package io.github.nierrecomp;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The game that was prepared in the data folder (the base game with its update, as the port runs it, without mods), copied
 * out for the player: the ExeFS (the game's code) or the RomFS (everything else), each into a folder of its own in
 * "NieR Automata 1.0.3". Only these files: never the keys, which are not in the data folder anyway.
 * No Android in here (tests/game_files_test.java).
 */
final class GameExport {
    private GameExport() {}

    /** What there is of the ExeFS, by its names there. Empty when the game is not prepared (main or sdk is missing). */
    static Map<String, File> exefs(File data) {
        Map<String, File> out = new LinkedHashMap<>();
        // The importer writes the modules to exefs/ and the rest to analysis/. Games prepared before 1.2 have no rtld.
        String[] names = {"main", "main.npdm", "rtld", "sdk", "subsdk0", "subsdk1", "subsdk2", "subsdk3", "subsdk4", "subsdk5",
                "subsdk6", "subsdk7", "subsdk8", "subsdk9"};
        for (String n : names) {
            File f = new File(data, "exefs/" + n);
            if (!f.isFile() && n.equals("main.npdm")) f = new File(data, "analysis/" + n);
            if (f.isFile() && f.canRead()) out.put(n, f);
        }
        if (!out.containsKey("main") || !out.containsKey("sdk")) out.clear();
        return out;
    }

    static long size(Map<String, File> files) {
        long n = 0;
        for (File f : files.values()) n += f.length();
        return n;
    }

    /** The name of the folder, with the version that main's build ID (NSO header +0x40) says. */
    static String folder(File data, String buildId103) {
        String id = "";
        try (RandomAccessFile f = new RandomAccessFile(new File(data, "exefs/main"), "r")) {
            byte[] b = new byte[8];
            f.seek(0x40);
            f.readFully(b);
            for (byte x : b) id += String.format(Locale.ROOT, "%02X", x & 0xff);
        } catch (IOException ignored) {  // no main: a name without a version, but not that of the data folder
        }
        return "NieR Automata" + (id.equals(buildId103) ? " 1.0.3" : id.isEmpty() ? " files" : " (build " + id + ")");
    }

    /** Is `f` this folder or somewhere in it? */
    static boolean inside(File f, File folder) throws IOException {
        File top = folder.getCanonicalFile();
        for (File p = f.getCanonicalFile(); p != null; p = p.getParentFile())
            if (p.equals(top)) return true;
        return false;
    }

    /** The folder that the system's folder picker means by this document ID ("primary:Games", "1A2B-3C4D:"); null: not one with a path. */
    static File picked(String documentId, File internal) {
        int at = documentId.indexOf(':');
        if (at <= 0) return null;
        String volume = documentId.substring(0, at), path = documentId.substring(at + 1);
        if (volume.equals("raw") && path.startsWith("/")) return new File(path);
        File root = volume.equals("primary") ? internal : volume.equals("home") ? new File(internal, "Documents")
                : volume.matches("[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}") ? new File("/storage", volume) : null;
        return root == null || path.isEmpty() ? root : new File(root, path);
    }
}
