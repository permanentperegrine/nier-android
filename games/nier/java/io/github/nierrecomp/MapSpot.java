package io.github.nierrecomp;

import java.util.List;

/**
 * The middle of the second screen's map: the player, or once a finger has moved the map a place on the ground, which
 * stays there while the player walks on and the map turns with the camera. All places are in the units of the game's
 * minimap, from the player. Used on the activity's thread only; nothing of Android's in it (tests/map_spot_test.java).
 */
final class MapSpot {
    /** One of the map's pictures: its name, and where the point u, v of it is, both 0 to 1. */
    static final class Piece {
        final long id;
        private final float a, b, x, c, d, y;

        // The matrix of a quad (x = a u + b v + x0, y = c u + d v + y0) with its corners before that.
        Piece(long id, float a, float b, float x0, float c, float d, float y0, float left, float top, float width, float height) {
            this.id = id;
            this.a = a * width;
            this.b = b * height;
            this.c = c * width;
            this.d = d * height;
            x = a * left + b * top + x0;
            y = c * left + d * top + y0;
        }

        private float x(float u, float v) { return a * u + b * v + x; }

        private float y(float u, float v) { return c * u + d * v + y; }

        private boolean flat() { return Math.abs(a * d - b * c) < 1e-3f; }

        private float u(float px, float py) { return (d * (px - x) - b * (py - y)) / (a * d - b * c); }

        private float v(float px, float py) { return (a * (py - y) - c * (px - x)) / (a * d - b * c); }
    }

    private boolean moved;
    private float x, y;
    private Piece on;    // the piece that the place is on, as in `last`, and where on it
    private float u, v;
    private List<Piece> last = new java.util.ArrayList<>();

    /** Whether it is a place of its own, not the player. */
    boolean moved() { return moved; }

    float x() { return x; }

    float y() { return y; }

    /** Back to the player. */
    void reset() {
        moved = false;
        x = y = 0;
        on = null;
    }

    /** The map's pieces as they are now. None says nothing; none of those from before is another map, with the player. */
    void frame(List<Piece> now) {
        if (now.isEmpty()) return;
        List<Piece> before = last;
        last = now;
        if (!moved) return;
        Piece there = find(now, on.id);
        for (int k = 0; there == null && k < before.size(); k++) {
            Piece old = before.get(k);
            there = old.flat() ? null : find(now, old.id);
            if (there == null) continue;
            u = old.u(x, y);
            v = old.v(x, y);
        }
        if (there == null) {
            reset();
            return;
        }
        on = there;
        x = on.x(u, v);
        y = on.y(u, v);
    }

    /** Moves the middle, but not off the map: to the nearest place on it. */
    void move(float dx, float dy) {
        float toX = x + dx, toY = y + dy, nearest = Float.MAX_VALUE;
        for (Piece p : last) {
            if (p.flat()) continue;
            float pu = Math.max(0, Math.min(1, p.u(toX, toY))), pv = Math.max(0, Math.min(1, p.v(toX, toY)));
            float far = (float) Math.hypot(p.x(pu, pv) - toX, p.y(pu, pv) - toY);
            if (far >= nearest) continue;
            nearest = far;
            on = p;
            u = pu;
            v = pv;
        }
        if (nearest == Float.MAX_VALUE) return;
        moved = true;
        x = on.x(u, v);
        y = on.y(u, v);
    }

    private static Piece find(List<Piece> in, long id) {
        for (Piece p : in) if (p.id == id && !p.flat()) return p;
        return null;
    }
}
