package io.github.nierrecomp;

import android.content.Context;
import android.content.pm.PackageManager;
import android.hardware.display.DisplayManager;
import android.view.Display;

/**
 * What this device has, for the settings that only some can use: the launcher and the menu during play leave out the others. Nothing is
 * changed in config.txt for it, so a saved value is there again with what it needs (a display that is connected). Most of them do nothing
 * without that anyway; for the rest see GameActivity.onCreate.
 */
final class Device {
    final boolean adreno, touch, second, wide, fast;

    /**
     * @param adreno a Qualcomm GPU on Qualcomm's kernel driver
     * @param touch  a touchscreen
     * @param second another display than the game's
     * @param wide   the game's display has another shape than its 16:9 picture
     * @param fast   that display has a mode of 120 Hz
     */
    Device(boolean adreno, boolean touch, boolean second, boolean wide, boolean fast) {
        this.adreno = adreno;
        this.touch = touch;
        this.second = second;
        this.wide = wide;
        this.fast = fast;
    }

    /** As it is now. What it does not tell counts as there. */
    static Device of(Context c) {
        boolean touch = true, second = true, wide = true, fast = true;
        try {
            touch = c.getPackageManager().hasSystemFeature(PackageManager.FEATURE_TOUCHSCREEN);
            DisplayManager m = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
            second = m.getDisplays().length > 1;
            Display d = m.getDisplay(Display.DEFAULT_DISPLAY);
            wide = !sixteenToNine(d.getMode().getPhysicalWidth(), d.getMode().getPhysicalHeight());
            fast = false;
            for (Display.Mode mode : d.getSupportedModes()) fast |= Math.abs(mode.getRefreshRate() - 120) < 4;  // as ScreenRate asks for
        } catch (RuntimeException e) {
            android.util.Log.w(GameActivity.TAG, "device", e);
        }
        return new Device(Launcher.adreno(), touch, second, wide, fast);
    }

    static boolean sixteenToNine(int width, int height) {
        return Math.abs(Math.max(width, height) * 9f / (Math.min(width, height) * 16f) - 1) < 0.01f;
    }

    /** Whether this setting does something here. */
    boolean uses(String key) {
        switch (key) {
            case "NX_GPU_TURBO":      // a call of Qualcomm's kernel driver (perf_hint.cpp)
            case "NX_IMAGE_STORAGE":  // for the compression of Adreno GPUs (nvn_image.cpp)
                return adreno;
            case "NX_SECOND_SCREEN":
            case "NX_HIDE_MINIMAP":
            case "NX_MAP_RATE":
                return second;
            case "NX_STRETCH":
                return wide;
            case "NX_TOUCH_SHOW":
            case "NX_TOUCH_HIDE":
            case "NX_TOUCH_SIZE":
            case "NX_TOUCH_OPACITY":
            case "NX_STICK_SENSITIVITY":
            case "NX_CAMERA_SENSITIVITY":
                return touch;
            default:
                return true;
        }
    }

    /** Whether there is anything to set in this category. */
    boolean uses(Launcher.Category c) {
        for (String key : c.keys) if (uses(key)) return true;
        return false;
    }

    /** Whether the player can pick this value: one that does nothing here is only shown while it is on. */
    boolean offers(Launcher.Option o, int which) {
        return o.offers(which) && (which == o.pick || fast || !o.values[which].equals(PerformanceModes.BATTERY_FRAMES));
    }
}
