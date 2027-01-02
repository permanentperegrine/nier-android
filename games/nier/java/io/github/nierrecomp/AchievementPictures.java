package io.github.nierrecomp;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;

/**
 * The game's own pictures of its achievements. They come out of the player's copy of the game on the device (games/nier/misc_picture.h)
 * and are kept in the app's own storage, and nowhere else. Until they are there, or without them, a drawn one is shown (MenuLook.Medal).
 */
final class AchievementPictures {
    private static final int NEUTRAL = 99;  // the game's own for one that it does not tell yet
    private static final int MOST = 192;    // pixels: they are shown about as large
    private static final Bitmap[] ALL = new Bitmap[Achievements.COUNT];
    private static volatile Bitmap neutral;
    private static boolean started;

    private AchievementPictures() {}

    /** Null: none. One that is not earned and tells the story has the neutral one. */
    static Bitmap of(Achievements.One a, boolean earned) {
        synchronized (ALL) {
            return earned || !a.hidden && !secret(a.number) ? ALL[a.number] : neutral;
        }
    }

    // Those that the game itself does not show before they are earned (main+8576d0).
    private static boolean secret(int n) { return n <= 18 || n >= 30 && n <= 33 || n >= 40; }

    /** On a thread of its own; `ready` runs on the activity's when there are any. Once is enough. */
    static void load(Context context, final Runnable ready) {
        if (started) return;
        started = true;
        final File folder = new File(context.getNoBackupFilesDir(), "achievements");
        final android.os.Handler back = new android.os.Handler(android.os.Looper.getMainLooper());
        Thread t = new Thread("achievement pictures") {
            @Override
            public void run() {
                android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
                int found = 0;
                try {
                    if (!folder.isDirectory() && !folder.mkdirs()) Live.log("achievements: no folder for the pictures");
                    for (int n = 0; n <= Achievements.COUNT; n++) {
                        Bitmap b = one(folder, n < Achievements.COUNT ? n + 1 : NEUTRAL);
                        if (b == null) continue;
                        found++;
                        synchronized (ALL) {
                            if (n < Achievements.COUNT) ALL[n] = b;
                            else neutral = b;
                        }
                    }
                } finally {
                    Live.trophyPicture(-1, null);
                }
                if (found > 0) back.post(ready);
            }
        };
        t.start();
    }

    // The game's side knows where its files are only when it runs, and has more important things to read until it shows something.
    private static boolean playing() {
        for (int k = 0; k < 600; k++) {
            if (Live.frames() > 0) return true;
            try {
                Thread.sleep(500);
            } catch (InterruptedException e) {
                return false;
            }
        }
        return false;
    }

    private static Bitmap one(File folder, int number) {
        File kept = new File(folder, number + ".png");
        Bitmap b = BitmapFactory.decodeFile(kept.getPath());
        if (b != null) return b;
        if (!playing()) return null;
        int[] size = new int[2], pixels = Live.trophyPicture(number, size);
        if (pixels == null) return null;
        b = Bitmap.createBitmap(pixels, size[0], size[1], Bitmap.Config.ARGB_8888);
        int side = Math.max(size[0], size[1]);
        if (side > MOST) b = Bitmap.createScaledBitmap(b, Math.max(1, size[0] * MOST / side), Math.max(1, size[1] * MOST / side), true);
        File part = new File(folder, number + ".part");
        try (FileOutputStream out = new FileOutputStream(part)) {
            if (!b.compress(Bitmap.CompressFormat.PNG, 100, out)) throw new IOException("not written");
        } catch (IOException e) {
            Live.log("achievements: picture " + number + " not kept: " + e);
            return b;
        }
        if (!part.renameTo(kept)) Live.log("achievements: picture " + number + " not kept");
        return b;
    }
}
