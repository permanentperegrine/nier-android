package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.List;

/**
 * Which objective a finger is on. Places are in the units of the game's minimap, from the player (MapSpot). Nothing of
 * Android's in it (tests/map_marks_test.java).
 */
final class MapObjectives {
    static final int FLOATS = 4;  // of one, as Live.objectives() gives them: x, y, the radius of an area or 0, the quest
    private static final float SIGN = 11, NEAR = 14;  // half an icon with its margin; from an icon at the edge to where it should be

    private MapObjectives() {}

    /** What is seen of the map: its middle, and half its size. */
    static final class View {
        final float x, y, halfWidth, halfHeight;

        View(float x, float y, float halfWidth, float halfHeight) {
            this.x = x;
            this.y = y;
            this.halfWidth = halfWidth;
            this.halfHeight = halfHeight;
        }

        /** How much of the way from the middle to a place is in view, with that much around it: 1 when it is itself. */
        float inside(float atX, float atY, float marginX, float marginY) {
            float dx = Math.abs(atX - x) / Math.max(1, halfWidth - marginX), dy = Math.abs(atY - y) / Math.max(1, halfHeight - marginY);
            return 1 / Math.max(1, Math.max(dx, dy));
        }
    }

    /**
     * The quests of the objectives at x, y: the nearest first, then those whose areas it is in.
     * @param signs the places of the icons that stand at the view's edge for one that is out of it, x and y of each
     */
    static List<Integer> at(float[] all, int count, View view, List<float[]> signs, float x, float y, float reach) {
        final ArrayList<float[]> found = new ArrayList<>();  // {how far, quest}
        for (int k = 0; k < count; k++) {
            float ox = all[k * FLOATS], oy = all[k * FLOATS + 1], radius = all[k * FLOATS + 2], quest = all[k * FLOATS + 3];
            float in = view.inside(ox, oy, SIGN, SIGN), atX = view.x + (ox - view.x) * in, atY = view.y + (oy - view.y) * in;
            boolean drawn = in == 1;
            for (int s = 0; s < signs.size() && !drawn; s++) drawn = Math.hypot(signs.get(s)[0] - atX, signs.get(s)[1] - atY) < NEAR;
            float far = (float) Math.hypot(atX - x, atY - y);
            if (drawn && far <= reach) found.add(new float[] {far, quest});
            else if (Math.hypot(ox - x, oy - y) <= radius) found.add(new float[] {1e6f + radius, quest});
        }
        java.util.Collections.sort(found, new java.util.Comparator<float[]>() {
            @Override
            public int compare(float[] a, float[] b) { return Float.compare(a[0], b[0]); }
        });
        ArrayList<Integer> quests = new ArrayList<>();
        for (float[] f : found) if (!quests.contains((int) f[1])) quests.add((int) f[1]);
        return quests;
    }
}
