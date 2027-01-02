package io.github.nierrecomp;

import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * The performance modes: settings that only make sense together, set by one choice. Not a setting of their own: which one is on
 * follows from the settings, and OWN is when they are none of them. Each mode gives every one of KEYS a value, so nothing stays
 * behind from the one before. No Android in it, for tests/performance_modes_test.java.
 */
final class PerformanceModes {
    static final String KEY = "PERFORMANCE_MODE", OWN = "own", STANDARD = "standard", BATTERY = "battery", BALANCED = "balanced",
            SMOOTH = "smooth", FULL = "full", PICTURE = "picture";

    /** What they set. The first four differ between them; the others are how the port gets its work done faster, on in all but STANDARD. */
    static final List<String> KEYS = Arrays.asList("RESOLUTION", "NX_FPS_CAP", "NX_NIER_MIN_SCALE", "NX_HOLD_FPS", "NX_SHOW_LESS",
            "NX_REPLAY_THREAD", "NX_EARLY_SUBMIT", "NX_LATE_RESULTS", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN", "NX_EVEN_PACING");

    private static final Map<String, Map<String, String>> ALL = new LinkedHashMap<>();

    static {
        // Every setting's normal value (Launcher.allOptions).
        ALL.put(STANDARD, mode("720p", "30", "0.6", "0", "0", "0", "0", "0", "0", "0", "0"));
        // What a Thor was measured with (ThorSettings): docs/nvn/android-perf/THOR-2612.md. The others go from there.
        // 40 fps took 3.5 W of 11.6 less, and 60% instead of 70% another 0.5.
        ALL.put(BATTERY, mode("1080p", "40", "0.6", "2", "0", "2", "1", "1", "2", "1", "1"));
        // NX_SHOW_LESS: late frames while running went from 8% to 2%.
        ALL.put(BALANCED, mode("1080p", "60", "0.7", "2", "1", "2", "1", "1", "2", "1", "1"));
        // Half the pixels: 1.7 ms of the GPU's time at the same clock.
        ALL.put(SMOOTH, mode("1080p", "60", "0.5", "2", "1", "2", "1", "1", "2", "1", "1"));
        // As BALANCED, with every pixel: a minimum of 100% is the full resolution all the time (nvn_gpu_busy.cpp), so nothing is left to hold.
        ALL.put(FULL, mode("1080p", "60", "1", "0", "1", "2", "1", "1", "2", "1", "1"));
        // The time of 30 fps, for the game's own resolution.
        ALL.put(PICTURE, mode("1080p", "30", "0.8333", "0", "0", "2", "1", "1", "2", "1", "1"));
    }

    private PerformanceModes() {}

    private static Map<String, String> mode(String... values) {
        if (values.length != KEYS.size()) throw new IllegalArgumentException();
        Map<String, String> m = new LinkedHashMap<>();
        for (int k = 0; k < values.length; k++) m.put(KEYS.get(k), values[k]);
        return m;
    }

    /** What this one sets; empty for OWN. */
    static Map<String, String> settings(String mode) {
        Map<String, String> m = ALL.get(mode);
        return m == null ? new LinkedHashMap<String, String>() : m;
    }

    /** NX_SHOW_LESS came to BALANCED and FULL in 1.2. This line in config.txt says that it was decided for who had one of them on before. */
    static final String SHOW_LESS = "NX_SHOW_LESS", SHOW_LESS_DECIDED = "SHOW_LESS_DECIDED";

    /** Whether these are BALANCED or FULL as they were without it. */
    static boolean addition(Map<String, String> now) {
        if ("1".equals(now.get(SHOW_LESS))) return false;
        Map<String, String> with = new LinkedHashMap<>(now);
        with.put(SHOW_LESS, "1");
        String mode = of(with);
        return mode.equals(BALANCED) || mode.equals(FULL);
    }

    /** The one that these settings are. */
    static String of(Map<String, String> now) {
        for (Map.Entry<String, Map<String, String>> m : ALL.entrySet()) {
            boolean all = true;
            for (Map.Entry<String, String> s : m.getValue().entrySet()) all &= s.getValue().equals(now.get(s.getKey()));
            if (all) return m.getKey();
        }
        return OWN;
    }
}
