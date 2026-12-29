package io.github.nierrecomp;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.zip.CRC32;

/**
 * The game's own files (the RomFS, about 11 of the 12 GB) as a folder that can lie on internal storage or on an SD card:
 * copied from one to the other and checked, or deleted. No Android in here (tests/game_files_test.java).
 *
 * PROOF is the last file written and the first one deleted, here and in the importer: a folder that has it is complete.
 */
final class GameFiles {
    static final String PROOF = "data000.cpk", PART = ".part";
    static final int COPYING = 1, CHECKING = 2;
    private static final int CHUNK = 1 << 20;
    private static final long MARGIN = 64L << 20;

    /** Told how far it is, on the copying thread; true: stop. */
    interface Watch {
        boolean stop(int phase, long done, long total);
    }

    static final class Stopped extends IOException {
        Stopped() { super("stopped"); }
    }

    static final class NoSpace extends IOException {
        final long needed, free;

        NoSpace(long needed, long free) {
            super("not enough free space: " + needed + " needed, " + free + " free");
            this.needed = needed;
            this.free = free;
        }
    }

    /** What was written came back different, twice. */
    static final class Damaged extends IOException {
        Damaged(String name) { super(name); }
    }

    private GameFiles() {}

    static boolean ready(File romfs) { return new File(romfs, PROOF).canRead(); }

    /** The paths of the files below `dir`, relative to it, PROOF last. */
    static List<String> list(File dir) throws IOException {
        List<String> out = new ArrayList<>();
        walk(dir, "", out);
        if (out.remove(PROOF)) out.add(PROOF);
        return out;
    }

    private static void walk(File dir, String prefix, List<String> out) throws IOException {
        File[] in = dir.listFiles();
        if (in == null) throw new IOException("cannot read " + dir);
        java.util.Arrays.sort(in);
        for (File f : in) {
            if (f.isDirectory()) walk(f, prefix + f.getName() + "/", out);
            else if (!f.getName().endsWith(PART)) out.add(prefix + f.getName());
        }
    }

    /**
     * Copies the game's files from one folder to the other and reads them all back. `from` is never changed. What an earlier
     * copy that was stopped has left is used, after the same check. Returns the speed of the copying in MB/s, 0 when there
     * was nothing left to copy.
     * The system may answer some of the reading from its memory, so this finds a broken copy, not every bad card: `from` is
     * only deleted when the player asks for that, later.
     */
    static int copy(File from, File to, Watch watch) throws IOException {
        if (!ready(from)) throw new IOException("the game's files are not complete in " + from);
        if (from.getCanonicalFile().equals(to.getCanonicalFile())) throw new IOException("the same folder: " + to);
        final Map<String, File> sources = new LinkedHashMap<>();
        for (String n : list(from)) sources.put(n, new File(from, n));
        return copy(sources, to, watch);
    }

    /** The same for single files, each with its name in `to`; PROOF, if it is one of them, has to be the last. */
    static int copy(Map<String, File> sources, File to, Watch watch) throws IOException {
        final List<String> names = new ArrayList<>(sources.keySet());
        if (!to.isDirectory() && !to.mkdirs()) throw new IOException("cannot make the folder " + to);
        final File proof = new File(to, PROOF), hidden = new File(to, PROOF + PART);
        final boolean proven = sources.containsKey(PROOF);
        if (proven && proof.exists() && !proof.renameTo(hidden)) throw new IOException("cannot write " + proof);

        long total = 0, missing = 0;
        for (String n : names) {
            long size = sources.get(n).length();
            total += size;
            if (at(to, n).length() != size) missing += size - (n.equals(PROOF) ? hidden.length() : 0);
        }
        // An interrupted file's part is written anew, so its room comes free first.
        for (String n : names)
            if (!n.equals(PROOF)) new File(to, n + PART).delete();
        if (missing > 0 && to.getUsableSpace() < missing + MARGIN) throw new NoSpace(missing + MARGIN, to.getUsableSpace());

        final Map<String, Long> sums = new HashMap<>();
        final byte[] buf = new byte[CHUNK];
        long done = 0, written = 0, start = System.nanoTime();
        for (String n : names) {
            File source = sources.get(n), target = at(to, n);
            if (target.length() != source.length() || !target.isFile()) {
                sums.put(n, write(source, target, buf, watch, done, total));
                written += source.length();
            }
            done += source.length();
        }
        final long ns = Math.max(1, System.nanoTime() - start);

        done = 0;
        for (String n : names) {
            File source = sources.get(n), target = at(to, n);
            Long sum = sums.get(n);
            if (sum == null) sum = sum(source, buf, watch, done, total);
            if (sum(target, buf, watch, done, total) != sum) {
                sum = write(source, target, buf, watch, done, total);
                if (sum(target, buf, watch, done, total) != sum) {
                    target.delete();
                    throw new Damaged(n);
                }
            }
            done += source.length();
        }
        if (proven && !hidden.renameTo(proof)) throw new IOException("cannot write " + proof);
        return written == 0 ? 0 : (int) Math.max(1, written * 1000 / ns);
    }

    // PROOF keeps another name until everything is checked.
    private static File at(File to, String name) { return new File(to, name.equals(PROOF) ? PROOF + PART : name); }

    // Its CRC-32. The name says that a file is whole, so it gets it last.
    private static long write(File source, File target, byte[] buf, Watch watch, long before, long total) throws IOException {
        File dir = target.getParentFile(), part = target.getName().endsWith(PART) ? target : new File(target.getPath() + PART);
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("cannot make the folder " + dir);
        CRC32 crc = new CRC32();
        long size = source.length(), n = 0;
        try (FileInputStream in = new FileInputStream(source); FileOutputStream out = new FileOutputStream(part)) {
            for (int r; (r = in.read(buf)) > 0; n += r) {
                if (watch.stop(COPYING, before + n, total)) throw new Stopped();
                crc.update(buf, 0, r);
                out.write(buf, 0, r);
            }
            out.getFD().sync();
        }
        if (n != size) throw new IOException("cannot read all of " + source);
        if (part != target) {
            target.delete();
            if (!part.renameTo(target)) throw new IOException("cannot write " + target);
        }
        return crc.getValue();
    }

    private static long sum(File f, byte[] buf, Watch watch, long before, long total) throws IOException {
        CRC32 crc = new CRC32();
        long n = 0;
        try (FileInputStream in = new FileInputStream(f)) {
            for (int r; (r = in.read(buf)) > 0; n += r) {
                if (watch.stop(CHECKING, before + n, total)) throw new Stopped();
                crc.update(buf, 0, r);
            }
        }
        return crc.getValue();
    }

    /** Deletes the game's files, PROOF first. False when something is left. */
    static boolean delete(File romfs) {
        File proof = new File(romfs, PROOF);
        if (proof.exists() && !proof.delete()) return false;
        return tree(romfs);
    }

    private static boolean tree(File f) {
        File[] in = f.listFiles();
        if (in != null)
            for (File k : in) tree(k);
        return f.delete() || !f.exists();
    }
}
