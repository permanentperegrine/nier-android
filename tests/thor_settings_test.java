// games/nier/java/.../ThorSettings.java, the speed settings that an AYN Thor gets by itself:
//   javac -d /tmp/thor games/nier/java/io/github/nierrecomp/ThorSettings.java tests/thor_settings_test.java && java -cp /tmp/thor io.github.nierrecomp.ThorSettingsTest
package io.github.nierrecomp;

import java.util.HashMap;
import java.util.Map;

final class ThorSettingsTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static Map<String, String> normal() {
        Map<String, String> m = new HashMap<>();
        for (String[] s : ThorSettings.ALL) m.put(s[0], "0");
        m.put("RESOLUTION", "720p");
        m.put("NX_FPS_CAP", "30");
        m.put("NX_NIER_MIN_SCALE", "0.6");
        m.put("NX_HANG_DIAGNOSIS", "0");
        return m;
    }

    private static Map<String, String> after(String... changed) {
        Map<String, String> now = normal();
        for (int k = 0; k < changed.length; k += 2) now.put(changed[k], changed[k + 1]);
        now.putAll(ThorSettings.changes(now, normal()));
        return now;
    }

    public static void main(String[] args) {
        check(ThorSettings.fits("AYN", "AYN Thor", "kalama", "QCS8550"), "a Thor");
        check(ThorSettings.fits("AYN", "AYN Thor", "kalama", ""), "a Thor, by its board");
        check(ThorSettings.fits("AYN", "AYN Thor", "", "SM8550"), "a Thor, by its chip");
        check(!ThorSettings.fits("AYN", "AYN Thor", "kona", "SM8250"), "not a Thor Lite");
        check(!ThorSettings.fits("AYN", "AYN Thor", null, null), "not a Thor with an unknown chip");
        check(!ThorSettings.fits("AYN", "Odin2", "kalama", "QCS8550"), "not another device of the same maker");
        check(!ThorSettings.fits("samsung", "SM-S911B", "kalama", "SM8550"), "not another device with the same chip");
        check(ThorSettings.adreno740("kalama", "") && ThorSettings.adreno740("", "SM8550"), "its GPU, in any device");
        check(!ThorSettings.adreno740("parrot", "SM7435") && !ThorSettings.adreno740(null, null), "not another GPU");

        check(ThorSettings.byLetter("AYN", "AYN Thor", "0") && ThorSettings.byLetter("AYN", "AYN Thor", null), "a Thor's buttons by their letters");
        check(!ThorSettings.byLetter("AYN", "AYN Thor", "1"), "by position with the system's Xbox style");
        check(!ThorSettings.byLetter("AYN", "Odin2", "0") && !ThorSettings.byLetter("samsung", "SM-S911B", null) && !ThorSettings.byLetter(null, null, null), "by position on any other device");

        boolean strong = true;
        for (String soc : new String[] {"SM8550", "QCS8550", "SM8550-AC", "SM8735", "SM8650", "SM8650-AC", "SM8845", "SM8750", "SM8750-AB", "SM8850"}) strong &= ThorSettings.strong("", soc);
        check(strong && ThorSettings.strong("kalama", null), "medium graphics from a Snapdragon 8 Gen 2 on");
        for (String soc : new String[] {"SM8635", "SM8475", "SM8250", "SM7675", "SM87501", "Tensor G4", "MT6989", "", null}) strong &= !ThorSettings.strong("pineapple", soc);
        check(strong && !ThorSettings.strong(null, null), "low on slower and unknown ones");

        Map<String, String> all = after();
        boolean set = true;
        for (String[] s : ThorSettings.ALL) set &= s[1].equals(all.get(s[0]));
        check(set, "untouched: all of them");
        check(ThorSettings.changes(all, normal()).isEmpty(), "already on: nothing to change");

        Map<String, String> sixty = after("NX_FPS_CAP", "40", "RESOLUTION", "480p");
        check(sixty.get("NX_FPS_CAP").equals("40") && sixty.get("RESOLUTION").equals("480p"), "the player's frame rate and resolution are kept");
        check(sixty.get("NX_REPLAY_THREAD").equals("2") && sixty.get("NX_NIER_MIN_SCALE").equals("0.7"), "the others are set beside them");

        Map<String, String> own = after("NX_FPS_CAP", "60", "NX_REPLAY_THREAD", "1");
        check(own.get("NX_EARLY_SUBMIT").equals("0") && own.get("RESOLUTION").equals("720p"), "with an experimental one changed, nothing is");
        Map<String, String> before = new HashMap<>(all);
        before.put(ThorSettings.EVEN_PACING, "0");
        before.put("RESOLUTION", "720p");
        check(ThorSettings.addition(before), "who had them on gets what came later, whatever the resolution");
        before.put("NX_HOLD_FPS", "2");
        check(ThorSettings.addition(before), "also with the 3D always at its minimum, as up to 1.1");
        check(!ThorSettings.addition(normal()) && !ThorSettings.addition(own), "nobody else does");
        boolean touched = false;
        for (String[] s : ThorSettings.ALL) touched |= s[0].equals("NX_HANG_DIAGNOSIS");
        check(!touched, "the hang diagnosis is not one of them: \"Speed settings\" leaves it alone");
        System.exit(failed == 0 ? 0 : 1);
    }
}
