// games/nier/java/.../PerformanceModes.java, the settings that go together:
//   javac -d /tmp/modes games/nier/java/io/github/nierrecomp/{PerformanceModes,ThorSettings}.java tests/performance_modes_test.java && java -cp /tmp/modes io.github.nierrecomp.PerformanceModesTest
package io.github.nierrecomp;

import java.util.HashMap;
import java.util.Map;

final class PerformanceModesTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    public static void main(String[] args) {
        String[] modes = {PerformanceModes.STANDARD, PerformanceModes.BATTERY, PerformanceModes.BALANCED, PerformanceModes.SMOOTH, PerformanceModes.FULL, PerformanceModes.PICTURE};
        Map<String, String> now = new HashMap<>();
        for (String from : modes)
            for (String to : modes) {
                now.putAll(PerformanceModes.settings(from));
                now.putAll(PerformanceModes.settings(to));
                check(PerformanceModes.of(now).equals(to), from + " to " + to + " leaves nothing behind");
            }
        now.put("NX_KEEP_UPLOADS", "0");
        check(PerformanceModes.of(now).equals(PerformanceModes.OWN), "one changed: the player's own");
        check(PerformanceModes.of(new HashMap<String, String>()).equals(PerformanceModes.OWN), "nothing known: none of them");
        check(PerformanceModes.settings(PerformanceModes.OWN).isEmpty(), "the player's own sets nothing");

        // What a Thor gets by itself is the balanced mode.
        now.clear();
        now.putAll(PerformanceModes.settings(PerformanceModes.STANDARD));
        now.putAll(ThorSettings.changes(now, PerformanceModes.settings(PerformanceModes.STANDARD)));
        check(PerformanceModes.of(now).equals(PerformanceModes.BALANCED), "a Thor starts in the balanced mode");
        // Who was on one of the two before NX_SHOW_LESS came to them.
        for (String m : modes) {
            now.clear();
            now.putAll(PerformanceModes.settings(m));
            check(!PerformanceModes.addition(now), m + " as it is: nothing to add");
            now.put(PerformanceModes.SHOW_LESS, "0");
            check(PerformanceModes.addition(now) == (m.equals(PerformanceModes.BALANCED) || m.equals(PerformanceModes.FULL)), m + " without it");
            now.put("NX_FPS_CAP", "50");
            check(!PerformanceModes.addition(now), m + ", changed: left alone");
        }
        System.exit(failed == 0 ? 0 : 1);
    }
}
