package io.github.nierrecomp;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.view.View;
import android.view.WindowManager;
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

    /** With these the screen copies the game's files from one folder to the other instead (GameFiles.copy). */
    static final String EXTRA_COPY_FROM = "copy_from", EXTRA_COPY_TO = "copy_to", RESULT_SPEED = "speed";
    /** With this the copy is one for the player (GameExport): the RomFS, or without EXTRA_COPY_FROM the ExeFS. */
    static final String EXTRA_DUMP = "dump";
    /** Where the game's files (extract/romfs) go when that is not the data folder. */
    static final String EXTRA_ROMFS = "romfs";

    TextView status;
    ProgressBar bar;
    MenuLook.Bar back;
    final Handler ui = new Handler(Looper.getMainLooper());
    volatile boolean running, stop;
    private volatile long[] at = {0, 0, 0};  // phase, done, total of the copy
    boolean unpacked;

    String t(String spanish, String english) { return Lang.t(spanish, english); }

    int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        MenuLook.Title title = new MenuLook.Title(this);
        final boolean convert = getIntent().hasExtra(EXTRA_CONVERT), copy = getIntent().hasExtra(EXTRA_COPY_TO),
                dump = getIntent().hasExtra(EXTRA_DUMP);
        title.set(copy ? t("Copiando los archivos del juego", "Copying the game's files") : convert ? t("Convirtiendo a .nsp", "Converting to .nsp") : t("Preparando el juego", "Preparing the game"));
        root.addView(title);
        TextView note = MenuLook.text(this, "", 15, MenuLook.INK);
        note.setText(dump ? t("Deja la app abierta hasta que termine. Los archivos se copian y luego se comprueban. Si lo paras, sigue donde estaba "
                        + "cuando vuelvas a elegir la misma carpeta.",
                "Keep the app open until it ends. The files are copied and then checked. If you stop it, it goes on from there when you "
                        + "choose the same folder again.") : copy ? t("Deja la app abierta hasta que termine. Copia unos 11 GB y luego los comprueba; según la tarjeta, puede tardar bastante. "
                        + "La copia de origen no se borra. Si lo paras, la próxima vez sigue donde estaba.",
                "Keep the app open until it ends. It copies about 11 GB and then checks them, which can take a long time with a slow card. "
                        + "The files that are copied from stay where they are. If you stop it, it goes on from there the next time.") : convert ? t("Deja la app abierta hasta que termine. El .nsp queda en la carpeta Download; tu .nsz no cambia.",
                "Keep the app open until it ends. The .nsp goes to the Download folder; your .nsz is not changed.") : t("Solo hace falta una vez. Deja la app abierta hasta que termine: copia el juego con su "
                        + "actualización (unos 12 GB) y traduce sus shaders, unos minutos.",
                "This is needed only once. Keep the app open until it ends: it writes the game with its update (about "
                        + "12 GB) and translates its shaders, a few minutes."));
        note.setPadding(0, dp(8), 0, dp(20));
        root.addView(note);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(1000);
        bar.setProgressTintList(android.content.res.ColorStateList.valueOf(MenuLook.INK));
        bar.setProgressBackgroundTintList(android.content.res.ColorStateList.valueOf(MenuLook.INK));
        root.addView(bar, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(24)));
        status = MenuLook.text(this, "", 17, MenuLook.INK);
        status.setPadding(0, dp(12), 0, dp(12));
        root.addView(status);
        back = new MenuLook.Bar(this, MenuLook.Bar.STRONG, 18, 44);
        back.set(t("Volver", "Back"), "");
        back.setVisibility(View.GONE);
        back.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (running) {
                    stop = true;
                    back.setEnabled(false);
                } else finish();
            }
        });
        root.addView(back);
        // Between the lines with their dots, and to scroll where a note is long and the screen low.
        LinearLayout all = new LinearLayout(this);
        all.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.topMargin = dp(20);
        all.addView(new MenuLook.Ornament(this), p);
        p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1);
        p.leftMargin = p.rightMargin = dp(28);
        p.topMargin = p.bottomMargin = dp(12);
        all.addView(MenuLook.scroll(this, root), p);
        all.addView(new MenuLook.Ornament(this));
        setContentView(MenuLook.page(this, all));
        if (copy) copy();
        else if (convert) convert();
        else start();
    }

    @Override
    public void onBackPressed() {
        if (!running) super.onBackPressed();
    }

    @Override
    protected void onDestroy() {
        stop = true;
        super.onDestroy();
    }

    void copy() {
        final String source = getIntent().getStringExtra(EXTRA_COPY_FROM);
        final boolean dump = getIntent().hasExtra(EXTRA_DUMP);
        final File to = new File(getIntent().getStringExtra(EXTRA_COPY_TO));
        running = true;
        back.set(t("Parar", "Stop"), "");
        back.setVisibility(View.VISIBLE);
        new Thread(new Runnable() {
            @Override
            public void run() {
                String error = null;
                int speed = 0;
                try {
                    GameFiles.Watch watch = new GameFiles.Watch() {
                        @Override
                        public boolean stop(int phase, long done, long total) {
                            at = new long[] {phase, done, total};
                            return stop;
                        }
                    };
                    if (source != null) speed = GameFiles.copy(new File(source), to, watch);
                    else {
                        java.util.Map<String, File> code = GameExport.exefs(Launcher.dataDir());
                        if (code.isEmpty()) throw new java.io.IOException("exefs");
                        speed = GameFiles.copy(code, to, watch);
                    }
                    if (dump) {  // so that file pickers and a PC list them at once
                        java.util.List<String> made = new java.util.ArrayList<>();
                        for (String n : GameFiles.list(to)) made.add(new File(to, n).getPath());
                        android.media.MediaScannerConnection.scanFile(getApplicationContext(), made.toArray(new String[0]), null, null);
                    }
                } catch (GameFiles.Stopped e) {
                    error = t("Parado.", "Stopped.");
                } catch (GameFiles.NoSpace e) {
                    error = Lang.f("No hay espacio: hacen falta %.1f GB y hay %.1f GB libres.", "Not enough space: %.1f GB are needed and %.1f GB are free.",
                            e.needed / 1e9, e.free / 1e9);
                } catch (GameFiles.Damaged e) {
                    error = Lang.f("%s no se leyó igual que se escribió, dos veces. Puede que la tarjeta esté dañada o sea falsa.",
                            "%s did not read back as it was written, twice. The card may be damaged or fake.", e.getMessage());
                } catch (Exception e) {
                    error = Lang.f("No se pudo copiar: %s", "It could not be copied: %s", String.valueOf(e.getMessage()));
                }
                final String message = error;
                final int mbs = speed;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        running = false;
                        back.setEnabled(true);
                        back.set(t("Volver", "Back"), "");
                        if (message != null) {
                            status.setText(message);
                            return;
                        }
                        bar.setProgress(1000);
                        status.setText(t("Listo: copiado y comprobado.", "Done: copied and checked.")
                                + (mbs > 0 ? " " + Lang.f("Velocidad de copia: %d MB/s.", "Copying speed: %d MB/s.", mbs) : "")
                                + (dump ? "\n" + to.getPath() : ""));
                        setResult(RESULT_OK, new Intent().putExtra(RESULT_SPEED, mbs));
                    }
                });
            }
        }).start();
        ui.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (!running) return;
                long[] p = at;
                if (p[2] > 0) {
                    // Copying is the longer half: 0-65 %, the check to 100 %.
                    double share = (double) p[1] / p[2];
                    bar.setProgress((int) (p[0] == GameFiles.COPYING ? 650 * share : 650 + 350 * share));
                    status.setText(p[0] == GameFiles.COPYING
                            ? Lang.f("Copiando (%d de %d MB)…", "Copying (%d of %d MB)…", p[1] >> 20, p[2] >> 20)
                            : Lang.f("Comprobando (%d de %d MB)…", "Checking (%d of %d MB)…", p[1] >> 20, p[2] >> 20));
                }
                ui.postDelayed(this, 500);
            }
        }, 500);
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
        final String romfs = getIntent().getStringExtra(EXTRA_ROMFS);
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
                            titleKeys.exists() ? titleKeys.getPath() : "", data.getPath(), romfs == null ? "" : romfs,
                            work.getPath(), jobs);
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
