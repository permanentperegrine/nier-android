package io.github.nierrecomp;

import java.util.ArrayList;
import java.util.List;

/** What the runtime finds in the running game for the second screen (games/nier/live.cpp, in libnier.so). */
final class Live {
    static final int FIND_ITEMS = 1, RECORD_SCREEN = 2, RECORD_DRAWS = 3, RECORD_MARKERS = 4;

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

    private static native void use(int id);

    private static native void change(int what, int set, int slot, int id);

    private static native void sound(int sound);

    private static native void earned();

    private static native void menuTakesPad(boolean on);

    private static native void screenWish(boolean on);

    private static native boolean paused();

    private static native boolean scene();

    private static native boolean idle();

    private static native int[] logo(int[] size);

    private static native byte[] symbols();

    private static native int[] trophy(int number, int[] size);

    private static native boolean achievements(int[] out);

    private static native int minimap(int last, int[] pixels, int[] size);

    private static native int map(float[] quads, long[] ids);

    private static native int objectives(float[] out);

    private static native boolean setMarker(boolean there, float x, float y);

    private static native int[] picture(long id, int times, int[] size);

    private static native void note(String line);

    private static native int mark(int heldMs);

    private static native boolean marking();

    private static native void battery(long current, int millivolts, int percent, int tenthsCelsius, boolean plugged);

    private static native int ask(String name, String value);

    private static native int test();

    private static native long presented();

    /** How many frames the game has shown. */
    static long frames() { return loaded ? presented() : 0; }

    static final int LATER = 0, NOW = 1, RESTART = 2;

    /** Gives one of the settings (NX_...) another value: NOW, or only from the next start on; LATER: not yet possible. */
    static int set(String name, String value) { return loaded ? ask(name, value) : LATER; }

    /** The performance test that is on, 0: none, -1: not known yet. */
    static int testMode() { return loaded ? test() : -1; }

    static String read() { return loaded ? state() : ""; }

    /** The battery's state once a second, for the log and the performance test (runtime power_log.cpp). */
    static void power(long current, int millivolts, int percent, int tenthsCelsius, boolean plugged) {
        if (loaded) battery(current, millivolts, percent, tenthsCelsius, plugged);
    }

    static void send(int command) { if (loaded) command(command); }

    /** Whether the game is paused or has a menu open. */
    static boolean isPaused() { return loaded && paused(); }

    /** Whether the game shows a film or a scene of its own. Always asked from the same thread. */
    static boolean isScene() { return loaded && scene(); }

    /** Whether there is nothing to show yet: in the main menu, and while the game loads. */
    static boolean isIdle() { return loaded && idle(); }

    /**
     * The YoRHa emblem and lettering of the game's loading screen, as the alpha of a white picture; null until the game has
     * drawn it once. It is kept in the app's own storage on the device, and nowhere else. Not for the activity's thread.
     */
    static synchronized android.graphics.Bitmap logo(android.content.Context context) {
        if (logo != null) return logo;
        java.io.File kept = new java.io.File(context.getNoBackupFilesDir(), "loading_logo.png");
        if (!logoRead) {
            logoRead = true;
            logo = android.graphics.BitmapFactory.decodeFile(kept.getPath());
            if (logo != null) return logo;
        }
        int[] size = new int[2], pixels = loaded ? logo(size) : null;
        if (pixels == null) return null;
        android.graphics.Bitmap b =
                android.graphics.Bitmap.createBitmap(pixels, size[0], size[1], android.graphics.Bitmap.Config.ARGB_8888);
        logo = b;
        java.io.File part = new java.io.File(kept.getPath() + ".part");
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(part)) {
            if (!b.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, out)) throw new java.io.IOException("not written");
        } catch (java.io.IOException e) {
            log("live: logo: not kept: " + e);
            return b;
        }
        if (!part.renameTo(kept)) log("live: logo: not kept");
        return b;
    }

    private static android.graphics.Bitmap logo;
    private static boolean logoRead;

    /** The menu's symbols for TabSymbols, null until the game has shown its minimap or its menu. From one thread at a time. */
    static byte[] menuSymbols() { return loaded ? symbols() : null; }

    /** A picture for AchievementPictures out of the game's files, ARGB; null: none. -1 lets go of them all. From one thread at a time. */
    static int[] trophyPicture(int number, int[] size) { return loaded ? trophy(number, size) : null; }

    /**
     * What the game did with its achievements in this session (achievement_record.h): bits of those unlocked (out[0] and out[1], the
     * higher ones) and of those that it says are (out[2], out[3]), then its counters, -1: not known. False: nothing to tell.
     */
    static boolean achievementsNow(int[] out) { return loaded && achievements(out); }

    /** Has the game use one of the player's items; what became of it is in the next states. */
    static void useItem(int id) { if (loaded) use(id); }

    /** Takes the first or the second set of weapons (0, 1) in hand. */
    static void useSet(int set) { if (loaded) change(0, set, 0, 0); }

    /** Puts a weapon in a set, 0: none; slot: 0 for light attacks, 1 for heavy ones. */
    static void equip(int set, int slot, int weapon) { if (loaded) change(1, set, slot, weapon); }

    /** Takes one of the three sets of chips (0 to 2). */
    static void useChips(int loadout) { if (loaded) change(2, 0, 0, loadout); }

    /** Gives one of the pods (0 to 2) another program. */
    static void useProgram(int pod, int program) { if (loaded) change(3, pod, 0, program); }

    /** Has the player take another of the pods (0 to 2). */
    static void usePod(int pod) { if (loaded) change(4, pod, 0, 0); }

    /** Has the game play its menu's sound for going to another entry. */
    static void soundMove() { if (loaded) sound(0); }

    /** The same for choosing one. */
    static void soundConfirm() { if (loaded) sound(1); }

    /** The sound for an achievement's popup. */
    static void soundEarned() { if (loaded) earned(); }

    /** Whether the controller is for the menu instead of the game: GameActivity.onPad then gets what is pressed. */
    /** Whether the game's window asks for a refresh rate of its own (ScreenRate). */
    static void wishScreen(boolean on) { if (loaded) screenWish(on); }

    static void takePad(boolean on) { if (loaded) menuTakesPad(on); }

    /** Whether a held finger marks moments: only while one of the performance tests is on. */
    static boolean canMark() { return loaded && marking(); }

    /**
     * Marks this moment in nx.log: the player saw something, and has held a finger down for `heldMs` since. Answers the
     * mark's number, 0 when there is no log.
     */
    static int markMoment(int heldMs) {
        int number = loaded ? mark(heldMs) : 0;
        if (number > 0) log(LogMarks.START + number + ": the device: " + DeviceMode.text());
        return number;
    }

    /** The objectives on the map as it is now (MapObjectives), FLOATS each; how many there are. */
    static int objectivesNow(float[] out) { return loaded ? objectives(out) : 0; }

    /** Has the game set its own marker, the one of its pause menu's map, at a place of the map, or remove it. False: it cannot. */
    static boolean marker(boolean there, float x, float y) { return loaded && setMarker(there, x, y); }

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

    /**
     * The panel's own map: the game's map pictures and marks, and where they go, in the units of the game's minimap
     * (228 wide) around its middle. Updated on a thread of its own, drawn on the activity's from an immutable Frame.
     */
    static final class OwnMap {
        static final int QUADS = 1500, FLOATS = 12;

        // MapQuad::Show in own_map.h. FAR: at the edge when its place is out of view; FAR_AREA: only then; AREA: a circle,
        // without a picture of the game's; MARKER: the player's, without one until the game has drawn it once.
        static final int PLAIN = 0, FAR = 1, FAR_AREA = 2, AREA = 3, MARKER = 4;

        static final class Quad {
            android.graphics.Bitmap picture, sharp;  // sharp: the larger one, null while there is none
            final android.graphics.Matrix place = new android.graphics.Matrix();  // of the picture's texels
            final android.graphics.Matrix sharpPlace = new android.graphics.Matrix();
            float grown;  // how much `place` enlarges a texel, in the map's units
            int alpha;
            int show;  // PLAIN, ...; and its place and half its size
            float x, y, halfWidth, halfHeight;
            MapSpot.Piece piece;  // one of the maps, null: a mark
        }

        private static final class Picture {
            android.graphics.Bitmap small;
            volatile android.graphics.Bitmap large;  // null: none
            long id;
            volatile boolean sharp;
            boolean map;
            float far;  // its middle from the view's
            long used;
        }

        private final float[] quads = new float[QUADS * FLOATS];
        private final long[] ids = new long[2 * QUADS];
        private final java.util.HashMap<Long, Picture> pictures = new java.util.HashMap<>();
        private final java.util.concurrent.ExecutorService sharpener = java.util.concurrent.Executors.newSingleThreadExecutor(
                new java.util.concurrent.ThreadFactory() {
                    @Override
                    public Thread newThread(Runnable r) {
                        Thread t = new Thread(r, "nier-map-sharp");
                        t.setPriority(Thread.MIN_PRIORITY);
                        t.setDaemon(true);
                        return t;
                    }
                });
        volatile Quad[] frame;  // null while there is no map
        volatile boolean seen;  // there has been one
        volatile float viewX, viewY;  // the middle of what is shown, from the player: the maps near it get sharp ones

        // What it costs, for the logs: the time to get the map and to draw it, and the memory of its pictures.
        private long updateNanos, updates, reported;
        final java.util.concurrent.atomic.AtomicLong drawNanos = new java.util.concurrent.atomic.AtomicLong(), draws =
                new java.util.concurrent.atomic.AtomicLong();

        /** Whether there is a new one since the last call. */
        boolean update() {
            long from = System.nanoTime();
            boolean fresh = next();
            long now = System.nanoTime();
            if (fresh) {
                updateNanos += now - from;
                updates++;
            }
            if (reported == 0) reported = now;
            if (now - reported > 20000000000L && updates > 0) {
                long bytes = 0, n = Math.max(1, draws.get()), large = 0;
                for (Picture p : pictures.values()) {
                    android.graphics.Bitmap b = p.large;
                    bytes += p.small.getAllocationByteCount();
                    if (b != null) large += 4L * b.getWidth() * b.getHeight();
                }
                Live.log(String.format(java.util.Locale.ROOT,
                        "live: second screen: %d maps in 20 s, %.2f ms each to get and %.2f ms to draw; %d pictures, %d MB, and %d MB in the GPU's memory", updates,
                        updateNanos / 1e6 / updates, drawNanos.get() / 1e6 / n, pictures.size(), bytes >> 20, large >> 20));
                updateNanos = updates = 0;
                drawNanos.set(0);
                draws.set(0);
                reported = now;
            }
            return fresh;
        }

        private boolean next() {
            int n = loaded ? map(quads, ids) : -1;
            if (n < 0) return false;
            if (n == 0) {
                boolean had = frame != null;
                frame = null;
                return had;
            }
            long now = android.os.SystemClock.uptimeMillis();
            ArrayList<Quad> out = new ArrayList<>(n);
            for (int k = 0; k < n; k++) {
                int f = k * FLOATS;
                if (quads[f + 11] == AREA) {
                    out.add(quad(area(), quads, f));
                    continue;
                }
                Picture p = find(ids[2 * k], quads[f + 8] >= 256 && quads[f + 9] >= 256, now);  // OwnMap::is_map
                if (p == null) {
                    if (quads[f + 11] == MARKER) out.add(quad(null, quads, f));
                    continue;
                }
                Quad q = quad(p.small, quads, f);
                sharp(q, p.large, quads, f);
                float u = quads[f + 6] + q.halfWidth, v = quads[f + 7] + q.halfHeight;
                p.far = (float) Math.hypot(quads[f] * u + quads[f + 1] * v + q.x - viewX, quads[f + 3] * u + quads[f + 4] * v + q.y - viewY);
                if (p.map)
                    q.piece = new MapSpot.Piece(ids[2 * k + 1], quads[f], quads[f + 1], quads[f + 2], quads[f + 3], quads[f + 4],
                            quads[f + 5], quads[f + 6], quads[f + 7], quads[f + 8], quads[f + 9]);
                out.add(q);
            }
            // A large map takes 20 MB, and the open world has many.
            for (java.util.Iterator<Picture> i = pictures.values().iterator(); i.hasNext();) {
                Picture p = i.next();
                if (now - p.used > (p.map ? 10000 : 60000)) i.remove();
            }
            sharpen();
            if (out.isEmpty()) return false;  // their pictures are on the way
            frame = out.toArray(new Quad[0]);
            seen = true;
            return true;
        }

        static Quad quad(android.graphics.Bitmap picture, float[] q, int f) {
            Quad out = new Quad();
            out.picture = picture;
            out.alpha = Math.round(255 * Math.max(0, Math.min(1, q[f + 10])));
            out.show = Math.round(q[f + 11]);
            out.x = q[f + 2];
            out.y = q[f + 5];
            out.halfWidth = q[f + 8] / 2;
            out.halfHeight = q[f + 9] / 2;
            if (picture == null) return out;
            out.place.setValues(new float[] {q[f], q[f + 1], q[f + 2], q[f + 3], q[f + 4], q[f + 5], 0, 0, 1});
            out.place.preTranslate(q[f + 6], q[f + 7]);
            out.place.preScale(q[f + 8] / picture.getWidth(), q[f + 9] / picture.getHeight());
            return out;
        }

        private static void sharp(Quad q, android.graphics.Bitmap b, float[] from, int f) {
            q.sharp = b;
            if (b == null) return;
            q.sharpPlace.set(q.place);
            q.sharpPlace.preScale((float) q.picture.getWidth() / b.getWidth(), (float) q.picture.getHeight() / b.getHeight());
            q.grown = (float) Math.hypot(from[f], from[f + 3]) * from[f + 8] / q.picture.getWidth();
        }

        private static android.graphics.Bitmap area;

        /** An objective's area as on the pause menu's map: a thin circle, filled with dots that shrink towards it. */
        static synchronized android.graphics.Bitmap area() {
            if (area != null) return area;
            final int side = 512;
            final float r = side / 2f, step = r * 0.065f;
            android.graphics.Bitmap b = android.graphics.Bitmap.createBitmap(side, side, android.graphics.Bitmap.Config.ARGB_8888);
            android.graphics.Canvas c = new android.graphics.Canvas(b);
            android.graphics.Paint p = new android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG);
            android.graphics.Path dots = new android.graphics.Path();
            dots.addCircle(r, r, 0.64f * r, android.graphics.Path.Direction.CW);
            for (int j = -15; j <= 15; j++)
                for (int k = -15; k <= 15; k++) {
                    if ((j + k) % 2 != 0) continue;
                    float x = k * step, y = j * step, far = (float) Math.hypot(x, y) / r;
                    if (far > 0.58f && far < 0.94f) dots.addCircle(r + x, r + y, step * Math.min(1, 2.7f * (0.97f - far)), android.graphics.Path.Direction.CW);
                }
            p.setColor(0x70E8805F);
            c.drawPath(dots, p);
            p.setStyle(android.graphics.Paint.Style.STROKE);
            p.setStrokeWidth(0.03f * r);
            p.setColor(0xFFE88A6C);
            c.drawCircle(r, r, 0.98f * r, p);
            b.setHasMipMap(true);
            return area = b;
        }

        private Picture find(long id, boolean map, long now) {
            if (id == 0) return null;
            Picture p = pictures.get(id);
            if (p == null) {
                p = new Picture();
                p.map = map;
                p.small = load(id, 1);
                p.id = id;
                if (p.small == null) return null;
                pictures.put(id, p);
            }
            p.used = now;
            return p;
        }

        // The maps are small pictures of plain areas: larger ones with sharp edges replace the nearest when they are done.
        // They take some 20 MB each, so those that are left behind get their small one back.
        // They live in the GPU's memory (Config.HARDWARE). As ordinary bitmaps they went through the cache of Android's
        // drawing thread, which holds about 95 MB here: with more than that in view, every redraw sent all of them to the
        // GPU again and made their smaller levels. That took more than a whole core, 40 ms for each redraw, and the game
        // ran at ~32 fps beside it (the Thor's log 20, "RenderThread" in its power lines).
        private void sharpen() {
            ArrayList<Picture> maps = new ArrayList<>();
            for (Picture p : pictures.values()) if (p.map) maps.add(p);
            java.util.Collections.sort(maps, new java.util.Comparator<Picture>() {
                @Override
                public int compare(Picture a, Picture b) {
                    return Float.compare(a.far, b.far);
                }
            });
            for (int k = 0; k < maps.size(); k++) {
                final Picture p = maps.get(k);
                if (k >= 10 && p.sharp) {
                    p.sharp = false;
                    p.large = null;
                } else if (k < 8 && !p.sharp) {
                    p.sharp = true;
                    final int times = p.small.getWidth() > 512 ? 2 : 3;
                    sharpener.execute(new Runnable() {
                        @Override
                        public void run() {
                            android.graphics.Bitmap b = p.sharp ? load(p.id, times) : null;
                            if (b == null) return;
                            android.graphics.Bitmap there = null;
                            try {
                                there = b.copy(android.graphics.Bitmap.Config.HARDWARE, false);
                            } catch (RuntimeException e) {
                                Live.log("live: second screen: no picture in the GPU's memory: " + e);
                            }
                            b.recycle();
                            if (there != null && p.sharp) p.large = there;
                        }
                    });
                }
            }
        }

        private static android.graphics.Bitmap load(long id, int times) {
            int[] size = new int[2];
            int[] pixels = picture(id, times, size);
            if (pixels == null) return null;
            android.graphics.Bitmap b =
                    android.graphics.Bitmap.createBitmap(pixels, size[0], size[1], android.graphics.Bitmap.Config.ARGB_8888);
            b.setHasMipMap(true);
            return b;
        }
    }

    /** The runtime's answer: lines of fields between tabs. */
    static final class State {
        String status = "", money;
        final List<String[]> items = new ArrayList<>();  // name, count, kind (SecondScreen.KINDS), id, "1" if usable; by kind
        final List<String[]> quests = new ArrayList<>();  // name, text, state (SecondScreen.QUESTS), number
        final java.util.Map<String, List<String[]>> needs = new java.util.HashMap<>();  // what a quest's step asks for, by the quest's number: name, how many there are, how many it takes
        final java.util.Map<String, String> objectives = new java.util.HashMap<>();  // the quests with one on the map: number ("0": the story), name or ""
        final List<String[]> weapons = new ArrayList<>(), programs = new ArrayList<>();  // name, level, id
        final List<String[]> chips = new ArrayList<>();  // name, cost, "101": the loadouts that have it, id
        // The light and the heavy weapon's ids, "0": none, "-": 9S has no heavy one; "1" if in use; "1" if it can be changed.
        // Two sets or, with nobody to play, none.
        final List<String[]> sets = new ArrayList<>();
        final List<String[]> pods = new ArrayList<>();  // the player's: name, its program's id or "0", number (0 to 2), "1" if it is out and another can be taken
        int loadout = -1;  // the one in use, -1: not known
        String loadouts = "000", fists = "";  // "101": the loadouts that can be taken; the game's name for having no weapon

        void parse(String text) {
            status = "";
            money = null;
            items.clear();
            quests.clear();
            needs.clear();
            objectives.clear();
            weapons.clear();
            programs.clear();
            chips.clear();
            sets.clear();
            pods.clear();
            loadout = -1;
            loadouts = "000";
            fists = "";
            for (String row : text.split("\n")) {
                String[] f = row.split("\t", -1);
                if (f[0].equals("status") && f.length > 1) status = said(f[1]);
                else if (f[0].equals("money") && f.length > 1) money = f[1];
                else if (f[0].equals("item") && f.length > 5)
                    items.add(new String[] {name(f[1], f[3]), f[2], f[4], f[1], f[5]});
                else if (f[0].equals("quest") && f.length > 4)
                    quests.add(new String[] {f[3].isEmpty() ? numbered("Misión %s", "Quest %s", f[1]) : f[3], f[4], f[2], f[1]});
                else if (f[0].equals("need") && f.length > 5) {
                    List<String[]> all = needs.get(f[1]);
                    if (all == null) needs.put(f[1], all = new ArrayList<>());
                    all.add(new String[] {name(f[2], f[5]), f[3], f[4]});
                } else if (f[0].equals("objective") && f.length > 2) objectives.put(f[1], f[2]);
                else if (f[0].equals("loadout") && f.length > 2) {
                    loadout = Integer.parseInt(f[1]);
                    loadouts = f[2];
                } else if (f[0].equals("set") && f.length > 4) sets.add(new String[] {f[1], f[2], f[3], f[4]});
                else if (f[0].equals("fists") && f.length > 1) fists = f[1];
                else if (f[0].equals("pod") && f.length > 3)
                    pods.add(new String[] {f[3].isEmpty() ? numbered("Pod %s", "Pod %s", String.valueOf((char) ('A' + Integer.parseInt(f[1])))) : f[3], f[2], f[1], f.length > 4 ? f[4] : "0"});
                else if (f[0].equals("weapon") && f.length > 3)
                    weapons.add(new String[] {f[3].isEmpty() ? numbered("Arma %s", "Weapon %s", f[1]) : f[3], f[2], f[1]});
                else if (f[0].equals("program") && f.length > 3)
                    programs.add(new String[] {f[3].isEmpty() ? numbered("Programa %s", "Program %s", f[1]) : f[3], f[2], f[1]});
                else if (f[0].equals("chip") && f.length > 4)
                    chips.add(new String[] {f[4].isEmpty() ? numbered("Chip %s", "Chip %s", f[1]) : f[4], f[2], f[3], f[1]});
            }
        }

        private static String numbered(String spanish, String english, String n) {
            return String.format(java.util.Locale.ROOT, Lang.game(spanish, english), n);
        }

        // What live.cpp says to players; what it says while it records something for the logs stays as it is.
        private static String said(String s) {
            if (s.startsWith("Used: ")) return numbered("Usado: %s", "Used: %s", s.substring(6));
            switch (s) {
                case "It cannot be changed right now": return Lang.game("No se puede cambiar ahora", s);
                case "It cannot be used right now": return Lang.game("No se puede usar ahora", s);
                case "Close the game's menu first": return Lang.game("Cierra antes el menú del juego", s);
                case "Looking for your items": return Lang.game("Buscando tus objetos", s);
                case "No items found. Load a save first": return Lang.game("No hay objetos. Carga antes una partida", s);
                default: return s;
            }
        }

        // The game's own name for the item, or when that was not found the one in its scripts.
        private static String name(String id, String script) {
            if (script.isEmpty()) return numbered("Objeto %s", "Item %s", id);
            return script.startsWith("item_") ? script.substring(5).replace('_', ' ') : script;
        }
    }
}
