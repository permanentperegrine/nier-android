package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.List;

/** What the runtime finds in the running game for the second screen (games/nier/live.cpp, in libnier.so). */
final class Live {
    static final int FIND_ITEMS = 1, RECORD_SCREEN = 2, RECORD_WALK = 3;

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

    static String read() { return loaded ? state() : ""; }

    static void send(int command) { if (loaded) command(command); }

    /** The runtime's answer: lines of fields between tabs. */
    static final class State {
        String status = "", money;
        float[] player;
        final List<String[]> items = new ArrayList<>();  // name, count

        void parse(String text) {
            status = "";
            money = null;
            player = null;
            items.clear();
            for (String row : text.split("\n")) {
                String[] f = row.split("\t", -1);
                if (f[0].equals("status") && f.length > 1) status = f[1];
                else if (f[0].equals("money") && f.length > 1) money = f[1];
                else if (f[0].equals("player") && f.length > 3)
                    player = new float[] {Float.parseFloat(f[1]), Float.parseFloat(f[2]), Float.parseFloat(f[3])};
                else if (f[0].equals("item") && f.length > 3) items.add(new String[] {name(f[1], f[3]), f[2]});
            }
        }

        // Until the game's own texts are read: the item's name in the game's scripts.
        private static String name(String id, String script) {
            if (script.isEmpty()) return "Item " + id;
            return (script.startsWith("item_") ? script.substring(5) : script).replace('_', ' ');
        }
    }
}
