package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.List;

/**
 * The player's own pins on the second screen's map. Each keeps where it is on up to three of the map's pictures, whose names
 * are the same at every start of the game: the one it is on and its neighbours. Some pictures look the same as others, plain
 * ground mostly, so one alone does not say where it is when there are more. Places as in MapSpot, whose thread this is
 * for too; nothing of Android's in it (tests/map_marks_test.java).
 */
final class MapPins {
    static final int MOST = 200;
    private static final int PIECES = 3;
    private static final float SAME = 6;  // how far apart the pictures may put a pin, in the map's units

    static final class Pin {
        private final ArrayList<long[]> on = new ArrayList<>();  // {the piece's name, u, v as bits of floats}
        boolean there;  // on the map that is shown, at x, y
        float x, y;

        private static float bits(long f) { return Float.intBitsToFloat((int) f); }

        private void find(List<MapSpot.Piece> pieces) {
            there = false;
            int most = Math.min(2, on.size()) - 1;
            for (long[] a : on)
                for (MapSpot.Piece p : pieces) {
                    if (p.id != a[0] || p.flat()) continue;
                    float px = p.x(bits(a[1]), bits(a[2])), py = p.y(bits(a[1]), bits(a[2]));
                    int agree = 0;
                    for (long[] b : on) if (b == a || near(b, pieces, px, py)) agree++;
                    if (agree <= most) continue;
                    most = agree;
                    there = true;
                    x = px;
                    y = py;
                }
        }

        private static boolean near(long[] at, List<MapSpot.Piece> pieces, float x, float y) {
            for (MapSpot.Piece p : pieces)
                if (p.id == at[0] && !p.flat() && Math.hypot(p.x(bits(at[1]), bits(at[2])) - x, p.y(bits(at[1]), bits(at[2])) - y) < SAME) return true;
            return false;
        }
    }

    final ArrayList<Pin> pins = new ArrayList<>();
    private List<MapSpot.Piece> last = new ArrayList<>();

    /** @param kept what text() was */
    MapPins(String kept) {
        for (String row : kept.split(";")) {
            Pin pin = new Pin();
            try {
                for (String piece : row.split(",")) {
                    String[] f = piece.split(":");
                    float u = Float.parseFloat(f[1]), v = Float.parseFloat(f[2]);
                    pin.on.add(new long[] {Long.parseLong(f[0]), Float.floatToIntBits(u), Float.floatToIntBits(v)});
                }
            } catch (RuntimeException e) {
                continue;  // not a pin
            }
            if (pins.size() < MOST) pins.add(pin);
        }
    }

    String text() {
        StringBuilder s = new StringBuilder();
        for (Pin pin : pins) {
            String between = s.length() == 0 ? "" : ";";
            for (long[] a : pin.on) {
                s.append(between).append(a[0]).append(':').append(Pin.bits(a[1])).append(':').append(Pin.bits(a[2]));
                between = ",";
            }
        }
        return s.toString();
    }

    /** The map's pieces as they are now, none while there is no map. */
    void frame(List<MapSpot.Piece> now) {
        last = now;
        for (Pin pin : pins) pin.find(now);
    }

    /** A new pin there; null when that is not on the map, or there are too many. */
    Pin add(final float x, final float y) {
        ArrayList<MapSpot.Piece> by = new ArrayList<>();
        boolean on = false;
        for (MapSpot.Piece p : last) {
            if (p.flat()) continue;
            by.add(p);
            on |= off(p, x, y) == 0;
        }
        if (!on || pins.size() >= MOST) return null;
        java.util.Collections.sort(by, new java.util.Comparator<MapSpot.Piece>() {
            @Override
            public int compare(MapSpot.Piece a, MapSpot.Piece b) { return Float.compare(off(a, x, y), off(b, x, y)); }
        });
        Pin pin = new Pin();
        for (MapSpot.Piece p : by) {
            boolean twice = false;
            for (long[] a : pin.on) twice |= a[0] == p.id;
            if (!twice && pin.on.size() < PIECES)
                pin.on.add(new long[] {p.id, Float.floatToIntBits(p.u(x, y)), Float.floatToIntBits(p.v(x, y))});
        }
        pin.find(last);
        pins.add(pin);
        return pin;
    }

    /** How far a place is from the nearest one of the piece. */
    private static float off(MapSpot.Piece p, float x, float y) {
        float u = p.u(x, y), v = p.v(x, y), nu = Math.max(0, Math.min(1, u)), nv = Math.max(0, Math.min(1, v));
        return u == nu && v == nv ? 0 : (float) Math.hypot(p.x(nu, nv) - x, p.y(nu, nv) - y);
    }

    /** The pin that is nearest to a place, within reach of it; null: none. */
    Pin at(float x, float y, float reach) {
        Pin nearest = null;
        for (Pin pin : pins) {
            float far = (float) Math.hypot(pin.x - x, pin.y - y);
            if (!pin.there || far > reach) continue;
            nearest = pin;
            reach = far;
        }
        return nearest;
    }
}
