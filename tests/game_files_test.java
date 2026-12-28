// games/nier/java/.../GameFiles.java, the game's files copied to an SD card and back (made-up files):
//   javac -d /tmp/gf games/nier/java/io/github/nierrecomp/GameFiles.java tests/game_files_test.java && java -cp /tmp/gf io.github.nierrecomp.GameFilesTest
package io.github.nierrecomp;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.List;
import java.util.Random;

final class GameFilesTest {
    private static int failed;
    private static final GameFiles.Watch ON = (phase, done, total) -> false;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static void file(File dir, String name, int size) throws IOException {
        byte[] b = new byte[size];
        new Random(name.hashCode()).nextBytes(b);
        File f = new File(dir, name);
        f.getParentFile().mkdirs();
        Files.write(f.toPath(), b);
    }

    private static boolean same(File a, File b) throws IOException {
        List<String> n = GameFiles.list(a);
        if (!n.equals(GameFiles.list(b))) return false;
        for (String s : n)
            if (!Arrays.equals(Files.readAllBytes(new File(a, s).toPath()), Files.readAllBytes(new File(b, s).toPath()))) return false;
        return true;
    }

    private static File fresh(File top, String name) { return new File(top, name + "/NieR Automata/extract/romfs"); }

    // Changes one byte of the file as soon as the check starts, as a bad card would; `always`: also after it was written again.
    private static GameFiles.Watch damage(final File f, final boolean always) {
        return new GameFiles.Watch() {
            boolean done;

            @Override
            public boolean stop(int phase, long at, long total) {
                if (phase == GameFiles.COPYING) {
                    if (done && always) done = false;
                    return false;
                }
                if (done || !f.exists()) return false;
                done = true;
                try (RandomAccessFile r = new RandomAccessFile(f, "rw")) {
                    r.seek(r.length() - 1);
                    int b = r.read();
                    r.seek(r.length() - 1);
                    r.write(b ^ 1);
                } catch (IOException e) {
                    throw new RuntimeException(e);
                }
                return false;
            }
        };
    }

    public static void main(String[] args) throws Exception {
        final File top = Files.createTempDirectory("game_files").toFile(), from = fresh(top, "internal");
        file(from, "data000.cpk", 3_000_000);
        file(from, "data001.cpk", 2_500_001);
        file(from, "sound/a/b.wem", 1 << 20);
        file(from, "movie/x.usm", 0);
        file(from, "zz.bin", 17);
        List<String> names = GameFiles.list(from);
        check(names.size() == 5 && names.get(4).equals("data000.cpk"), "all files, the proof last");

        File to = fresh(top, "card");
        final boolean[] early = {false};
        final long[] last = {0, 0, 0};
        int speed = GameFiles.copy(from, to, (phase, done, total) -> {
            early[0] |= GameFiles.ready(to) || done > total || phase < last[0] || phase == last[0] && done < last[1];
            last[0] = phase;
            last[1] = done;
            return false;
        });
        check(!early[0], "not complete before the end, and the progress only grows");
        check(GameFiles.ready(to) && same(from, to) && speed > 0, "copied");
        check(GameFiles.copy(from, to, ON) == 0 && same(from, to), "again: nothing to copy");

        final File cut = fresh(top, "cut");
        try {
            GameFiles.copy(from, cut, (phase, done, total) -> done > 4_000_000);
            check(false, "stopped");
        } catch (GameFiles.Stopped e) {
            check(!GameFiles.ready(cut) && new File(cut, "data001.cpk").length() == 2_500_001, "stopped: not complete, what was done is kept");
        }
        GameFiles.copy(from, cut, ON);
        check(same(from, cut), "goes on after a stop");

        File stale = fresh(top, "stale");
        file(stale, "data001.cpk", 2_500_001);
        try (RandomAccessFile r = new RandomAccessFile(new File(stale, "data001.cpk"), "rw")) { r.write(new byte[100]); }
        file(stale, "zz.bin.part", 9);
        GameFiles.copy(from, stale, ON);
        check(same(from, stale) && !new File(stale, "zz.bin.part").exists(), "a file of the right size but other content is replaced");

        File once = fresh(top, "once");
        GameFiles.copy(from, once, damage(new File(once, "data001.cpk"), false));
        check(same(from, once), "a file that came back different is written again");
        File bad = fresh(top, "bad");
        try {
            GameFiles.copy(from, bad, damage(new File(bad, "data001.cpk"), true));
            check(false, "different twice");
        } catch (GameFiles.Damaged e) {
            check(!GameFiles.ready(bad) && e.getMessage().equals("data001.cpk"), "different twice: an error, and not complete");
        }

        try {
            GameFiles.copy(from, from, ON);
            check(false, "onto itself");
        } catch (IOException e) {
            check(GameFiles.ready(from) && same(from, to), "onto itself: refused, nothing changed");
        }
        try {
            GameFiles.copy(fresh(top, "empty"), to, ON);
            check(false, "from nothing");
        } catch (IOException e) {
            check(GameFiles.ready(to), "from an incomplete folder: refused");
        }

        check(GameFiles.delete(to) && !to.exists() && same(from, once), "deleted, and only that one");
        check(GameFiles.delete(top), "cleaned up");
        System.exit(failed == 0 ? 0 : 1);
    }
}
