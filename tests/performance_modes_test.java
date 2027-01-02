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
        // Who was on one of the two before they changed in 1.2.
        for (String m : modes) {
            boolean both = m.equals(PerformanceModes.BALANCED), less = both || m.equals(PerformanceModes.FULL);
            now.clear();
            now.putAll(PerformanceModes.settings(m));
            check(PerformanceModes.additions(now).isEmpty(), m + " as it is: nothing to add");
            now.put(PerformanceModes.SHOW_LESS, "0");
            if (both) now.put(PerformanceModes.HOLD, "2");
            check(PerformanceModes.additions(now).size() == (both ? 2 : less ? 1 : 0), m + " as it was");
            now.put("NX_FPS_CAP", "50");
            check(PerformanceModes.additions(now).isEmpty(), m + ", changed: left alone");
        }
        now.clear();
        now.putAll(PerformanceModes.settings(PerformanceModes.BALANCED));
        now.put(PerformanceModes.HOLD, "2");
        now.put(PerformanceModes.SHOW_LESS_DECIDED, "1");
        check("{NX_HOLD_FPS=1}".equals(PerformanceModes.additions(now).toString()), "balanced of test build 4: the resolution's");
        now.put(PerformanceModes.SHOW_LESS, "0");
        check(PerformanceModes.additions(now).isEmpty(), "one turned off since: the player's own, left alone");
        now.put(PerformanceModes.SHOW_LESS, "1");
        now.put(PerformanceModes.HOLD_DECIDED, "1");
        check(PerformanceModes.additions(now).isEmpty(), "decided: always at the minimum stays");
        System.exit(failed == 0 ? 0 : 1);
    }
}
