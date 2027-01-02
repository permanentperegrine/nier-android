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
    static final String KEY = "PERFORMANCE_MODE", OWN = "own", STANDARD = "standard", BATTERY = "battery", BATTERY_FRAMES = "battery_frames", BALANCED = "balanced",
            SMOOTH = "smooth", FULL = "full", LIGHT = "light";

    /** What they all set; the frame rate and the frame generation are choices of their own, which only BATTERY_FRAMES sets. The first four differ between them; the others are how the port gets its work done faster, on in all but STANDARD. */
    static final List<String> KEYS = Arrays.asList("RESOLUTION", "NX_NIER_MIN_SCALE", "NX_HOLD_FPS", "NX_SHOW_LESS",
            "NX_REPLAY_THREAD", "NX_EARLY_SUBMIT", "NX_LATE_RESULTS", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN", "NX_EVEN_PACING");

    private static final String RATE = "NX_FPS_CAP", GENERATION = "NX_FRAME_GEN";
    // What BATTERY_FRAMES sets beside KEYS, the line with the player's own meanwhile, and its normal value.
    private static final String[][] SAVED = {{RATE, "FPS_CAP_BEFORE_SAVER", "30"}, {GENERATION, "FRAME_GEN_BEFORE_SAVER", "0"}};

    private static final Map<String, Map<String, String>> ALL = new LinkedHashMap<>();

    static {
        // Every setting's normal value (Launcher.allOptions).
        ALL.put(STANDARD, mode("720p", "0.6", "0", "0", "0", "0", "0", "0", "0", "0"));
        // What a Thor was measured with (ThorSettings): docs/nvn/android-perf/THOR-2612.md. The others go from there.
        // Always at 70%: what a cheaper frame saves is not spent on more pixels.
        final Map<String, String> battery = mode("1080p", "0.7", "2", "1", "2", "1", "1", "2", "1", "1"), frames = new LinkedHashMap<>(battery);
        // The same at 40 fps with made-up pictures between: 6.6 W on a Thor, 6.3 without them and 8.7 at 60 fps. On a screen that stays at 60 Hz
        // it is 40 fps alone (nvn_vk.cpp, screen_twice). Before BATTERY, which it is too (of).
        frames.put(RATE, "40");
        frames.put(GENERATION, "1");
        ALL.put(BATTERY_FRAMES, frames);
        ALL.put(BATTERY, battery);
        // NX_SHOW_LESS: late frames while running went from 8% to 2%.
        // The 3D goes up from 70% where the GPU has the time.
        ALL.put(BALANCED, mode("1080p", "0.7", "1", "1", "2", "1", "1", "2", "1", "1"));
        // Half the pixels: 1.7 ms of the GPU's time at the same clock.
        ALL.put(SMOOTH, mode("1080p", "0.5", "2", "1", "2", "1", "1", "2", "1", "1"));
        // As BALANCED, with every pixel: a minimum of 100% is the full resolution all the time (nvn_gpu_busy.cpp), so nothing is left to hold.
        ALL.put(FULL, mode("1080p", "1", "0", "1", "2", "1", "1", "2", "1", "1"));
        // BALANCED at 720p, for a phone that is too slow for 1080p. On an Adreno 710 (issue 1) at 30 fps 720p with the 3D at 83% ran better
        // than 1080p at 50%. NX_REPLAY_THREAD is 1 as there: its four fast cores are alike, and 2 was not tried on it.
        ALL.put(LIGHT, mode("720p", "0.6", "1", "1", "1", "1", "1", "2", "1", "1"));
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

    /** Chooses a mode. The player's own of what only BATTERY_FRAMES sets wait in two lines of config.txt until another one is chosen. */
    static void set(Map<String, String> now, String mode) {
        if (!ALL.containsKey(mode)) return;
        for (String[] s : SAVED) {
            if (!mode.equals(BATTERY_FRAMES)) {
                String own = now.remove(s[1]);
                if (own != null) now.put(s[0], own);
            } else if (!now.containsKey(s[1])) now.put(s[1], now.containsKey(s[0]) ? now.get(s[0]) : s[2]);
        }
        now.putAll(ALL.get(mode));
        // With the player's own 40 fps and frame generation this would still be the other one.
        if (mode.equals(BATTERY) && of(now).equals(BATTERY_FRAMES)) now.put(GENERATION, "0");
        now.put(KEY, mode);
    }

    /** The player changed this one: if it is one of the two, it is what comes back. */
    static void chosen(Map<String, String> now, String key) {
        for (String[] s : SAVED) if (s[0].equals(key) && now.containsKey(s[1])) now.put(s[1], now.get(key));
    }

    /** The two lines, as they are in one map, in another. */
    static void copySaved(Map<String, String> from, Map<String, String> to) {
        for (String[] s : SAVED)
            if (from.containsKey(s[1])) to.put(s[1], from.get(s[1]));
            else to.remove(s[1]);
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
