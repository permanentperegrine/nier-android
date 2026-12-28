package io.github.nierrecomp;

import android.content.Context;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * The port's settings during play, on a swipe from the right edge of the screen or on Back (GameActivity), in the corner of the game's screen: the performance test, one tap for each and only
 * for this session (the next start has the launcher's again), the export of the logs, the way back to the launcher, and the launcher's settings in its categories,
 * all of them listed and one open at a time; those that do not change at once (runtime nvn_live_settings.h) say so. They go into config.txt as from the launcher.
 * The tests are there only when the debug category shows them (Launcher.DEVELOPER). The game goes on meanwhile.
 */
final class GameMenu extends ScrollView {
    private static final int PAPER = SecondScreen.Panel.PAPER, BAR = SecondScreen.Panel.BAR, INK = SecondScreen.Panel.INK;
    private static final String TEST = "NX_PERF_TEST";
    // Those of nvn_live_settings.cpp that the launcher has. The rest are for the next start.
    private static final List<String> LIVE = java.util.Arrays.asList("NX_FPS_CAP", "NX_SHADOWS", "NX_NIER_MIN_SCALE", "NX_UPSCALE",
            "NX_DISABLE_BLOOM", "NX_SHOW_FPS", "NX_MAP_RATE", "NX_HIDE_MINIMAP", "NX_EARLY_SUBMIT", "NX_GPU_TRAIL_SPLIT",
            "NX_LATE_RESULTS", "NX_PASS_TRIM", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN", "NX_CLEARS_V2", "NX_HOLD_FPS", "NX_DIRECT_LOOKUPS",
            "NX_LEAN_RESULTS", "NX_LEAN_RECORDING", "NX_LEAN_CALLS",
            "NX_STILL_LIGHT", "NX_QUICK_WAKE");
    // Not a setting of its own (Launcher.setFastest), and one with a place of its own here.
    private static final List<String> LEFT_OUT = java.util.Arrays.asList("SPEED_SETTINGS", TEST);
    private static final String[] ES = {"Ninguna", "Velocidad", "Consumo", "Parpadeo", "General"},
            EN = {"Off", "Speed", "Power", "Flicker", "General"};

    private final Runnable close, launcher;
    private final LinearLayout list;
    private final TextView[] tests = new TextView[EN.length];
    private Launcher.Option test;
    private TextView about;
    private final int unit;     // a hundredth of the screen's shorter side, in pixels
    static final int WIDE = 80;  // units
    private Launcher.Category open;  // its settings are unfolded
    private static boolean exporting;

    GameMenu(Context c, int unit, Runnable close, Runnable launcher) {
        super(c);
        this.unit = unit;
        this.close = close;
        this.launcher = launcher;
        setBackgroundColor(PAPER);
        setClickable(true);  // nothing behind it gets a touch
        list = new LinearLayout(c);
        list.setOrientation(LinearLayout.VERTICAL);
        addView(list);
        fill();
    }

    private static String t(String es, String en) { return Lang.t(es, en); }

    private static File file() { return new File(Launcher.dataDir(), "config.txt"); }

    private void fill() {
        list.removeAllViews();
        list.setPadding(3 * unit, 2 * unit, 3 * unit, 3 * unit);
        Map<String, String> config = Launcher.readConfig(file());
        final boolean developer = Launcher.developer(config);
        List<Launcher.Option> options = new ArrayList<>();
        for (Launcher.Option o : Launcher.allOptions()) {
            o.pick(config.get(o.key));
            if (o.key.equals(TEST)) test = o;
            if (!LEFT_OUT.contains(o.key) && (developer || !Launcher.FOR_DEVELOPERS.contains(o.key))) options.add(o);
        }

        LinearLayout head = row();
        head.addView(text(t("Ajustes del port", "Port settings"), 4, INK), wide());
        TextView x = button(t("Cerrar", "Close"));
        x.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { close.run(); }
        });
        head.addView(x);
        list.addView(head);

        if (developer) {
            heading(t("Prueba de rendimiento (solo esta sesión)", "Performance test (this session only)"));
            LinearLayout row = row();
            for (int k = 0; k < tests.length; k++) {
                final int mode = k;
                tests[k] = button(t(ES[k], EN[k]));
                tests[k].setPadding(0, 0, 0, 0);
                tests[k].setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, 3 * unit);
                LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, 11 * unit, 1);
                if (k > 0) p.leftMargin = unit;
                row.addView(tests[k], p);
                tests[k].setOnClickListener(new OnClickListener() {
                    @Override
                    public void onClick(View v) { pickTest(mode); }
                });
            }
            list.addView(row);
            about = text("", 2.8f, INK);
            about.setPadding(0, unit, 0, 0);
            list.addView(about);
            showTest(Live.testMode(), "");
        }

        if (getContext() instanceof GameActivity && ((GameActivity) getContext()).canRecord()) {
            final GameActivity game = (GameActivity) getContext();
            LinearLayout row = row();
            row.setPadding(0, 2 * unit, 0, 0);
            TextView record = button(game.isRecording() ? t("Parar la grabación", "Stop recording") : t("Grabar las dos pantallas", "Record both screens"));
            paint(record, game.isRecording());
            record.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) { game.toggleRecording(); }
            });
            row.addView(record, wide());
            list.addView(row);
        }

        LinearLayout more = row();
        final TextView export = button(t("Exportar registros", "Export logs"));
        final TextView done = text("", 2.8f, INK);
        export.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { export(done); }
        });
        more.addView(export, wide());
        more.setPadding(0, 2 * unit, 0, 0);
        list.addView(more);
        list.addView(done);
        launcherRow();

        for (Launcher.Category c : Launcher.CATEGORIES) {
            category(c);
            if (c != open) continue;
            for (Launcher.Option o : c.of(options)) setting(o, LIVE.contains(o.key));
        }
    }

    // What is only in the launcher, which is skipped by default. The first tap asks: the game ends with it.
    private void launcherRow() {
        LinearLayout row = row();
        row.setPadding(0, 2 * unit, 0, 0);
        final TextView open = button(t("Abrir el lanzador", "Open the launcher"));
        row.addView(open, wide());
        list.addView(row);
        final TextView says = text(t("Ahí están las partidas, los mods, el driver de GPU, los archivos del juego y la posición de los controles.",
                "Saves, mods, the GPU driver, the game's files and the position of the controls are there."), 2.8f, INK);
        list.addView(says);
        open.setOnClickListener(new OnClickListener() {
            private boolean asked;

            @Override
            public void onClick(View v) {
                if (asked) {
                    launcher.run();
                    return;
                }
                asked = true;
                open.setText(t("Cerrar el juego y abrir el lanzador", "Close the game and open the launcher"));
                paint(open, true);
                says.setText(t("Lo que no hayas guardado se pierde. Toca otra vez para seguir.",
                        "What you have not saved is lost. Tap again to go on."));
            }
        });
    }

    private void category(final Launcher.Category c) {
        final TextView v = text((c == open ? "\u25BE  " : "\u25B8  ") + t(c.es, c.en), 3.6f, INK);
        v.setTypeface(Typeface.DEFAULT_BOLD);
        v.setGravity(Gravity.CENTER_VERTICAL);
        v.setMinHeight(9 * unit);
        LinearLayout.LayoutParams p = wideRow();
        p.topMargin = unit;
        list.addView(v, p);
        v.setTag(c);
        v.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View was) {
                final int before = was.getTop() - getScrollY();
                open = c == open ? null : c;
                fill();
                final View now = list.findViewWithTag(c);
                now.addOnLayoutChangeListener(new OnLayoutChangeListener() {  // the finger stays on it
                    @Override
                    public void onLayoutChange(View v, int l, int top, int r, int b, int ol, int ot, int or, int ob) {
                        v.removeOnLayoutChangeListener(this);
                        final int to = top - before;
                        post(new Runnable() {
                            @Override
                            public void run() { scrollTo(0, to); }
                        });
                    }
                });
            }
        });
    }

    private void pickTest(int mode) {
        int answer = Live.set(TEST, String.valueOf(mode));
        showTest(Live.testMode(), answer == Live.NOW ? "" : answer == Live.LATER
                ? t("El juego aún está arrancando.", "The game is still starting.")
                : t("Esta prueba necesita que el juego arranque a 40 o 60 fps.", "This test needs the game to be started at 40 or 60 fps."));
    }

    private void showTest(int on, String problem) {
        for (int k = 0; k < tests.length; k++) paint(tests[k], k == on);
        String says = problem.isEmpty() && on >= 0 && on < test.values.length ? t(test.labelsEs[on], test.labelsEn[on]) : problem;
        if (problem.isEmpty() && (on == 1 || on == 2))
            says += "\n" + t("Mientras tanto decide ella varios de los ajustes de abajo.", "Meanwhile it decides several of the settings below.");
        about.setText(says);
    }

    // Into a file of its own each time: the ones before may not have been sent yet. The game goes on, so there is no share
    // sheet, which would cover it.
    private void export(final TextView done) {
        if (exporting) return;
        exporting = true;
        done.setText(t("Exportando...", "Exporting..."));
        final Context app = getContext().getApplicationContext();
        final String name = new java.text.SimpleDateFormat("'nier-log-'yyyyMMdd-HHmmss'.txt'", java.util.Locale.ROOT).format(new java.util.Date());
        new Thread("log export") {
            @Override
            public void run() {
                String says;
                try {
                    Launcher.writeLogs(app, name);
                    says = Lang.f("Registros exportados a Descargas/%s", "Logs exported to Download/%s", name);
                } catch (Exception | OutOfMemoryError e) {
                    says = Lang.f("No se pudieron exportar los registros: %s", "Could not export the logs: %s", String.valueOf(e.getMessage()));
                }
                final String text = says;
                new android.os.Handler(android.os.Looper.getMainLooper()).post(new Runnable() {
                    @Override
                    public void run() {
                        exporting = false;
                        done.setText(text);
                        if (!done.isAttachedToWindow()) android.widget.Toast.makeText(app, text, android.widget.Toast.LENGTH_LONG).show();
                    }
                });
            }
        }.start();
    }

    /** A name with its value below; each tap goes to the next value. */
    private void setting(final Launcher.Option o, final boolean live) {
        LinearLayout both = new LinearLayout(getContext());
        both.setOrientation(LinearLayout.VERTICAL);
        both.setBackgroundColor(BAR);
        both.setPadding(2 * unit, unit, 2 * unit, unit);
        both.setMinimumHeight(10 * unit);
        both.setGravity(Gravity.CENTER_VERTICAL);
        both.addView(text(t(o.es, o.en), 3.4f, INK));
        final TextView value = text(t(o.labelsEs[o.pick], o.labelsEn[o.pick]), 2.8f, INK);
        value.setTypeface(Typeface.DEFAULT_BOLD);
        both.addView(value);
        final boolean shows = o.key.equals(Launcher.DEVELOPER);  // only what is in this menu
        if (!live && !shows) both.addView(text(t("Cambia con el próximo inicio del juego", "Changes with the next start of the game"), 2.4f, INK));
        LinearLayout.LayoutParams p = wideRow();
        p.topMargin = unit;
        list.addView(both, p);
        both.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                String before = o.values[o.pick];
                o.pick = (o.pick + 1) % o.values.length;
                String says = t(o.labelsEs[o.pick], o.labelsEn[o.pick]);
                if (shows) {
                    if (!keep(o)) {
                        value.setText(says + " " + t("(no se pudo guardar)", "(could not be saved)"));
                        return;
                    }
                    if (o.pick == 0 && Live.testMode() > 0) Live.set(TEST, "0");  // none goes on that nobody could see
                    fill();
                    if (o.pick == 1) scrollTo(0, 0);  // to the tests
                    return;
                }
                boolean waits = !live || Live.set(o.key, o.values[o.pick]) != Live.NOW;
                if (!keep(o)) says += " " + t("(no se pudo guardar)", "(could not be saved)");
                // The runtime notes what changes at once.
                if (waits) Live.log("SETTING: " + o.key + " " + before + " -> " + o.values[o.pick] + ", from the next start on");
                if (waits && live) says += " " + t("(desde el próximo inicio)", "(from the next start)");
                value.setText(says);
            }
        });
    }

    // The file as it is now, with this one line changed and what follows from it.
    private static boolean keep(Launcher.Option o) {
        Map<String, String> config = Launcher.readConfig(file());
        if (config.isEmpty()) return false;  // not readable: nothing is to be lost
        config.put(o.key, o.values[o.pick]);
        if (o.key.equals(Launcher.SKIP)) SkipLauncher.chosen(config);
        if (o.key.equals(Launcher.DEVELOPER) && o.pick == 0) config.put(TEST, "0");
        if (o.key.equals("RESOLUTION") || o.key.equals("GRAPHICS")) Launcher.derive(config);
        return Launcher.writeConfig(file(), config);
    }

    private void heading(String s) {
        TextView v = text(s, 3.2f, INK);
        v.setPadding(0, 4 * unit, 0, unit);
        list.addView(v);
    }

    private LinearLayout row() {
        LinearLayout row = new LinearLayout(getContext());
        row.setGravity(Gravity.CENTER_VERTICAL);
        return row;
    }

    private static LinearLayout.LayoutParams wide() { return new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1); }

    private static LinearLayout.LayoutParams wideRow() {
        return new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
    }

    private TextView button(String s) {
        TextView v = text(s, 3.4f, INK);
        v.setGravity(Gravity.CENTER);
        v.setMinHeight(9 * unit);
        v.setPadding(4 * unit, 0, 4 * unit, 0);
        paint(v, false);
        return v;
    }

    private static void paint(TextView v, boolean on) {
        v.setBackgroundColor(on ? INK : BAR);
        v.setTextColor(on ? PAPER : INK);
    }

    private TextView text(String s, float size, int colour) {
        TextView v = new TextView(getContext());
        v.setText(s);
        v.setTextColor(colour);
        v.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, size * unit);
        return v;
    }
}
