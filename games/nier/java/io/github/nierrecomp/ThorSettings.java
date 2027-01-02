package io.github.nierrecomp;

import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The speed settings of an AYN Thor, turned on by themselves there, once (Launcher.thorSettings). No Android in it, for
 * tests/thor_settings_test.java.
 */
final class ThorSettings {
    /** The line in config.txt that says it was decided: after it only the player changes them. */
    static final String DECIDED = "THOR_DECIDED";

    /** Came to them in 1.1: who had them on already gets it once (addition), and this line in config.txt says that it was decided. */
    static final String EVEN_PACING = "NX_EVEN_PACING", ADDITION_DECIDED = "EVEN_PACING_DECIDED";

    // What an AYN Thor was played and measured with (docs/nvn/android-perf/THOR-2612.md): 60 fps, the interface at 1080p and
    // the 3D at 70% of it or more, as the GPU has time (up to 1.1 always at 70%), enlarged by NX_UPSCALE. Off, each goes back to its normal value.
    static final String[][] ALL = {{"RESOLUTION", "1080p"}, {"NX_FPS_CAP", "60"}, {"NX_NIER_MIN_SCALE", "0.7"}, {"NX_HOLD_FPS", "1"},
            {"NX_REPLAY_THREAD", "2"}, {"NX_EARLY_SUBMIT", "1"}, {"NX_LATE_RESULTS", "1"}, {"NX_KEEP_UPLOADS", "2"},
            {"NX_SKIP_HIDDEN", "1"}, {EVEN_PACING, "1"}, {"NX_SHOW_LESS", "1"}};

    // The experimental ones. Whoever changed one of these has been choosing among them, so what is off may be off on purpose.
    private static final java.util.List<String> EXPERIMENTAL = java.util.Arrays.asList("NX_HOLD_FPS", "NX_REPLAY_THREAD",
            "NX_EARLY_SUBMIT", "NX_LATE_RESULTS", "NX_KEEP_UPLOADS", "NX_SKIP_HIDDEN");

    private ThorSettings() {}

    /**
     * An AYN Thor with the chip that they were measured on, the Snapdragon 8 Gen 2 (QCS8550, "kalama"). The Thor Lite has a
     * Snapdragon 865, which is too slow for them.
     */
    static boolean fits(String maker, String model, String board, String soc) {
        return thor(maker, model) && adreno740(board, soc);
    }

    /** An AYN Thor with any chip: all have the same buttons, A on the right and B at the bottom. */
    static boolean thor(String maker, String model) {
        String name = lower(maker) + " " + lower(model);
        return name.contains("ayn") && name.contains("thor");
    }

    /** AYN's system setting (Settings.System) for the controller style: 1 Xbox, 0 its own. Of a game with a style of its own, that one. */
    static final String STYLE = "flip_button_layout";

    /**
     * Whether the buttons of the device itself are to be taken by their letters (NX_GAMEPAD_LAYOUT=1) when the player has not chosen. In
     * AYN's own style the right button reports A, as it says; any other controller, and a Thor in the Xbox style, reports B there.
     * @param style STYLE's value, null: there is none, or it cannot be read
     */
    static boolean byLetter(String maker, String model, String style) { return thor(maker, model) && !"1".equals(style); }

    /** The Snapdragon 8 Gen 2, and so an Adreno 740: the GPU that this was played with, on the driver PurpleVK. */
    static boolean adreno740(String board, String soc) { return lower(board).contains("kalama") || lower(soc).contains("8550"); }

    // The Snapdragon 8 Gen 2, and those whose GPU is as fast by the published figures or faster: 8s Gen 4, 8 Gen 3, 8 Gen 5, 8 Elite, 8 Elite Gen 5.
    // Not the 8s Gen 3 (SM8635). With a suffix, as SM8550-AC.
    private static final java.util.regex.Pattern STRONG = java.util.regex.Pattern.compile("(sm8550|qcs8550|sm8735|sm8650|sm8845|sm8750|sm8850)([^0-9].*)?");

    /** A chip that starts with medium graphics; any other, or one that does not say what it is, with low. */
    static boolean strong(String board, String soc) { return adreno740(board, soc) || STRONG.matcher(lower(soc).trim()).matches(); }

    /** Whether the player has the experimental ones of ALL on, as they were before EVEN_PACING. Frame rate and resolution are a taste. */
    static boolean addition(Map<String, String> now) {
        for (String[] s : ALL)
            if (EXPERIMENTAL.contains(s[0]) && !s[1].equals(now.get(s[0])) && !(s[0].equals("NX_HOLD_FPS") && "2".equals(now.get(s[0])))) return false;  // 2: up to 1.1
        return true;
    }

    private static String lower(String s) { return s == null ? "" : s.toLowerCase(Locale.ROOT); }

    /**
     * What to change, from the values as they are and the normal ones. config.txt holds the normal value of what nobody touched
     * too, so only another value counts as the player's choice, and is kept.
     */
    static Map<String, String> changes(Map<String, String> now, Map<String, String> normal) {
        Map<String, String> out = new LinkedHashMap<>();
        for (String key : EXPERIMENTAL)
            if (!normal.get(key).equals(now.get(key))) return out;
        for (String[] s : ALL)
            if (normal.get(s[0]).equals(now.get(s[0])) && !s[1].equals(now.get(s[0]))) out.put(s[0], s[1]);
        return out;
    }
}
