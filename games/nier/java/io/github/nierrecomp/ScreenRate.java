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
 * more than both (DisplayModeDirector), so this looks at what came of it, and tells the player when the screen stays slow. On an AYN Thor the screen
 * stayed at 60 Hz when that setting was raised during play, until the game was started again: then the wish is taken back and made again.
 */
final class ScreenRate {
    private final Activity game;
    private final Handler clock;
    private int wanted, tries;
    private boolean able;   // the screen has such a rate
    private float last;     // the rate that the log has
    private String limits;  // the system's, as they were
    private final Runnable look = new Runnable() {
        @Override
        public void run() { look(); }
    };
    private final Runnable again = new Runnable() {
        @Override
        public void run() {
            Live.wishScreen(true);
            want(wanted);
            clock.removeCallbacks(look);
            clock.postDelayed(look, 4000);
        }
    };
    private final android.database.ContentObserver settings;

    ScreenRate(Activity game, Handler clock) {
        this.game = game;
        this.clock = clock;
        limits = limits();
        settings = new android.database.ContentObserver(clock) {
            @Override
            public void onChange(boolean self) {  // of any setting; often several at once
                final String now = limits();
                if (now.equals(limits)) return;
                Live.log("screen: the system's limits went from " + limits + " to " + now);
                limits = now;
                tries = 0;
                if (wanted <= 60) return;
                clock.removeCallbacks(look);
                clock.postDelayed(look, 2000);
            }
        };
        game.getContentResolver().registerContentObserver(Settings.System.CONTENT_URI, true, settings);
    }

    void stop() {
        game.getContentResolver().unregisterContentObserver(settings);
        clock.removeCallbacks(look);
        clock.removeCallbacks(again);
        Live.wishScreen(true);
    }

    /** From Android: something about a display is different. */
    void changed() {
        final float hz = game.getWindowManager().getDefaultDisplay().getRefreshRate();
        if (Math.abs(hz - last) < 1) return;
        last = hz;
        Live.log(String.format(Locale.ROOT, "screen: runs at %.2f now", hz));
    }

    void want(int hz) {
        final boolean other = hz != wanted;
        if (other) tries = 0;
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
            able = best != null;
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
        if (!other) return;  // the same once more: the look at it is on its way
        clock.removeCallbacks(look);
        if (hz > 60) clock.postDelayed(look, 4000);
    }

    private void look() {
        if (game.isFinishing() || wanted <= 60) return;
        final float hz = game.getWindowManager().getDefaultDisplay().getRefreshRate();
        PowerManager power = (PowerManager) game.getSystemService(Context.POWER_SERVICE);
        final boolean saving = power != null && power.isPowerSaveMode();
        Live.log(String.format(Locale.ROOT, "screen: %d Hz wanted, it runs at %.2f; battery saver %s, the system's limits %s", wanted, hz,
                saving ? "on" : "off", limits()));
        final boolean allowed = able && !saving && highest() > wanted - 10;
        if (hz < wanted - 10 && allowed && tries < 2) {
            tries++;
            Live.log("screen: the wish taken back and made again, " + tries);
            Live.wishScreen(false);
            WindowManager.LayoutParams a = game.getWindow().getAttributes();
            a.preferredDisplayModeId = 0;
            game.getWindow().setAttributes(a);
            clock.postDelayed(again, tries == 1 ? 700 : 3000);  // the second time the system has time to raise it by itself
            return;
        }
        if (hz > wanted - 10 || !able) return;
        final java.util.Map<String, String> config = Launcher.readConfig(new File(Launcher.dataDir(), "config.txt"));
        if (!"1".equals(config.get("NX_FRAME_GEN"))) return;
        // Who saves battery with both is not to turn the system's off: the game runs at 40 fps then.
        if (saving && PerformanceModes.of(config).equals(PerformanceModes.BATTERY_FRAMES)) return;
        Toast.makeText(game, allowed
                ? Lang.t("Generación de fotogramas: la pantalla sigue a 60 Hz. Reinicia el juego para pasar a 120 Hz.",
                        "Frame generation: the screen still runs at 60 Hz. Restart the game to switch to 120 Hz.")
                : saving
                ? Lang.t("Generación de fotogramas: el ahorro de batería deja la pantalla a 60 Hz. Desactívalo.",
                        "Frame generation: battery saver keeps the screen at 60 Hz. Turn it off.")
                : Lang.t("Generación de fotogramas: la pantalla sigue a 60 Hz. Elige 120 Hz en los ajustes de pantalla de Android.",
                        "Frame generation: the screen stays at 60 Hz. Choose 120 Hz in Android's display settings."), Toast.LENGTH_LONG).show();
    }

    private String limits() { return setting("min_refresh_rate") + " to " + setting("peak_refresh_rate"); }

    /** The system's highest rate; 0: not known. */
    private float highest() {
        try {
            return Float.parseFloat(String.valueOf(setting("peak_refresh_rate")));
        } catch (NumberFormatException e) {
            return 0;
        }
    }

    private String setting(String name) {
        try {
            return Settings.System.getString(game.getContentResolver(), name);
        } catch (RuntimeException e) {  // not for apps
            return "not told";
        }
    }
}
