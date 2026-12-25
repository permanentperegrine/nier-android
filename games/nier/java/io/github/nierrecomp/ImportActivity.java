package io.github.nierrecomp;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.File;

/**
 * Prepares the game once (its own process, ":import": the shader translator's runtime never shares the game's): writes
 * the base game the player picked with update 1.0.3 into Internal storage/NieR Automata (extract/romfs, exefs), then
 * extracts and translates its shaders into spirv (Importer, games/nier/import). Started by Launcher with the two
 * files' URIs and names (no update when the base game's file has it inside).
 */
public class ImportActivity extends Activity {
    static final String EXTRA_BASE = "base", EXTRA_BASE_NAME = "base_name", EXTRA_UPDATE = "update",
            EXTRA_UPDATE_NAME = "update_name";
    /** With this extra (and no others) the screen converts that .nsz to a .nsp in Download instead; its name goes with it. */
    static final String EXTRA_CONVERT = "convert", EXTRA_CONVERT_NAME = "convert_name";

    TextView status;
    ProgressBar bar;
    Button back;
    final Handler ui = new Handler(Looper.getMainLooper());
    volatile boolean running;
    boolean unpacked;

    String t(String spanish, String english) { return Lang.t(spanish, english); }

    int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Launcher.BACKGROUND);
        int pad = dp(32);
        root.setPadding(pad, pad, pad, pad);
        TextView title = new TextView(this);
        final boolean convert = getIntent().hasExtra(EXTRA_CONVERT);
        title.setText(convert ? t("Convirtiendo a .nsp", "Converting to .nsp") : t("Preparando el juego", "Preparing the game"));
        title.setTextColor(Launcher.PARCHMENT);
        title.setTextSize(28);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        root.addView(title);
        TextView note = new TextView(this);
        note.setText(convert ? t("Deja la app abierta hasta que termine. El .nsp queda en la carpeta Download; tu .nsz no cambia.",
                "Keep the app open until it ends. The .nsp goes to the Download folder; your .nsz is not changed.") : t("Solo hace falta una vez. Deja la app abierta hasta que termine: copia el juego con su "
                        + "actualización (unos 12 GB) y traduce sus shaders, unos minutos.",
                "This is needed only once. Keep the app open until it ends: it writes the game with its update (about "
                        + "12 GB) and translates its shaders, a few minutes."));
        note.setTextColor(Color.rgb(200, 200, 200));
        note.setTextSize(15);
        note.setPadding(0, dp(8), 0, dp(20));
        root.addView(note);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        root.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(24)));
        status = new TextView(this);
        status.setTextColor(Color.WHITE);
        status.setTextSize(17);
        status.setPadding(0, dp(12), 0, dp(12));
        root.addView(status);
        back = new Button(this);
        back.setAllCaps(false);
        back.setTextSize(18);
        back.setText(t("Volver", "Back"));
        back.setVisibility(View.GONE);
        back.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                finish();
            }
        });
        root.addView(back);
        setContentView(root);
        if (convert) convert();
        else start();
    }

    @Override
    public void onBackPressed() {
        if (!running) super.onBackPressed();
    }

    void convert() {
        final Uri source = Uri.parse(getIntent().getStringExtra(EXTRA_CONVERT));
        final String name = getIntent().getStringExtra(EXTRA_CONVERT_NAME);
        final File dir = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS);
        final String stem = name.replaceAll("(?i)\\.nsz$", "").replaceAll("[/\\\\:*?\"<>|]", "_");
        File free = new File(dir, stem + ".nsp");
        for (int k = 1; free.exists(); k++) free = new File(dir, stem + " (" + k + ").nsp");
        final File out = free;
        running = true;
        status.setText(t("Abriendo el archivo…", "Opening the file…"));
        new Thread(new Runnable() {
            @Override
            public void run() {
                int rc;
                String error = "";
                try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(source, "r")) {
                    dir.mkdirs();
                    rc = Importer.toNsp(f.getFd(), name, out.getPath());
                    if (rc != 0) error = Importer.error();
                } catch (Exception e) {
                    rc = 1;
                    error = String.valueOf(e.getMessage());
                }
                final int result = rc;
                final String message = error;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        running = false;
                        back.setVisibility(View.VISIBLE);
                        if (result == 1) {
                            status.setText(t("No se pudo convertir: ", "It could not be converted: ") + message);
                            return;
                        }
                        bar.setProgress(1000);
                        status.setText(Lang.f("Listo: Download/%s", "Done: Download/%s", out.getName()) + "\n" + (result == 0
                                ? t("Comprobado: el juego coincide con el original.", "Checked: the game matches the original.")
                                : t("Aviso: estas partes no coinciden con el original y puede que no funcione: ",
                                        "Warning: these parts do not match the original, so it may not work: ") + message));
                    }
                });
            }
        }).start();
        ui.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (!running) return;
                int[] p = Importer.progress();
                if (p[2] > 0) {
                    bar.setProgress((int) (1000L * p[1] / p[2]));
                    status.setText(Lang.f("Convirtiendo (%d de %d MB)…", "Converting (%d of %d MB)…", p[1], p[2]));
                }
                ui.postDelayed(this, 500);
            }
        }, 500);
    }

    void start() {
        final Uri base = Uri.parse(getIntent().getStringExtra(EXTRA_BASE)), update = getIntent().getStringExtra(EXTRA_UPDATE) == null
                ? null : Uri.parse(getIntent().getStringExtra(EXTRA_UPDATE));
        final String baseName = getIntent().getStringExtra(EXTRA_BASE_NAME), updateName = getIntent().getStringExtra(EXTRA_UPDATE_NAME);
        final File keys = Launcher.keysFile(this, "prod.keys"), titleKeys = Launcher.keysFile(this, "title.keys");
        final File data = Launcher.dataDir(), work = new File(getCacheDir(), "import");
        running = true;
        status.setText(t("Abriendo el juego…", "Opening the game…"));
        new Thread(new Runnable() {
            @Override
            public void run() {
                int rc;
                String error = "";
                try (ParcelFileDescriptor b = getContentResolver().openFileDescriptor(base, "r");
                     ParcelFileDescriptor u = update == null ? null : getContentResolver().openFileDescriptor(update, "r")) {
                    int jobs = Math.max(2, Runtime.getRuntime().availableProcessors());
                    data.mkdirs();
                    rc = Importer.run(b.getFd(), baseName, u == null ? -1 : u.getFd(), update == null ? "" : updateName, keys.getPath(),
                            titleKeys.exists() ? titleKeys.getPath() : "", data.getPath(), work.getPath(), jobs);
                    if (rc != 0) error = Importer.error();
                } catch (Exception e) {
                    rc = 1;
                    error = String.valueOf(e.getMessage());
                }
                final int result = rc;
                final String message = error;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        running = false;
                        back.setVisibility(View.VISIBLE);
                        if (result == 0) {
                            bar.setProgress(1000);
                            status.setText(t("Listo. Ya puedes jugar.", "Done. You can play now."));
                            setResult(RESULT_OK);
                        } else {
                            status.setText(t("No se pudo preparar el juego: ", "The game could not be prepared: ") + message);
                        }
                    }
                });
            }
        }).start();
        ui.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (!running) return;
                int[] p = Importer.progress();
                int phase = p[0], done = p[1], total = Math.max(1, p[2]);
                // the bar: writing the game 0-60 %, extracting 60-62 %, translating 62-99 %, finishing to 100 %
                double share = (double) Math.min(done, total) / total;
                // a compressed dump is unpacked first: that takes half of the writing's share
                if (phase == 6) unpacked = true;
                int value = phase == 6 ? (int) (300 * share)
                        : phase <= 1 ? unpacked ? 300 + (int) (300 * share) : (int) (600 * share) : phase == 2 ? 600 + (int) (20 * share)
                        : phase == 3 ? 620 + (int) (370 * share) : 990;
                bar.setProgress(value);
                if (phase == 1 && p[2] > 0)
                    status.setText(Lang.f("Copiando el juego con su actualización (%d de %d MB)…",
                            "Writing the game with its update (%d of %d MB)…", done, total));
                else if (phase == 6)
                    status.setText(Lang.f("Descomprimiendo tu copia (%d de %d MB)…", "Unpacking your compressed dump (%d of %d MB)…",
                            done, total));
                else if (phase == 2)
                    status.setText(Lang.f("Extrayendo los shaders del juego (%d de %d)…", "Extracting the game's shaders (%d of %d)…",
                            done, total));
                else if (phase == 3)
                    status.setText(Lang.f("Traduciendo los shaders (%d de %d)…", "Translating the shaders (%d of %d)…", done,
                            total));
                else if (phase == 4)
                    status.setText(t("Terminando…", "Finishing…"));
                ui.postDelayed(this, 500);
            }
        }, 500);
    }
}
