package io.github.nierrecomp;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffColorFilter;
import android.graphics.Rect;
import android.graphics.RectF;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;

/**
 * The symbols that the game's own menu has in the squares of its tabs, for the second screen's tabs and buttons. They come out of the
 * running game (games/nier/menu_symbols.h), and are kept in the app's own storage on the device, and nowhere else.
 */
final class TabSymbols {
    private static final int COUNT = 5;  // SecondScreen.Panel.TABS, in their order
    private static final float SIZE = 30 / 28f;  // of the square, as in the game
    private static boolean looked;  // for the kept ones
    private static TabSymbols found;  // also for a panel that is made anew

    private final Bitmap all;  // next to each other, white with alpha
    private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);

    private final Bitmap[] large = new Bitmap[COUNT];

    private TabSymbols(Bitmap all) { this.all = all; }

    /** Null until the game has shown its minimap or its menu once. Not for the activity's thread. */
    static synchronized TabSymbols find(Context context) {
        if (found == null) found = look(context);
        return found;
    }

    private static TabSymbols look(Context context) {
        File kept = new File(context.getNoBackupFilesDir(), "menu_symbols.png");
        if (!looked) {
            looked = true;
            Bitmap b = BitmapFactory.decodeFile(kept.getPath());
            if (b != null && b.getWidth() == COUNT * b.getHeight()) return new TabSymbols(b);
        }
        byte[] ink = Live.menuSymbols();
        if (ink == null) return null;
        int side = (int) Math.round(Math.sqrt(ink.length / (double) COUNT));
        int[] pixels = new int[ink.length];
        for (int k = 0; k < pixels.length; k++) pixels[k] = ink[k] << 24 | 0xFFFFFF;
        Bitmap b = Bitmap.createBitmap(pixels, COUNT * side, side, Bitmap.Config.ARGB_8888);
        File part = new File(kept.getPath() + ".part");
        try (FileOutputStream out = new FileOutputStream(part)) {
            if (!b.compress(Bitmap.CompressFormat.PNG, 100, out)) throw new IOException("not written");
        } catch (IOException e) {
            Live.log("live: the menu's symbols: not kept: " + e);
            return new TabSymbols(b);
        }
        if (!part.renameTo(kept)) Live.log("live: the menu's symbols: not kept");
        return new TabSymbols(b);
    }

    /** Draws the symbol of a tab over its square, which is `side` wide. */
    void draw(Canvas c, int tab, float left, float top, float side, int colour) {
        if (tab >= COUNT) return;
        int cell = all.getHeight();
        float more = side * (SIZE - 1) / 2;
        paint.setColorFilter(new PorterDuffColorFilter(colour, PorterDuff.Mode.SRC_IN));
        c.save();
        c.clipRect(left, top, left + side, top + side);
        c.drawBitmap(all, new Rect(tab * cell, 0, (tab + 1) * cell, cell),
                new RectF(left - more, top - more, left + side + more, top + side + more), paint);
        c.restore();
    }

    /** Draws the symbol of a tab without its square, around x, y. `side`: of the whole picture, which has some room around the symbol. */
    void drawLarge(Canvas c, int tab, float x, float y, int side, int colour) {
        if (tab >= COUNT || side <= 0) return;
        if (large[tab] == null || large[tab].getWidth() != side) large[tab] = enlarge(tab, side);
        paint.setColorFilter(new PorterDuffColorFilter(colour, PorterDuff.Mode.SRC_IN));
        c.drawBitmap(large[tab], Math.round(x - side / 2f), Math.round(y - side / 2f), paint);
    }

    /** Several times as large as the game has it, with edges as sharp as those of the text next to it. Its outermost pixels are beside the tab's square too. */
    private Bitmap enlarge(int tab, int side) {
        int cell = all.getHeight();
        int[] from = new int[cell * cell], to = new int[side * side];
        all.getPixels(from, 0, cell, tab * cell, 0, cell, cell);
        float scale = side / (float) cell;
        float[] across = new float[4], down = new float[4];
        for (int y = 0; y < side; y++) {
            int top = weights((y + 0.5f) / scale - 0.5f, down);
            for (int x = 0; x < side; x++) {
                int left = weights((x + 0.5f) / scale - 0.5f, across);
                float ink = 0;
                for (int k = 0; k < 16; k++) {
                    int px = left + k % 4, py = top + k / 4;
                    if (px > 0 && py > 0 && px < cell - 1 && py < cell - 1) ink += across[k % 4] * down[k / 4] * (from[py * cell + px] >>> 24);
                }
                ink = 127.5f + (ink - 127.5f) * Math.max(1, scale);
                to[y * side + x] = Math.round(Math.max(0, Math.min(255, ink))) << 24 | 0xFFFFFF;
            }
        }
        return Bitmap.createBitmap(to, side, side, Bitmap.Config.ARGB_8888);
    }

    /** Catmull-Rom: what each of four pixels counts at `at`; returns the first of them. */
    private static int weights(float at, float[] out) {
        int first = (int) Math.floor(at);
        float t = at - first;
        out[0] = ((2 - t) * t - 1) * t / 2;
        out[1] = ((3 * t - 5) * t * t + 2) / 2;
        out[2] = ((4 - 3 * t) * t + 1) * t / 2;
        out[3] = (t - 1) * t * t / 2;
        return first - 1;
    }
}
