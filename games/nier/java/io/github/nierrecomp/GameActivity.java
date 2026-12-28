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
    private android.app.Dialog menu;  // the settings, on the game's own screen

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

    @Override
    protected void onCreate(Bundle state) {
        romfs = GameStorage.romfs(this);
        final boolean card = !romfs.equals(GameStorage.internal());
        if (card && !GameFiles.ready(romfs)) toLauncher(false);  // Android can open this screen again without the launcher
        java.util.Map<String, String> config = Launcher.readConfig(new File(Launcher.dataDir(), "config.txt"));
        backMenu = !"0".equals(config.get("NX_BACK_MENU"));
        try {
            android.system.Os.setenv("NX_BACK_MENU", backMenu ? "1" : "0", true);  // the runtime then leaves Back to us
            if (card) android.system.Os.setenv("NX_ROMFS_DIR", romfs.getPath(), true);  // romfs_dir.h
            else android.system.Os.unsetenv("NX_ROMFS_DIR");
            android.system.Os.setenv("NX_EDGE_MENU", "1", true);  // and tells a swipe from the right edge (onEdgeSwipe)
            // Its default goes by the GPU; a line in config.txt counts more. Without one: started past the launcher after an update.
            if (!config.containsKey("NX_UPSCALE")) android.system.Os.setenv("NX_UPSCALE", Launcher.adreno() ? "3" : "0", true);
        } catch (android.system.ErrnoException e) {
            Log.w(TAG, "environment", e);
        }
        super.onCreate(state);
        alive = loaded = true;
        if (card) registerReceiver(cardGone, GameStorage.changes());
        Live.load();
        keepRightEdge();
        if ("0".equals(config.get("NX_SECOND_SCREEN"))) return;
        displays = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
    }

    @Override
    protected void onStart() {
        super.onStart();
        started = true;
        if (good < RUNS) clock.postDelayed(watch, 1000);
        power = new PowerSampler(this);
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
        if (displays != null) displays.unregisterDisplayListener(this);
        close();
        closeMenu();
        if (recording != null) recording.stop();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        alive = false;
        if (!romfs.equals(GameStorage.internal())) unregisterReceiver(cardGone);
        close();
        super.onDestroy();
    }

    /**
     * Back shows the settings and hides them again. The runtime sees every key first and only leaves this one to us. The
     * game goes on, and keeps the controller: the menu is for the fingers. On the game's screen, so that it is there on every
     * device.
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() != KeyEvent.KEYCODE_BACK || !backMenu) return super.dispatchKeyEvent(e);
        boolean same = android.os.SystemClock.uptimeMillis() - swiped < 700;  // Android took the swipe for Back as well
        if (e.getAction() == KeyEvent.ACTION_UP && !e.isCanceled() && !same) toggleMenu();
        return true;
    }

    private long swiped = -1000;

    /** From the runtime, which gets the touches (edge_swipe.h): a finger came in from the right edge. It only opens. */
    void onEdgeSwipe() {
        swiped = android.os.SystemClock.uptimeMillis();
        if (started && menu == null) toggleMenu();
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

    void toggleMenu() {
        if (menu != null) {
            closeMenu();
            return;
        }
        android.app.Dialog d = new android.app.Dialog(this, android.R.style.Theme_Material_NoActionBar);
        View game = getWindow().getDecorView();
        int unit = Math.max(1, Math.min(game.getWidth(), game.getHeight()) / 100);
        d.setContentView(new GameMenu(this, unit, new Runnable() {
            @Override
            public void run() { closeMenu(); }
        }, new Runnable() {
            @Override
            public void run() { showLauncher(); }
        }));
        d.setCancelable(false);
        Window w = d.getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL);
        w.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(0));
        w.setLayout(GameMenu.WIDE * unit, WindowManager.LayoutParams.WRAP_CONTENT);
        w.setGravity(Gravity.TOP | Gravity.END);
        d.show();
        menu = d;
    }

    // Both screens in one video (BothScreens): the button in the menu, Android's questions, then its service, then the start.
    private static final int ASK_SOUND = 71, ASK_CAPTURE = 72;
    private BothScreens recording;

    boolean isRecording() { return recording != null; }

    boolean canRecord() { return second != null; }

    void toggleRecording() {
        closeMenu();
        if (recording != null) {
            recording.stop();
            return;
        }
        if (checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) == android.content.pm.PackageManager.PERMISSION_GRANTED) askCapture();
        else requestPermissions(new String[] {android.Manifest.permission.RECORD_AUDIO}, ASK_SOUND);
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] names, int[] results) {
        super.onRequestPermissionsResult(request, names, results);
        if (request == ASK_SOUND && results.length > 0) askCapture();  // without the permission: no sound
    }

    private void askCapture() {
        startActivityForResult(getSystemService(android.media.projection.MediaProjectionManager.class).createScreenCaptureIntent(), ASK_CAPTURE);
    }

    @Override
    protected void onActivityResult(int request, final int result, final android.content.Intent data) {
        super.onActivityResult(request, result, data);
        if (request != ASK_CAPTURE || result != RESULT_OK || data == null || recording != null) return;
        BothScreens.Permit.ready = new Runnable() {
            @Override
            public void run() { record(result, data); }
        };
        startForegroundService(new android.content.Intent(this, BothScreens.Permit.class));
    }

    private void record(int result, android.content.Intent data) {
        String says = null;
        try {
            if (second == null || second.getWindow() == null) throw new java.io.IOException(Lang.t("no hay segunda pantalla", "there is no second screen"));
            File dir = android.os.Environment.getExternalStoragePublicDirectory(android.os.Environment.DIRECTORY_DOWNLOADS);
            File file = new File(dir, new java.text.SimpleDateFormat("'nier-both-screens-'yyyyMMdd-HHmmss'.mp4'", java.util.Locale.ROOT)
                    .format(new java.util.Date()));
            BothScreens r = new BothScreens(getSystemService(android.media.projection.MediaProjectionManager.class).getMediaProjection(result, data),
                    second.getWindow(), file, new BothScreens.Done() {
                @Override
                public void run(File file, String problem) { recorded(file, problem); }
            });
            r.start(this, checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) == android.content.pm.PackageManager.PERMISSION_GRANTED);
            recording = r;
        } catch (java.io.IOException | RuntimeException e) {
            Log.w(TAG, "both screens", e);
            Live.log("both screens: not started: " + e);
            stopService(new android.content.Intent(this, BothScreens.Permit.class));
            says = Lang.f("No se pudo grabar: %s", "Could not record: %s", String.valueOf(e.getMessage()));
        }
        if (says != null) android.widget.Toast.makeText(this, says, android.widget.Toast.LENGTH_LONG).show();
    }

    private void recorded(File file, String problem) {
        recording = null;
        stopService(new android.content.Intent(this, BothScreens.Permit.class));
        android.media.MediaScannerConnection.scanFile(getApplicationContext(), new String[] {file.getPath()}, null, null);
        android.widget.Toast.makeText(getApplicationContext(), problem == null
                ? Lang.f("Vídeo guardado en Descargas/%s", "Video saved to Download/%s", file.getName())
                : Lang.f("La grabación falló: %s", "The recording failed: %s", problem), android.widget.Toast.LENGTH_LONG).show();
    }

    private void closeMenu() {
        if (menu == null) return;
        try {
            menu.dismiss();
        } catch (RuntimeException e) {
            Log.w(TAG, "menu: dismiss", e);
        }
        menu = null;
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
    public void onDisplayChanged(int id) { update(); }
}
