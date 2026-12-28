// games/nier/java/.../SkipLauncher.java, when the launcher's skipping turns itself on:
//   javac -d /tmp/skip games/nier/java/io/github/nierrecomp/SkipLauncher.java tests/skip_launcher_test.java && java -cp /tmp/skip io.github.nierrecomp.SkipLauncherTest
package io.github.nierrecomp;

import java.util.HashMap;
import java.util.Map;

final class SkipLauncherTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static Map<String, String> config(String skip) {
        Map<String, String> m = new HashMap<>();
        m.put("RESOLUTION", "720p");
        if (skip != null) m.put(SkipLauncher.KEY, skip);
        return m;
    }

    public static void main(String[] args) {
        Map<String, String> fresh = config("0");
        check(!SkipLauncher.on(fresh), "off before the first good start");
        check(SkipLauncher.afterGoodStart(fresh) && SkipLauncher.on(fresh), "on after it");
        check(fresh.get("RESOLUTION").equals("720p"), "the other lines stay");
        check(!SkipLauncher.afterGoodStart(fresh), "decided only once");

        fresh.put(SkipLauncher.KEY, "0");
        check(!SkipLauncher.afterGoodStart(fresh) && !SkipLauncher.on(fresh), "turned off afterwards: stays off");

        Map<String, String> off = config("0");
        SkipLauncher.chosen(off);
        check(!SkipLauncher.afterGoodStart(off) && !SkipLauncher.on(off), "chosen off before the first start: stays off");

        Map<String, String> old = config("1");
        check(SkipLauncher.afterGoodStart(old) && SkipLauncher.on(old), "on in an older version: stays on");
        Map<String, String> none = config(null);
        check(SkipLauncher.afterGoodStart(none) && SkipLauncher.on(none), "no line yet: on");
        Map<String, String> empty = new HashMap<>();
        check(!SkipLauncher.afterGoodStart(empty) && empty.isEmpty(), "a config that could not be read is left alone");
        System.exit(failed == 0 ? 0 : 1);
    }
}
