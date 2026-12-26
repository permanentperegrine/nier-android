package io.github.nierrecomp;

import android.app.NativeActivity;
import android.content.Context;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;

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

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        Live.load();
        String on = Launcher.readConfig(new File(Launcher.dataDir(), "config.txt")).get("NX_SECOND_SCREEN");
        if ("0".equals(on)) return;
        displays = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
    }

    @Override
    protected void onStart() {
        super.onStart();
        started = true;
        power = new PowerSampler(this);
        if (displays == null) return;
        displays.registerDisplayListener(this, null);
        update();
    }

    @Override
    protected void onStop() {
        started = false;
        if (power != null) power.stop();
        power = null;
        if (displays != null) displays.unregisterDisplayListener(this);
        close();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        close();
        super.onDestroy();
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
