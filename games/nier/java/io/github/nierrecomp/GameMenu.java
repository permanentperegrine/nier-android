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
 * The port's settings during play, on Back (GameActivity), in the corner of the game's screen. It opens small, to leave the
 * place in view that a test is for: the performance test, one tap for each and only for this session (the next start has the
 * launcher's again), and the export of the logs. The launcher's settings unfold below, those that change at once (runtime nvn_live_settings.h) before those that wait for the next start.
 * They go into config.txt as from the launcher. Without the launcher's developer options there are no tests here. The game goes on meanwhile.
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
    private static final List<String> LEFT_OUT = java.util.Arrays.asList("SPEED_SETTINGS", TEST, Launcher.DEVELOPER);
    private static final String[] ES = {"Ninguna", "Velocidad", "Consumo", "Parpadeo", "General"},
            EN = {"Off", "Speed", "Power", "Flicker", "General"};

    private final Runnable close;
    private final LinearLayout list;
    private final TextView[] tests = new TextView[EN.length];
    private Launcher.Option test;
    private TextView about;
    private final int unit;     // a hundredth of the screen's shorter side, in pixels
    static final int WIDE = 80;  // units
    private boolean all;        // the settings are unfolded
    private static boolean exporting;

    GameMenu(Context c, int unit, Runnable close) {
        super(c);
        this.unit = unit;
        this.close = close;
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
        List<Launcher.Option> now = new ArrayList<>(), later = new ArrayList<>();
        for (Launcher.Option o : Launcher.allOptions()) {
            o.pick(config.get(o.key));
            if (o.key.equals(TEST)) test = o;
            if (!LEFT_OUT.contains(o.key) && (developer || !Launcher.FOR_DEVELOPERS.contains(o.key))) (LIVE.contains(o.key) ? now : later).add(o);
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

        LinearLayout more = row();
        final TextView export = button(t("Exportar registros", "Export logs")), fold =
                button(all ? t("Menos ajustes", "Fewer settings") : t("Más ajustes", "More settings"));
        final TextView done = text("", 2.8f, INK);
        export.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { export(done); }
        });
        fold.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                all = !all;
                scrollTo(0, 0);
                fill();
            }
        });
        more.addView(export, wide());
        LinearLayout.LayoutParams p = wide();
        p.leftMargin = unit;
        more.addView(fold, p);
        more.setPadding(0, 2 * unit, 0, 0);
        list.addView(more);
        list.addView(done);
        if (!all) return;

        heading(t("Cambian al momento", "Change at once"));
        for (Launcher.Option o : now) setting(o, true);
        heading(t("Desde el próximo inicio del juego", "From the next start of the game"));
        for (Launcher.Option o : later) setting(o, false);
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
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        p.topMargin = unit;
        list.addView(both, p);
        both.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                String before = o.values[o.pick];
                o.pick = (o.pick + 1) % o.values.length;
                String says = t(o.labelsEs[o.pick], o.labelsEn[o.pick]);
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
