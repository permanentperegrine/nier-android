package io.github.nierrecomp;

import android.content.Context;
import android.view.View;
import android.view.ViewTreeObserver;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The port's settings during play, on a swipe from the right edge of the screen or from the strip at its top (TopMenu): a panel at the
 * right of the game's screen, in the look of the launcher (MenuLook) and with its tabs. The first tab has what is changed most
 * during play. Touching a setting shows its choices below it; those that do not change at once (runtime nvn_live_settings.h)
 * come after the others and say so. They go into config.txt as from the launcher. The performance tests, one tap for each and only
 * for this session (the next start has the launcher's again), are in the first tab, only while the developer options are shown
 * (Launcher.DEVELOPER). Below all of it is the way back to the launcher. The game goes on meanwhile.
 */
final class GameMenu extends FrameLayout {
    private static final int INK = MenuLook.INK;
    private static final String TEST = "NX_PERF_TEST";
    // Those of nvn_live_settings.cpp that the launcher has. The rest are for the next start.
    private static final List<String> LIVE = java.util.Arrays.asList("NX_FPS_CAP", "NX_SHADOWS", "NX_NIER_MIN_SCALE", "NX_UPSCALE",
            "NX_DISABLE_BLOOM", "NX_SHOW_FPS", "NX_MAP_RATE", "NX_HIDE_MINIMAP", "NX_DPAD", "NX_EARLY_SUBMIT", "NX_HANG_DIAGNOSIS",
            "NX_LATE_RESULTS", "NX_PASS_TRIM", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN", "NX_SHOW_LESS", "NX_PASS_BARRIER_NARROW", "NX_AWAY_PAUSE", "NX_EVEN_PACING", "NX_FRAME_GEN", "NX_CLEARS_V2", "NX_HOLD_FPS", "NX_DIRECT_LOOKUPS",
            "NX_LEAN_RESULTS", "NX_LEAN_RECORDING", "NX_LEAN_CALLS",
            "NX_STILL_LIGHT", "NX_QUICK_WAKE");
    private static final String[] ES = {"Ninguna", "Velocidad", "Consumo", "Parpadeo", "General"},
            EN = {"Off", "Speed", "Power", "Flicker", "General"};

    private static final Launcher.Category QUICK = new Launcher.Category("Acceso rápido", "Quick", PerformanceModes.KEY, "NX_FPS_CAP",
            Launcher.FRAME_GEN);
    // Here with those of the picture that cost speed and show it; the launcher has them under Picture.
    private static final Launcher.Category PERFORMANCE = new Launcher.Category(Launcher.PERFORMANCE.es, Launcher.PERFORMANCE.en,
            PerformanceModes.KEY, "NX_FPS_CAP", Launcher.FRAME_GEN, "NX_UPSCALE", "NX_SHADOWS", "NX_SHOW_FPS");
    private static final Launcher.Category[] ALL = {QUICK, Launcher.PICTURE, PERFORMANCE, Launcher.CONTROLS,
            Launcher.SECOND_SCREEN, Launcher.GAME};
    static final float WIDE = 372;
    private static final float LOW = 450;  // dp: WIDE is the panel, LOW a screen that has less room than others

    private final Launcher.Category[] categories;  // the tabs: those of ALL that have something for this device
    private final Device device;
    private final Runnable close, launcher, sample;
    private final MenuLook.TabRows tabs;
    private final MenuLook.Title title;
    private final LinearLayout list;
    private final ScrollView scroll;
    private final TextView warning;
    private final MenuLook.Bar leave;
    private final List<MenuLook.Bar> tests = new ArrayList<>();
    private final Map<String, String> notes = new HashMap<>();  // what came of a choice, by the setting's key
    private Launcher.Option test;
    private TextView about, done;
    private int tab;
    private Object open;        // the setting whose choices are shown (its key)
    private View last;          // of those choices
    private Object fold;        // the category that is unfolded below a tab's own
    private boolean leaving;    // the launcher was asked for once
    private static boolean exporting;

    /** @param width of the game's screen in pixels, @param height of what the panel has, @param sample shows an achievement that is none */
    GameMenu(Context c, int width, int height, Runnable close, Runnable launcher, Runnable sample) {
        super(scaled(c, width, height));
        this.close = close;
        this.launcher = launcher;
        this.sample = sample;
        device = Device.of(c);
        List<Launcher.Category> some = new ArrayList<>();
        for (Launcher.Category one : ALL) if (device.uses(one)) some.add(one);
        categories = some.toArray(new Launcher.Category[0]);
        c = getContext();
        setClickable(true);  // nothing behind it gets a touch
        boolean low = height < px(LOW);
        LinearLayout all = new LinearLayout(c);
        all.setOrientation(LinearLayout.VERTICAL);

        tabs = new MenuLook.TabRows(c, low ? 27 : 30);
        for (int k = 0; k < categories.length; k++) {
            final int which = k;
            tabs.add(t(categories[k].es, categories[k].en)).setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) { openTab(which); }
            });
        }
        all.addView(tabs, across(14, low ? 4 : 7, 14, low ? 2 : 5));
        all.addView(new MenuLook.Ornament(c));
        title = new MenuLook.Title(c, low ? 17 : 21);
        all.addView(title, across(14, low ? 1 : 6, 14, low ? 2 : 5));
        list = new LinearLayout(c);
        list.setOrientation(LinearLayout.VERTICAL);
        scroll = MenuLook.scroll(c, list);
        LinearLayout.LayoutParams p = across(14, 0, 4, 4);
        p.height = 0;
        p.weight = 1;
        all.addView(scroll, p);

        View line = new View(c);
        line.setBackgroundColor(INK);
        p = across(14, 0, 14, 0);
        p.height = Math.max(1, px(1.3f));
        all.addView(line, p);
        warning = MenuLook.text(c, "", 12, INK);
        all.addView(warning, across(14, 4, 14, 0));
        LinearLayout foot = new LinearLayout(c);
        leave = new MenuLook.Bar(c, MenuLook.Bar.BUTTON, 14, low ? 30 : 34);
        foot.addView(leave, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1));
        leave.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                if (leaving) GameMenu.this.launcher.run();
                else leaving(true);
            }
        });
        MenuLook.Bar x = new MenuLook.Bar(c, MenuLook.Bar.STRONG, 14, low ? 30 : 34);
        x.set(t("Cerrar", "Close"), "");
        x.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { GameMenu.this.close.run(); }
        });
        p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.MATCH_PARENT);
        p.leftMargin = px(8);
        x.setMinimumWidth(px(90));
        foot.addView(x, p);
        all.addView(foot, across(14, 0, 14, low ? 2 : 5));

        addView(MenuLook.page(c, all));
        View edge = new View(c);  // against the game's picture
        edge.setBackgroundColor(INK);
        addView(edge, new LayoutParams(Math.max(1, px(1.4f)), LayoutParams.MATCH_PARENT));
        openTab(0);
    }

    /** To the category before or after the open one. */
    void turn(int by) {
        if (tab + by >= 0 && tab + by < categories.length) openTab(tab + by);
    }

    /** How wide the panel wants to be, in pixels. */
    int wide() { return px(WIDE); }

    // As large as the launcher, but smaller where the panel would take much more than two fifths of the screen, or where it is very low.
    static Context scaled(Context c, int width, int height) {
        float unit = MenuLook.unit(c), by = Math.min(width * 0.41f / WIDE, height / 400f) / unit;
        if (by >= 1) return c;
        android.content.res.Configuration to = new android.content.res.Configuration(c.getResources().getConfiguration());
        to.densityDpi = Math.max(80, (int) (to.densityDpi * by));
        return c.createConfigurationContext(to);
    }

    private static String t(String es, String en) { return Lang.t(es, en); }

    private static File file() { return new File(Launcher.dataDir(), "config.txt"); }

    private int px(float dp) { return Math.round(dp * MenuLook.unit(getContext())); }

    private LinearLayout.LayoutParams across(float left, float top, float right, float bottom) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.setMargins(px(left), px(top), px(right), px(bottom));
        return p;
    }

    private void openTab(int which) {
        tab = which;
        open = fold = null;
        tabs.open(which);
        title.set(t(categories[which].es, categories[which].en));
        leaving(false);
        fill();
        scroll.scrollTo(0, 0);
    }

    // What is only in the launcher, which is skipped by default. The first tap asks: the game ends with it.
    private void leaving(boolean on) {
        leaving = on;
        leave.setSelected(on);
        leave.set(on ? t("Cerrar el juego y abrir el lanzador", "Close the game and open the launcher") : t("Abrir el lanzador", "Open the launcher"), "");
        warning.setText(on ? t("Lo que no hayas guardado se pierde. Toca otra vez para seguir.", "What you have not saved is lost. Tap again to go on.") : "");
        warning.setVisibility(on ? VISIBLE : GONE);
    }

    private void fill() {
        list.removeAllViews();
        tests.clear();
        last = null;
        Map<String, String> config = Launcher.readConfig(file());
        boolean developer = Launcher.developer(config);
        List<Launcher.Option> options = new ArrayList<>();
        for (Launcher.Option o : Launcher.allOptions()) {
            o.pick(config.get(o.key));
            if (o.key.equals(TEST)) test = o;
            options.add(o);
        }
        Launcher.showMode(options);
        options.remove(test);  // it has a place of its own here
        for (int k = options.size() - 1; k >= 0; k--) if (!device.uses(options.get(k).key)) options.remove(k);
        Launcher.Category c = categories[tab];
        List<Launcher.Option> mine = c.of(options);
        if (c == QUICK || c == PERFORMANCE)
            for (Launcher.Option o : mine) {
                setting(o);
                String note = o.key.equals(Launcher.FRAME_GEN) ? Launcher.frameNote(device) : o.key.equals(PerformanceModes.KEY) ? Launcher.modeNote() : null;
                if (note != null) list.addView(MenuLook.text(getContext(), note, 12, INK), across(0, 2, 0, 6));
            }
        else settings(mine);
        if (c == QUICK && developer) {
            tests();
            export();
        }
        if (c == PERFORMANCE) fold(Launcher.ADVANCED, options);
        if (c == Launcher.GAME) {
            if (developer) fold(Launcher.DEVELOPERS, options);
            else export();
            list.addView(MenuLook.text(getContext(), t("Las partidas, los mods, el driver de GPU, los archivos del juego y la posición de los controles están en el lanzador.",
                    "Saves, mods, the GPU driver, the game's files and the position of the controls are in the launcher."), 12, INK), across(0, 8, 0, 4));
        }
    }

    // Those that change at once, then the others.
    private void settings(List<Launcher.Option> of) {
        for (Launcher.Option o : of) if (atOnce(o)) setting(o);
        boolean first = true;
        for (Launcher.Option o : of) {
            if (atOnce(o)) continue;
            if (first) heading(t("Desde el próximo inicio del juego", "From the next start of the game"));
            first = false;
            setting(o);
        }
    }

    private static boolean live(Launcher.Option o) { return LIVE.contains(o.key); }

    // The developer options are only what this menu shows. What a mode changes later is told when it is chosen.
    private static boolean atOnce(Launcher.Option o) {
        return live(o) || o.key.equals(Launcher.DEVELOPER) || o.key.equals(PerformanceModes.KEY);
    }

    private void fold(final Launcher.Category c, List<Launcher.Option> options) {
        MenuLook.Bar b = new MenuLook.Bar(getContext(), MenuLook.Bar.HEAD, 14, 32);
        b.set(t(c.es, c.en), "");
        b.setActivated(fold == c);
        b.setTag(c);
        b.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                fold = fold == c ? null : c;
                open = null;
                fillAround(v);
            }
        });
        list.addView(b, across(0, 0, 0, 0));
        if (fold == c) settings(c.of(options));
    }

    /** Fills the list again. What was touched stays where it is, unless what is now below it needs the room. */
    private void fillAround(View touched) {
        final Object tag = touched.getTag();
        final int before = touched.getTop() - scroll.getScrollY();
        leaving(false);
        fill();
        scroll.getViewTreeObserver().addOnPreDrawListener(new ViewTreeObserver.OnPreDrawListener() {
            @Override
            public boolean onPreDraw() {
                scroll.getViewTreeObserver().removeOnPreDrawListener(this);
                View now = list.findViewWithTag(tag);
                if (now == null) return true;
                int end = tag.equals(open) && last != null ? last.getBottom() : now.getBottom();
                scroll.scrollTo(0, Math.min(now.getTop(), Math.max(now.getTop() - before, end - scroll.getHeight())));
                return true;
            }
        });
        scroll.invalidate();
    }

    private void tests() {
        heading(t("Prueba de rendimiento (solo esta sesión)", "Performance test (this session only)"));
        LinearLayout row = new LinearLayout(getContext());
        List<TextView> names = new ArrayList<>();
        for (int k = 0; k < EN.length; k++) {
            final int mode = k;
            MenuLook.Bar b = new MenuLook.Bar(getContext(), MenuLook.Bar.BUTTON, 12.5f, 32);
            b.set(t(ES[k], EN[k]), "");
            b.setPadding(0, 0, 0, 0);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1);
            p.leftMargin = k == 0 ? 0 : px(4);
            row.addView(b, p);
            tests.add(b);
            names.add(b.name);
            b.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) { pickTest(mode); }
            });
        }
        MenuLook.fit(names, px((WIDE - 38 - 16) / 5 - 4), 12.5f, 7);
        list.addView(row, across(0, 0, 0, 0));
        about = MenuLook.text(getContext(), "", 11.5f, INK);
        list.addView(about, across(0, 0, 0, 2));
        showTest(Live.testMode(), "");
    }

    private void export() {
        MenuLook.Bar b = new MenuLook.Bar(getContext(), MenuLook.Bar.BUTTON, 14, 32);
        b.set(t("Exportar registros", "Export logs"), "");
        done = MenuLook.text(getContext(), "", 12, INK);
        done.setVisibility(GONE);
        final TextView says = done;
        b.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { export(says); }
        });
        list.addView(b, across(0, 0, 0, 0));
        list.addView(done, across(0, 0, 0, 4));
        String pair = Release.PUBLIC ? "" : pairState();
        if (!pair.isEmpty()) list.addView(MenuLook.text(getContext(), pair, 12, INK), across(0, 0, 0, 4));
        if (!Release.PUBLIC) list.addView(MenuLook.text(getContext(), achievementState(), 12, INK), across(0, 0, 0, 4));
        if (Release.PUBLIC) return;
        MenuLook.Bar s = new MenuLook.Bar(getContext(), MenuLook.Bar.BUTTON, 14, 32);
        s.set(t("Mostrar un aviso de ejemplo", "Show a sample popup"), "");
        s.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { sample.run(); }
        });
        list.addView(s, across(0, 0, 0, 4));
    }

    // What the test of the achievements has seen so far (achievement_record.cpp). Only how many: their names tell the story.
    private String achievementState() {
        String[] n = {};
        try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(new java.io.File(Launcher.dataDir(), "achievement_state.txt")))) {
            String line = r.readLine();
            if (line != null) n = line.split(" ");
        } catch (java.io.IOException e) {
            // none yet
        }
        if (n.length != 2) return t("Prueba de logros: aún nada.", "Achievements test: nothing yet.");
        return t("Prueba de logros: en esta sesión, ", "Achievements test: in this session, ") + n[0]
                + t(" desbloqueos vistos. Según el juego, ya había ", " unlocks seen. The game says that ")
                + (n[1].startsWith("-") ? "?" : n[1]) + t(" de 47.", " of 47 are unlocked.");
    }

    // What the recording of the two characters has so far (pair_record.cpp).
    private String pairState() {
        String s = "";
        try (java.io.FileReader r = new java.io.FileReader(new java.io.File(Launcher.dataDir(), "pair_state2.txt"))) {
            char[] b = new char[4];
            if (r.read(b) == 4) s = new String(b);
        } catch (java.io.IOException e) {
            return t("Grabación de los personajes: aún nada.", "Character recording: nothing yet.");
        }
        if (s.equals("1111")) return t("Grabación de los personajes: completa. Ya puedes exportar los registros.", "Character recording: complete. You can export the logs now.");
        String[] es = {"el código", "los dos juntos", "una partida guardada", "una escena"}, en = {"the code", "the two together", "a save", "a scene"};
        StringBuilder has = new StringBuilder(), lacks = new StringBuilder();
        for (int k = 0; k < 4 && s.length() == 4; k++) {
            StringBuilder to = s.charAt(k) == '1' ? has : lacks;
            to.append(to.length() == 0 ? "" : ", ").append(t(es[k], en[k]));
        }
        return t("Grabación de los personajes. Tiene: ", "Character recording. Has: ") + (has.length() == 0 ? t("nada", "nothing") : has) + ". "
                + t("Falta: ", "Still needs: ") + lacks + ".";
    }

    private void pickTest(int mode) {
        int answer = Live.set(TEST, String.valueOf(mode));
        showTest(Live.testMode(), answer == Live.NOW ? "" : t("El juego aún está arrancando.", "The game is still starting."));
    }

    private void showTest(int on, String problem) {
        for (int k = 0; k < tests.size(); k++) tests.get(k).setSelected(k == on);
        String says = problem.isEmpty() && on >= 0 && on < test.values.length ? t(test.labelsEs[on], test.labelsEn[on]) : problem;
        if (problem.isEmpty() && (on == 1 || on == 2))
            says += "\n" + t("Mientras tanto decide ella varios de los ajustes de abajo.", "Meanwhile it decides several of the settings below.");
        about.setText(says);
        about.setVisibility(says.isEmpty() ? GONE : VISIBLE);
    }

    // Into a file of its own each time: the ones before may not have been sent yet. The game goes on, so there is no share
    // sheet, which would cover it.
    private void export(final TextView done) {
        if (exporting) return;
        exporting = true;
        done.setVisibility(VISIBLE);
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

    /** A name with its value. Touched, it shows its choices below it. */
    private void setting(final Launcher.Option o) {
        final boolean on = o.key.equals(open);
        MenuLook.Bar b = new MenuLook.Bar(getContext(), MenuLook.Bar.ROW, 14, 32);
        b.set(t(o.es, o.en), Launcher.split(t(o.labelsEs[o.pick], o.labelsEn[o.pick]))[0]);
        b.setSelected(on);
        b.setActivated(on);
        b.setTag(o.key);
        b.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                open = on ? null : o.key;
                fillAround(v);
            }
        });
        list.addView(b, across(0, 0, 0, 0));
        String note = notes.get(o.key);
        if (note != null) below(o, MenuLook.text(getContext(), note, 12, INK), 0);
        if (!on) return;
        for (int k = 0; k < o.values.length; k++) {
            final int which = k;
            if (!device.offers(o, k)) continue;
            String[] says = Launcher.split(t(o.labelsEs[k], o.labelsEn[k]));
            MenuLook.Bar c = new MenuLook.Bar(getContext(), MenuLook.Bar.CHOICE, 13.5f, 34);
            c.set(says[0], says[1]);
            c.setSelected(k == o.pick);
            c.setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) {
                    choose(o, which);
                    fillAround(list.findViewWithTag(o.key));
                }
            });
            below(o, c, k == 0 ? 0 : -4);
        }
    }

    // Belongs to the setting above it.
    private void below(Launcher.Option o, View v, float top) {
        if (o.key.equals(open)) last = v;
        list.addView(v, across(14, top, 0, 0));
    }

    private void choose(Launcher.Option o, int which) {
        if (which == o.pick) return;
        String before = o.values[o.pick];
        o.pick = which;
        notes.remove(o.key);
        if (o.key.equals(Launcher.DEVELOPER) || o.key.equals(PerformanceModes.KEY)) {
            several(o, before);
            return;
        }
        notes.remove(PerformanceModes.KEY);
        boolean waits = !live(o) || Live.set(o.key, o.values[o.pick]) != Live.NOW;
        if (!keep(o)) notes.put(o.key, t("No se pudo guardar", "Could not be saved"));
        else if (waits && live(o)) notes.put(o.key, t("Cambia con el próximo inicio del juego", "Changes with the next start of the game"));
        // The runtime notes what changes at once.
        if (waits) Live.log("SETTING: " + o.key + " " + before + " -> " + o.values[o.pick] + ", from the next start on");
    }

    // A mode, or the developer options: hidden, all of those are normal again, as none is to go on that nobody could see.
    private void several(Launcher.Option o, String before) {
        Map<String, String> config = Launcher.readConfig(file()), was = new HashMap<>(config);
        if (config.isEmpty()) {
            notes.put(o.key, t("No se pudo guardar", "Could not be saved"));
            return;
        }
        config.put(o.key, o.values[o.pick]);
        if (o.key.equals(PerformanceModes.KEY)) {
            PerformanceModes.set(config, o.values[o.pick]);
            Launcher.derive(config);
        } else if (o.pick == 0) {
            Launcher.hideDevelopers(config);
            if (Live.testMode() > 0) Live.set(TEST, "0");
        }
        if (!Launcher.writeConfig(file(), config)) {
            notes.put(o.key, t("No se pudo guardar", "Could not be saved"));
            return;
        }
        Live.log("SETTING: " + o.key + " " + before + " -> " + o.values[o.pick]);
        boolean waits = false;
        for (Launcher.Option s : Launcher.allOptions()) {
            if (s.key.equals(o.key) || s.key.equals(TEST)) continue;
            String from = was.get(s.key), to = config.get(s.key);
            if (from == null) from = s.values[s.normal];
            if (to == null || to.equals(from)) continue;
            notes.remove(s.key);
            if (live(s) && Live.set(s.key, to) == Live.NOW) continue;
            waits = true;
            Live.log("SETTING: " + s.key + " " + from + " -> " + to + ", from the next start on");
        }
        if (waits) notes.put(o.key, t("Una parte cambia con el próximo inicio del juego", "Part of it changes with the next start of the game"));
    }

    // The file as it is now, with this one line changed and what follows from it.
    private static boolean keep(Launcher.Option o) {
        Map<String, String> config = Launcher.readConfig(file());
        if (config.isEmpty()) return false;  // not readable: nothing is to be lost
        config.put(o.key, o.values[o.pick]);
        PerformanceModes.chosen(config, o.key);
        if (o.key.equals(Launcher.SKIP)) SkipLauncher.chosen(config);
        if (o.key.equals("RESOLUTION") || o.key.equals("GRAPHICS")) Launcher.derive(config);
        return Launcher.writeConfig(file(), config);
    }

    private void heading(String s) {
        list.addView(MenuLook.text(getContext(), s, 12.5f, INK), across(0, 6, 0, 2));
        View line = new View(getContext());
        line.setBackgroundColor(INK);
        LinearLayout.LayoutParams p = across(0, 0, 0, 2);
        p.height = Math.max(1, px(1));
        list.addView(line, p);
    }
}
