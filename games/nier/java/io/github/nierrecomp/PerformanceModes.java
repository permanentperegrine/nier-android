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
            SMOOTH = "smooth", FULL = "full";

    /** What they set; not the frame rate (NX_FPS_CAP), which is a choice of its own. The first four differ between them; the others are how the port gets its work done faster, on in all but STANDARD. */
    static final List<String> KEYS = Arrays.asList("RESOLUTION", "NX_NIER_MIN_SCALE", "NX_HOLD_FPS", "NX_SHOW_LESS",
            "NX_REPLAY_THREAD", "NX_EARLY_SUBMIT", "NX_LATE_RESULTS", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN", "NX_EVEN_PACING");

    private static final Map<String, Map<String, String>> ALL = new LinkedHashMap<>();

    static {
        // Every setting's normal value (Launcher.allOptions).
        ALL.put(STANDARD, mode("720p", "0.6", "0", "0", "0", "0", "0", "0", "0", "0"));
        // What a Thor was measured with (ThorSettings): docs/nvn/android-perf/THOR-2612.md. The others go from there.
        // Always at 70%: what a cheaper frame saves is not spent on more pixels.
        ALL.put(BATTERY, mode("1080p", "0.7", "2", "1", "2", "1", "1", "2", "1", "1"));
        // NX_SHOW_LESS: late frames while running went from 8% to 2%.
        // The 3D goes up from 70% where the GPU has the time.
        ALL.put(BALANCED, mode("1080p", "0.7", "1", "1", "2", "1", "1", "2", "1", "1"));
        // Half the pixels: 1.7 ms of the GPU's time at the same clock.
        ALL.put(SMOOTH, mode("1080p", "0.5", "2", "1", "2", "1", "1", "2", "1", "1"));
        // As BALANCED, with every pixel: a minimum of 100% is the full resolution all the time (nvn_gpu_busy.cpp), so nothing is left to hold.
        ALL.put(FULL, mode("1080p", "1", "0", "1", "2", "1", "1", "2", "1", "1"));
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

    /**
     * What changed in BALANCED and FULL with 1.2: NX_SHOW_LESS came to both, and NX_HOLD_FPS went from 2, always at the minimum, to 1 in
     * BALANCED. These lines in config.txt say that it was decided for who had one of them on before.
     */
    static final String SHOW_LESS = "NX_SHOW_LESS", SHOW_LESS_DECIDED = "SHOW_LESS_DECIDED", HOLD = "NX_HOLD_FPS", HOLD_DECIDED = "HOLD_FPS_DECIDED";

    /** What is to change in settings that are BALANCED or FULL as they were before; empty for any others. Only what was not decided yet counts. */
    static Map<String, String> additions(Map<String, String> now) {
        Map<String, String> with = new LinkedHashMap<>(now), out = new LinkedHashMap<>();
        final boolean less = "1".equals(now.get(SHOW_LESS)), decided = now.containsKey(SHOW_LESS_DECIDED);
        if (!decided && !less) out.put(SHOW_LESS, "1");
        // With NX_SHOW_LESS on and never decided these are BATTERY as it is now, and not what BALANCED was.
        if (!now.containsKey(HOLD_DECIDED) && (decided || !less) && "2".equals(now.get(HOLD))) out.put(HOLD, "1");
        with.putAll(out);
        String mode = of(with);
        return mode.equals(BALANCED) || mode.equals(FULL) ? out : new LinkedHashMap<String, String>();
    }

    /**
     * The modes as the test builds of 1.2 had them, when they set the frame rate too. "battery", 40 fps and 60%, goes to what BATTERY is now, at 60 fps;
     * "picture", 30 fps and up to 1080p, is gone: FULL is nearest, and the frame rate stays. Only for who had one on, and changed nothing in it.
     */
    static Map<String, String> moved(Map<String, String> now) {
        Map<String, String> out = new LinkedHashMap<>(), old = new LinkedHashMap<>(ALL.get(BATTERY));
        boolean battery = BATTERY.equals(now.get(KEY));
        if (!battery && !"picture".equals(now.get(KEY))) return out;
        old.put("NX_FPS_CAP", battery ? "40" : "30");
        old.put("NX_NIER_MIN_SCALE", battery ? "0.6" : "0.8333");
        old.put(HOLD, battery ? "2" : "0");
        old.put(SHOW_LESS, "0");
        for (Map.Entry<String, String> s : old.entrySet()) if (!s.getValue().equals(now.get(s.getKey()))) return out;
        out.put(KEY, battery ? BATTERY : FULL);
        out.putAll(ALL.get(battery ? BATTERY : FULL));
        if (battery) out.put("NX_FPS_CAP", "60");
        return out;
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
