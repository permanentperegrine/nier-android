package io.github.nierrecomp;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.drawable.Icon;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.FileOutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * The home screen in front of the game (GameActivity, a NativeActivity: libnier.so): checks for the player's data in Internal
 * storage/NieR Automata (asking for all-files access), shows the options and writes them to that folder's config.txt,
 * whose NX_* lines the runtime turns into its switches (the other keys it reads as settings):
 *   game text   the language of the game's texts (language=auto, default: the device's; or en-US, es, fr, de, it, ja,
 *               ko, zh-Hans, zh-Hant: runtime language.h hands it to the game as the console language)
 *   resolution  360p, 480p, 720p (default) or 1080p: NX_HANDHELD (1 below 1080p), resolution, NX_RENDER_RES, NX_RES
 *   fullscreen  the picture stretched to the whole screen (NX_STRETCH=1) or kept 16:9 (0, default)
 *   graphics    low (default), medium (default on a Snapdragon 8 Gen 2 or better: ThorSettings.strong) or high: textures one mip smaller (NX_LOD_BIAS=1), half a mip, or the game's own
 *   frame rate  30 (NX_FPS_CAP=30, default: runtime nvn_queue.cpp holds the present interval at 2), 40 or 60
 *   shadows     on (NX_SHADOWS=1, default), nearby only (2: the distant cascade is skipped) or off (0: runtime
 *               nvn_draw.cpp skips the draws into shadow maps)
 *   global illumination  experimental: how many of the game's 128 light volumes are used (NX_NIER_GI_VOLUMES, default all)
 *   minimum dynamic resolution  NX_NIER_MIN_SCALE: how low the game's dynamic resolution may take its 3D when the GPU
 *               is behind, 0.5, 0.6 (default), 0.7 or 0.8333 (the game's own floor; games/nier/game.cpp)
 *   3D upscaling  how a 3D scene below the window's resolution is enlarged: the game's own way (NX_UPSCALE=0,
 *               default), FSR 1 (1), FSR 1 without its sharpening (2) or Snapdragon GSR 1 (3, default on Adreno GPUs;
 *               runtime nvn_upscale.cpp)
 *   bloom       the glow around bright things: on (NX_DISABLE_BLOOM=0, default) or off (1: its picture is left black, runtime
 *               nvn_bloom.h)
 *   FPS counter off (default) or on (NX_SHOW_FPS)
 *   second screen  on (NX_SECOND_SCREEN=1, default: a panel on the device's other display, GameActivity) or off (0)
 *   main screen minimap  hidden while the second screen shows its map (NX_HIDE_MINIMAP=1, default, live.cpp) or shown (0)
 *   skip this launcher  SKIP_LAUNCHER=1: opening the app starts the game at once, but not after a crash or a start that did not
 *               get into the game; also in the menu during play (GameMenu), which can open this launcher too. Off until the
 *               game has run once, then on by itself unless the player chose (SkipLauncher)
 *   performance mode  several of these at once (PerformanceModes). On an AYN Thor the balanced one, which was measured there, is
 *               turned on once by itself, but for what the player changed (ThorSettings)
 *   developer options  DEBUG_TOOLS=1 shows what is there to find faults and to compare, and what was not worth it
 *               (DEVELOPERS). Off by default, and then all of those are as they normally are
 *   back button what Back does in the game: the port's menu (NX_BACK_MENU=1, default: GameMenu) or the minus button (0).
 *               Swipes from the top edge (that menu) and the right one (its settings) work either way
 *   d-pad during play  the game's shortcuts (NX_DPAD=0, default) or the camera's distance and the pod's fire (1: dpad.h)
 *   on-screen controls on (default) or off (NX_TOUCH_SHOW), their size (NX_TOUCH_SIZE) and opacity (NX_TOUCH_OPACITY),
 *               and where they are (NX_TOUCH_LAYOUT, written by ControlsEditor)
 *   touch stick and camera sensitivity  NX_STICK_SENSITIVITY and NX_CAMERA_SENSITIVITY, percent (100 default): how far
 *               the drawn left stick and the camera drag go for the same thumb travel (platform_android_input.cpp)
 *   copies on several cores  NX_COPY_THREADS: helpers for the upload copies (auto, default: 2 with 6 cores or more; 0 off)
 *   drawing on its own thread  experimental: NX_REPLAY_THREAD=1 replays the game's commands beside the game, not in it; 2 keeps that thread on
 *                       the fastest core
 *   early start for the GPU  experimental: NX_EARLY_SUBMIT=1 or 2 queues one or two parts of a frame while the rest
 *                       is still being recorded, only between render passes
 *   GPU hang diagnosis  off (NX_HANG_DIAGNOSIS=0, default), reduced (1: the log names the pass that the GPU stopped in) or
 *               detailed (2: the G-buffer pass is cut, so that the log names a few draws; more work for the GPU)
 *   GPU at full clock  off (default) or on (NX_GPU_TURBO=1: hotter; the runtime puts the normal clocks back when off)
 *   gamepad     physical controller buttons by position, Nintendo (NX_GAMEPAD_LAYOUT=0, default: the bottom button is
 *               B) or by label, Xbox / PC (1: the bottom button is A). On an AYN Thor by label is the default, and is what
 *               gives Nintendo's layout there (ThorSettings.byLetter)
 * They are shown by category (CATEGORIES), here and in the menu during play. Here each has a tab, in the look of the game's
 * menu (MenuLook): its settings are on the left, and the choices of the selected one on the right. "Advanced performance" and
 * "Developer options" are below the settings of the tabs "Performance" and "Game and app".
 * It imports or exports the saves (user/save, SaveFiles.java: a ZIP or a folder in, a ZIP in Download out), goes back to
 * one of the copies that are made of them after each save in the game (user/save_backups, SaveBackups.java), installs
 * or turns on and off the mods (mods/<Name>/romfs, Mods.java) and exports the logs (logcat tag "nier" and nx.log) to
 * Download/nier-log.txt.
 * The game data: the player picks their base game (.xci / .nsp, or compressed .xcz / .nsz), update 1.0.3 (.nsp / .nsz) and keys here, and
 * ImportActivity writes the game with its update to Internal storage/NieR Automata (exefs/, extract/romfs/) and
 * translates its shaders (spirv/), once. A data folder prepared on the PC (the same layout as private/nier) works too.
 * The icon: a home screen shortcut with a picture of the player's own (Android lets an app pin shortcuts, not change
 * its own icon).
 * Other lines of config.txt are kept as they were. The launcher itself speaks the device's language (Lang.java:
 * Spanish, English, French, German, Italian, Portuguese, Japanese, Korean, Chinese; English otherwise).
 */
public class Launcher extends Activity {
    static final String DATA = "NieR Automata";

    static final class Option {
        final String key, es, en;
        final String[] values, labelsEs, labelsEn;
        final int normal;  // the pick it starts with
        int pick;

        Option(String key, String es, String en, String[] values, String[] labelsEs, String[] labelsEn, int pick) {
            this.key = key;
            this.es = es;
            this.en = en;
            this.values = values;
            this.labelsEs = labelsEs;
            this.labelsEn = labelsEn;
            this.normal = this.pick = pick;
        }

        /** Whether the player can pick this one. Their own settings are no mode to pick, only what there is. */
        boolean offers(int which) { return which == pick || !values[which].equals(PerformanceModes.OWN); }

        /** The one with this value; without such a one it stays as it is. */
        void pick(String value) {
            for (int k = 0; value != null && k < values.length; k++)
                if (values[k].equals(value)) pick = k;
        }
    }

    /** Settings that belong together, in the order they are shown. */
    static final class Category {
        final String es, en;
        final List<String> keys;

        Category(String es, String en, String... keys) {
            this.es = es;
            this.en = en;
            this.keys = java.util.Arrays.asList(keys);
        }

        /** Those of `all` that are in it. */
        List<Option> of(List<Option> all) {
            List<Option> mine = new ArrayList<>();
            for (String key : keys)
                for (Option o : all)
                    if (o.key.equals(key)) mine.add(o);
            if (this == ADVANCED)  // with those that nobody has given a place
                for (Option o : all)
                    if (!placed(o.key)) mine.add(o);
            return mine;
        }

        private static boolean placed(String key) {
            for (Category c : CATEGORIES)
                if (c.keys.contains(key)) return true;
            return false;
        }
    }

    static final String SKIP = SkipLauncher.KEY, FRAME_GEN = "NX_FRAME_GEN";
    static final Category GAME = new Category("Juego y app", "Game and app", "language", SKIP, "NX_AWAY_PAUSE", "DEBUG_TOOLS"),
            PICTURE = new Category("Imagen", "Picture", "RESOLUTION", "NX_STRETCH", "GRAPHICS", "NX_UPSCALE", "NX_SHADOWS", "NX_DISABLE_BLOOM",
                    "NX_SHOW_FPS"),
            PERFORMANCE = new Category("Rendimiento", "Performance", PerformanceModes.KEY, "NX_FPS_CAP", FRAME_GEN),  // what any player is to see
            CONTROLS = new Category("Controles", "Controls", "NX_GAMEPAD_LAYOUT", "NX_BACK_MENU", "NX_DPAD", "NX_TOUCH_SHOW", "NX_TOUCH_HIDE",
                    "NX_TOUCH_SIZE", "NX_TOUCH_OPACITY", "NX_STICK_SENSITIVITY", "NX_CAMERA_SENSITIVITY"),
            SECOND_SCREEN = new Category("Segunda pantalla", "Second screen", "NX_SECOND_SCREEN", "NX_HIDE_MINIMAP"),
            ADVANCED = new Category("Rendimiento avanzado", "Advanced performance", "NX_NIER_MIN_SCALE", "NX_HOLD_FPS",
                    "NX_EVEN_PACING", "NX_REPLAY_THREAD", "NX_EARLY_SUBMIT", "NX_LATE_RESULTS", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN", "NX_SHOW_LESS",
                    "NX_PASS_BARRIER_NARROW"),
            // Shown only with DEBUG_TOOLS: what finds faults (the tests, the hang diagnosis), what gives the same picture either way or
            // a worse one, and what was not worth it when it was measured (docs/nvn/android-perf/THOR-2612.md).
            DEVELOPERS = new Category("Opciones de desarrollo", "Developer options", "NX_PERF_TEST", "NX_HANG_DIAGNOSIS", "NX_GPU_TURBO",
                    "NX_NIER_GI_VOLUMES", "NX_MAP_RATE", "NX_TEXEL_LAYERS", "NX_UPLOAD_RING_MB", "NX_COPY_THREADS", "NX_PASS_TRIM",
                    "NX_CLEARS_V2", "NX_IMAGE_STORAGE", "NX_DIRECT_LOOKUPS", "NX_LEAN_RECORDING", "NX_LEAN_CALLS", "NX_LEAN_RESULTS", "NX_STILL_LIGHT",
                    "NX_QUICK_WAKE");
    static final Category[] CATEGORIES = {GAME, PICTURE, PERFORMANCE, CONTROLS, SECOND_SCREEN, ADVANCED, DEVELOPERS};

    final List<Option> options = new ArrayList<>();
    final Map<String, String> config = new LinkedHashMap<>();
    static final int PICK_ZIP = 1, PICK_FOLDER = 2, PICK_ICON = 3, PICK_MOD = 4, PICK_DRIVER = 5, PICK_BASE = 6, PICK_UPDATE = 7,
            PICK_KEYS = 8, PREPARE = 9, PICK_CONVERT = 10, COPY = 11;

    String t(String spanish, String english) { return Lang.t(spanish, english); }

    String label(Option o) { return t(o.labelsEs[o.pick], o.labelsEn[o.pick]); }

    static File dataDir() { return new File(Environment.getExternalStorageDirectory(), DATA); }

    // Android 10 (API 29, the minimum) has no Environment.isExternalStorageManager: the call sits in a class of its own,
    // loaded only on 11 and later, so verifying the launcher on 10 never meets the missing method.
    static final class Api30Helper {
        static boolean isExternalStorageManager() { return Environment.isExternalStorageManager(); }
    }

    boolean hasAccess() {
        if (Build.VERSION.SDK_INT < 30)
            return checkSelfPermission(android.Manifest.permission.READ_EXTERNAL_STORAGE) == android.content.pm.PackageManager.PERMISSION_GRANTED;
        return Api30Helper.isExternalStorageManager();
    }

    String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception ignored) {
        }
        String last = uri.getLastPathSegment();
        return last == null ? "" : last.substring(last.lastIndexOf('/') + 1);
    }

    // ---- the game, prepared on the phone: the base game and update 1.0.3 the player picks, with their keys ----

    SharedPreferences prefs() { return getSharedPreferences("game", MODE_PRIVATE); }

    String gameUri(boolean update) { return prefs().getString(update ? "update_uri" : "base_uri", null); }

    String gameName(boolean update) { return prefs().getString(update ? "update_name" : "base_name", ""); }

    static File keysFile(Context c, String name) { return new File(new File(c.getFilesDir(), "keys"), name); }

    boolean hasKeys() { return keysFile(this, "prod.keys").length() > 0; }

    boolean readable(String uri) {
        if (uri == null) return false;
        try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(Uri.parse(uri), "r")) {
            return f != null;
        } catch (Exception e) {
            return false;
        }
    }

    // The base game (.xci / .nsp / .xcz / .nsz) or the update (.nsp / .nsz); the update is small (about 24 MB), the base game is not.
    void onGamePicked(Uri uri, boolean update) {
        String name = displayName(uri);
        String lower = name.toLowerCase(Locale.ROOT);
        long size = -1;
        try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(uri, "r")) {
            if (f != null) size = f.getStatSize();
        } catch (Exception ignored) {
        }
        boolean nsp = lower.endsWith(".nsp") || lower.endsWith(".nsz");
        boolean game = nsp || lower.endsWith(".xci") || lower.endsWith(".xcz");
        boolean looksUpdate = nsp && size >= 0 && size < (1L << 30);
        if (!game || (update && !nsp) || (update != looksUpdate && size >= 0)) {
            tell(t("Archivo no válido", "Not the right file"), update
                    ? t("Elige el .nsp o .nsz de la actualización 1.0.3 (v131072, unos 24 MB).",
                            "Choose update 1.0.3's .nsp or .nsz (v131072, about 24 MB).")
                    : t("Elige el .xci, .nsp o .nsz del juego base (el grande, no la actualización).",
                            "Choose the base game's .xci, .nsp or .nsz (the big one, not the update)."));
            return;
        }
        try {
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (Exception ignored) {  // a provider without persistable grants: works while the app runs
        }
        prefs().edit().putString(update ? "update_uri" : "base_uri", uri.toString())
                .putString(update ? "update_name" : "base_name", name).apply();
    }

    // prod.keys (and title.keys, when the dump needs it): copied into the app's own storage, never shared or logged.
    void onKeysPicked(Intent data) {
        List<Uri> uris = new ArrayList<>();
        ClipData clip = data.getClipData();
        if (clip != null)
            for (int k = 0; k < clip.getItemCount(); k++) uris.add(clip.getItemAt(k).getUri());
        else if (data.getData() != null) uris.add(data.getData());
        boolean prod = false;
        for (Uri uri : uris) {
            String name = displayName(uri).toLowerCase(Locale.ROOT);
            String target = name.contains("title") ? "title.keys" : "prod.keys";
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                byte[] buf = new byte[1 << 20];
                int n = 0, r;
                while (in != null && n < buf.length && (r = in.read(buf, n, buf.length - n)) > 0) n += r;
                String text = new String(buf, 0, n, "UTF-8");
                if (target.equals("prod.keys") && !text.contains("header_key") && !text.contains("master_key_00")) continue;
                File f = keysFile(this, target);
                f.getParentFile().mkdirs();
                try (OutputStream out = new FileOutputStream(f)) {
                    out.write(buf, 0, n);
                }
                prod |= target.equals("prod.keys");
            } catch (Exception ignored) {
            }
        }
        if (!prod && !hasKeys())
            tell(t("Claves no válidas", "Not a keys file"),
                    t("Ese archivo no tiene las claves (header_key). Elige el prod.keys de tu consola.",
                            "That file has no keys (header_key). Choose your console's prod.keys."));
    }

    // What the base game's file holds (Importer.inspect), looked up once per file and keys. Null: not known.
    long[] contents;
    String contentsOf, contentsError = "";

    void lookInside() {
        String uri = gameUri(false);
        String id = uri + "|" + keysFile(this, "prod.keys").lastModified() + "|" + keysFile(this, "title.keys").lastModified();
        if (id.equals(contentsOf)) return;
        contentsOf = id;
        contents = null;
        contentsError = "";
        if (uri == null || !hasKeys()) return;
        try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(Uri.parse(uri), "r")) {
            contents = Importer.inspect(f.getFd(), gameName(false), keysFile(this, "prod.keys").getPath(),
                    keysFile(this, "title.keys").getPath());
            if (contents == null) contentsError = Importer.error();
        } catch (Exception | LinkageError e) {
            contentsError = String.valueOf(e.getMessage());
        }
    }

    // A .nsz as the .nsp it was made from, in Download, for other programs (ImportActivity shows the progress).
    void convert(Uri uri) {
        String name = displayName(uri);
        if (!name.toLowerCase(Locale.ROOT).endsWith(".nsz")) {
            tell(t("Archivo no válido", "Not the right file"), t("Elige un archivo .nsz.", "Choose a .nsz file."));
            return;
        }
        Intent i = new Intent(this, ImportActivity.class);
        i.putExtra(ImportActivity.EXTRA_CONVERT, uri.toString());
        i.putExtra(ImportActivity.EXTRA_CONVERT_NAME, name);
        i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        startActivity(i);
    }

    // The chosen files' titles and file names, to check with one's own eyes (or in a screenshot).
    void showInside() {
        if (!hasKeys() || gameUri(false) == null) {
            tell(t("Qué hay dentro", "What's inside"), t("Elige antes el juego base y tus claves.", "Choose the base game and your keys first."));
            return;
        }
        StringBuilder text = new StringBuilder();
        for (boolean update : new boolean[] {false, true}) {
            if (gameUri(update) == null) continue;
            if (text.length() > 0) text.append("\n\n");
            text.append(gameName(update)).append("\n\n");
            try (ParcelFileDescriptor f = getContentResolver().openFileDescriptor(Uri.parse(gameUri(update)), "r")) {
                text.append(Importer.report(f.getFd(), gameName(update), keysFile(this, "prod.keys").getPath(),
                        keysFile(this, "title.keys").getPath()));
            } catch (Exception | LinkageError e) {
                text.append(e.getMessage());
            }
        }
        tell(t("Qué hay dentro", "What's inside"), text.toString());
    }

    // The base game's file has update 1.0.3 in it too: no other file is needed.
    boolean updateInside() {
        lookInside();
        return contents != null && contents[1] == 1 && contents[3] == 1;
    }

    void prepare() {
        Intent i = new Intent(this, ImportActivity.class);
        i.putExtra(ImportActivity.EXTRA_BASE, gameUri(false));
        i.putExtra(ImportActivity.EXTRA_BASE_NAME, gameName(false));
        if (!updateInside()) {
            i.putExtra(ImportActivity.EXTRA_UPDATE, gameUri(true));
            i.putExtra(ImportActivity.EXTRA_UPDATE_NAME, gameName(true));
        }
        if (GameStorage.onCard(this)) i.putExtra(ImportActivity.EXTRA_ROMFS, GameStorage.romfs(this).getPath());
        startActivityForResult(i, PREPARE);
    }

    boolean dataReady() { return missingData().isEmpty() && wrongBuild() == null; }

    // What the play button does first when the data is not ready: pick what is missing, then prepare.
    void nextStep() {
        if (!readable(gameUri(false))) pick(PICK_BASE, "*/*", false);
        else if (!hasKeys()) pick(PICK_KEYS, "*/*", true);  // before the update: they tell if the file has it inside
        else if (!updateInside() && !readable(gameUri(true))) pick(PICK_UPDATE, "*/*", false);
        else prepare();
    }

    void pick(int request, String type, boolean multiple) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(type);
        if (multiple) i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        startActivityForResult(i, request);
    }

    // A home screen shortcut with the player's picture (cropped to a square; an adaptive icon, so the home screen gives
    // it its own shape).
    void onIconPicked(Uri uri) {
        try {
            Bitmap src;
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                src = BitmapFactory.decodeStream(in);
            }
            if (src == null) throw new IllegalArgumentException("not a picture");
            int side = Math.min(src.getWidth(), src.getHeight());
            Bitmap square = Bitmap.createBitmap(src, (src.getWidth() - side) / 2, (src.getHeight() - side) / 2, side, side);
            Bitmap icon = Bitmap.createScaledBitmap(square, 432, 432, true);
            ShortcutManager sm = getSystemService(ShortcutManager.class);
            if (sm == null || !sm.isRequestPinShortcutSupported()) {
                tell(t("Icono", "Icon"), t("Tu pantalla de inicio no admite accesos directos.",
                        "Your home screen does not support shortcuts."));
                return;
            }
            Intent launch = new Intent(this, Launcher.class).setAction(Intent.ACTION_MAIN);
            ShortcutInfo info = new ShortcutInfo.Builder(this, "picture_" + System.currentTimeMillis())
                    .setShortLabel("NieR").setLongLabel("NieR Automata").setIcon(Icon.createWithAdaptiveBitmap(icon))
                    .setIntent(launch).build();
            sm.requestPinShortcut(info, null);
            tell(t("Icono", "Icon"), t("Acepta el aviso para poner el acceso directo con tu imagen en la pantalla de inicio. "
                            + "El icono del cajón de apps no cambia: Android no deja que una app cambie el suyo.",
                    "Accept the prompt to put the shortcut with your picture on the home screen. The icon in the app "
                            + "drawer stays: Android does not let an app change its own."));
        } catch (Exception e) {
            tell(t("Icono", "Icon"), t("No se pudo usar esa imagen.", "That picture could not be used."));
        }
    }

    // ---- the game data, prepared on the PC ----

    // What the game needs in the data folder: the game's files (extract/romfs, with its CPKs), the translated shaders
    // (spirv/, results.tsv holds their records) and the game's code: analysis/main.bin for the recompiled build (the
    // runtime's loader.cpp), exefs/main for the native one.
    List<String> missingData() {
        List<String> missing = new ArrayList<>();
        File d = dataDir();
        if (!GameFiles.ready(GameStorage.romfs(this))) missing.add("extract/romfs/data000.cpk");
        if (!new File(d, "spirv/results.tsv").canRead()) missing.add("spirv/results.tsv");
        if (!new File(d, "exefs/main").canRead()) missing.add("exefs/main");
        if (!new File(d, "exefs/sdk").canRead()) missing.add("exefs/sdk");
        return missing;
    }

    // The build ID the port is made for (NieR:Automata The End of YoRHa Edition, update 1.0.3): the start of
    // exefs/main's module ID (NSO header +0x40), as games/nier/game.cpp names it. The native build refuses another
    // (runtime main.cpp); say so here instead of closing.
    static final String BUILD_ID = "3C10EC35C5EF4C36";

    // Null when exefs/main is missing or a valid NSO image (US/EU/JP/Asia builds are all accepted).
    String wrongBuild() {
        File main = new File(dataDir(), "exefs/main");
        if (!main.canRead()) return null;
        byte[] magic = new byte[4];
        try (java.io.RandomAccessFile f = new java.io.RandomAccessFile(main, "r")) {
            f.readFully(magic);
        } catch (java.io.IOException e) {
            return "?";
        }
        if (magic[0] == 'N' && magic[1] == 'S' && magic[2] == 'O' && magic[3] == '0') return null;
        return "?";
    }

    /**
     * A Qualcomm GPU: its kernel driver is there. "3D upscaling" is then Snapdragon GSR 1 unless the player chose otherwise: on
     * an Adreno 740 it cost no measurable power. It would run on other GPUs too, but what it costs there is not known.
     */
    static boolean adreno() { return new File("/dev/kgsl-3d0").exists(); }

    /** An Arm Mali GPU on Arm's kernel driver (Pixel from the 6 on, Dimensity, Exynos before Xclipse), which MaliSX2 needs. */
    private static boolean mali() { return new File("/dev/mali0").exists(); }

    /** The GPUs that there are custom drivers for. */
    private static boolean takesDriver() { return adreno() || mali(); }

    /** Every setting, each at its default; for the menu during play too (GameMenu). */
    static boolean byLetter;  // ThorSettings.byLetter of this device, since lookAtButtons

    /** To be called before allOptions(). */
    static void lookAtButtons(Context c) {
        byLetter = ThorSettings.byLetter(Build.MANUFACTURER, Build.MODEL, buttonStyle(c));
    }

    private static String buttonStyle(Context c) {
        try {
            return android.provider.Settings.System.getString(c.getContentResolver(), ThorSettings.STYLE);
        } catch (RuntimeException e) {  // not for apps, on some version of the system
            return null;
        }
    }

    static List<Option> allOptions() {
        List<Option> options = new ArrayList<>();
        options.add(new Option(SKIP, "Abrir el juego directamente", "Skip this launcher", new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado (se cambia en el menú de ajustes del juego)"},
                new String[] {"Off", "On (change it in the settings menu during play)"}, 0));
        // The game's texts (runtime language.h): its own language names, as a console lists them.
        options.add(new Option("language", "Idioma de textos y subtítulos", "Text and subtitle language",
                new String[] {"auto", "en-US", "es", "fr", "de", "it", "ja", "ko", "zh-Hans", "zh-Hant"},
                new String[] {"Automático (idioma del dispositivo)", "English", "Español", "Français", "Deutsch",
                        "Italiano", "日本語", "한국어", "简体中文", "繁體中文"},
                new String[] {"Automatic (device language)", "English", "Español", "Français", "Deutsch", "Italiano",
                        "日本語", "한국어", "简体中文", "繁體中文"}, 0));
        options.add(new Option("RESOLUTION", "Resolución", "Resolution",
                new String[] {"360p", "480p", "720p", "1080p"},
                new String[] {"360p", "480p", "720p", "1080p"},
                new String[] {"360p", "480p", "720p", "1080p"}, 2));
        options.add(new Option("NX_STRETCH", "Pantalla completa (estirar)", "Fullscreen (stretch)",
                new String[] {"0", "1"},
                new String[] {"Desactivada", "Activada"},
                new String[] {"Off", "On"}, 0));
        options.add(new Option("GRAPHICS", "Gráficos", "Graphics", new String[] {"low", "medium", "high"},
                new String[] {"Bajos", "Medios", "Altos"}, new String[] {"Low", "Medium", "High"}, ThorSettings.strong(Build.BOARD, soc()) ? 1 : 0));
        options.add(new Option("NX_FPS_CAP", "Fotogramas por segundo", "Frame rate", new String[] {"30", "40", "60"},
                new String[] {"30 fps (lo más seguro en cualquier dispositivo)", "40 fps (en una AYN Thor, casi un tercio menos de consumo que a 60)", "60 fps (recomendado para AYN Thor y similares)"},
                new String[] {"30 fps (the safest on any device)", "40 fps (on an AYN Thor nearly a third less power than at 60)", "60 fps (recommended for AYN Thor and similar)"}, 0));
        // Not a setting of its own: sets those of PerformanceModes, and shows which of them they are.
        options.add(new Option(PerformanceModes.KEY, "Modo de rendimiento", "Performance mode",
                new String[] {PerformanceModes.OWN, PerformanceModes.STANDARD, PerformanceModes.BATTERY, PerformanceModes.BATTERY_FRAMES, PerformanceModes.BALANCED,
                        PerformanceModes.SMOOTH, PerformanceModes.FULL, PerformanceModes.LIGHT},
                new String[] {"Tus propios ajustes (cambiados uno a uno)", "Estándar (720p; lo más seguro en cualquier dispositivo)",
                        "Ahorro de batería (3D siempre al 70 % de 1080p; menos consumo que «Equilibrado»)",
                        "Ahorro de batería con generación de fotogramas (40 fps, 3D siempre al 70 %; en una AYN Thor, cerca de un cuarto menos de consumo que a 60 fps)",
                        "Equilibrado (3D del 70 al 100 % de 1080p; recomendado para AYN Thor y similares)",
                        "Máxima fluidez (3D al 50 %; imagen más suave y menos bajadas)",
                        "1080p completos (3D siempre al 100 %; más nítido, con más consumo y más bajadas)",
                        "Balanced at 720p (3D at 60 to 100% of 720p; for devices too slow for 1080p)"},  // not translated yet
                new String[] {"Your own settings (changed one by one)", "Standard (720p; the safest on any device)",
                        "Battery saver (3D always at 70% of 1080p; less power than \"Balanced\")",
                        "Battery saver with frame generation (40 fps, 3D always at 70%; on an AYN Thor about a quarter less power than 60 fps)",
                        "Balanced (3D at 70 to 100% of 1080p; recommended for AYN Thor and similar)",
                        "Smoothest (3D at 50%; softer picture, fewer dips)",
                        "Full 1080p (3D always at 100%; sharper, more power and more dips)",
                        "Balanced at 720p (3D at 60 to 100% of 720p; for devices too slow for 1080p)"}, 1));
        options.add(new Option("NX_SHADOWS", "Sombras", "Shadows", new String[] {"0", "2", "1"},
                new String[] {"Desactivadas", "Solo cercanas (experimental)", "Activadas"},
                new String[] {"Off", "Nearby only (experimental)", "On"}, 2));
        options.add(new Option("NX_NIER_GI_VOLUMES", "Iluminación global (experimental)", "Global illumination (experimental)",
                new String[] {"128", "64", "32", "16"},
                new String[] {"Completa (la del juego)", "1/2 de los volúmenes de luz", "1/4", "1/8 (más rápida)"},
                new String[] {"Full (the game's)", "1/2 of the light volumes", "1/4", "1/8 (fastest)"}, 0));
        options.add(new Option("NX_NIER_MIN_SCALE", "Resolución dinámica mínima", "Minimum dynamic resolution",
                new String[] {"0.5", "0.6", "0.7", "0.8333", "1"},
                new String[] {"50 % (más fluido)", "60 %", "70 %", "83 % (la del juego)", "100 % (siempre completa)"},
                new String[] {"50% (smoother)", "60%", "70%", "83% (the game's)", "100% (always full)"}, 1));
        options.add(new Option("NX_UPSCALE", "Escalado de la imagen 3D", "3D upscaling",
                new String[] {"0", "1", "2", "3"},
                new String[] {"El del juego (más suave)", "FSR 1 (más nítido; algo más de trabajo para la GPU)",
                        "FSR 1 sin realce de nitidez (menos trabajo)", "Snapdragon GSR 1 (casi tan nítido; pensado para GPU Adreno, donde es lo normal)"},
                new String[] {"The game's (softer)", "FSR 1 (sharper; a little more work for the GPU)",
                        "FSR 1 without its sharpening (less work)", "Snapdragon GSR 1 (nearly as sharp; made for Adreno GPUs, normal there)"}, adreno() ? 3 : 0));
        options.add(new Option("NX_DISABLE_BLOOM", "Bloom", "Bloom",
                new String[] {"0", "1"},
                new String[] {"Activado (normal)", "Desactivado"},
                new String[] {"On (normal)", "Off"}, 0));
        options.add(new Option("NX_SHOW_FPS", "Contador de FPS", "FPS counter", new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado"}, new String[] {"Off", "On"}, 0));
        options.add(new Option("NX_SECOND_SCREEN", "Segunda pantalla", "Second screen", new String[] {"1", "0"},
                new String[] {"Activada", "Desactivada"}, new String[] {"On", "Off"}, 0));
        options.add(new Option("NX_MAP_RATE", "Mapa de la segunda pantalla", "Second screen map", new String[] {"60", "30", "20"},
                new String[] {"Cada fotograma (normal)", "30 veces por segundo (menos batería)", "20 veces por segundo (menos batería)"},
                new String[] {"Every frame (normal)", "30 times a second (less battery)", "20 times a second (less battery)"}, 0));
        options.add(new Option("NX_HIDE_MINIMAP", "Minimapa en la pantalla principal", "Main screen minimap",
                new String[] {"0", "1"},
                new String[] {"Visible", "Oculto (si está en la segunda pantalla)"},
                new String[] {"Shown", "Hidden (while the second screen shows it)"}, 1));
        options.add(new Option("NX_BACK_MENU", "Botón Atrás en el juego", "Back button in the game", new String[] {"1", "0"},
                new String[] {"Menú de logros y ajustes (Atrás lo abre durante la partida)",
                    "Botón menos (Atrás abre el menú de atajos del juego. Deslizar desde el borde derecho sigue abriendo estos ajustes)"},
                new String[] {"Achievements and settings (Back opens their menu while you play)",
                    "Minus button (Back opens the game's shortcut menu. A swipe from the right edge still opens these settings)"}, 0));
        options.add(new Option("NX_DPAD", "Cruceta durante la partida", "D-pad while you play", new String[] {"0", "1"},
                new String[] {"La del juego (normal)", "Cámara y disparo del pod (arriba: acerca la cámara; abajo: la aleja; derecha: el pod dispara sin parar, sí o no)"},
                new String[] {"The game's (normal)", "Camera and pod fire (up: camera closer, down: further away, right: constant pod fire on or off)"}, 0));
        options.add(new Option("NX_TOUCH_SHOW", "Controles táctiles", "On-screen controls", new String[] {"1", "0"},
                new String[] {"Activados", "Desactivados"}, new String[] {"On", "Off"}, 0));
        options.add(new Option("NX_TOUCH_HIDE", "Ocultar controles en pantalla", "Hide on-screen controls",
                new String[] {"0", "1"},
                new String[] {"Visibles", "Ocultos (invisibles pero funcionales)"},
                new String[] {"Visible", "Hidden (invisible but functional)"}, 0));
        options.add(new Option("NX_TOUCH_SIZE", "Tamaño de los botones", "Button size",
                new String[] {"80", "100", "125"}, new String[] {"Pequeño", "Normal", "Grande"},
                new String[] {"Small", "Normal", "Large"}, 1));
        options.add(new Option("NX_TOUCH_OPACITY", "Opacidad de los botones", "Button opacity",
                new String[] {"50", "85", "100"}, new String[] {"Baja", "Normal", "Alta"},
                new String[] {"Low", "Normal", "High"}, 1));
        options.add(new Option("NX_STICK_SENSITIVITY", "Sensibilidad de la palanca táctil", "Touch stick sensitivity",
                new String[] {"50", "75", "100", "125", "150", "200"},
                new String[] {"50%", "75%", "100%", "125%", "150%", "200%"},
                new String[] {"50%", "75%", "100%", "125%", "150%", "200%"}, 2));
        options.add(new Option("NX_CAMERA_SENSITIVITY", "Sensibilidad de la cámara táctil", "Touch camera sensitivity",
                new String[] {"50", "75", "100", "125", "150", "200", "250"},
                new String[] {"50%", "75%", "100%", "125%", "150%", "200%", "250%"},
                new String[] {"50%", "75%", "100%", "125%", "150%", "200%", "250%"}, 2));
        // By position or by letter. What that comes to is the other way round where the right button reports A (ThorSettings.byLetter).
        String[] nintendo = {"Nintendo (A a la derecha, B abajo)", "Nintendo (A right, B down)"},
                xbox = {"Xbox / PC (A abajo, B a la derecha)", "Xbox / PC (A down, B right)"};
        options.add(new Option("NX_GAMEPAD_LAYOUT", "Botones del mando físico", "Physical gamepad buttons",
                new String[] {"0", "1"},
                new String[] {byLetter ? xbox[0] : nintendo[0], byLetter ? nintendo[0] : xbox[0]},
                new String[] {byLetter ? xbox[1] : nintendo[1], byLetter ? nintendo[1] : xbox[1]}, byLetter ? 1 : 0));
        options.add(new Option("NX_UPLOAD_RING_MB", "Buffer de carga GPU (Streaming)", "GPU upload buffer (Streaming)",
                new String[] {"auto", "64", "128", "256"},
                new String[] {"Automático (según la RAM)", "64 MB (Dispositivos 4-6 GB)",
                        "128 MB (Mapas grandes / 8 GB+ RAM)", "256 MB (12 GB+ RAM)"},
                new String[] {"Automatic (by the device's RAM)", "64 MB (4-6 GB devices)",
                        "128 MB (Large maps / 8 GB+ RAM)", "256 MB (12 GB+ RAM)"}, 0));
        options.add(new Option("NX_COPY_THREADS", "Copias en varios núcleos", "Copies on several cores",
                new String[] {"auto", "0", "1", "2", "3"},
                new String[] {"Automático", "Desactivado", "1 núcleo más", "2 núcleos más", "3 núcleos más"},
                new String[] {"Automatic", "Off", "1 more core", "2 more cores", "3 more cores"}, 0));
        options.add(new Option("NX_REPLAY_THREAD", "Dibujo en un hilo aparte (experimental)",
                "Drawing on its own thread (experimental)", new String[] {"0", "1", "2"},
                new String[] {"Desactivado", "Activado", "Activado, con el núcleo más rápido para él"},
                new String[] {"Off", "On", "On, with the fastest core to itself"}, 0));
        options.add(new Option("NX_EARLY_SUBMIT", "La GPU empieza antes (experimental)", "Early start for the GPU (experimental)",
                new String[] {"0", "1", "2"},
                new String[] {"Desactivado", "Activado", "Aún antes"}, new String[] {"Off", "On", "Even earlier"}, 0));
        // Up to 1.0.1 another key, NX_GPU_TRAIL_SPLIT, whose "detailed" config.txt has for everyone, chosen or not.
        options.add(new Option("NX_HANG_DIAGNOSIS", "Diagnóstico de bloqueos de la GPU", "GPU hang diagnosis",
                new String[] {"0", "1", "2"},
                new String[] {"Desactivado (normal)", "Reducido (para informar de un bloqueo)", "Detallado (más preciso y más lento)"},
                new String[] {"Off (normal)", "Reduced (to report a freeze)", "Detailed (more exact, slower)"}, 0));
        options.add(new Option("NX_LATE_RESULTS", "No esperar los resultados de la GPU (experimental)",
                "Do not wait for the GPU's results (experimental)", new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado (llegan al juego un fotograma tarde)"},
                new String[] {"Off", "On (they reach the game a frame late)"}, 0));
        options.add(new Option("NX_PASS_TRIM", "Omitir superficies sin uso (experimental)", "Skip unused targets (experimental)",
                new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado (menos trabajo de memoria para la GPU)"},
                new String[] {"Off", "On (less memory traffic for the GPU)"}, 0));
        options.add(new Option("NX_KEEP_UPLOADS", "Reutilizar la geometría sin cambios (experimental)",
                "Reuse unchanged geometry (experimental)", new String[] {"0", "1", "2"},
                new String[] {"Desactivado", "Activado (menos copias, hasta 192 MB más de memoria)",
                        "Activado, comprobada cada cuarto fotograma (menos consumo; un cambio puede verse 3 tarde)"},
                new String[] {"Off", "On (fewer copies, up to 192 MB more memory)",
                        "On, checked every fourth frame (less power; a change may show 3 frames late)"}, 0));
        options.add(new Option("NX_SKIP_HIDDEN", "Omitir objetos ocultos (experimental)",
                "Skip hidden objects (experimental)", new String[] {"0", "1", "2"},
                new String[] {"Desactivado", "Activado (menos trabajo; algo que aparece puede verse unos fotogramas tarde)",
                        "Activado, también en las sombras"},
                new String[] {"Off", "On (less work; something coming into view may show a few frames late)", "On, in shadows too"}, 0));
        options.add(new Option("NX_SHOW_LESS", "Al aparecer objetos ocultos, dibujar menos (experimental)",
                "Draw less when hidden objects appear (experimental)", new String[] {"0", "1"},
                new String[] {"Desactivado (se dibuja todo por un momento)", "Activado (menos tirones al correr; algo puede verse un poco más tarde)"},
                new String[] {"Off (everything is drawn for a moment)", "On (fewer dips while running; things may show a little later)"}, 0));
        options.add(new Option("NX_EVEN_PACING", "Mostrar los fotogramas al ritmo de la pantalla (experimental)",
                "Show frames in step with the screen (experimental)", new String[] {"0", "1"},
                new String[] {"Desactivado (cada fotograma en cuanto está listo)", "Activado (movimiento más uniforme; algo más de retardo en los controles)"},
                new String[] {"Off (each frame as soon as it is ready)", "On (more even motion; slightly more input delay)"}, 0));
        options.add(new Option(FRAME_GEN, "Generación de fotogramas (experimental)",
                "Frame generation (experimental)", new String[] {"0", "1"},
                new String[] {"Desactivada", "Activada (60 fps se ven como 120, y 30 como 60; los controles responden un poco más tarde, y se pausa en los sitios más exigentes)"},
                new String[] {"Off", "On (60 fps looks like 120, and 30 like 60; controls react slightly later, and it pauses in the most demanding places)"}, 0));
        options.add(new Option("NX_PASS_BARRIER_NARROW", "Menos esperas en la GPU (experimental)",
                "Less waiting on the GPU (experimental)", new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado (puede dar más fotogramas; si ves parpadeos o bandas negras, desactívalo)"},
                new String[] {"Off", "On (may raise the frame rate; turn it off if you see flicker or black bands)"}, 0));
        options.add(new Option("NX_AWAY_PAUSE", "Pausar el juego con la pantalla apagada o en otra app",
                "Pause the game while the screen is off or another app is open", new String[] {"1", "0"},
                new String[] {"Activado (vuelve con menos tirones)", "Desactivado (el juego sigue en segundo plano)"},
                new String[] {"On (smoother when you come back)", "Off (the game goes on in the background)"}, 0));
        options.add(new Option("NX_CLEARS_V2", "Borrar superficies al dibujar (experimental)",
                "Clear targets as part of drawing (experimental)", new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado (menos trabajo de memoria para la GPU)"},
                new String[] {"Off", "On (less memory traffic for the GPU)"}, 0));
        options.add(new Option("NX_IMAGE_STORAGE", "Superficies comprimidas (experimental)",
                "Compressed render targets (experimental)", new String[] {"1", "0"},
                new String[] {"Desactivado", "Activado (puede ahorrar memoria de vídeo en Adreno; reinicia el juego)"},
                new String[] {"Off", "On (may save GPU memory traffic on Adreno; from the next start)"}, 0));
        options.add(new Option("NX_TEXEL_LAYERS", "Corregir la luz ambiental",
                "Ambient light fix", new String[] {"0", "1"},
                new String[] {"Desactivada (sombras más duras)", "Activada (normal; cada lugar con su propia luz ambiental)"},
                new String[] {"Off (harsher shadows)", "On (normal; each place has its own ambient light)"}, 1));
        options.add(new Option("NX_DIRECT_LOOKUPS", "Lecturas directas en los shaders",
                "Direct lookups in the shaders", new String[] {"0", "1"},
                new String[] {"Desactivadas (para comparar)", "Activadas (normal; misma imagen, menos trabajo para la GPU)"},
                new String[] {"Off (to compare)", "On (normal; same picture, less work for the GPU)"}, 1));
        options.add(new Option("NX_LEAN_RECORDING", "Grabar los comandos con menos trabajo",
                "Record commands with less work", new String[] {"0", "1"},
                new String[] {"Desactivado (para comparar)", "Activado (normal; misma imagen, menos trabajo para el procesador)"},
                new String[] {"Off (to compare)", "On (normal; same picture, less work for the processor)"}, 1));
        options.add(new Option("NX_LEAN_CALLS", "Llamadas gráficas del juego por el camino corto",
                "The game's graphics calls take the short way", new String[] {"0", "1"},
                new String[] {"Desactivado (para comparar)", "Activado (normal; misma imagen, menos trabajo para el procesador)"},
                new String[] {"Off (to compare)", "On (normal; same picture, less work for the processor)"}, 1));
        options.add(new Option("NX_STILL_LIGHT", "No recalcular la luz indirecta si nada cambia",
                "Leave indirect light alone while nothing changes it", new String[] {"0", "1"},
                new String[] {"Desactivado (para comparar)", "Activado (normal; misma imagen, menos trabajo para el procesador)"},
                new String[] {"Off (to compare)", "On (normal; same picture, less work for the processor)"}, 1));
        options.add(new Option("NX_QUICK_WAKE", "Despertar los hilos del juego en menos pasos",
                "Wake the game's threads in fewer steps", new String[] {"0", "1"},
                new String[] {"Desactivado", "Activado (no ahorró nada al medirlo)"},
                new String[] {"Off", "On (saved nothing when measured)"}, 0));
        options.add(new Option("NX_LEAN_RESULTS", "Copiar las listas de luces una sola vez",
                "Copy the light lists only once", new String[] {"0", "1"},
                new String[] {"Desactivado (para comparar)", "Activado (normal; misma imagen, menos copias en memoria)"},
                new String[] {"Off (to compare)", "On (normal; same picture, fewer copies in memory)"}, 1));
        options.add(new Option("NX_HOLD_FPS", "Bajar la resolución 3D para mantener los fps (experimental)",
                "Lower the 3D resolution to hold the frame rate (experimental)", new String[] {"0", "1", "2"},
                new String[] {"Desactivado", "Activado (hasta la resolución dinámica mínima)",
                        "Siempre en la resolución dinámica mínima (menos consumo)"},
                new String[] {"Off", "On (down to the minimum dynamic resolution)",
                        "Always at the minimum dynamic resolution (less power)"}, 0));
        options.add(new Option("NX_GPU_TURBO", "GPU a máxima frecuencia", "GPU at full clock", new String[] {"0", "1"},
                new String[] {"Desactivada", "Activada (más calor y batería)"},
                new String[] {"Off", "On (more heat and battery use)"}, 0));
        options.add(new Option("NX_PERF_TEST", "Prueba de rendimiento", "Performance test", new String[] {"0", "1", "2", "3", "4"},
                new String[] {"Desactivada", "Velocidad (alterna ajustes cada 8 s y los mide en el registro)",
                        "Consumo (desactiva una mejora distinta cada 12 s y mide el consumo; quieto y sin cargador)",
                        "Parpadeo (busca qué se pierde en fotogramas sueltos; quédate quieto donde parpadea)",
                        "General (no cambia nada; marcar un momento graba 20 s de lo que hacen los hilos)"},
                new String[] {"Off", "Speed (switches settings every 8 s and measures them in the log)",
                        "Power (turns another improvement off every 12 s and measures the watts; stand still, on battery)",
                        "Flicker (stand still where it flickers; records what goes with it)",
                        "General (changes nothing; marking a moment records what the threads do for 20 s)"}, 0));
        options.add(new Option(DEVELOPER, "Opciones de desarrollo", "Developer options",
                new String[] {"0", "1"}, new String[] {"Ocultas (todas en su valor normal)", "Visibles (pruebas y ajustes que no hacen falta para jugar)"},
                new String[] {"Hidden (all at their normal values)", "Shown (tests, and settings that are not needed to play)"}, 0));
        return options;
    }

    static final String DEVELOPER = "DEBUG_TOOLS", TEST = "NX_PERF_TEST";
    private static final String DEVELOPER_DECIDED = "DEVELOPER_DECIDED";  // in config.txt: keepHidden was done

    /** Whether those are shown, by config.txt's lines. */
    static boolean developer(Map<String, String> config) {
        return "1".equals(config.get(DEVELOPER));
    }

    /** Whether the developers' settings are shown. */
    private boolean developer() {
        for (Option o : options) if (o.key.equals(DEVELOPER)) return o.pick == 1;
        return false;
    }

    // While they are hidden, none of them is left on that nobody could see.
    private void hideDevelopers() {
        if (!developer()) for (Option o : DEVELOPERS.of(options)) o.pick = o.normal;
    }

    /** The same for config.txt's lines. Whether that changed any. */
    static boolean hideDevelopers(Map<String, String> config) {
        boolean changed = false;
        for (Option o : DEVELOPERS.of(allOptions())) {
            String now = config.get(o.key);
            if (now == null || now.equals(o.values[o.normal])) continue;
            config.put(o.key, o.values[o.normal]);
            changed = true;
        }
        return changed;
    }

    /** Some became developer options in 1.2. Once: who had changed one of those keeps it, and sees them. */
    private void keepHidden() {
        if (!hasAccess()) return;
        File file = new File(dataDir(), "config.txt");
        Map<String, String> now = readConfig(file);
        if (now.isEmpty() || now.containsKey(DEVELOPER_DECIDED)) return;
        if (!developer(now))
            for (String key : new String[] {"NX_HANG_DIAGNOSIS", "NX_GPU_TURBO", "NX_NIER_GI_VOLUMES", "NX_MAP_RATE", "NX_TEXEL_LAYERS", "NX_UPLOAD_RING_MB"})
                for (Option o : allOptions())
                    if (o.key.equals(key) && now.containsKey(key) && !now.get(key).equals(o.values[o.normal])) now.put(DEVELOPER, "1");
        now.put(DEVELOPER_DECIDED, "1");
        writeConfig(file, now);
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        lookAtButtons(this);
        options.addAll(allOptions());
        tab = state == null ? -1 : state.getInt("tab", -1);  // -1: refresh() picks one
        if (state != null && state.getIntArray("rows") != null) selected = state.getIntArray("rows");
        build();
        if (state == null) skip();  // else Android brings us back, as when the game was left
        else purpleOffered = true;
    }

    // ---- straight into the game ----

    static final String SHOW = "show_launcher";  // the player asked for it during play (GameActivity)
    private String shownBecause;  // although it is to be skipped

    /** Starts the game at once when the player wants that, unless it did not go well the last time. */
    private void skip() {
        if (!hasAccess() || !SkipLauncher.on(readConfig(new File(dataDir(), "config.txt"))) || !dataReady()) return;
        if (prefs().getBoolean(SHOW, false)) {
            prefs().edit().remove(SHOW).apply();
            purpleOffered = true;  // they came for something else, and were asked when the game was started
            return;
        }
        if (GameActivity.alive) {  // opened again by another app while the game is there: back to it
            if (!isTaskRoot()) finish();
            return;
        }
        boolean stuck = prefs().getBoolean("starting", false), crashed = Build.VERSION.SDK_INT >= 30 && newCrash();
        if (stuck || crashed) {
            started(this);  // told once
            shownBecause = stuck ? t("El último inicio no llegó al juego, así que esta vez se muestra el lanzador.",
                    "The last start did not get into the game, so the launcher is shown this time.")
                    : t("El juego se cerró por un error, así que esta vez se muestra el lanzador.",
                    "The game closed with an error, so the launcher is shown this time.");
            if (ownDriver()) shownBecause += "\n" + t("Si pasa desde que instalaste un driver de GPU, quítalo en «Preparar el juego».",
                    "If this began when you installed a GPU driver, remove it under \"Game setup\".");
            return;
        }
        if (offersPurpleVk()) {  // onResume asks; the game starts from the answer
            skipAfterOffer = true;
            return;
        }
        hideMinimap();
        thorSettings();
        speedAddition();
        keepHidden();
        for (String s : new String[] {minimapNotice, thorNotice})
            if (s != null) Toast.makeText(this, s, Toast.LENGTH_LONG).show();
        getWindow().getDecorView().setAlpha(0);  // not seen for a moment before the game
        startGame();
    }

    @Override
    protected void onStop() {
        super.onStop();
        unregisterReceiver(cardChanged);
        getWindow().getDecorView().setAlpha(1);
    }

    private void startGame() {
        // Hidden, none of these is on that was left on before; also when this launcher is skipped.
        File file = new File(dataDir(), "config.txt");
        Map<String, String> now = readConfig(file);
        if (!developer(now) && hideDevelopers(now)) writeConfig(file, now);
        prefs().edit().putBoolean("starting", true).commit();  // on the disk before anything can go wrong
        startActivity(new Intent(this, GameActivity.class));
    }

    /** The game runs (GameActivity). */
    static void started(Context c) {
        c.getSharedPreferences("game", MODE_PRIVATE).edit().putBoolean("starting", false).apply();
    }

    /** The game has run for a while (GameActivity): from the next time on the app opens it at once, unless the player chose. */
    static void skipFromNowOn(Context c) {
        File file = new File(dataDir(), "config.txt");
        Map<String, String> now = readConfig(file);
        boolean was = SkipLauncher.on(now);
        if (!SkipLauncher.afterGoodStart(now) || !writeConfig(file, now) || was) return;
        Live.log("SETTING: " + SKIP + " 0 -> 1, by itself after a good start");
        Toast.makeText(c, Lang.t("Desde ahora la app abre el juego directamente. Para volver al lanzador, desliza desde el borde derecho.",
                "From now on the app opens the game directly. To get back to the launcher, swipe in from the right edge."), Toast.LENGTH_LONG).show();
    }

    // Whether the app's last end was a crash that was not told yet. The runtime ends itself with a status when it cannot go on.
    @android.annotation.TargetApi(30)
    private boolean newCrash() {
        try {
            android.app.ActivityManager am = (android.app.ActivityManager) getSystemService(ACTIVITY_SERVICE);
            for (android.app.ApplicationExitInfo x : am.getHistoricalProcessExitReasons(null, 0, 8)) {
                if (!getPackageName().equals(x.getProcessName())) continue;
                int why = x.getReason();
                boolean crash = why == android.app.ApplicationExitInfo.REASON_CRASH || why == android.app.ApplicationExitInfo.REASON_CRASH_NATIVE
                        || why == android.app.ApplicationExitInfo.REASON_ANR
                        || why == android.app.ApplicationExitInfo.REASON_EXIT_SELF && x.getStatus() != 0;
                if (!crash || x.getTimestamp() == prefs().getLong("crash_told", 0)) return false;
                prefs().edit().putLong("crash_told", x.getTimestamp()).apply();
                return true;
            }
        } catch (RuntimeException ignored) {
        }
        return false;
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
        backUpSaves();
        if (prefs().getBoolean(GameStorage.LOST, false)) {
            prefs().edit().remove(GameStorage.LOST).apply();
            shownBecause = t("La tarjeta SD salió mientras jugabas, así que el juego se cerró. Lo que no estaba guardado se perdió.",
                    "The SD card went away while you were playing, so the game was closed. What was not saved is lost.");
        }
        showState();
        if (ready && !purpleOffered && !GameActivity.alive && offersPurpleVk()) {
            purpleOffered = true;
            offerPurpleVk();
        }
    }

    // ---- the screen: a tab for each category, its list on the left, and on the right what belongs to the selected line ----

    static final int SETUP = 0;
    private int tab = -1;
    private int[] selected = new int[7];  // the line of each tab
    private final List<Item> items = new ArrayList<>();  // the open tab's
    private boolean advancedOpen, developersOpen = true;
    private boolean ready;        // the game can be started
    private String state = "";    // what there is to do, or where the game is
    private boolean building;     // focus that moves meanwhile was not moved by the player
    private MenuLook.Tabs tabs;
    private Device device;       // as it was when the list was made
    private MenuLook.Title title;
    private MenuLook.Bar play;
    private LinearLayout list, side;
    private ScrollView listScroll, sideScroll;
    private TextView status;

    /** A line of a tab's list. */
    private abstract class Item {
        final MenuLook.Bar bar = new MenuLook.Bar(Launcher.this, kind(), 15, 40);

        int kind() { return MenuLook.Bar.ROW; }

        abstract String name();

        String value() { return ""; }

        boolean shown() { return true; }

        /** Fills the right side, with heading(), note() and offer(). */
        void side() {}

        /** It was tapped or pressed, and is the selected one now. */
        void press() { toSide(); }
    }

    private final class Setting extends Item {
        final Option o;

        Setting(Option o) { this.o = o; }

        @Override
        String name() { return t(o.es, o.en); }

        @Override
        String value() { return split(label(o))[0]; }

        @Override
        void side() {
            heading(name());
            for (int k = 0; k < o.values.length; k++) {
                final int which = k;
                if (!device.offers(o, k)) continue;
                String[] says = split(t(o.labelsEs[k], o.labelsEn[k]));
                MenuLook.Bar b = offer(MenuLook.Bar.CHOICE, says[0], says[1], new Runnable() {
                    @Override
                    public void run() { choose(o, which); }
                });
                b.setSelected(k == o.pick);
            }
            if (o.key.equals(PerformanceModes.KEY)) note(modeNote());
            if (o.key.equals(FRAME_GEN)) note(frameNote(device));
        }
    }

    /** A line that does something at once. */
    private class Action extends Item {
        private final String name, value;
        private final Runnable run;

        Action(String name, String value, Runnable run) {
            this.name = name;
            this.value = value;
            this.run = run;
        }

        @Override
        String name() { return name; }

        @Override
        String value() { return value; }

        @Override
        void press() { run.run(); }
    }

    /** A line for picking a file, which shows the one that was picked. */
    private final class FileAction extends Action {
        private final int request;

        FileAction(String name, final int request) {
            super(name, t("Elegir", "Choose"), new Runnable() {
                @Override
                public void run() { pick(request, "*/*", request == PICK_KEYS); }
            });
            this.request = request;
        }

        @Override
        void side() {
            String file = request == PICK_KEYS ? hasKeys() ? "prod.keys \u2713" : "" : gameName(request == PICK_UPDATE);
            if (!file.isEmpty()) note(file);
        }
    }

    /** A heading in a list, which folds what is below it. */
    private abstract class Fold extends Item {
        final Category c;

        Fold(Category c) { this.c = c; }

        @Override
        int kind() { return MenuLook.Bar.HEAD; }

        @Override
        String name() { return t(c.es, c.en); }

        abstract boolean open();

        abstract void turn();

        @Override
        void press() {
            turn();
            update();
        }
    }

    /** A choice's name, and what is in brackets at its end: why one would pick it. */
    static String[] split(String label) {
        String s = label.trim();
        int open = Math.max(s.indexOf(" ("), s.indexOf('\uFF08'));
        if (open <= 0 || !s.endsWith(")") && !s.endsWith("\uFF09")) return new String[] {s, ""};
        String why = s.substring(open).trim();
        return new String[] {s.substring(0, open).trim(), why.substring(1, why.length() - 1)};
    }

    private int px(float dp) { return Math.round(dp * MenuLook.unit(this)); }

    private String tabName(int k) {
        return k == SETUP ? t("Preparar el juego", "Game setup") : k == 6 ? t("Partidas y mods", "Saves and mods") : t(TABS[k].es, TABS[k].en);
    }

    private static final Category[] TABS = {null, GAME, PICTURE, PERFORMANCE, CONTROLS, SECOND_SCREEN, null};

    void build() {
        LinearLayout all = new LinearLayout(this);
        all.setOrientation(LinearLayout.VERTICAL);
        final int across = LinearLayout.LayoutParams.MATCH_PARENT, own = LinearLayout.LayoutParams.WRAP_CONTENT, edge = px(28);
        boolean low = getResources().getDisplayMetrics().heightPixels < px(450);  // a phone on its side

        tabs = new MenuLook.Tabs(this);
        for (int k = 0; k < TABS.length; k++) {
            final int which = k;
            TextView v = tabs.add(tabName(k));
            v.setId(View.generateViewId());
            v.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) { openTab(which); }
            });
            v.setOnFocusChangeListener(new View.OnFocusChangeListener() {
                @Override
                public void onFocusChange(View v, boolean on) {
                    if (on && !building && tab != which) openTab(which);
                }
            });
        }
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(across, own);
        p.leftMargin = p.rightMargin = edge;
        all.addView(tabs, p);
        all.addView(new MenuLook.Ornament(this));

        LinearLayout both = new LinearLayout(this);
        p = new LinearLayout.LayoutParams(across, 0, 1);
        p.leftMargin = edge;
        p.rightMargin = edge - px(10);  // where the right side's scrollbar is
        p.topMargin = px(low ? 4 : 12);
        p.bottomMargin = px(6);
        all.addView(both, p);
        all.addView(new MenuLook.Ornament(this));

        LinearLayout left = new LinearLayout(this);
        left.setOrientation(LinearLayout.VERTICAL);
        both.addView(left, new LinearLayout.LayoutParams(0, across, 58));
        title = new MenuLook.Title(this);
        left.addView(title);
        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        listScroll = MenuLook.scroll(this, list);
        p = new LinearLayout.LayoutParams(across, 0, 1);
        p.topMargin = px(low ? 3 : 10);
        left.addView(listScroll, p);
        status = MenuLook.text(this, "", 12.5f, MenuLook.INK);
        status.setPadding(0, px(6), px(10), px(4));
        left.addView(status);

        LinearLayout right = new LinearLayout(this);
        right.setOrientation(LinearLayout.VERTICAL);
        p = new LinearLayout.LayoutParams(0, across, 42);
        p.leftMargin = px(12);
        both.addView(right, p);
        side = new LinearLayout(this);
        side.setOrientation(LinearLayout.VERTICAL);
        sideScroll = MenuLook.scroll(this, side);
        p = new LinearLayout.LayoutParams(across, 0, 1);
        p.topMargin = px(low ? 0 : 46);  // beside the list, below the title
        right.addView(sideScroll, p);
        play = new MenuLook.Bar(this, MenuLook.Bar.STRONG, 18, 40);
        play.setId(View.generateViewId());
        p = new LinearLayout.LayoutParams(across, own);
        p.topMargin = px(4);
        p.rightMargin = px(10);
        right.addView(play, p);
        play.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (!hasAccess()) {
                    askAccess();
                    return;
                }
                if (lookAgain || GameStorage.cardOut(Launcher.this)) {
                    refresh();
                    return;
                }
                if (!dataReady()) {
                    nextStep();
                    return;
                }
                SaveFiles.convertExistingSaves();
                save();
                startGame();
            }
        });
        setContentView(MenuLook.page(this, all));
    }

    // What the open tab's list has.
    private void addItems() {
        if (tab == SETUP) {
            items.add(new FileAction(t("Juego base (.xci / .nsp / .nsz)", "Base game (.xci / .nsp / .nsz)"), PICK_BASE));
            items.add(new FileAction(t("Claves (prod.keys)", "Keys (prod.keys)"), PICK_KEYS));
            items.add(new FileAction(t("Actualización 1.0.3 (.nsp / .nsz)", "Update 1.0.3 (.nsp / .nsz)"), PICK_UPDATE));
            if (takesDriver()) items.add(new Driver());
            addStorage();
            items.add(new Action(t("Qué hay dentro de tus archivos", "What's inside your files"), t("Ver", "Show"), new Runnable() {
                @Override
                public void run() { showInside(); }
            }));
            items.add(new Action(t("Convertir un .nsz a .nsp", "Convert a .nsz to .nsp"), t("Elegir", "Choose"), withAccess(new Runnable() {
                @Override
                public void run() { pick(PICK_CONVERT, "*/*", false); }
            })));
        } else if (tab == TABS.length - 1) {
            addSavesAndMods();
        } else {
            for (Option o : TABS[tab].of(options)) if (device.uses(o.key)) items.add(new Setting(o));
        }
        if (TABS[tab] == GAME) {
            items.add(new Action(t("Icono", "Icon"), t("Elegir imagen", "Choose a picture"), new Runnable() {
                @Override
                public void run() { pick(PICK_ICON, "image/*", false); }
            }));
            // Logs: logcat (the runtime's tag is the game id) and nx.log, into one text file in Download to send.
            items.add(new Action(t("Registros de depuración", "Debug logs"), t("Exportar registros", "Export logs"), withAccess(new Runnable() {
                @Override
                public void run() { exportLogs(); }
            })));
            fold(new Fold(DEVELOPERS) {
                @Override
                boolean shown() { return developer(); }

                @Override
                boolean open() { return developer() && developersOpen; }

                @Override
                void turn() { developersOpen = !developersOpen; }
            });
        } else if (TABS[tab] == PERFORMANCE) {
            fold(new Fold(ADVANCED) {
                @Override
                boolean open() { return advancedOpen; }

                @Override
                void turn() { advancedOpen = !advancedOpen; }
            });
            if (!takesDriver()) items.add(new Driver() {  // only says that there is none to import
                @Override
                boolean shown() { return advancedOpen; }
            });
        } else if (TABS[tab] == CONTROLS && device.touch) {
            items.add(new Action(t("Posición de los controles", "Controls position"), t("Mover", "Move"), withAccess(new Runnable() {
                @Override
                public void run() {
                    save();
                    startActivity(new Intent(Launcher.this, ControlsEditor.class));
                }
            })));
        }
    }

    // A category below another's settings.
    private void fold(final Fold head) {
        items.add(head);
        for (Option o : head.c.of(options)) {
            if (!device.uses(o.key)) continue;
            final Setting s = new Setting(o);
            items.add(new Item() {
                @Override
                String name() { return s.name(); }

                @Override
                String value() { return s.value(); }

                @Override
                boolean shown() { return head.open(); }

                @Override
                void side() { s.side(); }
            });
        }
    }

    private Runnable withAccess(final Runnable run) {
        return new Runnable() {
            @Override
            public void run() {
                if (hasAccess()) run.run();
                else askAccess();
            }
        };
    }

    private void lookAtDevice() {
        device = Device.of(this);
        for (int k = 0; k < TABS.length; k++) tabs.show(k, TABS[k] == null || device.uses(TABS[k]));
    }

    void openTab(int which) {
        boolean inList = list.hasFocus() || side.hasFocus();
        building = true;
        lookAtDevice();
        if (!tabs.shows(which)) which = 1;
        tab = which;
        tabs.open(which);
        title.set(tabName(which));
        items.clear();
        list.removeAllViews();
        addItems();
        for (int k = 0; k < items.size(); k++) {
            final int at = k;
            final Item item = items.get(k);
            item.bar.setId(View.generateViewId());
            item.bar.setNextFocusLeftId(item.bar.getId());
            item.bar.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    select(at);
                    item.press();
                }
            });
            item.bar.setOnFocusChangeListener(new View.OnFocusChangeListener() {
                @Override
                public void onFocusChange(View v, boolean on) {
                    if (on && !building) select(at);
                }
            });
            list.addView(item.bar);
        }
        items.get(0).bar.setNextFocusUpId(tabs.getChildAt(which).getId());
        listScroll.scrollTo(0, 0);
        sideScroll.scrollTo(0, 0);
        update();
        if (inList) item().bar.requestFocus();
        building = false;
        showState();
        listScroll.post(new Runnable() {  // to the selected line, once everything has its place
            @Override
            public void run() {
                View v = item().bar;
                if (v.getBottom() > listScroll.getScrollY() + listScroll.getHeight()) listScroll.scrollTo(0, v.getBottom() - listScroll.getHeight());
            }
        });
    }

    private Item item() { return items.get(selected[tab]); }

    private void select(int which) {
        if (which == selected[tab]) return;
        selected[tab] = which;
        sideScroll.scrollTo(0, 0);
        update();
    }

    /** Everything in the open tab, as it is now. */
    private void update() {
        boolean was = building;
        if (selected[tab] >= items.size() || !items.get(selected[tab]).shown()) selected[tab] = 0;
        for (int k = 0; k < items.size(); k++) {
            Item i = items.get(k);
            i.bar.set(i.name(), i.value());
            i.bar.setVisibility(i.shown() ? View.VISIBLE : View.GONE);
            i.bar.setSelected(k == selected[tab]);
            i.bar.setFocusedByDefault(k == selected[tab]);
            if (i instanceof Fold) i.bar.setActivated(((Fold) i).open());
        }
        // The right side is made anew: what had the focus there gets it back.
        building = true;
        int focus = side.hasFocus() ? side.indexOfChild(side.getFocusedChild()) : -1;
        side.removeAllViews();
        if (tab == SETUP && !ready) note(state);
        item().side();
        int line = item().bar.getId(), first = play.getId();
        for (int k = side.getChildCount() - 1; k >= 0; k--) {
            View v = side.getChildAt(k);
            if (!(v instanceof MenuLook.Bar)) continue;
            v.setNextFocusLeftId(line);
            v.setNextFocusRightId(v.getId());
            first = v.getId();
        }
        for (int k = 0; k < side.getChildCount(); k++)
            if (side.getChildAt(k) instanceof MenuLook.Bar && side.getChildAt(k).isSelected()) first = side.getChildAt(k).getId();
        item().bar.setNextFocusRightId(first);
        play.setNextFocusLeftId(line);
        for (int k = 0; k < tabs.getChildCount(); k++) tabs.getChildAt(k).setNextFocusDownId(line);
        if (focus >= 0) {
            View v = focus < side.getChildCount() ? side.getChildAt(focus) : null;
            if (v == null || !v.requestFocus()) item().bar.requestFocus();
        }
        building = was;
    }

    // With a gamepad a press on a line goes on to what is on its right. A finger goes there by itself.
    private void toSide() {
        if (item().bar.isInTouchMode()) return;
        View v = findViewById(item().bar.getNextFocusRightId());
        if (v != null && v != play) v.requestFocus();
    }

    private void heading(String s) {
        side.addView(MenuLook.text(this, s, 18, MenuLook.INK));
        View line = new View(this);
        line.setBackgroundColor(MenuLook.INK);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, Math.max(1, px(1.3f)));
        p.topMargin = px(3);
        p.bottomMargin = px(5);
        side.addView(line, p);
    }

    private void note(String s) {
        TextView v = MenuLook.text(this, s, 14, MenuLook.INK);
        v.setPadding(0, px(3), 0, px(8));
        side.addView(v);
    }

    private MenuLook.Bar offer(int kind, String name, String below, final Runnable run) {
        MenuLook.Bar b = new MenuLook.Bar(this, kind, kind == MenuLook.Bar.CHOICE ? 14 : 15, 42);
        b.set(name, below);
        b.setId(View.generateViewId());
        b.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) { run.run(); }
        });
        side.addView(b);
        return b;
    }

    private void offer(String name, Runnable run) { offer(MenuLook.Bar.BUTTON, name, "", run); }

    // What there is to do is beside the files that it is about. Anywhere else, and when all is ready, it is below the list,
    // with what is told once.
    private void showState() {
        StringBuilder s = new StringBuilder();
        for (String told : new String[] {shownBecause, thorNotice, minimapNotice, tab == SETUP && !ready ? null : state})
            if (told != null && !told.isEmpty()) s.append(s.length() == 0 ? "" : "\n").append(told);
        status.setText(s);
        status.setVisibility(s.length() == 0 ? View.GONE : View.VISIBLE);
    }

    private boolean skipChosen;  // the player changed it here

    private Map<String, String> asked;  // the settings with the last choice

    private void choose(Option o, int which) {
        o.pick = which;
        Map<String, String> now = new LinkedHashMap<>(config);
        for (Option s : options) now.put(s.key, s.values[s.pick]);
        if (o.key.equals(PerformanceModes.KEY)) {
            PerformanceModes.set(now, o.values[which]);
            for (String key : PerformanceModes.settings(PerformanceModes.BATTERY_FRAMES).keySet())
                for (Option s : options) if (s.key.equals(key)) s.pick(now.get(key));
        } else PerformanceModes.chosen(now, o.key);
        asked = now;
        showMode(options);
        hideDevelopers();
        if (SKIP.equals(o.key)) skipChosen = true;
        save();
        update();
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putInt("tab", tab);
        state.putIntArray("rows", selected);
    }

    // The shoulder buttons go through the tabs, as in the game's menu.
    @Override
    public boolean dispatchKeyEvent(android.view.KeyEvent e) {
        int by = e.getKeyCode() == android.view.KeyEvent.KEYCODE_BUTTON_L1 ? -1 : e.getKeyCode() == android.view.KeyEvent.KEYCODE_BUTTON_R1 ? 1 : 0;
        if (by == 0 || tab < 0) return super.dispatchKeyEvent(e);
        if (e.getAction() == android.view.KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0) {
            int to = tab;
            do to = (to + by + TABS.length) % TABS.length; while (!tabs.shows(to));
            openTab(to);
            if (tabs.hasFocus()) tabs.getChildAt(tab).requestFocus();
        }
        return true;
    }

    @Override
    public void onBackPressed() {
        if (side.hasFocus() && item().bar.requestFocus()) return;  // from the choices back to the setting
        super.onBackPressed();
    }

    /** The GPU driver (libadrenotools): which one, what is recommended, and a file in. Turnip is for Adreno GPUs, MaliSX2 for Mali. */
    private class Driver extends Item {
        @Override
        String name() { return driverLabel(); }

        @Override
        String value() { return takesDriver() ? t("Importar driver", "Import driver") : ""; }

        @Override
        void side() {
            if (!ownDriver()) note(driverAdvice());
            if (!takesDriver()) return;
            if (!ownDriver() && purpleVkFits()) offer(t("Descargar e instalar PurpleVK", "Download and install PurpleVK"), new Runnable() {
                @Override
                public void run() { getPurpleVk(); }
            });
            if (!adreno() && !ownDriver()) offerPage(t("Descargar MaliSX2", "Get MaliSX2"), "MaliSX2", MALISX2);
            offer(t("Importar driver", "Import driver"), new Runnable() {
                @Override
                public void run() { pick(PICK_DRIVER, "*/*", false); }
            });
            if (ownDriver()) offer(t("Quitar", "Remove"), new Runnable() {
                @Override
                public void run() { removeDriver(); }
            });
        }

        private void offerPage(String label, final String driver, final String page) {
            offer(label, new Runnable() {
                @Override
                public void run() { openPage(driver, page); }
            });
        }
    }

    private void openPage(String title, String page) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(page)));
        } catch (android.content.ActivityNotFoundException e) {
            tell(title, page);
        }
    }

    private void addStorage() {
        items.add(new Action("", t("Cambiar", "Change"), withAccess(new Runnable() {
            @Override
            public void run() { changeStorage(); }
        })) {
            @Override
            String name() { return storageLabel(); }
        });
        items.add(new Action("", t("Borrar", "Delete"), new Runnable() {
            @Override
            public void run() { deleteSpare(); }
        }) {
            @Override
            String name() {  // says which one it is: "the other copy" is easily taken for the wrong one
                return GameStorage.onCard(Launcher.this) ? t("Copia sin usar: almacenamiento interno", "Copy not in use: internal storage")
                        : t("Copia sin usar: tarjeta SD", "Copy not in use: SD card");
            }

            @Override
            boolean shown() { return hasAccess() && spare() != null; }
        });
    }

    private void addSavesAndMods() {
        // Saves: in from a ZIP or a folder (a Switch backup or another player's), out to a ZIP in Download.
        items.add(new Item() {
            @Override
            String name() { return t("Partidas guardadas", "Saves"); }

            @Override
            String value() { return t("Importar", "Import") + " / " + t("Exportar", "Export"); }

            @Override
            void side() {
                heading(name());
                offer(t("Importar", "Import"), withAccess(new Runnable() {
                    @Override
                    public void run() { askImport(); }
                }));
                offer(t("Exportar", "Export"), withAccess(new Runnable() {
                    @Override
                    public void run() { exportSaves(); }
                }));
            }
        });
        // The copies that are made after each save in the game (SaveBackups), to go back to one.
        items.add(new Item() {
            private List<File> all() { return hasAccess() ? saveBackups().list() : new ArrayList<File>(); }

            @Override
            String name() { return t("Copias automáticas", "Automatic backups"); }

            @Override
            String value() {
                List<File> all = all();
                return all.isEmpty() ? t("Ninguna todavía", "None yet") : when(all.get(0));
            }

            @Override
            void side() {
                heading(name());
                note(Lang.f("Cada vez que guardas en el juego, la app hace una copia de tus partidas. Se quedan las %d últimas. Elige una para restaurarla.",
                        "Each time you save in the game, the app makes a copy of your saves. The last %d are kept. Choose one to restore it.", SaveBackups.KEEP));
                for (final File b : all()) offer(when(b), withAccess(new Runnable() {
                    @Override
                    public void run() { askRestore(b); }
                }));
            }
        });
        // Mods: a ZIP (its romfs/ folder) or a .cpk in, and each mod in mods/ turned on or off.
        items.add(new Item() {
            @Override
            String name() { return t("Mods", "Mods"); }

            @Override
            String value() { return t("Instalar", "Install") + " / " + t("Gestionar", "Manage"); }

            @Override
            void side() {
                heading(name());
                offer(t("Instalar", "Install"), withAccess(new Runnable() {
                    @Override
                    public void run() { pick(PICK_MOD, "*/*", false); }
                }));
                offer(t("Gestionar", "Manage"), withAccess(new Runnable() {
                    @Override
                    public void run() { manageMods(); }
                }));
            }
        });
    }

    // ---- the game's files on an SD card (GameStorage) ----

    private boolean lookAgain;  // that is what the button says, and not "Play"

    private String storageLabel() {
        return GameStorage.onCard(this) ? t("Archivos del juego: tarjeta SD (experimental)", "Game's location: SD card (experimental)")
                : t("Archivos del juego: almacenamiento interno", "Game's location: internal storage");
    }

    // The complete copy that is not played from; null: there is none.
    private File spare() {
        File at = GameStorage.romfs(this), internal = GameStorage.internal(), card = GameStorage.card(this);
        if (!GameFiles.ready(at)) return null;
        File other = at.equals(internal) ? card : internal;
        return other != null && GameFiles.ready(other) ? other : null;
    }

    private void changeStorage() {
        final String title = t("Dónde están los archivos del juego", "Where the game's files are");
        final File at = GameStorage.romfs(this), internal = GameStorage.internal(), card = GameStorage.card(this);
        final boolean toCard = at.equals(internal);
        if (toCard && card == null) {
            tell(title, t("No se encuentra ninguna tarjeta SD.", "No SD card was found."));
            return;
        }
        final File to = toCard ? card : internal;
        final boolean copy = GameFiles.ready(at) && !GameFiles.ready(to);
        String text;
        if (!toCard) text = copy ? t("Copiar los archivos del juego (unos 11 GB) de la tarjeta SD al almacenamiento interno y jugar desde ahí. Los de la tarjeta no se borran.",
                "Copy the game's files (about 11 GB) from the SD card to internal storage and play from there. Those on the card are not deleted.")
                : t("Usar el almacenamiento interno en vez de la tarjeta SD.", "Use internal storage instead of the SD card.");
        else text = (copy ? t("Copiar los archivos del juego (unos 11 GB) a la tarjeta SD y jugar desde ahí. Los del almacenamiento interno no se borran.",
                "Copy the game's files (about 11 GB) to the SD card and play from there. Those on internal storage are not deleted.")
                : GameFiles.ready(to) ? t("La tarjeta SD ya tiene los archivos del juego. Jugar desde ahí.", "The SD card already has the game's files. Play from there.")
                : t("Preparar el juego en la tarjeta SD (unos 11 GB ahí, y alrededor de 1 GB en el almacenamiento interno).",
                "Prepare the game on the SD card (about 11 GB there, and around 1 GB on internal storage)."))
                + "\n\n" + t("Es experimental. El juego carga zonas mientras corres: con una tarjeta lenta puede haber tirones, cargas largas u objetos que aparecen tarde. "
                + "No saques la tarjeta mientras juegas. Partidas y ajustes siguen en el almacenamiento interno.",
                "This is experimental. The game loads areas while you run: a slow card can cause stutter, long loading or objects that appear late. "
                + "Do not take the card out while you play. Saves and settings stay on internal storage.")
                + (Build.VERSION.SDK_INT >= 30 ? "" : "\n\n" + t("En Android 10, si desinstalas la app se borran los archivos de la tarjeta.",
                "On Android 10, uninstalling the app deletes the files on the card."));
        new AlertDialog.Builder(this).setTitle(title).setMessage(text)
                .setPositiveButton(copy ? t("Copiar", "Copy") : t("Usar", "Use"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        if (copy) {
                            Intent i = new Intent(Launcher.this, ImportActivity.class);
                            i.putExtra(ImportActivity.EXTRA_COPY_FROM, at.getPath());
                            i.putExtra(ImportActivity.EXTRA_COPY_TO, to.getPath());
                            prefs().edit().putString("copy_to", to.getPath()).commit();
                            startActivityForResult(i, COPY);
                        } else {
                            GameStorage.choose(Launcher.this, toCard ? to : null);
                            refresh();
                        }
                    }
                }).setNegativeButton(t("Cancelar", "Cancel"), null).show();
    }

    private void onCopied(int speed) {
        String to = prefs().getString("copy_to", null);
        if (to == null) return;
        boolean card = !to.equals(GameStorage.internal().getPath());
        GameStorage.choose(this, card ? new File(to) : null);
        if (card && speed > 0) prefs().edit().putInt(GameStorage.SPEED, speed).apply();
    }

    private void deleteSpare() {
        final File spare = spare();
        if (spare == null) return;
        final boolean internal = spare.equals(GameStorage.internal());
        String title = internal ? t("Borrar la copia del almacenamiento interno", "Delete the copy on internal storage")
                : t("Borrar la copia de la tarjeta SD", "Delete the copy on the SD card");
        if (GameActivity.alive) {  // it may be playing from the one that goes
            tell(title, t("El juego sigue abierto. Ciérralo antes de borrar la copia.", "The game is still running. Close it before you delete the copy."));
            return;
        }
        String other = GameStorage.sharedWith(this);
        if (internal && other != null) {
            tell(title, Lang.f("«%s» también está instalada y juega con esos archivos, así que no se borran. Si ya no la necesitas, desinstálala antes. "
                            + "Tus partidas no se pierden: están en la carpeta %s.",
                    "\"%s\" is installed too and plays from those files, so they are not deleted. If you no longer need it, uninstall it first. "
                            + "Your saves are not lost by that: they are in the folder %s.", other, DATA));
            return;
        }
        String text = internal ? t("Esta app juega desde la tarjeta SD. Se borra la copia del almacenamiento interno, lo que libera unos 11 GB. Hazlo cuando hayas jugado un rato desde la tarjeta y todo vaya bien. Partidas y ajustes no se tocan.",
                "This app plays from the SD card. The copy on internal storage is deleted, which frees about 11 GB. Do it once you have played from the card for a while and everything is fine. Saves and settings are not touched.")
                : t("Esta app juega desde el almacenamiento interno. Se borra la copia de la tarjeta SD, lo que libera unos 11 GB. Si quieres jugar desde la tarjeta, cancela y elígela antes con «Cambiar». Partidas y ajustes no se tocan.",
                "This app plays from internal storage. The copy on the SD card is deleted, which frees about 11 GB. If you want to play from the card, cancel and choose it with \"Change\" first. Saves and settings are not touched.");
        if (other != null) text += "\n\n" + Lang.f("«%s» también está instalada. Si juega desde la tarjeta SD, ya no encontrará el juego ahí.",
                "\"%s\" is installed too. If it plays from the SD card, it will no longer find the game there.", other);
        new AlertDialog.Builder(this).setTitle(title).setMessage(text)
                .setPositiveButton(internal ? t("Borrar del almacenamiento interno", "Delete from internal storage") : t("Borrar de la tarjeta SD", "Delete from SD card"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        // The one that is played from must still be there: a card can be taken out while this is asked.
                        File again = spare();
                        if (again == null || !again.equals(spare) || GameActivity.alive) {
                            refresh();
                            return;
                        }
                        GameStorage.choose(Launcher.this, internal ? GameStorage.romfs(Launcher.this) : null);
                        if (!GameFiles.delete(spare)) tell("", Lang.f("No se pudo borrar todo: %s", "Not everything could be deleted: %s", spare.getPath()));
                        refresh();
                    }
                }).setNegativeButton(t("Cancelar", "Cancel"), null).show();
    }

    private final android.content.BroadcastReceiver cardChanged = new android.content.BroadcastReceiver() {
        @Override
        public void onReceive(Context c, Intent i) { refresh(); }
    };

    @Override
    protected void onStart() {
        super.onStart();
        registerReceiver(cardChanged, GameStorage.changes());
    }

    private static final String MALISX2 = "https://github.com/bmdhacks/malisx2/releases";

    /** Each option at what config.txt's lines say; without a line it stays as it is. */
    static void pickAll(List<Option> options, Map<String, String> config) {
        for (Option o : options) {
            String v = config.get(o.key);
            if ("RESOLUTION".equals(o.key) && v == null) {
                String hh = config.get("NX_HANDHELD");
                if ("0".equals(hh)) v = "1080p";
                else {
                    String r = config.get("resolution");
                    if (r != null && r.contains("360")) v = "360p";
                    else if (r != null && r.contains("480")) v = "480p";
                    else v = "720p";
                }
            }
            o.pick(v);
        }
    }

    private static final String MINIMAP = "NX_HIDE_MINIMAP", MINIMAP_DECIDED = "MINIMAP_DECIDED";
    private String minimapNotice;

    /**
     * Up to 1.0.1 the main screen's minimap was shown unless the player hid it, and config.txt has that "shown" for everyone, chosen
     * or not. So it is hidden once, and after that only the player changes it.
     */
    private void hideMinimap() {
        if (!hasAccess()) return;
        File file = new File(dataDir(), "config.txt");
        Map<String, String> now = readConfig(file);
        if (now.containsKey(MINIMAP_DECIDED) || now.isEmpty() && file.length() > 0) return;  // not readable: nothing is to be lost
        dataDir().mkdirs();
        boolean shown = "0".equals(now.get(MINIMAP));
        now.put(MINIMAP, "1");
        now.put(MINIMAP_DECIDED, "1");
        if (!writeConfig(file, now) || !shown) return;
        android.hardware.display.DisplayManager d = (android.hardware.display.DisplayManager) getSystemService(DISPLAY_SERVICE);
        if ("0".equals(now.get("NX_SECOND_SCREEN")) || d.getDisplays().length < 2) return;
        minimapNotice = t("El minimapa de la pantalla principal ahora se oculta mientras la segunda pantalla muestra el mapa. Se cambia en «Segunda pantalla».",
                "The main screen's minimap is now hidden while the second screen shows the map. You can change that under \"Second screen\".");
    }

    private String thorNotice;  // they were turned on since this screen was opened

    /**
     * The speed settings, by themselves on the device that they were measured on (ThorSettings): once, before anything is started
     * or shown. True when that changed something.
     */
    private boolean thorSettings() {
        if (!hasAccess() || !ThorSettings.fits(Build.MANUFACTURER, Build.MODEL, Build.BOARD, soc())) return false;
        File file = new File(dataDir(), "config.txt");
        Map<String, String> now = readConfig(file);
        if (now.containsKey(ThorSettings.DECIDED) || now.isEmpty() && file.length() > 0) return false;  // not readable: nothing is to be lost
        dataDir().mkdirs();
        List<Option> all = allOptions();
        Map<String, String> normal = new LinkedHashMap<>(), picked = new LinkedHashMap<>();
        for (Option o : all) normal.put(o.key, o.values[o.normal]);
        pickAll(all, now);
        for (Option o : all) picked.put(o.key, o.values[o.pick]);
        Map<String, String> changes = ThorSettings.changes(picked, normal);
        now.putAll(changes);
        now.put(ThorSettings.DECIDED, "1");
        if (changes.containsKey("RESOLUTION")) derive(now);
        if (!writeConfig(file, now) || changes.isEmpty()) return false;
        thorNotice = t("Ajustes para la AYN Thor activados. Lo que ya habías cambiado sigue igual. El modo se cambia en «Rendimiento».",
                "Settings for the AYN Thor turned on. What you had changed yourself stays as it was. The mode can be changed under \"Performance\".");
        return true;
    }

    /** What came to the speed settings with 1.1 (ThorSettings.EVEN_PACING) and with 1.2 (PerformanceModes.additions), once each, for a player who has them on. */
    private void speedAddition() {
        if (!hasAccess()) return;
        File file = new File(dataDir(), "config.txt");
        Map<String, String> now = readConfig(file);
        boolean pacing = now.containsKey(ThorSettings.ADDITION_DECIDED);
        Map<String, String> moved = PerformanceModes.moved(now);
        if (now.isEmpty() || moved.isEmpty() && pacing && now.containsKey(PerformanceModes.SHOW_LESS_DECIDED) && now.containsKey(PerformanceModes.HOLD_DECIDED)) return;
        if (!pacing && ThorSettings.addition(now)) now.put(ThorSettings.EVEN_PACING, "1");
        now.putAll(PerformanceModes.additions(now));
        now.putAll(moved);
        for (String decided : new String[] {ThorSettings.ADDITION_DECIDED, PerformanceModes.SHOW_LESS_DECIDED, PerformanceModes.HOLD_DECIDED}) now.put(decided, "1");
        writeConfig(file, now);
    }

    private static String soc() { return Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : ""; }

    void refresh() {
        hideMinimap();
        thorSettings();
        speedAddition();
        keepHidden();
        load();
        if (hasAccess() && dataReady()) {
            SaveFiles.convertExistingSaves();
        }
        pickAll(options, config);
        showMode(options);
        hideDevelopers();
        lookAgain = hasAccess() && GameStorage.cardOut(this);
        List<String> missing = hasAccess() ? missingData() : new ArrayList<String>();
        if (!hasAccess()) {
            state = t("Hace falta el permiso de acceso a todos los archivos para leer los datos del juego.",
                    "All-files access is needed to read the game data.");
            play.set(t("Dar permiso", "Grant access"), "");
        } else if (lookAgain) {
            state = t("No se encuentra la tarjeta SD con los archivos del juego. Vuelve a ponerla. Tus partidas están a salvo en el almacenamiento interno.",
                    "The SD card with the game's files was not found. Put it back in. Your saves are safe on internal storage.")
                    + (GameFiles.ready(GameStorage.internal()) ? "\n" + t("También hay una copia en el almacenamiento interno: elígela con «Cambiar».",
                    "There is also a copy on internal storage: choose it with \"Change\".") : "");
            play.set(t("Buscar otra vez", "Look again"), "");
        } else if (!dataReady() && !readable(gameUri(false))) {
            state = t("Elige tu juego base de NieR:Automata The End of YoRHa Edition (.xci, .nsp o .nsz), "
                            + "luego tus claves, y la actualización 1.0.3 si ese archivo no la lleva dentro. La app prepara el juego una sola vez "
                            + "(unos 12 GB en el almacenamiento).",
                    "Choose your NieR:Automata The End of YoRHa Edition base game (.xci, .nsp or .nsz), then "
                            + "your keys, and update 1.0.3 if that file does not have it inside. The app prepares the game once (about 12 GB of storage).");
            play.set(t("Elegir el juego base", "Choose the base game"), "");
        } else if (!dataReady() && !hasKeys()) {
            state = t("Falta tu prod.keys (y title.keys si tu volcado lo necesita).",
                    "Your prod.keys (and title.keys, if your dump needs it) is missing.");
            play.set(t("Elegir prod.keys", "Choose prod.keys"), "");
        } else if (!dataReady() && !updateInside() && !readable(gameUri(true))) {
            String found;
            if (contents == null)
                found = Lang.f("No se pudo mirar dentro: %s", "It could not be looked into: %s", contentsError);
            else if (contents[1] == 1)
                found = Lang.f("Lleva dentro la actualización v%d, pero hace falta la 1.0.3 (v131072).",
                        "It has update v%d inside, but 1.0.3 (v131072) is needed.", contents[2]);
            else if (contents[5] == 1)
                found = t("Una parte no se puede leer con tus claves: puede que lleve dentro una actualización. Mira «Qué hay dentro».",
                        "Part of it can't be read with your keys, so an update may be inside. See \"What's inside\".");
            else found = t("No lleva dentro ninguna actualización.", "It has no update inside.");
            state = Lang.f("Juego base: %s. Falta la actualización 1.0.3 (.nsp / .nsz, v131072).",
                    "Base game: %s. Update 1.0.3 (.nsp / .nsz, v131072) is missing.", gameName(false)) + "\n" + found
                    // each region's copy has its own title ID, and its update that one with 800 at the end
                    + (contents == null || contents[4] == 0 ? "" : "\n" + Lang.f("El ID de título de su actualización es %016X.",
                            "Its update's title ID is %016X.", contents[4] | 0x800));
            play.set(t("Elegir la actualización 1.0.3", "Choose update 1.0.3"), "");
        } else if (!dataReady()) {
            state = Lang.f("Listo para preparar: %s + %s. Copia el juego con su actualización a Almacenamiento "
                            + "interno/%s y traduce sus shaders, una sola vez.",
                    "Ready to prepare: %s + %s. It writes the game with its update to Internal storage/%s and translates "
                            + "its shaders, once.", gameName(false), updateInside()
                            ? contents[2] == 131072 ? t("actualización 1.0.3 (dentro)", "update 1.0.3 (inside)")
                            : t("actualización (dentro)", "update (inside)") : gameName(true), DATA)
                    + (GameStorage.onCard(this) ? "\n" + t("Los archivos grandes van a la tarjeta SD.", "The big files go to the SD card.") : "");
            play.set(t("Preparar el juego", "Prepare the game"), "");
        } else {
            state = Lang.f("Datos listos: %s", "Data ready: %s", GameStorage.onCard(this)
                    ? GameStorage.romfs(this).getPath() : dataDir().getPath());
            play.set(t("Jugar", "Play"), "");
        }
        ready = hasAccess() && !lookAgain && dataReady();
        // Opened: where the next step is, or the settings that are most worth a look.
        if (items.isEmpty()) openTab(tab >= 0 ? tab : ready ? 2 : SETUP);
        else update();
        showState();
    }

    /** Sets what this mode sets. */
    /** Which mode the settings are. */
    static void showMode(List<Option> options) {
        Map<String, String> now = new LinkedHashMap<>();
        for (Option o : options) now.put(o.key, o.values[o.pick]);
        for (Option o : options) if (o.key.equals(PerformanceModes.KEY)) o.pick(PerformanceModes.of(now));
    }

    static String frameNote(Device d) {
        // Two refreshes for each of the game's frames (nvn_vk.cpp, screen_twice).
        if (!d.fast) return Lang.t("Hace que el movimiento se vea más fluido y consume más batería. En esta pantalla, sin 120 Hz, solo funciona a 30 fps.",
                "Makes motion look smoother and uses more battery. On this screen, without 120 Hz, it only works at 30 fps.");
        return Lang.t("Hace que el movimiento se vea más fluido. Necesita la pantalla a 120 Hz y consume más batería.",
                "Makes motion look smoother. Needs the screen at 120 Hz and uses more battery.");
    }

    static String modeNote() {
        return Lang.t("Cada modo cambia a la vez la resolución y varios ajustes de «Rendimiento avanzado».",
                "Each mode sets the resolution and several settings under \"Advanced performance\" together.");
    }

    void tell(String title, String message) {
        new AlertDialog.Builder(this).setTitle(title).setMessage(message).setPositiveButton("OK", null).show();
    }

    // ---- saves ----

    void askImport() {
        new AlertDialog.Builder(this)
                .setTitle(t("Importar partidas", "Import saves"))
                .setMessage(t("Elige un archivo ZIP o una carpeta con partidas de NieR Automata (los archivos GameData y "
                                + "SlotData_0, SlotData_1..., de Switch o de PC .dat: se convierten automáticamente). "
                                + "Antes se guarda una copia de tus partidas actuales.",
                        "Pick a ZIP file or a folder with NieR Automata saves (the GameData and SlotData_0, SlotData_1... "
                                + "files, from Switch or PC .dat: converted automatically). Your "
                                + "current saves are copied aside first."))
                .setPositiveButton(t("Archivo ZIP", "ZIP file"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        i.addCategory(Intent.CATEGORY_OPENABLE);
                        i.setType("*/*");
                        i.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {"application/zip",
                                "application/x-zip-compressed", "application/octet-stream"});
                        startActivityForResult(i, PICK_ZIP);
                    }
                })
                .setNeutralButton(t("Carpeta", "Folder"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_FOLDER);
                    }
                })
                .setNegativeButton(t("Cancelar", "Cancel"), null)
                .show();
    }

    void importSaves(int request, Uri uri) {
        try {
            SaveFiles.Result r = request == PICK_ZIP ? SaveFiles.importZip(getContentResolver(), uri)
                    : SaveFiles.importTree(getContentResolver(), uri);
            if (r == null) {
                tell(t("No hay partidas", "No saves found"),
                        t("Ahí no encontré partidas de NieR Automata: busca los archivos GameData o SlotData_0, "
                                        + "SlotData_1... (en formato Switch o de PC .dat)",
                                "No NieR Automata saves there: look for the GameData or SlotData_0, SlotData_1... files (Switch or PC .dat format)."));
                return;
            }
            String kept = r.backup == null ? "" : Lang.f("\n\nTus partidas anteriores quedaron en user/%s.",
                    "\n\nYour previous saves are in user/%s.", r.backup);
            String pcNote = r.converted > 0 ? t("\n\nSe convirtieron partidas de PC al formato de Switch automáticamente.",
                    "\n\nPC saves were automatically converted to Switch format.") : "";
            tell(t("Partidas importadas", "Saves imported"),
                    Lang.f("%d archivos (%s). El juego los carga en su próximo inicio.",
                            "%d files (%s). The game loads them at its next start.", r.files,
                            android.text.TextUtils.join(", ", r.saves)) + pcNote + kept);
        } catch (Exception e) {
            tell(t("No se pudo importar", "Import failed"), String.valueOf(e.getMessage()));
        }
    }

    private static SaveBackups saveBackups() { return new SaveBackups(new File(dataDir(), "user")); }

    private static String when(File backup) {
        return java.text.DateFormat.getDateTimeInstance(java.text.DateFormat.MEDIUM, java.text.DateFormat.SHORT).format(SaveBackups.time(backup));
    }

    // A save from just before the app was closed: the game's screen had no time left to keep it.
    private void backUpSaves() {
        if (!hasAccess() || GameActivity.alive) return;
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (saveBackups().take() == null) return;
                } catch (java.io.IOException | RuntimeException e) {
                    android.util.Log.w(GameActivity.TAG, "save backup", e);
                    return;
                }
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() { if (!isDestroyed() && !items.isEmpty()) update(); }
                });
            }
        }).start();
    }

    private void askRestore(final File backup) {
        final String title = t("Restaurar una copia", "Restore a backup");
        if (GameActivity.alive) {  // it would write its own saves over them
            tell(title, t("El juego sigue abierto. Ciérralo antes de restaurar una copia.", "The game is still running. Close it before you restore a backup."));
            return;
        }
        new AlertDialog.Builder(this).setTitle(title)
                .setMessage(Lang.f("Todas tus partidas vuelven a estar como el %s. Antes se guarda una copia de las actuales, que también aparece en esta lista.",
                        "All your saves go back to how they were on %s. Your current ones are backed up first, and appear in this list too.", when(backup)))
                .setPositiveButton(t("Restaurar", "Restore"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        try {
                            saveBackups().restore(backup);
                            tell(t("Partidas restauradas", "Saves restored"), t("El juego las carga en su próximo inicio.", "The game loads them at its next start."));
                        } catch (java.io.IOException | RuntimeException e) {
                            tell(t("No se pudo restaurar", "Restore failed"), String.valueOf(e.getMessage()));
                        }
                        refresh();
                    }
                }).setNegativeButton(t("Cancelar", "Cancel"), null).show();
    }

    void exportSaves() {
        try {
            java.io.File out = SaveFiles.export();
            // Listed at once by the file pickers and the Files app (written straight to disk, it would wait for a scan).
            if (out != null) android.media.MediaScannerConnection.scanFile(this, new String[] {out.getPath()}, null, null);
            if (out == null) tell(t("No hay partidas", "No saves"), t("Todavía no hay partidas guardadas.", "There are no saves yet."));
            else tell(t("Partidas exportadas", "Saves exported"),
                    Lang.f("Guardadas en Descargas/%s. Se importan tal cual con el botón Importar.",
                            "Saved to Download/%s. The Import button takes it back as is.", out.getName()));
        } catch (Exception e) {
            tell(t("No se pudo exportar", "Export failed"), String.valueOf(e.getMessage()));
        }
    }

    // ---- mods ----

    // A ZIP or a .cpk, copied in on a thread of its own (a mod can be large) behind a dialog that waits for it.
    void installMod(final Uri uri) {
        final String name = displayName(uri);
        final String lower = name.toLowerCase(Locale.ROOT);
        if (!lower.endsWith(".zip") && !lower.endsWith(".cpk")) {
            tell(t("No es un mod", "Not a mod"), t("Elige el archivo ZIP de un mod (con una carpeta romfs dentro) o un "
                            + "archivo .cpk que reemplace uno del juego.",
                    "Choose a mod's ZIP file (with a romfs folder inside) or a .cpk file that replaces one of the game's."));
            return;
        }
        final AlertDialog wait = new AlertDialog.Builder(this).setTitle(t("Mods", "Mods"))
                .setMessage(t("Instalando el mod…", "Installing the mod…")).setCancelable(false).show();
        new Thread(new Runnable() {
            @Override
            public void run() {
                Mods.Result r = null;
                String error = null;
                try {
                    r = lower.endsWith(".zip") ? Mods.installZip(getContentResolver(), uri, name)
                            : Mods.installCpk(getContentResolver(), uri, name);
                } catch (Exception e) {
                    error = String.valueOf(e.getMessage());
                }
                final Mods.Result done = r;
                final String failed = error;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (isDestroyed()) return;  // the home screen closed while the mod was copied
                        wait.dismiss();
                        if (failed != null) tell(t("No se pudo instalar", "Install failed"), failed);
                        else if (done == null)
                            tell(t("No es un mod", "Not a mod"), t("Ese ZIP no tiene una carpeta romfs. Un mod lleva los "
                                            + "archivos que reemplaza en romfs/, con las mismas rutas que los del juego.",
                                    "That ZIP has no romfs folder. A mod holds the files it replaces under romfs/, with "
                                            + "the same paths as the game's."));
                        else tell(t("Mod instalado", "Mod installed"),
                                    Lang.f("%d archivos en mods/%s. El juego lo carga en su próximo inicio.",
                                            "%d files in mods/%s. The game loads it at its next start.", done.files,
                                            done.folder));
                    }
                });
            }
        }).start();
    }

    // The mods in mods/, each with a check box: on (Name) or off (_Name, which the runtime skips).
    void manageMods() {
        final List<Mods.Mod> mods = Mods.list();
        if (mods.isEmpty()) {
            tell(t("No hay mods", "No mods"), Lang.f("Todavía no hay mods. Instala un ZIP o un .cpk, o copia cada mod a "
                            + "Almacenamiento interno/%s/mods/<nombre>/romfs/ (con las mismas rutas que los archivos del "
                            + "juego).",
                    "No mods yet. Install a ZIP or a .cpk, or copy each mod to Internal storage/%s/mods/<name>/romfs/ "
                            + "(the same paths as the game's files).", DATA));
            return;
        }
        String[] names = new String[mods.size()];
        final boolean[] on = new boolean[mods.size()];
        for (int k = 0; k < mods.size(); k++) {
            names[k] = mods.get(k).name;
            on[k] = mods.get(k).on;
        }
        new AlertDialog.Builder(this)
                .setTitle(t("Mods activos", "Active mods"))
                .setMultiChoiceItems(names, on, new DialogInterface.OnMultiChoiceClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which, boolean checked) {
                        on[which] = checked;
                    }
                })
                .setPositiveButton(t("Aplicar", "Apply"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        List<String> failed = new ArrayList<>();
                        for (int k = 0; k < mods.size(); k++)
                            if (!Mods.setOn(mods.get(k), on[k])) failed.add(mods.get(k).name);
                        if (!failed.isEmpty())
                            tell(t("Mods", "Mods"), Lang.f("No se pudo renombrar la carpeta de un mod: %s",
                                    "A mod folder could not be renamed: %s", android.text.TextUtils.join(", ", failed)));
                    }
                })
                .setNegativeButton(t("Cancelar", "Cancel"), null)
                .show();
    }

    // ---- logs ----

    static final int LOG_TAIL = 3 << 20;  // the end of nx.log that goes in (the file grows with every run)
    static final int PROBE_TAIL = 8 << 20;  // of the recordings: one is several MB
    static final int SHARE_TEXT = 100000;  // what the share sheet gets as text (an Intent travels in ~1 MB at most)

    // The end of a text file, at most `max` bytes, from the start of a line.
    static String tail(File f, int max) throws java.io.IOException {
        try (java.io.RandomAccessFile r = new java.io.RandomAccessFile(f, "r")) {
            long start = Math.max(0, r.length() - max);
            byte[] buf = new byte[(int) (r.length() - start)];
            r.seek(start);
            r.readFully(buf);
            String s = new String(buf, "UTF-8");
            int nl = start > 0 ? s.indexOf('\n') : -1;
            return nl >= 0 ? s.substring(nl + 1) : s;
        }
    }

    // Download/nier-log.txt: the device, the moments the player marked (LogMarks), the runtime's logcat lines (its tag is
    // the game id, "nier"), crash dumps (DEBUG), the Vulkan driver's lines and the end of nx.log (written next to the
    // data by non-release builds); then the share sheet with the same text (its end, when long).
    File driverDir() {
        File dir = new File(getFilesDir(), "gpu_driver");
        dir.mkdirs();
        return dir;
    }

    String activeDriver() {
        File active = new File(driverDir(), "active.txt");
        if (!active.exists()) return "";
        try (BufferedReader r = new BufferedReader(new FileReader(active))) {
            String l = r.readLine();
            return l == null ? "" : l.trim();
        } catch (Exception e) {
            return "";
        }
    }

    private boolean ownDriver() { return !activeDriver().isEmpty(); }

    private String driverLabel() {
        return ownDriver() ? Lang.f("Driver de GPU: %s", "GPU driver: %s", activeDriver())
                : t("Driver de GPU (opcional): del sistema", "GPU driver (optional): the system's");
    }

    private boolean testedGpu() { return adreno() && ThorSettings.adreno740(Build.BOARD, soc()); }

    private String driverAdvice() {
        return !takesDriver() ? t("Solo hay drivers propios para GPU Adreno y Mali, no para esta.",
                "There are custom drivers only for Adreno and Mali GPUs, not for this one.")
                : !adreno() ? t("Experimental: MaliSX2, un driver para GPU Mali (un .zip). El juego aún no se ha probado con él: puede ir mejor o peor que con el del sistema, o no arrancar.",
                "Experimental: MaliSX2, a driver for Mali GPUs (a .zip). The game has not been tested with it yet: it may run better or worse than with the system's, or not start.")
                : testedGpu() ? t("Recomendado para tu GPU (Adreno 740): PurpleVK, un driver Turnip. Es con el que más se ha probado el juego. El del sistema también funciona.",
                "Recommended for your GPU (Adreno 740): PurpleVK, a Turnip driver. The game was tested most with it. The system's driver works too.")
                : t("Recomendado si la imagen se ve mal o el juego se cierra: un driver Turnip hecho para tu GPU Adreno (un .zip).",
                "Recommended if the picture looks wrong or the game closes: a Turnip driver made for your Adreno GPU (a .zip).");
    }

    private static void empty(File dir) {
        File[] files = dir.listFiles();
        if (files != null) for (File f : files) f.delete();
    }

    void removeDriver() {
        empty(driverDir());
        update();
        Toast.makeText(this, t("Driver del sistema activado", "System driver restored"), Toast.LENGTH_LONG).show();
    }

    static void copyDriverStream(InputStream in, File dest) throws java.io.IOException {
        try (OutputStream out = new FileOutputStream(dest)) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
    }

    /** A file that can be read from its start more than once. */
    private interface Source { InputStream open() throws java.io.IOException; }

    private static boolean zip(Source file) throws java.io.IOException {
        try (InputStream in = file.open()) {
            return in != null && in.read() == 'P' && in.read() == 'K';
        }
    }

    /**
     * Puts the driver in this file (a package, or the .so itself) in place of the one in use, which stays when this one is no good.
     * Returns the name of its .so.
     */
    private String installDriver(Source file, String picked) throws java.io.IOException {
        File dir = new File(getFilesDir(), "gpu_driver_new");  // the one in use stays until this one is found good
        dir.mkdirs();
        empty(dir);
        String libName = null;
        if (zip(file)) {  // by what is in it: a driver package can have another ending (.adpkg)
            String soEntry = null, wanted = null;
            try (java.util.zip.ZipInputStream zin = new java.util.zip.ZipInputStream(file.open())) {
                java.util.zip.ZipEntry e;
                while ((e = zin.getNextEntry()) != null) {
                    String base = new File(e.getName()).getName();
                    if (e.isDirectory()) continue;
                    if (base.equals("meta.json")) {
                        java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream();
                        byte[] buf = new byte[8192];
                        int n;
                        while ((n = zin.read(buf)) > 0) bo.write(buf, 0, n);
                        java.util.regex.Matcher m = java.util.regex.Pattern.compile("\"libraryName\"\\s*:\\s*\"([^\"]+)\"")
                                .matcher(bo.toString("UTF-8"));
                        if (m.find()) wanted = m.group(1);
                    } else if (base.endsWith(".so")) {
                        copyDriverStream(zin, new File(dir, base));
                        if (soEntry == null) soEntry = base;
                    }
                }
            }
            libName = wanted != null && new File(dir, wanted).exists() ? wanted : soEntry;
        } else {
            libName = picked.endsWith(".so") ? picked : picked + ".so";
            try (InputStream in = file.open()) {
                if (in == null) throw new java.io.IOException("Cannot open selected file");
                copyDriverStream(in, new File(dir, libName));
            }
        }
        if (libName == null) throw new java.io.IOException(t("No hay ningun .so dentro", "No .so file inside"));
        DriverFile driver;
        try (InputStream in = new java.io.FileInputStream(new File(dir, libName))) {
            driver = DriverFile.read(in);
        }
        String refused = driver.forAnotherGpu(!adreno()) ? t("Este driver es para otro tipo de GPU.", "This driver is for another kind of GPU.")
                : "Google".equals(Build.MANUFACTURER) && driver.restartsPixels()
                ? Lang.f("MaliSX2 %s hace que los Pixel se reinicien. Descarga la versión %s o una más nueva.",
                "MaliSX2 %s makes Pixel phones restart. Get version %s or a newer one.", driver.malisx2(), DriverFile.PIXEL_SAFE) : null;
        if (refused != null) {
            empty(dir);
            throw new java.io.IOException(refused);
        }
        try (FileWriter w = new FileWriter(new File(dir, "active.txt"))) {
            w.write(libName + "\n");
        }
        File used = driverDir();
        empty(used);
        if (!used.delete() || !dir.renameTo(used)) throw new java.io.IOException(t("No se pudo guardar", "Could not be saved"));
        return libName;
    }

    void importDriver(final Uri uri) {
        try {
            String libName = installDriver(new Source() {
                @Override
                public InputStream open() throws java.io.IOException { return getContentResolver().openInputStream(uri); }
            }, displayName(uri));
            update();
            new AlertDialog.Builder(this)
                    .setTitle(t("Driver importado", "Driver imported"))
                    .setMessage(String.format(Locale.ROOT, GameActivity.loaded
                            ? t("%s\n\nCierra la app por completo y ábrela otra vez. Para volver al driver del sistema pulsa Quitar.",
                            "%s\n\nClose the app completely and open it again. To go back to the system driver press Remove.")
                            : t("%s\n\nEl juego lo usará cuando pulses Jugar. Para volver al driver del sistema pulsa Quitar.",
                            "%s\n\nThe game uses it when you press Play. To go back to the system driver press Remove."), libName))
                    .setPositiveButton("OK", null)
                    .show();
        } catch (Exception e) {
            new AlertDialog.Builder(this)
                    .setTitle(t("No se pudo importar el driver", "Driver import failed"))
                    .setMessage(String.valueOf(e.getMessage()))
                    .setPositiveButton("OK", null)
                    .show();
        }
    }

    // ---- PurpleVK, offered ----

    private static final String PURPLE_NEVER = "purple_never";  // "Don't show again"
    private boolean purpleOffered;   // at this start
    private boolean skipAfterOffer;  // the launcher is only here to ask

    private static boolean purpleVkFits() { return adreno() && PurpleVk.fits(PurpleVk.model(GpuName.get()), Build.VERSION.SDK_INT); }

    /** At each start, until there is a driver of the player's own or they do not want to be asked. */
    private boolean offersPurpleVk() { return !ownDriver() && !prefs().getBoolean(PURPLE_NEVER, false) && purpleVkFits(); }

    private void offerPurpleVk() {
        int model = PurpleVk.model(GpuName.get());
        String why = model == 740 ? t("PurpleVK es un driver de GPU gratuito, y con él se ha probado más el juego en tu GPU (Adreno 740). Con el driver del sistema, los gráficos nuevos pueden dar tirones la primera vez que aparecen.",
                "PurpleVK is a free GPU driver, and the one the game was tested with most on your GPU (Adreno 740). With the system's driver, new graphics can stutter the first time they appear.")
                : Lang.f("PurpleVK es un driver de GPU gratuito, y con él se ha probado más el juego, pero en una Adreno 740. En tu GPU (Adreno %d) aún no se ha probado: puede ir mejor o peor.",
                "PurpleVK is a free GPU driver, and the one the game was tested with most, but on an Adreno 740. It has not been tested on your GPU (Adreno %d) yet: the game may run better or worse.",
                model);
        new AlertDialog.Builder(this)
                .setTitle(t("¿Instalar el driver PurpleVK?", "Install the PurpleVK driver?"))
                .setMessage(why + "\n\n" + t("Se descarga de la página de su autor en GitHub. Solo lo usa esta app, y puedes quitarlo cuando quieras en «Preparar el juego».",
                        "It is downloaded from its maker's page on GitHub. Only this app uses it, and you can remove it at any time under \"Game setup\"."))
                .setCancelable(false)
                .setPositiveButton(t("Descargar e instalar", "Download and install"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) { getPurpleVk(); }
                })
                .setNegativeButton(t("Ahora no", "Not now"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) { afterOffer(); }
                })
                .setNeutralButton(t("No volver a mostrar", "Don't show again"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        prefs().edit().putBoolean(PURPLE_NEVER, true).apply();
                        afterOffer();
                    }
                }).show();
    }

    /** On into the game, when the launcher would have been skipped. */
    private void afterOffer() {
        if (!skipAfterOffer) return;
        skipAfterOffer = false;
        if (ready) startGame();
    }

    private void getPurpleVk() {
        final java.util.concurrent.atomic.AtomicBoolean stop = new java.util.concurrent.atomic.AtomicBoolean();
        final AlertDialog wait = new AlertDialog.Builder(this).setTitle("PurpleVK")
                .setMessage(t("Descargando…", "Downloading…")).setCancelable(false)
                .setNegativeButton(t("Cancelar", "Cancel"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        stop.set(true);
                        afterOffer();
                    }
                }).show();
        new Thread(new Runnable() {
            private long shown = -1;

            @Override
            public void run() {
                final File file = new File(getCacheDir(), "purplevk.zip");
                String error = null;
                try {
                    String about = PurpleVk.text(PurpleVk.ABOUT), url = PurpleVk.file(about);
                    if (url == null) throw new java.io.IOException(PurpleVk.TAG);
                    boolean whole = PurpleVk.download(url, file, PurpleVk.sha256(about), new PurpleVk.Progress() {
                        @Override
                        public boolean at(final long done, final long all) {
                            if (done >> 20 != shown && all > 0) {
                                shown = done >> 20;
                                runOnUiThread(new Runnable() {
                                    @Override
                                    public void run() {
                                        wait.setMessage(Lang.f("Descargando (%d de %d MB)…", "Downloading (%d of %d MB)…", done >> 20, (all >> 20) + 1));
                                    }
                                });
                            }
                            return !stop.get();
                        }
                    });
                    if (!whole || stop.get()) return;
                    installDriver(new Source() {
                        @Override
                        public InputStream open() throws java.io.IOException { return new java.io.FileInputStream(file); }
                    }, "purplevk");
                } catch (java.io.IOException | RuntimeException e) {
                    android.util.Log.w(GameActivity.TAG, "PurpleVK", e);
                    error = e instanceof java.net.UnknownHostException ? t("No hay conexión a internet.", "There is no internet connection.") : String.valueOf(e.getMessage());
                } finally {
                    file.delete();
                }
                final String failed = error;
                runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        if (isDestroyed()) return;
                        // Cancelled as it ended: the answer was given, and the game may be starting.
                        if (stop.get()) {
                            if (!items.isEmpty()) update();
                            return;
                        }
                        wait.dismiss();
                        update();
                        if (failed != null) purpleVkFailed(failed);
                        else purpleVkInstalled();
                    }
                });
            }
        }).start();
    }

    private void purpleVkInstalled() {
        AlertDialog.Builder told = new AlertDialog.Builder(this).setTitle(t("PurpleVK instalado", "PurpleVK installed"));
        if (GameActivity.loaded) {
            told.setMessage(t("Cierra la app por completo y ábrela otra vez para usarlo.", "Close the app completely and open it again to use it."))
                    .setPositiveButton("OK", null).show();
            return;
        }
        told.setMessage(t("El juego lo usa desde ahora. Si algo va mal, quítalo en «Preparar el juego».",
                "The game uses it from now on. If something goes wrong, remove it under \"Game setup\"."));
        if (skipAfterOffer) told.setCancelable(false).setPositiveButton(t("Jugar", "Play"), new DialogInterface.OnClickListener() {
            @Override
            public void onClick(DialogInterface d, int which) { afterOffer(); }
        }).show();
        else told.setPositiveButton("OK", null).show();
    }

    private void purpleVkFailed(String why) {
        new AlertDialog.Builder(this)
                .setTitle(t("No se pudo instalar PurpleVK", "PurpleVK could not be installed"))
                .setMessage(why + "\n\n" + t("El juego funciona también con el driver del sistema. Puedes descargar PurpleVK tú mismo y elegirlo con «Importar driver».",
                        "The game also runs with the system's driver. You can download PurpleVK yourself and choose it with \"Import driver\"."))
                .setCancelable(false)
                .setPositiveButton(t("Seguir", "Continue"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) { afterOffer(); }
                })
                .setNeutralButton(t("Abrir su página", "Open its page"), new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        skipAfterOffer = false;  // they come back to import it
                        openPage("PurpleVK", PurpleVk.PAGE);
                    }
                }).show();
    }

    // Why Android says the app's processes last ended (a crash, its memory killer, an ANR...), with the text of a native
    // crash's trace, or of one where the app did not answer: logcat has often dropped it by the time the log is exported.
    @android.annotation.TargetApi(30)
    static void exitReasons(Context c, StringBuilder sb) {
        sb.append("\n=== last exits ===\n");
        try {
            android.app.ActivityManager am = (android.app.ActivityManager) c.getSystemService(ACTIVITY_SERVICE);
            int traces = 0;
            for (android.app.ApplicationExitInfo x : am.getHistoricalProcessExitReasons(null, 0, 16)) {
                sb.append(new java.util.Date(x.getTimestamp())).append(' ').append(x.getProcessName()).append(": reason ")
                        .append(x.getReason()).append(" status ").append(x.getStatus()).append(" importance ")
                        .append(x.getImportance()).append(" pss ").append(x.getPss() >> 10).append(" MB rss ")
                        .append(x.getRss() >> 10).append(" MB ").append(x.getDescription()).append('\n');
                if (x.getReason() != android.app.ApplicationExitInfo.REASON_CRASH_NATIVE && x.getReason() != android.app.ApplicationExitInfo.REASON_ANR
                        || traces >= 2) continue;
                try (InputStream in = x.getTraceInputStream()) {  // a protobuf: its strings say enough
                    if (in == null) continue;
                    traces++;
                    StringBuilder run = new StringBuilder();
                    byte[] buf = new byte[65536];
                    int total = 0;
                    for (int n; total < 60000 && (n = in.read(buf)) > 0; )
                        for (int k = 0; k < n; k++) {
                            if (buf[k] >= 32 && buf[k] < 127) {
                                run.append((char) buf[k]);
                                continue;
                            }
                            if (run.length() >= 6) {
                                sb.append("  ").append(run).append('\n');
                                total += run.length();
                            }
                            run.setLength(0);
                        }
                }
            }
        } catch (Exception e) {
            sb.append("not available: ").append(e).append('\n');
        }
    }

    private static void storageLines(Context c, StringBuilder sb) {
        try {
            for (File f : GameStorage.cards(c)) {
                File at = f;
                while (at != null && at.getTotalSpace() == 0) at = at.getParentFile();  // its folders may not be there yet
                sb.append("SD card: ").append(at == null ? 0 : at.getTotalSpace() / 1000000000L).append(" GB, ")
                        .append(at == null ? 0 : at.getUsableSpace() / 1000000000L).append(" GB free, game ")
                        .append(GameFiles.ready(f) ? "complete" : f.isDirectory() ? "not complete" : "not there").append('\n');
            }
            int speed = GameStorage.prefs(c).getInt(GameStorage.SPEED, 0);
            sb.append("Game files: ").append(GameStorage.onCard(c) ? "SD card" : "internal storage")
                    .append(GameStorage.cardOut(c) ? ", which is not in" : "").append(GameFiles.ready(GameStorage.internal()) ? "; complete on internal storage" : "")
                    .append(speed > 0 ? "; copied to the card at " + speed + " MB/s" : "").append('\n');
        } catch (RuntimeException e) {
            sb.append("Game files: ").append(e).append('\n');
        }
    }

    /** Every setting as config.txt has it, and beside those that a new player would not have on this device what it is then. */
    private static void settingLines(StringBuilder sb) {
        try {
            Map<String, String> config = readConfig(new File(dataDir(), "config.txt")), fresh = new LinkedHashMap<>();
            List<Option> options = allOptions();
            for (Option o : options) fresh.put(o.key, o.values[o.normal]);
            boolean thor = ThorSettings.fits(Build.MANUFACTURER, Build.MODEL, Build.BOARD, soc());
            if (thor) for (String[] s : ThorSettings.ALL) fresh.put(s[0], s[1]);
            fresh.put(PerformanceModes.KEY, PerformanceModes.of(fresh));
            pickAll(options, config);
            showMode(options);
            sb.append("\n=== settings (a new player's on this device").append(thor ? ", an AYN Thor," : "").append(" where they differ) ===\n");
            for (Option o : options) {
                String now = o.values[o.pick], was = config.get(o.key);
                sb.append(o.key).append('=').append(now);
                if (was != null && !was.equals(now) && !o.key.equals(PerformanceModes.KEY)) sb.append("  (the file has ").append(shown(was)).append(')');
                if (!now.equals(fresh.get(o.key))) sb.append("  <- new: ").append(fresh.get(o.key));
                sb.append('\n');
                config.remove(o.key);
            }
            // Lines of older builds, or written by hand. Only the port's own: what else is there need not be anyone's business.
            for (Map.Entry<String, String> e : config.entrySet())
                if (e.getKey().matches("NX_\\w+|\\w+_DECIDED")) sb.append("also there: ").append(e.getKey()).append('=').append(shown(e.getValue())).append('\n');
        } catch (RuntimeException e) {
            sb.append("settings: ").append(e).append('\n');
        }
    }

    /** A value for the log, but no path or longer text. */
    private static String shown(String value) { return value.matches("[\\w.,:;+-]{0,40}") ? value : "(not shown)"; }

    /** Writes the logs to a file of this name in Download; from the menu during play too (GameMenu), on any thread. */
    static File writeLogs(Context c, String name) throws java.io.IOException {
        File dl = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS);
        if (!dl.isDirectory() && !dl.mkdirs()) throw new java.io.IOException("cannot make " + dl);
        File out = new File(dl, name);
        StringBuilder sb = new StringBuilder();
        sb.append("=== NieR Automata Recomp Log Export ===\n");
        try {
            sb.append("App: ").append(c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName).append('\n');
        } catch (Exception ignored) {
        }
        sb.append("Device: ").append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append('\n');
        sb.append("Chip: ").append(soc()).append(" (").append(Build.BOARD).append(")\n");
        if (ThorSettings.thor(Build.MANUFACTURER, Build.MODEL))
            sb.append("Controller style (").append(ThorSettings.STYLE).append("): ").append(buttonStyle(c)).append('\n');
        sb.append("Android: ").append(Build.VERSION.RELEASE).append(" (API ").append(Build.VERSION.SDK_INT).append(")\n");
        sb.append("Date: ").append(new java.util.Date()).append('\n');
        storageLines(c, sb);
        settingLines(sb);
        for (String part : new String[] {"nx.log", "nx.log.prev", "nx.log.played"}) {
            File log = new File(dataDir(), part);
            String marks = log.canRead() ? LogMarks.of(log, LOG_TAIL) : "";
            if (!marks.isEmpty()) sb.append("\n=== marks in ").append(part).append(" ===\n").append(marks);
        }
        sb.append("\n=== logcat ===\n");
        try {
            Process p = Runtime.getRuntime().exec(new String[] {"logcat", "-d", "-t", "500"});
            try (BufferedReader br = new BufferedReader(new java.io.InputStreamReader(p.getInputStream()))) {
                for (String line; (line = br.readLine()) != null; ) sb.append(line).append('\n');
            }
        } catch (Exception e) {
            sb.append("logcat capture error: ").append(e.getMessage()).append('\n');
        }
        if (Build.VERSION.SDK_INT >= 30) exitReasons(c, sb);
        for (String part : new String[] {"nx.log", "nx.log.prev", "nx.log.played"}) {  // log_rotate.h
            File log = new File(dataDir(), part);
            if (!log.canRead()) continue;
            sb.append("\n=== ").append(part).append(log.length() > LOG_TAIL ? " (its last 3 MB)" : "").append(" ===\n");
            sb.append(tail(log, LOG_TAIL));
        }
        // The second screen's recordings (live.cpp). They hold the game's code and texts, so never in the build for others, not
        // even those that another build left there.
        for (String part : Release.PUBLIC ? new String[0] : new String[] {"nier-code.txt", "nier-progress.txt", "nier-probe.txt", "nier-pair-code.txt", "nier-pair.txt", "nier-achievements.txt"}) {
            File probe = new File(dl, part);
            if (!probe.canRead()) continue;
            sb.append("\n=== ").append(part).append(probe.length() > PROBE_TAIL ? " (its last 8 MB)" : "").append(" ===\n");
            sb.append(tail(probe, PROBE_TAIL));
        }
        try (FileWriter w = new FileWriter(out)) {
            w.write(sb.toString());
        }
        // Listed at once by the file pickers and the Files app, as the saves' export; the recordings with their new date.
        android.media.MediaScannerConnection.scanFile(c, new String[] {out.getPath(),
                new File(dl, "nier-progress.txt").getPath(), new File(dl, "nier-probe.txt").getPath()}, null, null);
        return out;
    }

    void exportLogs() {
        try {
            File out = writeLogs(this, "nier-log.txt");
            Toast.makeText(this, Lang.f("Registros exportados a Descargas/%s", "Logs exported to Download/%s",
                    out.getName()), Toast.LENGTH_SHORT).show();
            Uri logUri = Uri.parse("content://" + getPackageName() + ".logprovider" + out.getAbsolutePath());
            Intent share = new Intent(Intent.ACTION_SEND);
            share.setType("text/plain");
            share.putExtra(Intent.EXTRA_STREAM, logUri);
            share.putExtra(Intent.EXTRA_SUBJECT, "NieR Automata debug log");
            share.setClipData(android.content.ClipData.newRawUri("Log", logUri));
            share.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivity(Intent.createChooser(share, t("Compartir archivo de registros", "Share log file")));
        } catch (Exception e) {
            tell(t("Registros de depuración", "Debug logs"), Lang.f("No se pudieron exportar los registros: %s",
                    "Could not export the logs: %s", String.valueOf(e.getMessage())));
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == PREPARE || request == COPY) {
            if (request == COPY && result == RESULT_OK) onCopied(data == null ? 0 : data.getIntExtra(ImportActivity.RESULT_SPEED, 0));
            refresh();
            return;
        }
        if (result == RESULT_OK && data != null && request == PICK_KEYS) {
            onKeysPicked(data);
            refresh();
            return;
        }
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        if (request == PICK_CONVERT) {
            convert(data.getData());
        } else if (request == PICK_BASE || request == PICK_UPDATE) {
            onGamePicked(data.getData(), request == PICK_UPDATE);
            refresh();
        } else if (request == PICK_DRIVER && data.getData() != null) importDriver(data.getData());
        else if (request == PICK_ICON) onIconPicked(data.getData());
        else if (request == PICK_MOD) installMod(data.getData());
        else if (request == PICK_ZIP || request == PICK_FOLDER) importSaves(request, data.getData());
    }

    void askAccess() {
        if (Build.VERSION.SDK_INT < 30) {
            requestPermissions(new String[] {android.Manifest.permission.READ_EXTERNAL_STORAGE,
                    android.Manifest.permission.WRITE_EXTERNAL_STORAGE}, 100);
            return;
        }
        try {
            startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName())));
        } catch (Exception e) {
            startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
        }
    }

    // ---- config.txt: KEY=value lines, in order ----

    static Map<String, String> readConfig(File f) {
        Map<String, String> out = new LinkedHashMap<>();
        if (!f.canRead()) return out;
        try (BufferedReader r = new BufferedReader(new FileReader(f))) {
            for (String line; (line = r.readLine()) != null; ) {
                line = line.trim();
                int eq = line.indexOf('=');
                if (eq > 0) out.put(line.substring(0, eq), line.substring(eq + 1));
            }
        } catch (Exception ignored) {
        }
        return out;
    }

    static boolean writeConfig(File f, Map<String, String> config) {
        try (FileWriter w = new FileWriter(f)) {
            for (Map.Entry<String, String> e : config.entrySet()) w.write(e.getKey() + "=" + e.getValue() + "\n");
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    void load() {
        config.clear();
        config.putAll(readConfig(new File(dataDir(), "config.txt")));
    }

    /** The lines that follow from RESOLUTION and GRAPHICS. */
    static void derive(Map<String, String> config) {
        final String res = config.get("RESOLUTION");
        if ("360p".equals(res)) {
            config.put("NX_HANDHELD", "1");
            config.put("resolution", "360p");
            config.put("NX_RENDER_RES", "360p");
            config.put("NX_RES", "360p");
        } else if ("480p".equals(res)) {
            config.put("NX_HANDHELD", "1");
            config.put("resolution", "480p");
            config.put("NX_RENDER_RES", "480p");
            config.put("NX_RES", "480p");
        } else if ("1080p".equals(res)) {
            config.put("NX_HANDHELD", "0");
            config.put("resolution", "1080p");
            config.put("NX_RENDER_RES", "1080p");
            config.put("NX_RES", "1080p");
        } else {
            config.put("NX_HANDHELD", "1");
            config.put("resolution", "720p");
            config.put("NX_RENDER_RES", "720p");
            config.put("NX_RES", "720p");
        }
        for (String k : new String[] {"RENDER_SCALE", "NX_ANISO_MAX", "NX_LOD_BIAS",
                "NX_INPUT_SCRIPT", "NX_INPUT", "NX_INPUT_RECORD"}) config.remove(k);
        final String preset = config.get("GRAPHICS");
        if ("low".equals(preset)) config.put("NX_LOD_BIAS", "1");
        else if ("medium".equals(preset)) config.put("NX_LOD_BIAS", "0.5");
    }

    void save() {
        if (!hasAccess()) return;
        dataDir().mkdirs();
        if (!dataDir().isDirectory()) return;
        load();
        for (Option o : options) config.put(o.key, o.values[o.pick]);
        if (asked != null) PerformanceModes.copySaved(asked, config);
        asked = null;
        if (skipChosen) SkipLauncher.chosen(config);
        derive(config);
        writeConfig(new File(dataDir(), "config.txt"), config);
    }
}
