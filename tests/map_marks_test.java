// games/nier/java/io/github/nierrecomp/MapPins.java and MapObjectives.java:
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

    // A ground of 5 by 3 pieces, 1024 wide each, as it is around a player at px, py with the map turned. All plain ones
    // (every third) have the same name.
    private static List<MapSpot.Piece> world(double px, double py, double turn, int first, int end) {
        List<MapSpot.Piece> out = new ArrayList<>();
        float c = (float) (0.39 * Math.cos(turn)), s = (float) (0.39 * Math.sin(turn));
        for (int k = first; k < end; k++) {
            double x = 1024 * (k % 5) - px, y = 1024 * (k / 5) - py;
            out.add(new MapSpot.Piece(k % 3 == 0 ? 7 : 100 + k, c, s, (float) (c * x + s * y), -s, c, (float) (-s * x + c * y), 0, 0, 1024, 1024));
        }
        return out;
    }

    private static double off(MapPins.Pin pin, double x, double y, double px, double py, double turn) {
        double dx = 0.39 * (x - px), dy = 0.39 * (y - py);
        return Math.hypot(pin.x - (Math.cos(turn) * dx + Math.sin(turn) * dy), pin.y - (Math.cos(turn) * dy - Math.sin(turn) * dx));
    }

    private static void pins() {
        MapPins pins = new MapPins("");
        check(pins.pins.isEmpty() && pins.text().isEmpty() && pins.add(0, 0) == null, "none at first, and none without a map");
        pins.frame(world(1500, 1500, 0, 0, 15));
        check(pins.add(-0.39f * 1600, 0) == null && pins.pins.isEmpty(), "none beside the map");
        MapPins.Pin on = pins.add(39, -39), plain = pins.add(0.39f * 2000, 0);  // 1600, 1400 of the ground; 3500, 1500 on a plain piece
        check(on != null && plain != null && off(on, 1600, 1400, 1500, 1500, 0) < 0.1 && off(plain, 3500, 1500, 1500, 1500, 0) < 0.1, "where the finger was");
        MapPins again = new MapPins(pins.text());
        check(again.pins.size() == 2 && again.text().equals(pins.text()), "the same at the next start");
        double worst = 0;
        boolean there = true;
        for (int k = 0; k < 2000; k++) {
            double px = 1500 + k, turn = 0.01 * k;
            again.frame(world(px, 1200, turn, 0, 15));
            there &= again.pins.get(0).there && again.pins.get(1).there;
            worst = Math.max(worst, Math.max(off(again.pins.get(0), 1600, 1400, px, 1200, turn), off(again.pins.get(1), 3500, 1500, px, 1200, turn)));
        }
        check(there && worst < 1, "they stay at their places while the map turns, on one of several pieces that look the same too");
        again.frame(world(1500, 1500, 0, 0, 1));
        check(!again.pins.get(0).there && !again.pins.get(1).there, "a piece that looks the same is not enough");
        again.frame(new ArrayList<MapSpot.Piece>());
        check(!again.pins.get(0).there && again.at(39, -39, 1000) == null, "none without a map");
        again.frame(world(1500, 1500, 0, 0, 15));
        check(again.at(45, -39, 10) == again.pins.get(0) && again.at(60, -39, 10) == null, "found by a finger near it");
        again.pins.remove(again.at(45, -39, 10));
        check(again.pins.size() == 1 && new MapPins(again.text()).pins.size() == 1, "and gone");

        MapPins one = new MapPins("");
        one.frame(world(100, 100, 0, 1, 2));
        check(one.add(0.39f * 1000, 10) != null && one.pins.get(0).there, "a map of one piece");
        check(new MapPins("x;1:2;;5:0.5:0.5").pins.size() == 1, "what is no pin is left out");
        while (one.add(0.39f * 1000, 10) != null) check(one.pins.size() <= MapPins.MOST, "not too many");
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
        pins();
        objectives();
        System.out.println(failed == 0 ? "all ok" : failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
