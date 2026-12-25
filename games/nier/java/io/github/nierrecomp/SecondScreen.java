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
 * In the style of the pause screen, with what the runtime finds in the running game (Live): a map made of the
 * game's own map pictures, the player's items, and the buttons that record what the rest needs. It asks for the map at the screen's pace while
 * its tab is open, for the rest twice a second, and draws only when something changed.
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
        static final int CROSSED = 0xFFC0BBA5, CROSS = 0xFF8C8979;  // noMap()
        static final String[] TABS = {"MAP", "QUESTS", "ITEMS"};
        static final String[] BUTTONS = {null, "Record this screen", null};
        static final int[] COMMANDS = {0, Live.RECORD_SCREEN, 0};
        // The items' kinds, after live_scan.h's ItemKind; the last ones only when the player has any.
        static final String[] KINDS = {"RESTORE", "ENHANCE", "SUPPORT", "MATERIAL", "KEY ITEMS", "FISH", "OTHER"};

        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG),
                line = new Paint(Paint.ANTI_ALIAS_FLAG);
        private volatile int tab;
        private int stolen;
        private android.os.HandlerThread mapThread;
        private android.os.Handler mapHandler;
        private String state = "";
        private final Live.State live = new Live.State();
        private float scroll, downY, lastY;
        private boolean dragging;
        private static final int GROUND = 0xFF4F4A42;  // what the game has behind its maps
        // How much the map shows, in widths of the game's minimap. Two fingers change it, a double tap puts it back.
        static final float ACROSS = 1.6f, CLOSEST = 0.5f, WIDEST = 8;
        private final android.content.SharedPreferences kept;
        float across;
        private float span;        // between the two fingers, at the last event; 0: not zooming
        private boolean pinched;   // since the first finger came down: lifting them is no tap
        private long tapped = -1000;
        final Live.OwnMap own = new Live.OwnMap();
        final Live.Minimap minimap = new Live.Minimap();  // until there is one of our own
        private final Paint smooth = new Paint(Paint.FILTER_BITMAP_FLAG);
        private final android.graphics.RectF place = new android.graphics.RectF();

        Panel(Context c) {
            super(c);
            kept = c.getSharedPreferences("second_screen", Context.MODE_PRIVATE);
            across = Math.max(CLOSEST, Math.min(WIDEST, kept.getFloat("across", ACROSS)));
            text.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
            line.setStyle(Paint.Style.STROKE);
        }

        private final Runnable poll = new Runnable() {
            @Override
            public void run() {
                show(Live.read());
                postDelayed(this, 500);
            }
        };

        private final Runnable follow = new Runnable() {
            @Override
            public void run() {
                if (tab == 0 && (own.update() || !own.seen && minimap.update())) postInvalidate();
                mapHandler.postDelayed(this, tab == 0 ? 16 : 200);
            }
        };

        @Override
        protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            post(poll);
            mapThread = new android.os.HandlerThread("nier-map");
            mapThread.start();
            mapHandler = new android.os.Handler(mapThread.getLooper());
            mapHandler.post(follow);
        }

        @Override
        protected void onDetachedFromWindow() {
            removeCallbacks(poll);
            mapHandler.removeCallbacks(follow);
            mapThread.quit();
            super.onDetachedFromWindow();
        }

        void show(String now) {
            if (now.equals(state)) return;
            state = now;
            live.parse(now);
            fillRows();
            invalidate();
        }

        void pick(int k) {
            tab = k;
            chosen = null;
            scroll = 0;
            invalidate();
        }

        void stolen() {
            if (stolen++ == 0) Log.w(GameActivity.TAG, "second screen: controller input reached the panel, not the game");
            invalidate();
        }

        // Sizes follow the shorter side, so one layout fits a nearly place lower screen and a wide external one.
        private float u() { return Math.min(getWidth(), getHeight()) / 100f; }

        private float tabLeft(int k) { return 4 * u() + k * (getWidth() - 8 * u()) / TABS.length; }

        private float tabRight(int k) { return tabLeft(k + 1) - 2 * u(); }

        private float tabTop() { return 4 * u(); }

        private float tabBottom() { return 15 * u(); }

        private float listTop() { return 40 * u(); }

        private float listBottom() { return getHeight() - 18.5f * u(); }

        private float buttonTop() { return getHeight() - 17 * u(); }

        private float buttonBottom() { return getHeight() - 8 * u(); }

        private float buttonRight() { return (tab == 0 ? 36 : 50) * u(); }

        private static final float ROW = 8;

        private int kind = -1;  // the one shown, -1: all, each under its name
        private final java.util.ArrayList<String[]> rows = new java.util.ArrayList<>();  // Live.State.items, or {a kind's name}
        private String chosen;  // the number of the item that a second tap uses

        private void fillRows() {
            rows.clear();
            int last = -1;
            for (String[] item : live.items) {
                int k = Integer.parseInt(item[2]);
                if (kind >= 0 && k != kind) continue;
                if (kind < 0 && k != last) rows.add(new String[] {KINDS[k]});
                last = k;
                rows.add(item);
            }
            scroll = Math.max(0, Math.min(maxScroll(), scroll));
        }

        /** The kinds with a button: OTHER is for what the game's lists do not explain. */
        private int kinds() {
            for (String[] item : live.items) if (item[2].equals("6")) return KINDS.length;
            return KINDS.length - 1;
        }

        private float kindLeft(int k) { return 4 * u() + k * (getWidth() - 7 * u()) / (kinds() + 1); }

        private float itemsTop() { return 44 * u(); }

        private float maxScroll() {
            return Math.max(0, rows.size() * ROW * u() - (listBottom() - itemsTop()));
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            float y = e.getY();
            if (tab == 0 && pinch(e)) return true;
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    pinched = false;
                    downY = lastY = y;
                    dragging = false;
                    break;
                case MotionEvent.ACTION_MOVE:
                    if (Math.abs(y - downY) > 2 * u()) dragging = true;
                    if (dragging && tab == 2) {
                        scroll = Math.max(0, Math.min(maxScroll(), scroll + lastY - y));
                        invalidate();
                    }
                    lastY = y;
                    break;
                case MotionEvent.ACTION_UP:
                    if (!dragging && !pinched) tap(e.getX(), y);
                    break;
                default:
            }
            return true;
        }

        /** Two fingers on the map: what is between them grows and shrinks with their distance. */
        private boolean pinch(MotionEvent e) {
            int action = e.getActionMasked();
            if (e.getPointerCount() < 2 || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_CANCEL) {
                if (span > 0) kept.edit().putFloat("across", across).apply();
                span = 0;  // from the fingers that are left, at the next event
                return e.getPointerCount() > 1;
            }
            pinched = true;
            float now = (float) Math.hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1));
            now = Math.max(now, 4 * u());
            if (span > 0) {
                across = Math.max(CLOSEST, Math.min(WIDEST, across * span / now));
                invalidate();
            }
            span = now;
            return true;
        }

        private void tap(float x, float y) {
            if (y < tabBottom() + 3 * u()) {
                for (int k = 0; k < TABS.length; k++) if (x >= tabLeft(k) && x < tabLeft(k + 1)) pick(k);
            } else if (BUTTONS[tab] != null && y >= buttonTop() && y < buttonBottom() && x < buttonRight()) {
                Live.send(COMMANDS[tab]);
            } else if (tab == 2 && live.money != null && y >= 35 * u() && y < 43.5f * u()) {
                for (int k = 0; k <= kinds(); k++)
                    if (x >= kindLeft(k) && x < kindLeft(k + 1)) {
                        kind = k - 1;
                        chosen = null;
                        scroll = 0;
                        fillRows();
                        invalidate();
                    }
            } else if (tab == 2 && y >= itemsTop() && y < listBottom()) {
                int k = (int) ((y - itemsTop() + scroll) / (ROW * u()));
                String[] row = k >= 0 && k < rows.size() ? rows.get(k) : null;
                String id = row != null && row.length > 4 && row[4].equals("1") ? row[3] : null;
                if (id != null && id.equals(chosen)) {
                    Live.useItem(Integer.parseInt(id));
                    chosen = null;
                } else {
                    chosen = id;
                }
                invalidate();
            } else if (tab == 0 && place.contains(x, y)) {
                long now = android.os.SystemClock.uptimeMillis();
                if (now - tapped < 350) {
                    across = ACROSS;
                    kept.edit().putFloat("across", across).apply();
                    invalidate();
                }
                tapped = now;
            }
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

            if (tab != 0) {  // the map takes the title's place
                text.setTextSize(9 * u);
                text.setLetterSpacing(0.12f);
                text.setColor(BAR);
                c.drawText(TABS[tab], 4.8f * u, 33.8f * u, text);
                text.setColor(INK);
                c.drawText(TABS[tab], 4 * u, 33 * u, text);
            }

            text.setTextSize(4 * u);
            text.setLetterSpacing(0.04f);
            if (tab == 0) map(c);
            else if (tab == 1) lines(c, "Your quests will be shown here.", "To help find them, open the pause menu's",
                    "quest list, then press the button below.");
            else items(c);

            if (BUTTONS[tab] != null) {
                fill.setColor(INK);
                c.drawRect(4 * u, buttonTop(), buttonRight(), buttonBottom(), fill);
                text.setColor(PAPER);
                c.drawText(BUTTONS[tab], 7 * u, buttonTop() + 6 * u, text);
            }
            text.setColor(INK);
            text.setTextSize(3.2f * u);
            String s = stolen > 0 ? "Controller input taken from the game: " + stolen : live.status;
            if (tab == 0) label(c, s);
            else c.drawText(s, w - 4 * u - text.measureText(s), 33 * u, text);
        }

        /** The status in a corner of the map. */
        private void label(Canvas c, String s) {
            if (s.isEmpty()) return;
            float u = u(), bottom = place.bottom - 2 * u, left = place.left + 2 * u;
            fill.setColor(PAPER);
            c.drawRect(left, bottom - 6 * u, left + text.measureText(s) + 4 * u, bottom, fill);
            c.drawText(s, left + 2 * u, bottom - 1.9f * u, text);
        }

        private void lines(Canvas c, String... rows) {
            float y = listTop() + 5 * u();
            for (String row : rows) {
                c.drawText(row, 4 * u(), y, text);
                y += 6.5f * u();
            }
        }

        // The map in a frame like the game's, over the whole width.
        private void map(Canvas c) {
            float u = u(), left = 6 * u, top = 24 * u, right = getWidth() - left, bottom = getHeight() - 10 * u;
            place.set(left, top, right, bottom);
            Live.OwnMap.Quad[] quads = own.frame;
            android.graphics.Bitmap picture = own.seen ? null : minimap.picture;
            if (quads == null && picture == null) {
                noMap(c);
                return;
            }
            fill.setColor(BAR);
            c.drawRect(place, fill);
            if (quads != null) {
                fill.setColor(GROUND);
                c.drawRect(place, fill);
                c.save();
                c.clipRect(place);
                c.translate(place.centerX(), place.centerY());
                float scale = Math.min(place.width(), place.height()) / (228 * across);
                c.scale(scale, scale);
                for (Live.OwnMap.Quad q : quads) {
                    smooth.setAlpha(q.alpha);
                    c.drawBitmap(q.picture, q.place, smooth);
                }
                smooth.setAlpha(255);
                c.restore();
            } else if (picture != null) {
                float side = Math.min(place.width(), place.height()) / 2, x = place.centerX(), y = place.centerY();
                c.drawBitmap(picture, null, new android.graphics.RectF(x - side, y - side, x + side, y + side), smooth);
            }
            float m = 1.6f * u, s = 0.8f * u;
            line.setColor(INK);
            line.setStrokeWidth(0.4f * u);
            c.drawRect(left - m, top - m, right + m, bottom + m, line);
            fill.setColor(INK);
            for (int k = 0; k < 4; k++) {
                float x = k % 2 == 0 ? left - m : right + m, y = k < 2 ? top - m : bottom + m;
                c.drawRect(x - s, y - s, x + s, y + s, fill);
            }
        }

        /** What the game has for a save without a picture: crossed out, one of the lines broken where they meet. */
        private void noMap(Canvas c) {
            float m = 1.6f * u(), l = place.left - m, t = place.top - m, r = place.right + m, b = place.bottom + m;
            fill.setColor(CROSSED);
            c.drawRect(l, t, r, b, fill);
            line.setColor(CROSS);
            line.setStrokeWidth(0.3f * u());
            c.drawRect(l, t, r, b, line);
            c.drawLine(l, b, r, t, line);
            float x = (r - l) * 0.46f, y = (b - t) * 0.46f;
            c.drawLine(l, t, l + x, t + y, line);
            c.drawLine(r - x, b - y, r, b, line);
        }

        private void items(Canvas c) {
            float u = u(), w = getWidth();
            if (live.money == null) {
                lines(c, "Your items will be shown here once a save", "is loaded. This can take a minute.");
                return;
            }
            // The kinds, as many as the game's menu has, in one row.
            for (int k = 0; k <= kinds(); k++) {
                boolean on = k - 1 == kind;
                float left = kindLeft(k), right = kindLeft(k + 1) - u;
                fill.setColor(on ? INK : BAR);
                c.drawRect(left, 36 * u, right, 42 * u, fill);
                text.setColor(on ? PAPER : INK);
                String name = k == 0 ? "ALL" : KINDS[k - 1];
                text.setTextSize(2.9f * u);
                text.setTextSize(2.9f * u * Math.min(1, (right - left - 1.2f * u) / text.measureText(name)));
                c.drawText(name, (left + right - text.measureText(name)) / 2, 40 * u, text);
            }
            text.setColor(INK);
            text.setTextSize(4 * u);
            if (rows.isEmpty()) c.drawText("Nothing here.", 4 * u, itemsTop() + 5 * u, text);
            c.save();
            c.clipRect(0, itemsTop(), w, listBottom());
            float y = itemsTop() - scroll;
            for (String[] row : rows) {
                if (y > itemsTop() - ROW * u && y < listBottom()) {
                    if (row.length == 1) {
                        c.drawText(row[0], 4 * u, y + 5 * u, text);
                        line.setColor(INK);
                        line.setStrokeWidth(0.3f * u);
                        c.drawLine(4 * u, y + 6.5f * u, w - 4 * u, y + 6.5f * u, line);
                    } else {
                        boolean on = row[3].equals(chosen);
                        String right = on ? "TAP AGAIN TO USE   " + row[1] : row[1];
                        fill.setColor(on ? INK : BAR);
                        c.drawRect(4 * u, y, w - 4 * u, y + 6.8f * u, fill);
                        fill.setColor(on ? PAPER : INK);
                        text.setColor(on ? PAPER : INK);
                        c.drawRect(5.5f * u, y + 2.2f * u, 8 * u, y + 4.7f * u, fill);
                        c.drawText(row[0], 10 * u, y + 4.8f * u, text);
                        c.drawText(right, w - 6 * u - text.measureText(right), y + 4.8f * u, text);
                        text.setColor(INK);
                    }
                }
                y += ROW * u;
            }
            c.restore();
            String g = live.money + " G";
            c.drawText(g, w - 4 * u - text.measureText(g), buttonTop() + 6 * u, text);
        }
    }
}
