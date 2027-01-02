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
        System.exit(failed == 0 ? 0 : 1);
    }
}
