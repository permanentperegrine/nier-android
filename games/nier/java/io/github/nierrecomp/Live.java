package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.List;

/** What the runtime finds in the running game for the second screen (games/nier/live.cpp, in libnier.so). */
final class Live {
    static final int FIND_ITEMS = 1, RECORD_SCREEN = 2, FIND_MAP = 4;

    private static boolean loaded;

    private Live() {}

    // The activity's own library: loaded here too, so that its methods are found from Java.
    static void load() {
        try {
            System.loadLibrary("nier");
            loaded = true;
        } catch (UnsatisfiedLinkError e) {
            android.util.Log.w(GameActivity.TAG, "live data: not available", e);
        }
    }

    private static native String state();

    private static native void command(int command);

    private static native int minimap(int last, int[] pixels, int[] size);

    private static native void note(String line);

    static String read() { return loaded ? state() : ""; }

    static void send(int command) { if (loaded) command(command); }

    /** A line for nx.log, which the exported logs hold. */
    static void log(String line) { if (loaded) note(line); }

    /** The game's minimap as it last drew it. Updated on a thread of its own, drawn on the activity's. */
    static final class Minimap {
        private final int[] pixels = new int[800 * 800], size = new int[1];
        private final android.graphics.Bitmap[] turns = new android.graphics.Bitmap[3];  // never the one being drawn
        private int last, turn;
        volatile android.graphics.Bitmap picture;  // null until the game has shown one

        /** Whether there is a new one since the last call. */
        boolean update() {
            int now = loaded ? minimap(last, pixels, size) : 0;
            if (now == 0) return false;
            last = now;
            int side = size[0];
            turn = (turn + 1) % turns.length;
            if (turns[turn] == null || turns[turn].getWidth() != side)
                turns[turn] = android.graphics.Bitmap.createBitmap(side, side, android.graphics.Bitmap.Config.ARGB_8888);
            turns[turn].setPixels(pixels, 0, side, 0, 0, side, side);
            picture = turns[turn];
            return true;
        }
    }

    /** The runtime's answer: lines of fields between tabs. */
    static final class State {
        String status = "", money;
        final List<String[]> items = new ArrayList<>();  // name, count

        void parse(String text) {
            status = "";
            money = null;
            items.clear();
            for (String row : text.split("\n")) {
                String[] f = row.split("\t", -1);
                if (f[0].equals("status") && f.length > 1) status = f[1];
                else if (f[0].equals("money") && f.length > 1) money = f[1];
                else if (f[0].equals("item") && f.length > 3) items.add(new String[] {name(f[1], f[3]), f[2]});
            }
        }

        // The game's own name for the item, or when that was not found the one in its scripts.
        private static String name(String id, String script) {
            if (script.isEmpty()) return "Item " + id;
            return script.startsWith("item_") ? script.substring(5).replace('_', ' ') : script;
        }
    }
}
