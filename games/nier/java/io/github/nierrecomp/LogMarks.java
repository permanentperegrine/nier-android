package io.github.nierrecomp;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;

/**
 * The moments the player marked (SecondScreen.Marker, "MARK 1: ..." in nx.log). The exported logs only hold the end of a
 * long nx.log, so its marks go in from all of it, and with the lines around them where the end no longer has those. What
 * the player changed in the menu meanwhile (GameMenu, "SETTING: ...") goes in between them, in order.
 */
final class LogMarks {
    static final String START = "MARK ", SETTING = "SETTING: ";
    private static final int BEFORE = 150, AFTER = 30, LINE = 400;  // the log writes some 12 lines a second

    private LogMarks() {}

    /** The marks of a log of which the last `tail` bytes are exported anyway; "" when there are none. */
    static String of(File log, long tail) throws IOException {
        long cut = log.length() - tail, at = 0;
        StringBuilder marks = new StringBuilder(), around = new StringBuilder();
        ArrayDeque<String> before = new ArrayDeque<>();
        int after = 0;
        // One byte is one character here, so the lengths are the file's.
        try (BufferedReader r = new BufferedReader(
                new InputStreamReader(new FileInputStream(log), StandardCharsets.ISO_8859_1), 1 << 16)) {
            for (String line; (line = r.readLine()) != null; ) {
                boolean gone = at < cut;
                at += line.length() + 1;
                boolean mark = line.startsWith(START);
                if (line.startsWith(SETTING)) marks.append(line).append('\n');
                if (!mark && !gone && after == 0) continue;
                String s = line.length() > LINE ? line.substring(0, LINE) + "..." : line;
                if (mark) {
                    marks.append(line).append('\n');
                    if (gone && after == 0) {
                        around.append("...\n");
                        for (String b : before) around.append(b).append('\n');
                        before.clear();
                    }
                    if (gone) after = AFTER;
                }
                if (after > 0) {
                    around.append(s).append('\n');
                    if (!mark) after--;
                } else if (gone) {
                    before.add(s);
                    if (before.size() > BEFORE) before.remove();
                }
            }
        }
        if (marks.length() == 0) return "";
        if (around.length() > 0) marks.append("-- the lines around those that are not in the part of the log below\n").append(around);
        return marks.toString();
    }
}
