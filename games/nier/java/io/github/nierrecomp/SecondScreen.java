package io.github.nierrecomp;

import android.app.Presentation;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;

/**
 * The window on the second display (GameActivity). It never takes the focus: the controller's buttons and sticks go to
 * the focused window, which has to stay the game's while the player touches this one.
 *
 * For now a test panel in the style of the pause screen: tabs, and what each touch does. It draws only when something
 * changes, so it costs the game nothing while nobody touches it.
 */
final class SecondScreen extends Presentation {
    private Panel panel;

    SecondScreen(Context context, Display display) { super(context, display, THEME); }

    private static final int THEME = android.R.style.Theme_Material_NoActionBar_Fullscreen;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        setCancelable(false);
        panel = new Panel(getContext());
        panel.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        setContentView(panel);
    }

    // Controller input here would be input the game lost: counted and shown, so a test on a device tells.
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (panel != null && e.getAction() == KeyEvent.ACTION_DOWN) panel.stolen();
        return super.dispatchKeyEvent(e);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (panel != null) panel.stolen();
        return super.dispatchGenericMotionEvent(e);
    }

    static final class Panel extends View {
        static final int PAPER = 0xFFCDC8B0, BAR = 0xFFB4AF9A, INK = 0xFF4B4841, FAINT = 0x334B4841;
        static final String[] TABS = {"MAP", "QUESTS", "ITEMS"};

        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG),
                line = new Paint(Paint.ANTI_ALIAS_FLAG);
        private int tab, taps, stolen, fingers;
        private final float[] fx = new float[10], fy = new float[10];

        Panel(Context c) {
            super(c);
            text.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
            line.setStyle(Paint.Style.STROKE);
        }

        void stolen() {
            if (stolen++ == 0) Log.w(GameActivity.TAG, "second screen: controller input reached the panel, not the game");
            invalidate();
        }

        // Sizes follow the shorter side, so one layout fits a nearly square lower screen and a wide external one.
        private float u() { return Math.min(getWidth(), getHeight()) / 100f; }

        private float tabLeft(int k) { return 4 * u() + k * (getWidth() - 8 * u()) / TABS.length; }

        private float tabRight(int k) { return tabLeft(k + 1) - 2 * u(); }

        private float tabTop() { return 4 * u(); }

        private float tabBottom() { return 15 * u(); }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            int action = e.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
                float x = e.getX(e.getActionIndex()), y = e.getY(e.getActionIndex());
                taps++;
                if (y < tabBottom() + 3 * u())
                    for (int k = 0; k < TABS.length; k++) if (x >= tabLeft(k) && x < tabLeft(k + 1)) tab = k;
            }
            fingers = 0;
            if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL)
                for (int k = 0; k < e.getPointerCount() && fingers < fx.length; k++) {
                    if (action == MotionEvent.ACTION_POINTER_UP && k == e.getActionIndex()) continue;
                    fx[fingers] = e.getX(k);
                    fy[fingers++] = e.getY(k);
                }
            invalidate();
            return true;
        }

        private void ornament(Canvas c, float y, float down) {
            float u = u(), w = getWidth();
            line.setColor(INK);
            line.setStrokeWidth(0.3f * u);
            c.drawLine(0, y, w, y, line);
            fill.setColor(INK);
            for (float x = 4 * u; x < w - 3 * u; x += 9 * u) {
                c.drawCircle(x, y + down * 1.4f * u, 0.45f * u, fill);
                c.drawCircle(x + 1.6f * u, y + down * 1.4f * u, 0.45f * u, fill);
                c.drawCircle(x + 0.8f * u, y + down * 2.6f * u, 0.45f * u, fill);
            }
        }

        @Override
        protected void onDraw(Canvas c) {
            float u = u(), w = getWidth(), h = getHeight();
            c.drawColor(PAPER);
            line.setColor(FAINT);
            line.setStrokeWidth(0.15f * u);
            c.drawCircle(w * 0.1f, h * 0.35f, 38 * u, line);
            c.drawCircle(w * 0.95f, h * 0.9f, 30 * u, line);

            text.setTextSize(4.4f * u);
            text.setLetterSpacing(0.08f);
            float mid = (tabTop() + tabBottom()) / 2;
            for (int k = 0; k < TABS.length; k++) {
                boolean on = k == tab;
                fill.setColor(on ? INK : BAR);
                c.drawRect(tabLeft(k), tabTop(), tabRight(k), tabBottom(), fill);
                fill.setColor(on ? PAPER : INK);
                c.drawRect(tabLeft(k) + 2 * u, mid - 2 * u, tabLeft(k) + 6 * u, mid + 2 * u, fill);
                text.setColor(on ? PAPER : INK);
                c.drawText(TABS[k], tabLeft(k) + 8 * u, mid + 1.6f * u, text);
            }
            ornament(c, 18 * u, 1);
            ornament(c, h - 6 * u, 1);

            text.setTextSize(9 * u);
            text.setLetterSpacing(0.12f);
            text.setColor(BAR);
            c.drawText(TABS[tab], 4.8f * u, 33.8f * u, text);
            text.setColor(INK);
            c.drawText(TABS[tab], 4 * u, 33 * u, text);

            text.setTextSize(4 * u);
            text.setLetterSpacing(0.04f);
            String[] rows = {"Second screen test", "Screen: " + (int) w + " x " + (int) h, "Touches: " + taps,
                    "Fingers down: " + fingers,
                    stolen == 0 ? "Controller: stays with the game" : "Controller input taken from the game: " + stolen};
            float y = 40 * u;
            for (String row : rows) {
                fill.setColor(BAR);
                c.drawRect(4 * u, y, w - 4 * u, y + 7.5f * u, fill);
                fill.setColor(INK);
                c.drawRect(5.5f * u, y + 2.5f * u, 8 * u, y + 5 * u, fill);
                c.drawText(row, 10 * u, y + 5.2f * u, text);
                y += 9.5f * u;
            }

            line.setColor(INK);
            line.setStrokeWidth(0.5f * u);
            for (int k = 0; k < fingers; k++) {
                c.drawCircle(fx[k], fy[k], 7 * u, line);
                c.drawCircle(fx[k], fy[k], 1 * u, fill);
            }
        }
    }
}
