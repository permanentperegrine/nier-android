package io.github.nierrecomp;

import java.util.Map;

/**
 * "Skip this launcher", turned on by itself once the game has run (Launcher.skipFromNowOn). No Android in it, for
 * tests/skip_launcher_test.java.
 */
final class SkipLauncher {
    /** SKIP_LAUNCHER=1 in config.txt: on. SKIP_DECIDED: it was decided, and only the player changes it from then on. */
    static final String KEY = "SKIP_LAUNCHER", DECIDED = "SKIP_DECIDED";

    private SkipLauncher() {}

    static boolean on(Map<String, String> config) { return "1".equals(config.get(KEY)); }

    /** The player picked a value, whichever: it stays. */
    static void chosen(Map<String, String> config) { config.put(DECIDED, "1"); }

    /**
     * The game ran. True when config is to be written. Up to 1.0.1 config.txt has the "off" of everyone, chosen or not, so an
     * "off" without DECIDED counts as nobody's choice.
     */
    static boolean afterGoodStart(Map<String, String> config) {
        if (config.isEmpty() || config.containsKey(DECIDED)) return false;  // empty: not readable, and nothing is to be lost
        config.put(KEY, "1");
        config.put(DECIDED, "1");
        return true;
    }
}
