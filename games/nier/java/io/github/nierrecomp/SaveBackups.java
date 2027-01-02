package io.github.nierrecomp;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.text.ParseException;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.Date;
import java.util.Enumeration;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.TreeMap;
import java.util.regex.Pattern;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * The last saves, kept without being asked: after the game wrote a slot, the whole save folder goes into a ZIP in
 * user/save_backups, named by when the game saved. The newest KEEP stay. They are made like an export, so the Import button takes
 * them too. The game's screen looks for new saves while it is open (Watcher), and the launcher once when it is shown, for a
 * save from just before the app was closed. No Android in here (tests/save_backups_test.java).
 */
final class SaveBackups {
    static final int KEEP = 10;
    private static final int MOST = 64 << 20;  // bytes in the save folder, which has about 1 MB: more is not the game's
    private static final Pattern SLOT = Pattern.compile("SlotData_\\d+", Pattern.CASE_INSENSITIVE);
    private static final Pattern NAME = Pattern.compile("NieR-saves-\\d{8}-\\d{6}\\.zip");
    private static final Object LOCK = new Object();  // the launcher and the game's screen are in one process

    private final File user, saves, dir;

    /** `user`: the folder that has the game's save folder. */
    SaveBackups(File user) {
        this.user = user;
        saves = new File(user, "save");
        dir = new File(user, "save_backups");
    }

    private static SimpleDateFormat format() { return new SimpleDateFormat("'NieR-saves-'yyyyMMdd-HHmmss'.zip'", Locale.US); }

    /** When the game wrote what is in this backup. */
    static Date time(File backup) {
        try {
            return format().parse(backup.getName());
        } catch (ParseException e) {
            return new Date(backup.lastModified());
        }
    }

    /** The backups, the newest first. */
    List<File> list() {
        List<File> all = new ArrayList<>();
        File[] kids = dir.listFiles();
        if (kids != null) for (File k : kids) if (NAME.matcher(k.getName()).matches()) all.add(k);
        Collections.sort(all, new Comparator<File>() {
            @Override
            public int compare(File a, File b) { return b.getName().compareTo(a.getName()); }
        });
        return all;
    }

    // ---- what is in the save folder, and in a backup ----

    private static void files(File at, String path, Map<String, File> out) {
        File[] kids = at.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            if (k.isDirectory()) files(k, path + k.getName() + "/", out);
            else out.put(path + k.getName(), k);
        }
    }

    private Map<String, File> files() {
        Map<String, File> out = new TreeMap<>();
        files(saves, "", out);
        return out;
    }

    /** Changes when the game writes a save. */
    String state() {
        StringBuilder s = new StringBuilder();
        for (Map.Entry<String, File> f : files().entrySet())
            s.append(f.getKey()).append(' ').append(f.getValue().length()).append(' ').append(f.getValue().lastModified()).append('\n');
        return s.toString();
    }

    private static byte[] read(InputStream in, int most) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[1 << 16];
        for (int n; (n = in.read(buf)) > 0; ) {
            if (out.size() + n > most) throw new IOException("too big for a save");
            out.write(buf, 0, n);
        }
        return out.toByteArray();
    }

    // Every file, or an IOException when the game wrote meanwhile.
    private Map<String, byte[]> current() throws IOException {
        String before = state();
        Map<String, byte[]> out = new TreeMap<>();
        int left = MOST;
        for (Map.Entry<String, File> f : files().entrySet()) {
            try (InputStream in = new FileInputStream(f.getValue())) {
                byte[] b = read(in, left);
                left -= b.length;
                out.put(f.getKey(), b);
            }
        }
        if (!before.equals(state())) throw new IOException("the saves changed while they were read");
        return out;
    }

    private static String mark(long size, long crc) { return size + " " + Long.toHexString(crc); }

    private static Map<String, String> marks(Map<String, byte[]> files, boolean slotsOnly) {
        Map<String, String> out = new TreeMap<>();
        for (Map.Entry<String, byte[]> f : files.entrySet()) {
            if (slotsOnly && !SLOT.matcher(f.getKey()).matches()) continue;
            CRC32 crc = new CRC32();
            crc.update(f.getValue());
            out.put(f.getKey(), mark(f.getValue().length, crc.getValue()));
        }
        return out;
    }

    // From the ZIP's list of files; null when it cannot be read.
    private static Map<String, String> marks(File backup, boolean slotsOnly) {
        Map<String, String> out = new TreeMap<>();
        try (ZipFile z = new ZipFile(backup)) {
            for (Enumeration<? extends ZipEntry> all = z.entries(); all.hasMoreElements(); ) {
                ZipEntry e = all.nextElement();
                String name = e.getName().startsWith("save/") ? e.getName().substring(5) : e.getName();
                if (!slotsOnly || SLOT.matcher(name).matches()) out.put(name, mark(e.getSize(), e.getCrc()));
            }
        } catch (IOException | RuntimeException e) {
            return null;
        }
        return out;
    }

    // ---- making one ----

    /** Keeps the saves when a slot has something that no backup has. The new backup, or null. */
    File take() throws IOException {
        synchronized (LOCK) {
            Map<String, byte[]> now = current();
            Map<String, String> slots = marks(now, true);
            if (slots.isEmpty()) return null;
            for (Map.Entry<String, byte[]> f : now.entrySet())
                if (slots.containsKey(f.getKey()) && f.getValue().length == 0) return null;  // cut off: it must not push out a good one
            return add(now, true, null);
        }
    }

    private File add(Map<String, byte[]> now, boolean slotsOnly, File spared) throws IOException {
        Map<String, String> marks = marks(now, slotsOnly);
        for (File b : list()) if (marks.equals(marks(b, slotsOnly))) return null;
        long when = 0;
        for (Map.Entry<String, File> f : files().entrySet())
            if (SLOT.matcher(f.getKey()).matches()) when = Math.max(when, f.getValue().lastModified());
        if (when == 0) when = System.currentTimeMillis();
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("cannot make " + dir);
        File out;
        while ((out = new File(dir, format().format(new Date(when)))).exists()) when += 1000;
        // Under another name until it is complete: one of its own, as another installed version may be making one here too.
        File[] kids = dir.listFiles();
        if (kids != null) for (File k : kids)  // left by an app that was closed meanwhile
            if (k.getName().endsWith(".part") && Math.abs(System.currentTimeMillis() - k.lastModified()) > 600_000) k.delete();
        File part = File.createTempFile("save", ".part", dir);
        try (FileOutputStream file = new FileOutputStream(part)) {
            ZipOutputStream z = new ZipOutputStream(file);
            for (Map.Entry<String, byte[]> f : now.entrySet()) {
                z.putNextEntry(new ZipEntry("save/" + f.getKey()));
                z.write(f.getValue());
                z.closeEntry();
            }
            z.finish();
            z.flush();
            file.getFD().sync();
        }
        Files.move(part.toPath(), out.toPath(), StandardCopyOption.REPLACE_EXISTING);
        List<File> all = list();
        int over = all.size() - KEEP;
        for (int k = all.size() - 1; k >= 0 && over > 0; k--) {
            if (all.get(k).equals(out) || all.get(k).equals(spared)) continue;  // whatever the clock said
            if (all.get(k).delete()) over--;
        }
        return out;
    }

    // ---- going back to one ----

    /**
     * Makes the save folder what it was in this backup. What is there now is kept as a backup first, unless one has it. The backup
     * is read to its end before anything changes.
     */
    void restore(File backup) throws IOException {
        synchronized (LOCK) {
            Map<String, byte[]> then = new TreeMap<>();
            int left = MOST;
            boolean slot = false;
            try (ZipInputStream z = new ZipInputStream(new FileInputStream(backup))) {
                for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                    if (e.isDirectory()) continue;
                    String name = e.getName();
                    if (!name.startsWith("save/") || name.contains("..") || name.contains("\\")) throw new IOException("not a backup: " + name);
                    byte[] b = read(z, left);  // checks its CRC
                    left -= b.length;
                    then.put(name.substring(5), b);
                    slot |= SLOT.matcher(name.substring(5)).matches();
                }
            }
            if (!slot || !marks(then, false).equals(marks(backup, false))) throw new IOException("the backup is damaged");
            Map<String, byte[]> now = current();
            if (!now.isEmpty()) add(now, false, backup);

            File fresh = new File(user, "save_restore");  // all of it is on the disk before the first one is replaced
            for (Map.Entry<String, byte[]> f : then.entrySet()) {
                File to = new File(fresh, f.getKey());
                Files.createDirectories(to.getParentFile().toPath());
                try (FileOutputStream out = new FileOutputStream(to)) {
                    out.write(f.getValue());
                    out.getFD().sync();
                }
            }
            for (String name : then.keySet()) {
                File to = new File(saves, name);
                Files.createDirectories(to.getParentFile().toPath());
                Files.move(new File(fresh, name).toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
            }
            java.util.TreeSet<String> stay = new java.util.TreeSet<>(String.CASE_INSENSITIVE_ORDER);  // as the shared storage has it
            stay.addAll(then.keySet());
            for (String name : now.keySet()) if (!stay.contains(name)) Files.deleteIfExists(new File(saves, name).toPath());
            deleteEmpty(fresh);
        }
    }

    private static void deleteEmpty(File at) {
        File[] kids = at.listFiles();
        if (kids != null) for (File k : kids) if (k.isDirectory()) deleteEmpty(k);
        at.delete();
    }

    // ---- while the game is open ----

    interface Told {
        void line(String s);
    }

    /** Looks every few seconds whether the game saved, and keeps the saves once it is done writing. */
    static final class Watcher extends Thread {
        private final SaveBackups backups;
        private final Told told;
        private final long idle, settle;  // ms between two looks, and until what was written counts as complete
        private String last, done;
        private boolean ending;

        Watcher(SaveBackups backups, Told told, long idle, long settle) {
            super("save backups");
            this.backups = backups;
            this.told = told;
            this.idle = idle;
            this.settle = settle;
            setPriority(MIN_PRIORITY);
        }

        /** The last look, and the end after it. Does not wait for it. */
        synchronized void end() {
            ending = true;
            notifyAll();
        }

        // False: the game may still be writing.
        private boolean look() {
            String now = backups.state();
            if (now.equals(done)) return true;
            if (!now.equals(last)) {
                last = now;
                return false;
            }
            done = now;  // also when it fails: told once, and tried again after the next save
            try {
                File made = backups.take();
                if (made != null) told.line("save backup: " + made.getName());
            } catch (IOException | RuntimeException e) {
                told.line("save backup: failed, " + e);
            }
            return true;
        }

        @Override
        public void run() {
            while (true) {
                boolean settled = look();
                synchronized (this) {
                    if (settled && ending) return;
                    try {
                        wait(settled ? idle : settle);
                    } catch (InterruptedException e) {
                        return;
                    }
                }
            }
        }
    }
}
