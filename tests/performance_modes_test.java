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
        String[] modes = {PerformanceModes.STANDARD, PerformanceModes.BATTERY, PerformanceModes.BATTERY_FRAMES, PerformanceModes.BALANCED, PerformanceModes.SMOOTH, PerformanceModes.FULL, PerformanceModes.LIGHT};
        Map<String, String> now = new HashMap<>();
        for (String from : modes)
            for (String to : modes) {
                now.put("NX_FPS_CAP", "60");
                now.put("NX_FRAME_GEN", "0");
                PerformanceModes.set(now, from);
                PerformanceModes.set(now, to);
                boolean frames = to.equals(PerformanceModes.BATTERY_FRAMES);
                check(PerformanceModes.of(now).equals(to) && now.get("NX_FPS_CAP").equals(frames ? "40" : "60") && now.get("NX_FRAME_GEN").equals(frames ? "1" : "0")
                        && now.containsKey("FPS_CAP_BEFORE_SAVER") == frames, from + " to " + to + " leaves nothing behind");
            }
        // Changed by the player in that mode: the other one comes back, and the changed one stays.
        now.clear();
        now.put("NX_FPS_CAP", "30");
        PerformanceModes.set(now, PerformanceModes.BATTERY_FRAMES);
        check("30".equals(now.get("FPS_CAP_BEFORE_SAVER")) && "0".equals(now.get("FRAME_GEN_BEFORE_SAVER")), "the player's own are kept");
        now.put("NX_FPS_CAP", "60");
        PerformanceModes.chosen(now, "NX_FPS_CAP");
        check(!PerformanceModes.of(now).equals(PerformanceModes.BATTERY_FRAMES), "another frame rate: no longer that mode");
        PerformanceModes.set(now, PerformanceModes.BATTERY_FRAMES);
        PerformanceModes.set(now, PerformanceModes.FULL);
        check("60".equals(now.get("NX_FPS_CAP")) && "0".equals(now.get("NX_FRAME_GEN")), "and it is what comes back");
        now.put("NX_FPS_CAP", "40");
        now.put("NX_FRAME_GEN", "1");
        PerformanceModes.set(now, PerformanceModes.BALANCED);
        check("40".equals(now.get("NX_FPS_CAP")) && "1".equals(now.get("NX_FRAME_GEN")), "the other modes leave both alone");
        PerformanceModes.set(now, PerformanceModes.BATTERY);
        check(PerformanceModes.of(now).equals(PerformanceModes.BATTERY) && "40".equals(now.get("NX_FPS_CAP")), "the plain one is that one");
        now.put("NX_KEEP_UPLOADS", "0");
        check(PerformanceModes.of(now).equals(PerformanceModes.OWN), "one changed: the player's own");
        check(PerformanceModes.of(new HashMap<String, String>()).equals(PerformanceModes.OWN), "nothing known: none of them");
        check(PerformanceModes.settings(PerformanceModes.OWN).isEmpty(), "the player's own sets nothing");

        // What a Thor gets by itself is the balanced mode.
        now.clear();
        Map<String, String> normal = new HashMap<>(PerformanceModes.settings(PerformanceModes.STANDARD));
        normal.put("NX_FPS_CAP", "30");
        now.putAll(normal);
        now.putAll(ThorSettings.changes(now, normal));
        check("60".equals(now.get("NX_FPS_CAP")), "a Thor starts at 60 fps");
        check(PerformanceModes.of(now).equals(PerformanceModes.BALANCED), "a Thor starts in the balanced mode");
        // Who was on one of the two before they changed in 1.2.
        for (String m : modes) {
            boolean both = m.equals(PerformanceModes.BALANCED), less = both || m.equals(PerformanceModes.FULL);
            now.clear();
            now.putAll(PerformanceModes.settings(m));
            check(PerformanceModes.additions(now).isEmpty(), m + " as it is: nothing to add");
            now.put(PerformanceModes.SHOW_LESS, "0");
            if (both) now.put(PerformanceModes.HOLD, "2");
            // BATTERY without NX_SHOW_LESS is what BALANCED was up to 1.1.
            check(PerformanceModes.additions(now).size() == (both || m.startsWith(PerformanceModes.BATTERY) ? 2 : less ? 1 : 0), m + " as it was");
            now.put("NX_KEEP_UPLOADS", "1");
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
        // The modes of the test builds, which set the frame rate.
        for (String old : new String[] {"battery", "picture"}) {
            boolean battery = old.equals("battery");
            now.clear();
            now.putAll(PerformanceModes.settings(PerformanceModes.BALANCED));
            check(PerformanceModes.moved(now).isEmpty(), "balanced: nothing moved");
            now.put(PerformanceModes.KEY, old);
            now.put("NX_FPS_CAP", battery ? "40" : "30");
            now.put("NX_NIER_MIN_SCALE", battery ? "0.6" : "0.8333");
            now.put(PerformanceModes.HOLD, battery ? "2" : "0");
            now.put(PerformanceModes.SHOW_LESS, "0");
            Map<String, String> changed = new HashMap<>(now);
            changed.put("NX_FPS_CAP", "60");
            check(PerformanceModes.moved(changed).isEmpty(), old + ", changed: left alone");
            now.putAll(PerformanceModes.moved(now));
            check(PerformanceModes.of(now).equals(battery ? PerformanceModes.BATTERY : PerformanceModes.FULL), old + " goes on");
            check(now.get("NX_FPS_CAP").equals(battery ? "60" : "30"), old + ": its frame rate");
            check(PerformanceModes.moved(now).isEmpty(), old + ": once");
        }
        now.put("NX_FPS_CAP", "40");
        check(PerformanceModes.of(now).equals(PerformanceModes.FULL), "another frame rate is still the same mode");
        System.exit(failed == 0 ? 0 : 1);
    }
}
