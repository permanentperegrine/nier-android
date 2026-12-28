package io.github.nierrecomp;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.ColorDrawable;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * What the launcher is made of, in the look of the game's menu that the second screen has too (SecondScreen.Panel, whose colours
 * and grid these are): the paper with its circles, the patterned line, the tabs, the large title and the bars.
 */
final class MenuLook {
    static final int PAPER = SecondScreen.Panel.PAPER, BAR = SecondScreen.Panel.BAR, INK = SecondScreen.Panel.INK,
            PICKED = SecondScreen.Panel.PICKED, FAINT = SecondScreen.Panel.FAINT;

    private MenuLook() {}

    /** Pixels for each dp: larger than the device's own on a tablet, whose screen would be mostly empty else. */
    static float unit(Context c) {
        android.util.DisplayMetrics m = c.getResources().getDisplayMetrics();
        float w = m.widthPixels / m.density, h = m.heightPixels / m.density;
        return m.density * Math.max(1, Math.min(1.6f, Math.min(w / 1000, h / 560)));
    }

    /** Text as large as `sp` says, and larger with unit(). */
    static TextView text(Context c, String s, float sp, int colour) {
        TextView v = new TextView(c);
        v.setText(s);
        v.setTextColor(colour);
        size(v, sp);
        v.setLetterSpacing(0.02f);
        return v;
    }

    private static void size(TextView v, float sp) {
        Context c = v.getContext();
        android.util.DisplayMetrics m = c.getResources().getDisplayMetrics();
        v.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, sp * m.scaledDensity * unit(c) / m.density);
    }

    /** Content on the paper, below the grid. It keeps clear of the system's bars and of a camera in the screen. */
    static FrameLayout page(Context c, final View content) {
        final FrameLayout page = new FrameLayout(c);
        page.addView(new Ground(c));
        page.addView(content);
        page.addView(new SecondScreen.Grid(c));
        page.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override
            public android.view.WindowInsets onApplyWindowInsets(View v, android.view.WindowInsets i) {
                int l = i.getSystemWindowInsetLeft(), t = i.getSystemWindowInsetTop(), r = i.getSystemWindowInsetRight(), b = i.getSystemWindowInsetBottom();
                android.view.DisplayCutout cut = i.getDisplayCutout();
                if (cut != null) {
                    l = Math.max(l, cut.getSafeInsetLeft());
                    t = Math.max(t, cut.getSafeInsetTop());
                    r = Math.max(r, cut.getSafeInsetRight());
                    b = Math.max(b, cut.getSafeInsetBottom());
                }
                content.setPadding(l, t, r, b);
                return i;
            }
        });
        return page;
    }

    /** A list that shows where it is, as long as there is more of it than fits. */
    static ScrollView scroll(Context c, View content) {
        ScrollView s = new ScrollView(c);
        s.addView(content);
        s.setScrollbarFadingEnabled(false);
        s.setScrollBarStyle(View.SCROLLBARS_OUTSIDE_OVERLAY);  // beside the bars
        s.setScrollBarSize(Math.round(3 * unit(c)));
        s.setVerticalScrollbarThumbDrawable(new ColorDrawable(INK));
        s.setVerticalScrollbarTrackDrawable(new ColorDrawable(BAR));
        s.setPadding(0, 0, Math.round(10 * unit(c)), 0);
        s.setFocusable(false);
        return s;
    }

    private static final class Ground extends View {
        private final Paint line = new Paint(Paint.ANTI_ALIAS_FLAG);

        Ground(Context c) {
            super(c);
            line.setStyle(Paint.Style.STROKE);
            line.setColor(FAINT);
            line.setStrokeWidth(unit(c));
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            c.drawColor(PAPER);
            c.drawCircle(w * 0.1f, h * 0.35f, h * 0.42f, line);
            c.drawCircle(w * 0.95f, h * 0.9f, h * 0.33f, line);
        }
    }

    /** The line with its dots, from edge to edge. */
    static final class Ornament extends View {
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float u;

        Ornament(Context c) {
            super(c);
            u = unit(c);
            fill.setColor(INK);
        }

        @Override
        protected void onMeasure(int w, int h) { setMeasuredDimension(MeasureSpec.getSize(w), Math.round(20 * u)); }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), r = 2.1f * u;
            c.drawRect(0, 0, w, 1.4f * u, fill);
            for (float x = 18 * u; x < w - 14 * u; x += 43 * u) {
                c.drawCircle(x, 7 * u, r, fill);
                c.drawCircle(x + 7.6f * u, 7 * u, r, fill);
                c.drawCircle(x + 3.8f * u, 12.6f * u, r, fill);
            }
        }
    }

    /** The tabs: as wide as their names need, and all of them on the screen. The open one reaches down to the line. */
    static final class Tabs extends LinearLayout {
        static final int TOP = 14, BOTTOM = 10;  // dp above a tab, and between one that is not open and the line
        private static final float SIZE = 13, SMALLEST = 8;
        private int fitted = -1;

        Tabs(Context c) { super(c); }

        TextView add(String name) {
            TextView v = new Tab(getContext(), name);
            addView(v, new LayoutParams(0, Math.round(56 * unit(getContext()))));
            return v;
        }

        void open(int which) {
            for (int k = 0; k < getChildCount(); k++) getChildAt(k).setSelected(k == which);
        }

        @Override
        protected void onMeasure(int w, int h) {
            int wide = MeasureSpec.getSize(w);
            if (wide != fitted) {
                fitted = wide;
                fit(wide);
            }
            super.onMeasure(w, h);
        }

        private void fit(int wide) {
            int n = getChildCount();
            float u = unit(getContext()), gap = 5 * u, room = wide - n * (Tab.LEFT + Tab.RIGHT + 1) * u - (n - 1) * gap, sum = 0;
            for (int k = 0; k < n; k++) {
                size((TextView) getChildAt(k), SIZE);
                sum += width(k);
            }
            float by = Math.max(SMALLEST / SIZE, Math.min(1, room / sum)), over = Math.max(0, room - sum * by) / n;
            for (int k = 0; k < n; k++) {
                size((TextView) getChildAt(k), SIZE * by);
                LayoutParams p = (LayoutParams) getChildAt(k).getLayoutParams();
                p.width = 0;
                p.weight = width(k) + over + (Tab.LEFT + Tab.RIGHT + 1) * u;
                p.leftMargin = k == 0 ? 0 : Math.round(gap);
            }
        }

        private float width(int k) {
            TextView v = (TextView) getChildAt(k);
            return v.getPaint().measureText(v.getText().toString());
        }
    }

    private static final class Tab extends TextView {
        static final int LEFT = 27, RIGHT = 6;  // dp beside the name; the mark is on the left
        private final Paint fill = new Paint();
        private final float u;

        Tab(Context c, String name) {
            super(c);
            u = unit(c);
            setText(name);
            setLetterSpacing(0.02f);
            setSingleLine();
            setEllipsize(TextUtils.TruncateAt.END);
            setGravity(Gravity.CENTER_VERTICAL);
            setPadding(Math.round(LEFT * u), Math.round(Tabs.TOP * u), Math.round(RIGHT * u), Math.round(Tabs.BOTTOM * u));
            setTextColor(INK);
            setFocusable(true);
            setDefaultFocusHighlightEnabled(false);
        }

        @Override
        public void setSelected(boolean on) {
            super.setSelected(on);
            setTextColor(on ? PAPER : INK);
            invalidate();
        }

        @Override
        protected void drawableStateChanged() {
            super.drawableStateChanged();
            invalidate();
        }

        @Override
        public void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo info) {
            super.onInitializeAccessibilityNodeInfo(info);
            info.setClassName("android.widget.TabWidget");
        }

        @Override
        protected void onDraw(Canvas c) {
            boolean on = isSelected();
            float top = Tabs.TOP * u, bottom = getHeight() - Tabs.BOTTOM * u, mid = (top + bottom) / 2, half = 5 * u;
            fill.setColor(on ? INK : isPressed() ? PICKED : BAR);
            c.drawRect(0, top, getWidth(), on ? getHeight() : bottom, fill);
            if (isFocused()) {
                fill.setColor(INK);
                c.drawRect(0, top - 4.5f * u, getWidth(), top - 3 * u, fill);
            }
            fill.setColor(on ? PAPER : INK);
            c.drawRect(9 * u, mid - half, 9 * u + 2 * half, mid + half, fill);
            super.onDraw(c);
        }
    }

    /** The large title with its shadow, in the game's letters where they have all that it needs. */
    static final class Title extends View {
        private static final float HEIGHT = 30, SHADOW = 0.18f;
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final float u;
        private String word = "";
        private Lettering letters;

        Title(Context c) {
            super(c);
            u = unit(c);
            fill.setLetterSpacing(0.12f);
        }

        void set(String name) {
            word = name.toUpperCase(java.util.Locale.getDefault());
            setContentDescription(name);
            letters = null;
            invalidate();
        }

        // With what is above a capital (an accent) and the shadow below.
        @Override
        protected void onMeasure(int w, int h) {
            setMeasuredDimension(MeasureSpec.getSize(w), Math.round((HEIGHT * (1 + SHADOW) + (Lettering.accented(word) ? 9 : 0) + 1) * u));
        }

        @Override
        protected void onDraw(Canvas c) {
            float shadow = HEIGHT * SHADOW * u, wide = getWidth() - shadow, foot = getHeight() - shadow - u;
            if (Lettering.has(word)) {
                if (letters == null) letters = new Lettering(new String[] {word}, HEIGHT * u, wide, 11, 50);
                c.translate(shadow, foot + shadow);
                fill.setColor(BAR);
                c.drawPath(letters.words[0], fill);
                c.translate(-shadow, -shadow);
                fill.setColor(INK);
                c.drawPath(letters.words[0], fill);
                return;
            }
            fill.setTextSize(HEIGHT * u);
            fill.setTextSize(HEIGHT * u * Math.min(1, wide / fill.measureText(word)));
            fill.setColor(BAR);
            c.drawText(word, shadow / 2, foot + shadow / 2, fill);
            fill.setColor(INK);
            c.drawText(word, 0, foot, fill);
        }
    }

    /**
     * A bar with a name and, at its right, a value: a setting, one of its choices or a button. Around the bar there is room for the
     * two thin lines of the one that is selected.
     */
    static final class Bar extends LinearLayout {
        static final int ROW = 0, CHOICE = 1, BUTTON = 2, STRONG = 3, HEAD = 4;
        static final float AROUND = 5;  // dp above and below
        private final int kind;
        private final float u;
        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        final TextView name, value;

        /** below: the value goes under the name, smaller. */
        Bar(Context c, int kind, float sp, float high) {
            super(c);
            this.kind = kind;
            u = unit(c);
            boolean below = kind == CHOICE, centred = kind == BUTTON || kind == STRONG;
            setWillNotDraw(false);
            setOrientation(below ? VERTICAL : HORIZONTAL);
            setGravity(below ? Gravity.CENTER_VERTICAL : centred ? Gravity.CENTER : Gravity.CENTER_VERTICAL);
            setMinimumHeight(Math.round((high + 2 * AROUND) * u));
            int side = Math.round(12 * u), edge = Math.round((AROUND + 3) * u);
            setPadding(centred ? side : Math.round(32 * u), edge, side, edge);
            name = text(c, "", sp, INK);
            value = text(c, "", below ? sp - 2.5f : sp, INK);
            if (below) {
                addView(name);
                addView(value);
            } else {
                addView(name, new LayoutParams(centred ? LayoutParams.WRAP_CONTENT : 0, LayoutParams.WRAP_CONTENT, centred ? 0 : 1));
                if (!centred) {
                    LayoutParams p = new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
                    p.leftMargin = side;
                    addView(value, p);
                    value.setGravity(Gravity.END);
                }
            }
            if (centred) name.setGravity(Gravity.CENTER);
            setFocusable(true);
            setClickable(true);
            setDefaultFocusHighlightEnabled(false);
            colours();
        }

        void set(String n, String v) {
            name.setText(n);
            value.setText(v);
            value.setVisibility(v.isEmpty() ? GONE : VISIBLE);
        }

        @Override
        protected void onMeasure(int w, int h) {
            if (kind == ROW) value.setMaxWidth(Math.round((MeasureSpec.getSize(w) - 44 * u) * 0.5f));  // a long one wraps, the name keeps half
            super.onMeasure(w, h);
        }

        @Override
        public void setSelected(boolean on) {
            super.setSelected(on);
            colours();
        }

        @Override
        protected void drawableStateChanged() {
            super.drawableStateChanged();
            if (name != null) colours();
        }

        private int back() {
            if (kind == HEAD) return isFocused() || isPressed() ? BAR : 0;
            if (kind == STRONG) return isPressed() ? PICKED : INK;
            if (isPressed()) return INK;
            if (isSelected()) return kind == CHOICE ? INK : PICKED;
            return kind == BUTTON && isFocused() ? PICKED : BAR;
        }

        private void colours() {
            int back = back(), front = back == BAR || back == 0 ? INK : PAPER;
            name.setTextColor(front);
            value.setTextColor(front);
            invalidate();
        }

        @Override
        public CharSequence getAccessibilityClassName() { return "android.widget.Button"; }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), top = AROUND * u, bottom = getHeight() - top, mid = (top + bottom) / 2, half = 5.5f * u, x = 11 * u;
            int back = back();
            fill.setStyle(Paint.Style.FILL);
            fill.setColor(back);
            if (back != 0) c.drawRect(0, top, w, bottom, fill);
            // Framed: the setting that the choices are of, and with a gamepad what it is on.
            if (isFocused() || kind == ROW && isSelected() && isInTouchMode()) {
                fill.setColor(INK);
                c.drawRect(0, 0.5f * u, w, 1.9f * u, fill);
                c.drawRect(0, getHeight() - 1.9f * u, w, getHeight() - 0.5f * u, fill);
            }
            fill.setColor(back == BAR || back == 0 ? INK : PAPER);
            if (kind == BUTTON || kind == STRONG) return;
            if (kind == HEAD) {  // an arrow: down when what is below it is shown
                android.graphics.Path p = new android.graphics.Path();
                if (isActivated()) {
                    p.moveTo(x, mid - half * 0.6f);
                    p.lineTo(x + 2 * half, mid - half * 0.6f);
                    p.lineTo(x + half, mid + half * 0.8f);
                } else {
                    p.moveTo(x + half * 0.4f, mid - half);
                    p.lineTo(x + half * 1.8f, mid);
                    p.lineTo(x + half * 0.4f, mid + half);
                }
                p.close();
                c.drawPath(p, fill);
                return;
            }
            if (kind == CHOICE && !isSelected()) {
                fill.setStyle(Paint.Style.STROKE);
                fill.setStrokeWidth(1.5f * u);
                float in = 0.75f * u;
                c.drawRect(x + in, mid - half + in, x + 2 * half - in, mid + half - in, fill);
            } else {
                c.drawRect(x, mid - half, x + 2 * half, mid + half, fill);
            }
        }
    }
}
