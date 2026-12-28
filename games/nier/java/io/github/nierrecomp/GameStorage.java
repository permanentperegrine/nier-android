package io.github.nierrecomp;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Environment;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/**
 * Where the game's own files (extract/romfs) are: in the data folder on internal storage, or in the folder of the same name
 * on an SD card. Everything else (saves, settings, shaders, the game's code) stays in the data folder.
 * The choice is this app's own and not in config.txt, which other installed versions share.
 */
final class GameStorage {
    private static final String CHOSEN = "card_romfs";  // the folder on the card, also while the card is out
    static final String LOST = "card_lost", SPEED = "card_copy_speed";

    /** The apps that play from the same data folder. */
    private static final String[] APPS = {"io.github.nierrecomp", "io.github.permanentperegrine.nierautomataduo",
            "io.github.permanentperegrine.nierautomataduo.sdtest"};

    private GameStorage() {}

    static SharedPreferences prefs(Context c) { return c.getSharedPreferences("game", Context.MODE_PRIVATE); }

    static File internal() { return new File(Launcher.dataDir(), "extract/romfs"); }

    /**
     * The game's folder on each SD card that is in. In the card's root, so that it outlasts the app; Android 10 lets an app
     * write only to a folder of its own there.
     */
    static List<File> cards(Context c) {
        List<File> out = new ArrayList<>();
        File[] own = c.getExternalFilesDirs(null);  // the first is internal storage; USB sticks are not among them
        for (int k = 1; k < own.length; k++) {
            if (own[k] == null) continue;
            String path = own[k].getPath(), state = Environment.getExternalStorageState(own[k]);
            int at = path.indexOf("/Android/data/");
            boolean in = state.equals(Environment.MEDIA_MOUNTED) || state.equals(Environment.MEDIA_MOUNTED_READ_ONLY);
            if (at < 0 || !in || !Environment.isExternalStorageRemovable(own[k])) continue;
            File root = Build.VERSION.SDK_INT >= 30 ? new File(path.substring(0, at)) : own[k];
            out.add(new File(root, Launcher.DATA + "/extract/romfs"));
        }
        return out;
    }

    /** The folder on the card to use: the chosen one if it is in, else one that has the game, else the first. Null: no card. */
    static File card(Context c) {
        List<File> cards = cards(c);
        File chosen = chosen(c);
        if (chosen != null && cards.contains(chosen)) return chosen;
        for (File f : cards)
            if (GameFiles.ready(f)) return f;
        return cards.isEmpty() ? null : cards.get(0);
    }

    static File chosen(Context c) {
        String path = prefs(c).getString(CHOSEN, null);
        return path == null ? null : new File(path);
    }

    /** Null: internal storage. */
    static void choose(Context c, File card) {
        prefs(c).edit().putString(CHOSEN, card == null ? null : card.getPath()).apply();
    }

    /** Where the game is played from, or would be prepared to. */
    static File romfs(Context c) {
        File chosen = chosen(c), internal = internal();
        if (chosen == null ? GameFiles.ready(internal) : GameFiles.ready(chosen)) return chosen == null ? internal : chosen;
        // Not there: another card with the game, or one that the choice was lost for (the app was installed again).
        File card = card(c);
        if (card != null && GameFiles.ready(card)) return card;
        return chosen == null ? internal : chosen;
    }

    static boolean onCard(Context c) { return !romfs(c).equals(internal()); }

    /** The game is to be on a card, and that card is not in. */
    static boolean cardOut(Context c) {
        File at = romfs(c);
        return !at.equals(internal()) && !GameFiles.ready(at) && !cards(c).contains(at);
    }

    /** The name of another installed app that may need the files on internal storage; null: none. */
    static String sharedWith(Context c) {
        PackageManager pm = c.getPackageManager();
        for (String app : APPS) {
            if (app.equals(c.getPackageName())) continue;
            try {
                return pm.getApplicationLabel(pm.getApplicationInfo(app, 0)).toString();
            } catch (PackageManager.NameNotFoundException ignored) {
            }
        }
        return null;
    }

    /** What is told when a card goes or comes. */
    static android.content.IntentFilter changes() {
        android.content.IntentFilter f = new android.content.IntentFilter();
        for (String a : new String[] {android.content.Intent.ACTION_MEDIA_EJECT, android.content.Intent.ACTION_MEDIA_UNMOUNTED,
                android.content.Intent.ACTION_MEDIA_REMOVED, android.content.Intent.ACTION_MEDIA_BAD_REMOVAL,
                android.content.Intent.ACTION_MEDIA_MOUNTED}) f.addAction(a);
        f.addDataScheme("file");
        return f;
    }
}
