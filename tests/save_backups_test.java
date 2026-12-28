// games/nier/java/.../SaveBackups.java, the copies kept of the last saves (made-up files):
//   javac -d /tmp/sb games/nier/java/io/github/nierrecomp/SaveBackups.java tests/save_backups_test.java && java -cp /tmp/sb io.github.nierrecomp.SaveBackupsTest
package io.github.nierrecomp;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Random;

final class SaveBackupsTest {
    private static int failed;
    private static File top;
    private static long clock = 1_790_000_000_000L;

    private static void check(boolean ok, String what) {
        System.out.println((ok ? "ok: " : "FAILED: ") + what);
        if (!ok) failed++;
    }

    private static File user(String name) {
        File u = new File(top, name + "/user");
        new File(u, "save").mkdirs();
        return u;
    }

    // As the game writes it, a minute after the last one.
    private static void save(File user, String name, int seed) throws IOException {
        byte[] b = new byte[name.startsWith("Slot") ? 235980 : 1128];
        new Random(seed).nextBytes(b);
        File f = new File(user, "save/" + name);
        Files.write(f.toPath(), b);
        f.setLastModified(clock += 60_000);
    }

    private static String all(File user) throws IOException {
        StringBuilder s = new StringBuilder();
        File[] kids = new File(user, "save").listFiles();
        java.util.Arrays.sort(kids);
        for (File k : kids) s.append(k.getName()).append(java.util.Arrays.hashCode(Files.readAllBytes(k.toPath()))).append(' ');
        return s.toString();
    }

    private static boolean fails(SaveBackups b, File from) {
        try {
            b.restore(from);
            return false;
        } catch (IOException e) {
            return true;
        }
    }

    private static boolean soon(SaveBackups b, int count) throws InterruptedException {
        for (int k = 0; k < 200 && b.list().size() != count; k++) Thread.sleep(20);
        return b.list().size() == count;
    }

    public static void main(String[] args) throws Exception {
        if (args.length > 0) {
            new SaveBackups(new File(args[0])).take();
            return;
        }
        top = Files.createTempDirectory("save_backups").toFile();

        File u = user("a");
        SaveBackups b = new SaveBackups(u);
        check(b.take() == null && b.list().isEmpty(), "nothing to keep without saves");
        save(u, "GameData", 1);
        check(b.take() == null, "nor without a slot");
        save(u, "SlotData_0", 2);
        String first = all(u);
        File one = b.take();
        check(one != null && SaveBackups.time(one).getTime() == clock, "a save is kept, named by when the game wrote it");
        check(b.take() == null, "once");
        save(u, "GameData", 3);
        check(b.take() == null, "what the game writes beside the slots makes no new one");

        save(u, "SlotData_1", 4);
        String third = all(u);
        check(b.take() != null && b.list().size() == 2, "a second slot does");
        b.restore(one);
        check(all(u).equals(first), "going back: every file is as it was, and the slot from later is gone");
        check(b.list().size() == 2, "what was there had a backup already");
        check(b.take() == null, "the restored saves have one too");
        check(!new File(u, "save_restore").exists() && new File(u, "save_backups").list().length == b.list().size(), "nothing is left lying around");
        b.restore(b.list().get(0));
        check(all(u).equals(third), "and forward again");

        save(u, "GameData", 5);
        String fourth = all(u);
        b.restore(one);
        check(b.list().size() == 3, "saves that differ only beside the slots are kept before going back");
        b.restore(b.list().get(0));
        check(all(u).equals(fourth), "and can be had back");

        File cut = b.list().get(0);
        try (RandomAccessFile r = new RandomAccessFile(cut, "rw")) { r.setLength(r.length() / 2); }
        check(fails(b, cut) && all(u).equals(fourth), "a backup that is cut off changes nothing");
        File bad = b.list().get(1);
        try (RandomAccessFile r = new RandomAccessFile(bad, "rw")) {
            r.seek(100_000);
            int x = r.read();
            r.seek(100_000);
            r.write(x ^ 1);
        }
        check(fails(b, bad) && all(u).equals(fourth), "nor does a damaged one");

        u = user("b");
        b = new SaveBackups(u);
        List<File> made = new ArrayList<>();
        for (int k = 0; k < SaveBackups.KEEP + 3; k++) {
            save(u, "SlotData_0", 100 + k);
            made.add(b.take());
        }
        List<File> newest = new ArrayList<>(made.subList(3, made.size()));
        Collections.reverse(newest);
        check(b.list().equals(newest), "the newest " + SaveBackups.KEEP + " stay");
        save(u, "SlotData_0", 200);
        File oldest = newest.get(newest.size() - 1);
        b.restore(oldest);
        check(oldest.exists() && b.list().size() == SaveBackups.KEEP, "the one that is restored is not pushed out");
        save(u, "SlotData_0", 201);
        new File(u, "save/SlotData_0").setLastModified(1_000_000_000_000L);
        File early = b.take();
        check(early != null && early.exists(), "nor is a new one, with a clock that was wrong");
        List<File> before = b.list();
        Files.write(new File(u, "save/SlotData_0").toPath(), new byte[0]);
        check(b.take() == null && b.list().equals(before), "an empty slot file is not kept");

        u = user("c");
        b = new SaveBackups(u);
        save(u, "SlotData_0", 1);
        SaveBackups.Watcher w = new SaveBackups.Watcher(b, s -> { }, 50, 50);
        w.start();
        check(soon(b, 1), "watching: a save from before is kept");
        save(u, "SlotData_0", 2);
        check(soon(b, 2), "and a new one");
        save(u, "SlotData_0", 3);
        w.end();
        w.join(5000);
        check(!w.isAlive() && b.list().size() == 3, "and one from just before the end");

        // Two installed versions with the same folder, at the same moment: two processes, so without the lock between them.
        u = user("d");
        save(u, "SlotData_0", 1);
        List<Process> two = new ArrayList<>();
        for (int k = 0; k < 4; k++)
            two.add(new ProcessBuilder(System.getProperty("java.home") + "/bin/java", "-cp", System.getProperty("java.class.path"),
                    SaveBackupsTest.class.getName(), u.getPath()).inheritIO().start());
        boolean fine = true;
        for (Process p : two) fine &= p.waitFor() == 0;
        b = new SaveBackups(u);
        String then = all(u);
        fine &= !b.list().isEmpty();
        for (File f : b.list()) {
            save(u, "SlotData_0", 9);
            b.restore(f);
            fine &= all(u).equals(then);
        }
        check(fine, "two apps at once leave only complete backups");

        System.out.println(failed == 0 ? "all passed" : failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
