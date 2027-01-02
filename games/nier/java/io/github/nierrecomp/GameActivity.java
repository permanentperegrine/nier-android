package io.github.nierrecomp;

import android.app.NativeActivity;
import android.content.Context;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

import java.io.File;

/**
 * The game (the runtime in libnier.so, android_main), plus the second screen: on a device with another display, such as
 * the lower screen of a dual-screen handheld, a SecondScreen window is kept on it while the game is in front.
 * config.txt NX_SECOND_SCREEN=0 (the launcher's "Second screen") turns it off.
 */
public class GameActivity extends NativeActivity implements DisplayManager.DisplayListener {
    static final String TAG = "nier";

    private DisplayManager displays;
    private SecondScreen second;
    private boolean started;
    private PowerSampler power;
    private SaveBackups.Watcher saves;
    private boolean backMenu;
    static boolean alive;  // there is one in this process
    static boolean loaded;  // there was one: the GPU driver is loaded and stays the same until the process ends
    private static final int RUNS = 15;  // seconds with new frames after which the start went well (Launcher.skip)
    private final android.os.Handler clock = new android.os.Handler(android.os.Looper.getMainLooper());
    private int good;
    private long frames;
    private final Runnable watch = new Runnable() {
        @Override
        public void run() {
            long now = Live.frames();
            if (now > frames) good++;
            frames = now;
            if (good >= RUNS) {
                Launcher.started(GameActivity.this);
                Launcher.skipFromNowOn(GameActivity.this);
            } else clock.postDelayed(this, 1000);
        }
    };
    private android.app.Dialog strip, panel;  // the menu, and what is open at the right: from one of its tabs or by a swipe
    private TopMenu top;                      // in the strip
    private AchievementMenu list;             // in the panel, null: the settings are
    private GameMenu set;                     // in the panel: the settings
    private boolean padOpen;                  // the controller is for the menu (pad)
    private int shown;                        // the tab that the panel is of
    private Achievements achievements;
    private final int[] told = new int[13];   // Live.achievementsNow()

    private File romfs;  // the game's files, on internal storage or a card

    // The game cannot go on without its files, and would only crash: the launcher says what happened.
    private final android.content.BroadcastReceiver cardGone = new android.content.BroadcastReceiver() {
        @Override
        public void onReceive(Context c, android.content.Intent i) {
            if (android.content.Intent.ACTION_MEDIA_MOUNTED.equals(i.getAction()) || i.getData() == null || i.getData().getPath() == null) return;
            if (romfs.getPath().startsWith(i.getData().getPath() + "/")) toLauncher(true);
        }
    };

    /** Ends the game's process and opens the launcher. */
    private void toLauncher(boolean lost) {
        Log.w(TAG, lost ? "the card with the game was taken out" : "the card with the game is not there");
        GameStorage.prefs(this).edit().putBoolean("starting", false).putBoolean(GameStorage.LOST, lost).commit();
        endInLauncher();
    }

    /** The player wants the launcher (GameMenu). It is on the disk first: opening the app by hand shows it then too. */
    void showLauncher() {
        Live.log("the launcher was opened from the menu");
        GameStorage.prefs(this).edit().putBoolean("starting", false).putBoolean(Launcher.SHOW, true).commit();
        endInLauncher();
    }

    private void endInLauncher() {
        startActivity(new android.content.Intent(this, Launcher.class)
                .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK | android.content.Intent.FLAG_ACTIVITY_CLEAR_TASK));
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    private StuckWatch stuck;

    @Override
    protected void onCreate(Bundle state) {
        romfs = GameStorage.romfs(this);
        final boolean card = !romfs.equals(GameStorage.internal());
        if (card && !GameFiles.ready(romfs)) toLauncher(false);  // Android can open this screen again without the launcher
        java.util.Map<String, String> config = Launcher.readConfig(new File(Launcher.dataDir(), "config.txt"));
        backMenu = !"0".equals(config.get("NX_BACK_MENU"));
        Launcher.lookAtButtons(this);
        Lang.gameTexts(config.get("language"));
        try {
            android.system.Os.setenv("NX_BACK_MENU", backMenu ? "1" : "0", true);  // the runtime then leaves Back to us
            if (card) android.system.Os.setenv("NX_ROMFS_DIR", romfs.getPath(), true);  // romfs_dir.h
            else android.system.Os.unsetenv("NX_ROMFS_DIR");
            android.system.Os.setenv("NX_EDGE_MENU", "1", true);  // and tells a swipe from the right edge (onEdgeSwipe)
            // Its default goes by the GPU; a line in config.txt counts more. Without one: started past the launcher after an update.
            if (!config.containsKey("NX_UPSCALE")) android.system.Os.setenv("NX_UPSCALE", Launcher.adreno() ? "3" : "0", true);
            if (!config.containsKey("NX_GAMEPAD_LAYOUT")) android.system.Os.setenv("NX_GAMEPAD_LAYOUT", Launcher.byLetter ? "1" : "0", true);
            // Saved on another device, and not shown on this one (Device): as if it had never been chosen.
            if (!Launcher.adreno()) android.system.Os.setenv("NX_IMAGE_STORAGE", "1", true);
        } catch (android.system.ErrnoException e) {
            Log.w(TAG, "environment", e);
        }
        super.onCreate(state);
        alive = loaded = true;
        achievements = new Achievements(Launcher.dataDir());
        java.util.Arrays.fill(told, 4, told.length, -1);
        if (card) registerReceiver(cardGone, GameStorage.changes());
        Live.load();
        stuck = new StuckWatch();
        stuck.start();
        keepRightEdge();
        if ("0".equals(config.get("NX_SECOND_SCREEN"))) return;
        displays = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
    }

    @Override
    protected void onStart() {
        super.onStart();
        started = true;
        if (good < RUNS) clock.postDelayed(watch, 1000);
        clock.postDelayed(listen, 1000);
        AchievementPictures.load(this, new Runnable() {
            @Override
            public void run() {
                if (list != null) list.again();
                if (padOpen) pad.renewed();
            }
        });
        power = new PowerSampler(this);
        saves = new SaveBackups.Watcher(new SaveBackups(new File(Launcher.dataDir(), "user")), new SaveBackups.Told() {
            @Override
            public void line(String s) { Live.log(s); }
        }, 5000, 2000);
        saves.start();
        if (displays == null) return;
        displays.registerDisplayListener(this, null);
        update();
    }

    @Override
    protected void onStop() {
        started = false;
        clock.removeCallbacks(watch);
        if (good > 0 && Live.frames() > frames) Launcher.started(this);  // left early, but it ran
        if (power != null) power.stop();
        power = null;
        if (saves != null) saves.end();
        saves = null;
        if (displays != null) displays.unregisterDisplayListener(this);
        close();
        clock.removeCallbacks(listen);
        clock.removeCallbacks(sayNext);
        sayings.clear();
        dismiss(popup);
        popup = null;
        closeMenu();
        if (rate != null) rate.stop();
        rate = null;
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        alive = false;
        if (stuck != null) stuck.end();
        if (!romfs.equals(GameStorage.internal())) unregisterReceiver(cardGone);
        close();
        super.onDestroy();
    }

    /**
     * Back shows the menu (TopMenu) and hides it again, with what was opened from it. The runtime sees every key first and only leaves this one to us. The
     * game goes on, but the controller is for the menu then (MenuPad); a menu that a finger opened leaves it to the game. On the
     * game's screen, so that it is there on every device.
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() != KeyEvent.KEYCODE_BACK || !backMenu) return super.dispatchKeyEvent(e);
        boolean same = android.os.SystemClock.uptimeMillis() - swiped < 700;  // Android took the swipe for Back as well
        if (e.getAction() == KeyEvent.ACTION_UP && !e.isCanceled() && !same && (second == null || !second.tookBack())) toggleMenu();
        return true;
    }

    private long swiped = -1000;

    /** From the runtime, which gets the touches (edge_swipe.h): a finger came in from the right edge. Straight to the settings, without the strip. */
    void onEdgeSwipe() {
        swiped = android.os.SystemClock.uptimeMillis();
        if (!started || panel != null) return;
        closeMenu();
        View game = getWindow().getDecorView();
        settings(game.getWidth(), game.getHeight());
    }

    // Android's own Back gesture is at both edges. The right one is for the menu, so that it opens there even where Back is
    // the minus button; the left one stays Back. Android allows this for the whole height while its bars are hidden.
    private void keepRightEdge() {
        getWindow().getDecorView().addOnLayoutChangeListener(new View.OnLayoutChangeListener() {
            @Override
            public void onLayoutChange(View v, int l, int t, int r, int b, int ol, int ot, int or, int ob) {
                int strip = Math.round(40 * getResources().getDisplayMetrics().density);
                getWindow().setSystemGestureExclusionRects(
                        java.util.Collections.singletonList(new android.graphics.Rect(r - l - strip, 0, r - l, b - t)));
            }
        });
    }

    // Back: the menu, or away with all of it.
    private void toggleMenu() {
        if (strip != null || panel != null) closeMenu();
        else {
            padOpen = MenuLook.pad = true;
            openStrip();
            Live.takePad(true);
            pad.toStrip();
        }
    }

    private final MenuPad pad = new MenuPad(new MenuPad.Menu() {
        @Override
        public TopMenu strip() { return top; }
        @Override
        public android.view.ViewGroup panel() { return list != null ? list : set; }
        @Override
        public void away() {
            if (panel == null || top == null) closeMenu();
            else {
                pad.toStrip();
                closePanel();
                top.mark(-1);
            }
        }
        @Override
        public void tab(int by) {
            int to = panel == null ? (by < 0 ? TopMenu.ACHIEVEMENTS : TopMenu.SETTINGS) : shown + by;
            if (to >= TopMenu.ACHIEVEMENTS && to <= TopMenu.SETTINGS) openTab(to, -1);
        }
        @Override
        public void page(int by) {
            if (set == null) return;
            set.turn(by);
            pad.toPanel();
        }
    });

    /** From the runtime, while the menu has the controller: a word of menu_pad.h. */
    void onPad(int word) {
        if (padOpen && started) pad.word(word);
    }

    private ScreenRate rate;

    /** From the runtime: how many refreshes a second the game wants of the screen, with every new window and when that changes. */
    void onScreenRate(int hz) {
        if (!started) return;  // it comes again with the next window
        if (rate == null) rate = new ScreenRate(this, clock);
        rate.want(hz);
    }

    /** From the runtime, as onEdgeSwipe: a finger came in from the top edge. */
    void onTopSwipe() {
        if (started && strip == null && panel == null) openStrip();
    }

    private void openStrip() {
        View game = getWindow().getDecorView();
        top = new TopMenu(this, game.getWidth(), game.getHeight(), new TopMenu.Opener() {
            @Override
            public void open(int tab) { openTab(tab, -1); }
        }, closer);
        top.mark(-1);
        strip = window(top, WindowManager.LayoutParams.MATCH_PARENT, top.high(), Gravity.TOP | Gravity.START);
    }

    // Below the strip. Another touch on the tab that is open closes it again.
    private void openTab(int tab, int number) {
        boolean again = panel != null && shown == tab && number < 0;
        closePanel();
        top.mark(again ? -1 : tab);
        if (again) return;
        top.earned(tab == TopMenu.ACHIEVEMENTS ? achievements.count() : -1);
        View game = getWindow().getDecorView();
        int width = game.getWidth(), height = game.getHeight() - top.high();
        shown = tab;
        if (tab == TopMenu.SETTINGS) {
            settings(width, height);
            if (padOpen) pad.toPanel();
            return;
        }
        list = new AchievementMenu(this, width, height, achievements, java.util.Arrays.copyOfRange(told, 4, told.length));
        if (number >= 0) list.show(number);
        panel = window(list, list.wide(), height, Gravity.BOTTOM | Gravity.END);
        if (padOpen) pad.toPanel();
    }

    private void settings(int width, int height) {
        set = new GameMenu(this, width, height, closer, new Runnable() {
            @Override
            public void run() { showLauncher(); }
        }, new Runnable() {
            @Override
            public void run() { say(Lang.t("Logro conseguido", "Achievement earned"), "Paper Lantern", -1); }
        });
        panel = window(set, set.wide(), height, Gravity.BOTTOM | Gravity.END);
    }

    private final Runnable closer = new Runnable() {
        @Override
        public void run() { closeMenu(); }
    };

    // Over the game, which keeps the focus and every touch beside it.
    private android.app.Dialog window(View content, int width, int height, int where) {
        android.app.Dialog d = new android.app.Dialog(this, android.R.style.Theme_Material_NoActionBar);
        d.setContentView(content);
        d.setCancelable(false);
        Window w = d.getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL);
        w.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(0));
        w.setLayout(width, height);
        w.setGravity(where);
        d.show();
        return d;
    }

    private static void dismiss(android.app.Dialog d) {
        if (d == null) return;
        try {
            d.dismiss();
        } catch (RuntimeException e) {
            Log.w(TAG, "menu: dismiss", e);
        }
    }

    private void closePanel() {
        dismiss(panel);
        panel = null;
        list = null;
        set = null;
        if (top != null) top.earned(-1);
    }

    private void closeMenu() {
        if (padOpen) Live.takePad(false);
        padOpen = MenuLook.pad = false;
        pad.stop();
        closePanel();
        dismiss(strip);
        strip = null;
        top = null;
    }

    // ---- the achievements: once a second, what the game did with them ----

    private final Runnable listen = new Runnable() {
        @Override
        public void run() {
            if (!started) return;
            clock.postDelayed(this, 1000);
            if (!Live.achievementsNow(told)) return;
            int[] earlier = {0};
            java.util.List<Achievements.One> fresh = achievements.add(bits(told[0], told[1]), bits(told[2], told[3]), System.currentTimeMillis(), earlier);
            if (earlier[0] > 0) say(Lang.t("Logros conseguidos antes", "Achievements earned earlier"), String.valueOf(earlier[0]), -1);
            for (Achievements.One a : fresh) say(Lang.t("Logro conseguido", "Achievement earned"), a.name, a.number);
            if (fresh.isEmpty() && earlier[0] == 0) return;
            if (list == null) return;
            if (top != null) top.earned(achievements.count());
            list.again();
            if (padOpen) pad.renewed();
        }
    };

    private static long bits(int low, int high) { return low & 0xffffffffL | (long) high << 32; }

    private final java.util.ArrayDeque<Object[]> sayings = new java.util.ArrayDeque<>();  // those that wait for the one that is shown
    private android.app.Dialog popup;

    /** @param number the one that a touch shows in the list, -1: only the list */
    private void say(String above, String name, int number) {
        sayings.add(new Object[] {above, name, number});
        if (popup == null) sayNext();
    }

    private final Runnable sayNext = new Runnable() {
        @Override
        public void run() { sayNext(); }
    };

    private void sayNext() {
        clock.removeCallbacks(sayNext);
        dismiss(popup);
        popup = null;
        final Object[] s = sayings.poll();
        if (s == null || !started) return;
        View game = getWindow().getDecorView();
        AchievementPopup v = new AchievementPopup(this, game.getWidth(), game.getHeight(), (String) s[0], (String) s[1],
                (Integer) s[2] < 0 ? null : AchievementPictures.of(Achievements.get((Integer) s[2]), true));
        v.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View x) {
                sayNext();
                closeMenu();
                openStrip();
                openTab(TopMenu.ACHIEVEMENTS, (Integer) s[2]);
            }
        });
        popup = window(v, WindowManager.LayoutParams.WRAP_CONTENT, WindowManager.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM | Gravity.START);
        WindowManager.LayoutParams at = popup.getWindow().getAttributes();
        float u = MenuLook.unit(v.getContext());
        at.x = Math.round(20 * u);
        at.y = Math.round(24 * u);
        popup.getWindow().setAttributes(at);
        Live.soundEarned();
        clock.postDelayed(sayNext, AchievementPopup.TIME);
    }

    /** The display for the panel: one Android offers for presentations, else any other than the game's own. */
    private Display pick() {
        int own = getWindowManager().getDefaultDisplay().getDisplayId();
        for (Display d : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            if (usable(d, own)) return d;
        for (Display d : displays.getDisplays())
            if (usable(d, own)) return d;
        return null;
    }

    private static boolean usable(Display d, int own) {
        return d.getDisplayId() != own && d.isValid() && d.getState() != Display.STATE_OFF;
    }

    private void update() {
        if (!started || displays == null) return;
        Display d = pick();
        if (second != null) {
            if (d != null && second.isShowing() && second.getDisplay().getDisplayId() == d.getDisplayId()) return;
            close();
        }
        if (d == null) return;
        try {
            SecondScreen s = new SecondScreen(this, d);
            s.whenBack = backMenu ? new Runnable() {
                @Override
                public void run() { toggleMenu(); }
            } : null;
            s.show();
            second = s;
            String line = "second screen: shown on display " + d.getDisplayId() + " (" + d.getName() + ", "
                    + d.getMode().getPhysicalWidth() + "x" + d.getMode().getPhysicalHeight() + ")";
            Log.i(TAG, line);
            Live.log(line);
        } catch (RuntimeException e) {  // the display went away, or takes no windows of ours: the game goes on without it
            Log.w(TAG, "second screen: display " + d.getDisplayId() + " (" + d.getName() + ") not usable", e);
        }
    }

    private void close() {
        if (second == null) return;
        try {
            second.dismiss();
        } catch (RuntimeException e) {
            Log.w(TAG, "second screen: dismiss", e);
        }
        second = null;
    }

    @Override
    public void onDisplayAdded(int id) { update(); }

    @Override
    public void onDisplayRemoved(int id) { update(); }

    @Override
    public void onDisplayChanged(int id) {
        if (rate != null) rate.changed();
        update();
    }
}
