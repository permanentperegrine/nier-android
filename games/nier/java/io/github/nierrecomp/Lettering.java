package io.github.nierrecomp;

import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;

/**
 * Words in capitals like those of the game's menu, drawn as strokes along the middle of its letters: no font of Android's
 * has their shapes. A to Z with the accents of the launcher's languages, spaces, colons, apostrophes and points; those that the game's menu does
 * not show are made to match. All words of one set have the same size: the one asked for, or as much smaller as the longest of them
 * needs, always in the proportions of the game's letters. When a word has other letters (Japanese, Korean, Chinese), all words of
 * the set are in Android's font.
 */
final class Lettering {
    private static final float HEIGHT = 100;  // of a capital, in the units of letter()
    private final float stroke, gap;

    /** One outline for each word, ready to be filled: from x = 0, y = 0 being the foot of the letters. */
    final Path[] words;
    final float height;  // of the letters

    /**
     * @param height what the letters may have, @param width what no word may exceed
     * @param stroke how thick the strokes are, @param gap between the middles of two letters' strokes: of a letter 100 high
     */
    Lettering(String[] names, float height, float width, float stroke, float gap) { this(names, height, same(width, names.length), stroke, gap); }

    /** The same with a width for each word. */
    Lettering(String[] names, float height, float[] widths, float stroke, float gap) {
        this.stroke = stroke;
        this.gap = gap;
        for (String name : names)
            if (!has(name)) {
                words = inFont(names, height, widths);
                this.height = height;
                return;
            }
        float size = height / HEIGHT, half = stroke / 2, width = 0;
        for (int k = 0; k < names.length; k++) {
            size = Math.min(size, widths[k] / (length(names[k]) + stroke));
            width = Math.max(width, widths[k]);
        }
        height = this.height = size * HEIGHT;
        Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
        pen.setStyle(Paint.Style.STROKE);
        pen.setStrokeWidth(stroke * size);
        pen.setStrokeMiter(20);  // the points of A, M, N and W go past the letter's height, and are cut there
        words = new Path[names.length];
        for (int k = 0; k < names.length; k++) {
            Path lines = new Path(), marks = new Path(), cut = new Path();
            float x = 0, from = 0, wide = 0;
            for (char ch : apart(names[k]).toCharArray()) {
                if (mark(marks, ch, from + wide / 2)) continue;
                from = x;
                wide = letter(lines, ch, x);
                x += wide + gap;
            }
            Matrix m = new Matrix();
            m.setScale(size, size);
            m.postTranslate(half * size, -height);
            lines.transform(m);
            words[k] = new Path();
            pen.getFillPath(lines, words[k]);
            cut.addRect(-width, -height, 2 * width, 0, Path.Direction.CW);
            words[k].op(cut, Path.Op.INTERSECT);
            if (marks.isEmpty()) continue;
            marks.transform(m);
            Path accents = new Path();
            pen.getFillPath(marks, accents);
            words[k].op(accents, Path.Op.UNION);
        }
    }

    private static float[] same(float width, int n) {
        float[] out = new float[n];
        java.util.Arrays.fill(out, width);
        return out;
    }

    // Their signs fill more of a line than capitals and have more strokes: larger, with the same middle.
    private static Path[] inFont(String[] names, float height, float[] widths) {
        Paint font = new Paint(Paint.ANTI_ALIAS_FLAG);
        float size = 1.35f * height;
        font.setTextSize(size);
        for (int k = 0; k < names.length; k++) size = Math.min(size, 1.35f * height * widths[k] / Math.max(1, font.measureText(names[k])));
        font.setTextSize(size);
        Path[] out = new Path[names.length];
        for (int k = 0; k < names.length; k++) {
            out[k] = new Path();
            font.getTextPath(names[k], 0, names[k].length(), 0, 0.38f * size - height / 2, out[k]);
        }
        return out;
    }

    private static final String LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ: '.", MARKS = "\u0300\u0301\u0302\u0303\u0308\u0327";

    // Accents as characters of their own, after their letter.
    private static String apart(String name) { return java.text.Normalizer.normalize(name, java.text.Normalizer.Form.NFD); }

    /** Whether there is a shape for all of it. */
    static boolean has(String name) {
        for (char ch : apart(name).toCharArray()) if (LETTERS.indexOf(ch) < 0 && MARKS.indexOf(ch) < 0) return false;
        return true;
    }

    /** Whether something of it is above the letters' height. */
    static boolean accented(String name) {
        for (char ch : apart(name).toCharArray()) if (MARKS.indexOf(ch) >= 0 && ch != '\u0327') return true;
        return false;
    }

    /** Adds an accent to the letter whose middle is at x; false: it is a letter. */
    private static boolean mark(Path p, char ch, float x) {
        switch (ch) {
            case '\u0300':
                line(p, x, -16, -30, 8, -12);
                return true;
            case '\u0301':
                line(p, x, 16, -30, -8, -12);
                return true;
            case '\u0302':
                line(p, x, -20, -12, 0, -27, 20, -12);
                return true;
            case '\u0303':
                p.moveTo(x - 22, -14);
                p.cubicTo(x - 10, -34, x + 10, -4, x + 22, -24);
                return true;
            case '\u0308':
                line(p, x, -17, -25, -17, -13);
                line(p, x, 17, -25, 17, -13);
                return true;
            case '\u0327':
                line(p, x, 4, 98, -4, 116);
                return true;
            default:
                return false;
        }
    }

    private float length(String name) {
        float x = -gap;
        for (char ch : apart(name).toCharArray()) if (MARKS.indexOf(ch) < 0) x += letter(new Path(), ch, 0) + gap;
        return x;
    }

    private static void line(Path p, float x, float... points) {
        p.moveTo(x + points[0], points[1]);
        for (int k = 2; k < points.length; k += 2) p.lineTo(x + points[k], points[k + 1]);
    }

    /** Adds a letter whose first stroke's middle is at x, and returns how far its last one is from there. */
    private float letter(Path p, char ch, float x) {
        final float t = stroke / 2, b = HEIGHT - t;  // the middle of a stroke along the top, and along the bottom
        switch (ch) {
            case 'A':
                line(p, x, -5, 113, 40, 0, 85, 113);
                line(p, x, 12, 67, 68, 67);
                return 80;
            case 'B':
                line(p, x, 32, 48, 0, 48, 0, t, 30, t);
                p.cubicTo(x + 48, t, x + 56, 15, x + 56, 27);
                p.cubicTo(x + 56, 40, x + 48, 48, x + 32, 48);
                p.cubicTo(x + 52, 48, x + 62, 57, x + 62, 71);
                p.cubicTo(x + 62, 86, x + 52, b, x + 32, b);
                p.lineTo(x, b);
                p.lineTo(x, 40);
                return 62;
            case 'C':
            case 'G':
                p.moveTo(x + 78, 27);
                p.cubicTo(x + 70, 12, x + 58, t, x + 44, t);
                p.cubicTo(x + 16, t, x, 25, x, 50);
                p.cubicTo(x, 75, x + 16, b, x + 44, b);
                if (ch == 'G') {
                    p.cubicTo(x + 62, b, x + 78, 84, x + 78, 54);
                    p.lineTo(x + 46, 54);
                } else {
                    p.cubicTo(x + 58, b, x + 70, 88, x + 78, 73);
                }
                return 78;
            case 'D':
                line(p, x, 28, t, 0, t, 0, b, 28, b);
                p.cubicTo(x + 54, b, x + 68, 78, x + 68, 50);
                p.cubicTo(x + 68, 22, x + 54, t, x + 28, t);
                return 68;
            case 'E':
                line(p, x, 60, t, 0, t, 0, b, 60, b);
                line(p, x, 0, 48, 55, 48);
                return 58;
            case 'F':
                line(p, x, 60, t, 0, t, 0, 100);
                line(p, x, 0, 48, 52, 48);
                return 54;
            case 'H':
                line(p, x, 0, 0, 0, 100);
                line(p, x, 70, 0, 70, 100);
                line(p, x, 0, 48, 70, 48);
                return 70;
            case 'J':
                p.moveTo(x + 48, 0);
                p.lineTo(x + 48, 66);
                p.cubicTo(x + 48, 86, x + 40, b, x + 24, b);
                p.cubicTo(x + 9, b, x, 86, x, 70);
                return 48;
            case 'I':
                line(p, x, 0, 0, 0, 100);
                return 0;
            case 'K':
                line(p, x, 0, 0, 0, 100);
                line(p, x, 71, -10, 0, 68);
                line(p, x, 24, 42, 73, 110);
                return 64;
            case 'L':
                line(p, x, 0, 0, 0, b, 55, b);
                return 52;
            case 'M':
                line(p, x, 0, 110, 0, 0, 42, 100, 84, 0, 84, 110);
                return 84;
            case 'N':
                line(p, x, 0, 110, 0, 0, 70, 100, 70, -10);
                return 70;
            case 'O':
            case 'Q':
                p.addOval(x, t, x + 86, b, Path.Direction.CW);
                if (ch == 'Q') line(p, x, 52, 68, 88, 102);
                return 86;
            case 'P':
                line(p, x, 0, 100, 0, t, 32, t);
                p.cubicTo(x + 50, t, x + 60, 16, x + 60, 31);
                p.cubicTo(x + 60, 46, x + 50, 56, x + 32, 56);
                p.lineTo(x, 56);
                return 60;
            case 'R':
                line(p, x, 0, 100, 0, t, 32, t);
                p.cubicTo(x + 50, t, x + 60, 16, x + 60, 31);
                p.cubicTo(x + 60, 46, x + 50, 56, x + 32, 56);
                p.lineTo(x, 56);
                line(p, x, 32, 56, 66, 112);
                return 62;
            case 'S':
                p.moveTo(x + 61, 30);
                p.cubicTo(x + 60, 14, x + 49, t, x + 32, t);
                p.cubicTo(x + 14, t, x + 3, 14, x + 3, 26);
                p.cubicTo(x + 3, 41, x + 15, 45, x + 32, 49);
                p.cubicTo(x + 52, 54, x + 64, 58, x + 64, 73);
                p.cubicTo(x + 64, 87, x + 51, b, x + 33, b);
                p.cubicTo(x + 13, b, x + 1, 86, x, 68);
                return 64;
            case 'T':
                line(p, x, -3, t, 71, t);
                line(p, x, 34, t, 34, 100);
                return 68;
            case 'U':
                p.moveTo(x, 0);
                p.lineTo(x, 60);
                p.cubicTo(x, 83, x + 13, b, x + 35, b);
                p.cubicTo(x + 57, b, x + 70, 83, x + 70, 60);
                p.lineTo(x + 70, 0);
                return 70;
            case 'W':
                line(p, x, -5, -13, 27, 100, 57, 0, 87, 100, 119, -13);
                return 114;
            case 'V':
                line(p, x, -5, -13, 38, 100, 81, -13);
                return 76;
            case 'X':
                line(p, x, -4, -10, 74, 110);
                line(p, x, 74, -10, -4, 110);
                return 70;
            case 'Y':
                line(p, x, -5, -10, 35, 52, 75, -10);
                line(p, x, 35, 50, 35, 100);
                return 70;
            case 'Z':
                line(p, x, 0, t, 62, t, 0, b, 64, b);
                return 62;
            case ':':
                line(p, x, 0, 26, 0, 40);
                line(p, x, 0, 78, 0, 92);
                return 0;
            case '\'':
                line(p, x, 0, 0, 0, 28);
                return 0;
            case '.':
                line(p, x, 0, 87, 0, 100);
                return 0;
            case ' ':
                return 20;
            default:
                throw new IllegalArgumentException("no letter " + ch);
        }
    }
}
