package io.github.nierrecomp;

import android.app.Activity;
import android.content.Context;
import android.os.Handler;
import android.os.PowerManager;
import android.provider.Settings;
import android.view.Display;
import android.view.WindowManager;
import android.widget.Toast;

import java.io.File;
import java.util.Locale;

/**
 * The game's screen at 120 Hz, which frame generation needs. The runtime's wish (ANativeWindow_setFrameRate) is only one among those of
 * all that is on the screen; a display mode for the window weighs more. The refresh rate in the system's settings, battery saver and heat weigh
 * more than both (DisplayModeDirector), so this looks at what came of it, and tells the player when the screen stays slow.
 */
final class ScreenRate {
    private final Activity game;
    private final Handler clock;
    private int wanted;
    private final Runnable look = new Runnable() {
        @Override
        public void run() { look(); }
    };

    ScreenRate(Activity game, Handler clock) {
        this.game = game;
        this.clock = clock;
    }

    void want(int hz) {
        final boolean other = hz != wanted;
        wanted = hz;
        try {
            Display d = game.getWindowManager().getDefaultDisplay();
            Display.Mode now = d.getMode(), best = null;
            StringBuilder all = new StringBuilder();
            for (Display.Mode m : d.getSupportedModes()) {
                all.append(String.format(Locale.ROOT, " %d:%dx%d@%.2f", m.getModeId(), m.getPhysicalWidth(), m.getPhysicalHeight(), m.getRefreshRate()));
                if (m.getPhysicalWidth() != now.getPhysicalWidth() || m.getPhysicalHeight() != now.getPhysicalHeight()) continue;
                if (Math.abs(m.getRefreshRate() - hz) < 4 && (best == null || Math.abs(m.getRefreshRate() - hz) < Math.abs(best.getRefreshRate() - hz))) best = m;
            }
            final int id = hz > 60 && best != null ? best.getModeId() : 0;  // 0: no wish, as before
            WindowManager.LayoutParams a = game.getWindow().getAttributes();
            if (a.preferredDisplayModeId != id) {
                a.preferredDisplayModeId = id;
                game.getWindow().setAttributes(a);
            }
            if (other) Live.log("screen: " + hz + " Hz wanted, mode " + id + " asked for; it is in " + now.getModeId() + " of" + all);
        } catch (RuntimeException e) {
            Live.log("screen: no display mode asked for: " + e);
        }
        clock.removeCallbacks(look);
        if (hz > 60 && other) clock.postDelayed(look, 4000);
    }

    private void look() {
        if (game.isFinishing() || wanted <= 60) return;
        final float hz = game.getWindowManager().getDefaultDisplay().getRefreshRate();
        PowerManager power = (PowerManager) game.getSystemService(Context.POWER_SERVICE);
        final boolean saving = power != null && power.isPowerSaveMode();
        Live.log(String.format(Locale.ROOT, "screen: %d Hz wanted, it runs at %.2f; battery saver %s, the system's highest %s, lowest %s", wanted, hz,
                saving ? "on" : "off", setting("peak_refresh_rate"), setting("min_refresh_rate")));
        if (hz > wanted - 10 || !"1".equals(Launcher.readConfig(new File(Launcher.dataDir(), "config.txt")).get("NX_FRAME_GEN"))) return;
        Toast.makeText(game, saving
                ? Lang.t("Generación de fotogramas: el ahorro de batería deja la pantalla a 60 Hz. Desactívalo.",
                        "Frame generation: battery saver keeps the screen at 60 Hz. Turn it off.")
                : Lang.t("Generación de fotogramas: la pantalla sigue a 60 Hz. Elige 120 Hz en los ajustes de pantalla de Android.",
                        "Frame generation: the screen stays at 60 Hz. Choose 120 Hz in Android's display settings."), Toast.LENGTH_LONG).show();
    }

    private String setting(String name) {
        try {
            return Settings.System.getString(game.getContentResolver(), name);
        } catch (RuntimeException e) {  // not for apps
            return "not told";
        }
    }
}
