// games/nier/java/.../MapSpot.java, the middle of the second screen's map:
//   javac -d /tmp/map_spot games/nier/java/io/github/nierrecomp/MapSpot.java tests/map_spot_test.java && java -cp /tmp/map_spot io.github.nierrecomp.MapSpotTest
package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.List;

final class MapSpotTest {
    private static int failed;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    // Pieces 1024 wide around their own middles, 4 in a row, as own_map.h gives them: the player at px, py of the ground, the map turned.
    private static List<MapSpot.Piece> world(double px, double py, double turn, int first, int last, long names) {
        List<MapSpot.Piece> out = new ArrayList<>();
        float c = (float) (0.39 * Math.cos(turn)), s = (float) (0.39 * Math.sin(turn));
        for (int k = first; k <= last; k++) {
            double x = 1024 * (k % 4) - px, y = 1024 * (k / 4) - py;
            out.add(new MapSpot.Piece(names + k, c, s, (float) (c * x + s * y), -s, c, (float) (c * y - s * x), -512, -512, 1024, 1024));
        }
        return out;
    }

    // How far the spot is from gx, gy of the ground.
    private static double off(MapSpot spot, double gx, double gy, double px, double py, double turn) {
        double c = 0.39 * Math.cos(turn), s = 0.39 * Math.sin(turn), x = gx - px, y = gy - py;
        return Math.hypot(c * x + s * y - spot.x(), c * y - s * x - spot.y());
    }

    public static void main(String[] args) {
        MapSpot spot = new MapSpot();
        spot.move(10, 10);
        check(!spot.moved(), "nothing to move before there is a map");
        spot.frame(world(100, 100, 0, 0, 15, 1));
        spot.frame(world(200, 100, 0.5, 0, 15, 1));
        check(!spot.moved() && spot.x() == 0 && spot.y() == 0, "with the player until it is moved");

        spot.frame(world(100, 100, 0, 0, 15, 1));
        spot.move(39, 78);  // 100 and 200 of the ground
        check(spot.moved() && off(spot, 200, 300, 100, 100, 0) < 0.01, "moved by as much");
        double worst = 0;
        for (int k = 0; k < 100000; k++) {  // the player walks and turns; pieces come and go, also the one the spot is on
            double px = 100 + 1500 * Math.abs(Math.sin(0.001 * k)), turn = 0.01 * k;
            int first = k / 50 % 3 == 0 ? 1 : 0;
            spot.frame(world(px, 100, turn, first, first + 6, 1));
            worst = Math.max(worst, off(spot, 200, 300, px, 100, turn));
        }
        System.out.printf("off by %.3f at most%n", worst);
        check(spot.moved() && worst < 1, "stays at its place on the ground");
        spot.frame(new ArrayList<>());
        check(spot.moved(), "a frame without pieces says nothing");

        spot.frame(world(100, 100, 0, 0, 15, 1));
        spot.move(1e6f, 0);
        check(Math.abs(spot.x() - 0.39 * (3 * 1024 + 512 - 100)) < 0.1, "not off the map");
        spot.move(-39, 5);
        check(Math.abs(spot.x() - 0.39 * (3 * 1024 + 512 - 200)) < 0.1, "and back from its edge at once");

        spot.frame(world(100, 100, 0, 0, 3, 500));
        check(!spot.moved() && spot.x() == 0, "another map: with the player");
        spot.move(20, 20);
        spot.reset();
        check(!spot.moved() && spot.x() == 0 && spot.y() == 0, "put back");
        System.out.println(failed == 0 ? "all ok" : failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
