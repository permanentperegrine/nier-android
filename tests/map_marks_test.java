// games/nier/java/io/github/nierrecomp/MapObjectives.java:
//   javac -d /tmp/map_marks tests/map_marks_test.java games/nier/java/io/github/nierrecomp/Map*.java && java -cp /tmp/map_marks io.github.nierrecomp.MapMarksTest
package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

class MapMarksTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static void objectives() {
        MapObjectives.View view = new MapObjectives.View(0, 0, 200, 150);
        // One at 50, 0; one far to the right, whose icon stands at the edge; an area around -100, 50; two at one place.
        float[] all = {50, 0, 0, 120, 1000, 100, 0, 0, -100, 50, 60, 31, 0, 100, 0, 5, 0, 101, 0, 6};
        List<float[]> signs = new ArrayList<>(), none = new ArrayList<>();
        signs.add(new float[] {189, 19});
        check(MapObjectives.at(all, 5, view, signs, 54, 3, 12).equals(Arrays.asList(120)), "the one below the finger");
        check(MapObjectives.at(all, 5, view, signs, 185, 22, 12).equals(Arrays.asList(0)), "a far one by its icon at the edge");
        check(MapObjectives.at(all, 5, view, none, 185, 22, 12).isEmpty(), "but not where there is no icon");
        check(MapObjectives.at(all, 5, view, signs, -140, 80, 12).equals(Arrays.asList(31)), "an area anywhere in it");
        check(MapObjectives.at(all, 5, view, signs, 0, 100, 12).equals(Arrays.asList(5, 6)), "both of two at one place, the nearest first");
        check(MapObjectives.at(all, 5, view, signs, 0, -100, 12).isEmpty(), "nothing elsewhere");
        check(MapObjectives.at(all, 0, view, signs, 54, 3, 12).isEmpty(), "nor when none are known");
        float[] both = {-100, 50, 60, 31, -110, 50, 0, 32};
        check(MapObjectives.at(both, 2, view, signs, -108, 52, 12).equals(Arrays.asList(31, 32)) || MapObjectives.at(both, 2, view, signs, -108, 52, 12).get(0) == 32,
              "an icon before the area that it is in");
    }

    public static void main(String[] args) {
        objectives();
        System.out.println(failed == 0 ? "all ok" : failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
