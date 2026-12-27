package io.github.nierrecomp;

import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;

/**
 * Words in capitals like those of the game's menu, drawn as strokes along the middle of its letters: no font of Android's
 * has their shapes. All words of one set have the same size: the one asked for, or as much smaller as the longest of them
 * needs, always in the proportions of the game's letters.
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
    Lettering(String[] names, float height, float width, float stroke, float gap) {
        this.stroke = stroke;
        this.gap = gap;
        float size = height / HEIGHT, half = stroke / 2;
        for (String name : names) size = Math.min(size, width / (length(name) + stroke));
        height = this.height = size * HEIGHT;
        Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
        pen.setStyle(Paint.Style.STROKE);
        pen.setStrokeWidth(stroke * size);
        pen.setStrokeMiter(20);  // the points of A, M, N and W go past the letter's height, and are cut there
        words = new Path[names.length];
        for (int k = 0; k < names.length; k++) {
            Path lines = new Path(), cut = new Path();
            float x = 0;
            for (char ch : names[k].toCharArray()) x += letter(lines, ch, x) + gap;
            Matrix m = new Matrix();
            m.setScale(size, size);
            m.postTranslate(half * size, -height);
            lines.transform(m);
            words[k] = new Path();
            pen.getFillPath(lines, words[k]);
            cut.addRect(-width, -height, 2 * width, 0, Path.Direction.CW);
            words[k].op(cut, Path.Op.INTERSECT);
        }
    }

    private float length(String name) {
        float x = -gap;
        for (char ch : name.toCharArray()) x += letter(new Path(), ch, 0) + gap;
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
            case 'D':
                line(p, x, 28, t, 0, t, 0, b, 28, b);
                p.cubicTo(x + 54, b, x + 68, 78, x + 68, 50);
                p.cubicTo(x + 68, 22, x + 54, t, x + 28, t);
                return 68;
            case 'E':
                line(p, x, 60, t, 0, t, 0, b, 60, b);
                line(p, x, 0, 48, 55, 48);
                return 58;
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
            default:
                throw new IllegalArgumentException("no letter " + ch);
        }
    }
}
