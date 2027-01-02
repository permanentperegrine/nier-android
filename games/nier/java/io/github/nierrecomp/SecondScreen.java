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
 * game's own map pictures, the player's items and quests. It asks for the map at the screen's pace while
 * its tab is open, for the rest twice a second, and draws only when something changed.
 */
final class SecondScreen extends Presentation {
    // In the language of the game's texts, whose names are beside these.
    private static String t(String spanish, String english) { return Lang.game(spanish, english); }

    private static String f(String spanish, String english, Object... args) {
        return String.format(java.util.Locale.ROOT, t(spanish, english), args);
    }

    private Panel panel;
    private Veil veil;
    private Logo logo;
    private Grid grid;
    private Marker marker;
    private boolean shortcut;  // the touch began on one of the buttons beside the map
    Runnable whenBack;  // Back, should it come here and not to the game's window; null: it does nothing

    // Android's Back gesture on this screen: it takes a touch at the left or right edge from us, and Back follows.
    private static final long BACK = 3000;  // ms; it follows when the finger leaves
    private boolean atEdge;  // the touch began there, and no Back has come of it
    private long ended;      // when it was taken from us, 0: not yet

    /** Whether a Back that comes now is from a swipe on this screen, which is not for the menu. Once for each swipe. */
    boolean tookBack() {
        boolean ours = atEdge && (ended == 0 || android.os.SystemClock.uptimeMillis() - ended < BACK);
        if (ours) atEdge = false;
        return ours;
    }

    private void watchEdges(MotionEvent e) {
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            float strip = 40 * getContext().getResources().getDisplayMetrics().density;
            atEdge = e.getX() < strip || e.getX() >= panel.getWidth() - strip;
            ended = 0;
        } else if (action == MotionEvent.ACTION_UP) {
            atEdge = false;  // an ordinary touch
        } else if (action == MotionEvent.ACTION_CANCEL) {
            ended = android.os.SystemClock.uptimeMillis();
        }
    }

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
        veil = new Veil(getContext());
        veil.setAlpha(0);
        panel.whenPaused = new Runnable() {
            @Override
            public void run() { pause(panel.paused); }
        };
        panel.whenSaid = new Runnable() {
            @Override
            public void run() { veil.say(panel.live.status); }
        };
        android.widget.FrameLayout both = new android.widget.FrameLayout(getContext());
        both.addView(panel);
        logo = new Logo(getContext());
        both.addView(logo);
        panel.whenIdle = new Runnable() {
            @Override
            public void run() { idle(panel.idle, panel.logo); }
        };
        grid = new Grid(getContext());
        both.addView(grid);  // over everything but the veil, which has a stronger one
        both.addView(veil);
        marker = new Marker(getContext());
        both.addView(marker);  // over all of them: it works everywhere
        setContentView(both);
    }

    /** The logo over the panel, also before there is one to show: then only the menu's paper. No touches meanwhile. */
    private void idle(boolean on, android.graphics.Bitmap picture) {
        logo.show(picture);
        if (on == logo.on) return;
        if (on) panel.letGo();
        logo.fade(on);
    }

    /** The look that the game's own picture has while it is paused, and no touches: an item could be used in two places. */
    private void pause(boolean on) {
        if (on) panel.letGo();
        if (android.os.Build.VERSION.SDK_INT >= 31) {
            float r = 0.8f * panel.u();
            panel.setRenderEffect(on && r > 0
                    ? android.graphics.RenderEffect.createBlurEffect(r, r, android.graphics.Shader.TileMode.CLAMP) : null);
        }
        veil.animate().alpha(on ? 1 : 0).setDuration(150);
        grid.animate().alpha(on ? 0 : 1).setDuration(150);
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent e) {
        watchEdges(e);
        // During a performance test, a finger held anywhere, whatever is shown, marks the moment in the log. The rest
        // of that touch is no tap. Not on the buttons beside the map, where holding means something else.
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN) shortcut = panel.onShortcuts(e.getX(), e.getY());
        if (!shortcut && marker.touch(e)) {
            if (!marker.ended) {
                marker.ended = true;
                MotionEvent end = MotionEvent.obtain(e);
                end.setAction(MotionEvent.ACTION_CANCEL);
                super.dispatchTouchEvent(end);
                end.recycle();
            }
            return true;
        }
        if (logo.covers() || panel.paused) return true;
        return super.dispatchTouchEvent(e);
    }

    // Controller input here would be input the game lost: counted and shown, so a test on a device tells.
    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK && whenBack != null) {
            if (e.getAction() == KeyEvent.ACTION_UP && !e.isCanceled() && !tookBack()) whenBack.run();
            return true;
        }
        if (panel != null && e.getAction() == KeyEvent.ACTION_DOWN) panel.stolen();
        return super.dispatchKeyEvent(e);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (panel != null) panel.stolen();
        return super.dispatchGenericMotionEvent(e);
    }

    /**
     * While a performance test is on (Live.canMark), a finger held still for HOLD ms marks the moment in the log
     * (Live.markMoment), for what the player saw and the log cannot know. A ring around the finger fills up meanwhile,
     * then a line says that it is done.
     */
    static final class Marker extends View {
        private static final long HOLD = 1500, RING = 400, SAID = 2000;  // ms; the ring shows after RING: a tap has none
        boolean ended;  // the rest of the panel was told that the touch is over
        private boolean holding, marked;
        private float x, y;
        private long down, said = -SAID;
        private String text = "";
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

        Marker(Context c) {
            super(c);
            paint.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL));
            paint.setLetterSpacing(0.08f);
        }

        private float u() { return Math.min(getWidth(), getHeight()) / 100f; }

        /** Follows the fingers. Whether they have made a mark, and what else they do is nobody's. */
        boolean touch(MotionEvent e) {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    marked = ended = false;
                    removeCallbacks(step);
                    holding = Live.canMark();
                    if (!holding) {
                        said = -SAID;
                        invalidate();
                        break;
                    }
                    x = e.getX();
                    y = e.getY();
                    down = e.getDownTime();
                    postDelayed(step, RING);
                    break;
                case MotionEvent.ACTION_MOVE:
                    if (holding && Math.hypot(e.getX() - x, e.getY() - y) > 3 * u()) letGo();
                    break;
                case MotionEvent.ACTION_POINTER_DOWN:  // two zoom the map
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    letGo();
                    break;
                default:
            }
            return marked;
        }

        private void letGo() {
            holding = false;
            invalidate();
        }

        private final Runnable step = new Runnable() {
            @Override
            public void run() {
                long now = android.os.SystemClock.uptimeMillis();
                if (holding && now - down >= HOLD) {
                    holding = false;
                    marked = true;
                    int number = Live.markMoment((int) (now - down));
                    text = number > 0 ? f("MARCADO EN EL REGISTRO: %d", "MARKED IN THE LOG: %d", number)
                            : t("SIN MARCAR: NO HAY REGISTRO", "NOT MARKED: THERE IS NO LOG");
                    said = now;
                    performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS);
                }
                invalidate();
                if (holding) postOnAnimation(this);
                else if (now - said < SAID) postDelayed(this, SAID - (now - said));
            }
        };

        @Override
        protected void onDraw(Canvas c) {
            long now = android.os.SystemClock.uptimeMillis();
            float u = u();
            if (holding && now - down >= RING) {
                android.graphics.RectF ring = new android.graphics.RectF(x - 13 * u, y - 13 * u, x + 13 * u, y + 13 * u);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(2.4f * u);
                paint.setColor(Panel.PAPER);
                c.drawArc(ring, 0, 360, false, paint);
                paint.setStrokeWidth(1.4f * u);
                paint.setColor(Panel.INK);
                c.drawArc(ring, -90, 360f * Math.min(1, (now - down - RING) / (float) (HOLD - RING)), false, paint);
            }
            if (now - said >= SAID) return;
            paint.setStyle(Paint.Style.FILL);
            paint.setTextSize(4 * u);
            float w = paint.measureText(text), left = (getWidth() - w) / 2, base = getHeight() - 11 * u;
            paint.setColor(Panel.INK);
            c.drawRect(left - 4 * u, base - 6 * u, left + w + 4 * u, base + 3.4f * u, paint);
            paint.setColor(Panel.PAPER);
            c.drawText(text, left, base, paint);
        }
    }

    /**
     * The fine squares that the game has over all of its menus. Measured on a picture of one, 1080 high: they are 7.2
     * pixels wide, with soft lines some 3 levels of 255 darker, and twice that where two cross. Here in whole pixels.
     */
    static final class Grid extends View {
        private static final float LINE = 6;  // the lines' alpha, of 255
        private final Paint paint = new Paint();

        private final int like;  // the side that the cells are for, 0: the view's own shorter one

        Grid(Context c) { this(c, 0); }

        Grid(Context c, int like) {
            super(c);
            this.like = like;
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            if (w == 0 || h == 0) return;
            int cell = Math.max(3, Math.round((like > 0 ? like : Math.min(w, h)) / 150f));
            android.graphics.Bitmap tile = android.graphics.Bitmap.createBitmap(cell, cell, android.graphics.Bitmap.Config.ARGB_8888);
            for (int y = 0; y < cell; y++)
                for (int x = 0; x < cell; x++) tile.setPixel(x, y, Math.round(LINE * (line(x, cell) + line(y, cell))) << 24);
            paint.setShader(new android.graphics.BitmapShader(tile, android.graphics.Shader.TileMode.REPEAT,
                    android.graphics.Shader.TileMode.REPEAT));
        }

        // How much of a line is at this pixel of a cell: all in two of seven, less in the one on each side.
        private static float line(int at, int cell) {
            float d = Math.abs((at + 0.5f) * 7 / cell - 2);
            return Math.max(0, Math.min(1, 2 - d));
        }

        @Override
        protected void onDraw(Canvas c) { c.drawRect(0, 0, getWidth(), getHeight(), paint); }
    }

    /** In the main menu and while the game loads: the logo of its loading screen (Live.logo) in the menu's colours. */
    static final class Logo extends View {
        static final int GROUND = Panel.PAPER, INK = Panel.CROSS;
        private static final float WIDE = 0.74f;  // of the screen
        private static final float FADE = 300, STEP = 34;  // ms
        boolean on = true;
        private long last;  // the fade's last frame, 0: none yet
        private android.graphics.Bitmap picture;
        private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);

        Logo(Context c) {
            super(c);
            paint.setColorFilter(new android.graphics.PorterDuffColorFilter(INK, android.graphics.PorterDuff.Mode.SRC_IN));
        }

        /** Whether any of it is still to be seen. */
        boolean covers() { return on || getAlpha() > 0; }

        void fade(boolean on) {
            this.on = on;
            last = 0;
            removeCallbacks(step);
            postOnAnimation(step);
        }

        // Not an animator: those jump to the end when the device has animations off, and skip what a slow frame takes. The
        // panel's first frames with a new map are slow, and would take most of the fade.
        private final Runnable step = new Runnable() {
            @Override
            public void run() {
                long now = android.os.SystemClock.uptimeMillis();
                float by = last == 0 ? 0 : Math.min(STEP, now - last) / FADE;
                last = now;
                setAlpha(Math.max(0, Math.min(1, getAlpha() + (on ? by : -by))));
                if (getAlpha() != (on ? 1 : 0)) postOnAnimation(this);
            }
        };

        void show(android.graphics.Bitmap b) {
            if (b == picture) return;
            picture = b;
            if (b != null) b.setHasMipMap(true);
            invalidate();
        }

        @Override
        protected void onDraw(Canvas c) {
            c.drawColor(GROUND);
            if (picture == null) return;
            float w = getWidth() * WIDE, h = w * picture.getHeight() / picture.getWidth();
            float x = (getWidth() - w) / 2, y = (getHeight() - h) / 2;
            c.drawBitmap(picture, null, new android.graphics.RectF(x, y, x + w, y + h), paint);
        }
    }

    /** Over the panel while the game is paused or shows a scene: dimmed, a fine grid, dark edges and the word, as on the game's screen. */
    static final class Veil extends View {
        private static final int DIM = 0xA83D3934, WORD = 0xFFD8D3BD;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG), grid = new Paint(), edges = new Paint();

        private final android.graphics.Path word = word();

        private String said = "";

        Veil(Context c) { super(c); }

        /** What a recording is at, below the word. */
        void say(String s) {
            if (s.equals(said)) return;
            said = s;
            invalidate();
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            if (w == 0 || h == 0) return;
            float u = Math.min(w, h) / 100f;
            int cell = Math.max(3, Math.round(0.66f * u)), gap = Math.max(1, Math.round(cell * 0.35f));
            android.graphics.Bitmap tile = android.graphics.Bitmap.createBitmap(cell, cell, android.graphics.Bitmap.Config.ARGB_8888);
            for (int y = 0; y < cell; y++)
                for (int x = 0; x < cell; x++) tile.setPixel(x, y, x < gap || y < gap ? 0x16000000 : 0);
            grid.setShader(new android.graphics.BitmapShader(tile, android.graphics.Shader.TileMode.REPEAT,
                    android.graphics.Shader.TileMode.REPEAT));
            android.graphics.RadialGradient round = new android.graphics.RadialGradient(0, 0, 1, new int[] {0, 0, 0x8C1A1713},
                    new float[] {0, 0.5f, 1}, android.graphics.Shader.TileMode.CLAMP);
            android.graphics.Matrix m = new android.graphics.Matrix();
            m.setScale(w * 0.72f, h * 0.72f);
            m.postTranslate(w / 2f, h / 2f);
            round.setLocalMatrix(m);
            edges.setShader(round);
        }

        @Override
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), u = Math.min(w, h) / 100;
            c.drawColor(DIM);
            c.drawRect(0, 0, w, h, grid);
            c.drawRect(0, 0, w, h, edges);
            paint.setColor(WORD);
            paint.setStyle(Paint.Style.FILL);
            paint.setTextSize(3.2f * u);
            c.drawText(said, (w - paint.measureText(said)) / 2, h / 2 + 12 * u, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(5.8f);
            c.translate(w / 2, h / 2);
            c.scale(u / 10.8f, u / 10.8f);  // the units of word(): a 1080 high screen's, from its middle
            c.clipRect(-200, -28.3f, 200, 16);
            c.drawPath(word, paint);
        }

        /** PAUSED as strokes along the middle of the game's letters, which no font of Android's has. */
        private static android.graphics.Path word() {
            android.graphics.Path p = new android.graphics.Path();
            p.moveTo(17.1f, 12.6f); p.lineTo(17.1f, 55);
            p.moveTo(17.1f, 15.3f); p.lineTo(33, 15.3f); p.cubicTo(41, 15.3f, 44.7f, 20, 44.7f, 26.3f);
            p.cubicTo(44.7f, 32.7f, 41, 37.4f, 33, 37.4f); p.lineTo(17.1f, 37.4f);
            p.moveTo(82.7f, 60); p.lineTo(102, 12.6f); p.lineTo(121.3f, 60);
            p.moveTo(91, 40.4f); p.lineTo(113, 40.4f);
            p.moveTo(160, 12.6f); p.lineTo(160, 39); p.cubicTo(160, 48.5f, 165.5f, 53.4f, 174.4f, 53.4f);
            p.cubicTo(183.4f, 53.4f, 188.9f, 48.5f, 188.9f, 39); p.lineTo(188.9f, 12.6f);
            p.moveTo(254, 24.3f); p.cubicTo(253.3f, 18, 248.8f, 14.6f, 241.5f, 14.6f);
            p.cubicTo(234, 14.6f, 228.9f, 17.8f, 228.9f, 23.2f); p.cubicTo(228.9f, 29.5f, 234.5f, 31.3f, 241.7f, 33);
            p.cubicTo(250.5f, 35, 255.4f, 37.2f, 255.4f, 43.3f); p.cubicTo(255.4f, 49.8f, 250, 53.5f, 242, 53.5f);
            p.cubicTo(233.3f, 53.5f, 228.2f, 49.5f, 227.4f, 42.3f);
            p.moveTo(295.3f, 12.6f); p.lineTo(295.3f, 55);
            p.moveTo(295.3f, 15.3f); p.lineTo(321.7f, 15.3f);
            p.moveTo(295.3f, 33); p.lineTo(319.3f, 33);
            p.moveTo(295.3f, 52.4f); p.lineTo(322.3f, 52.4f);
            p.moveTo(359.5f, 12.6f); p.lineTo(359.5f, 55);
            p.moveTo(359.5f, 15.3f); p.lineTo(371, 15.3f); p.cubicTo(383.5f, 15.3f, 390, 22.5f, 390, 33.9f);
            p.cubicTo(390, 45.3f, 383.5f, 52.5f, 371, 52.5f); p.lineTo(359.5f, 52.5f);
            p.offset(-204, -40);
            return p;
        }
    }

    static final class Panel extends View {
        static final int PAPER = 0xFFCDC8B0, BAR = 0xFFB4AF9A, INK = 0xFF4B4841, PICKED = 0xFF635F54, FAINT = 0x334B4841;
        static final int CROSSED = 0xFFC0BBA5, CROSS = 0xFF8C8979;  // noMap()
        final String[] TABS = {t("MAPA", "MAP"), t("MISIONES", "QUESTS"), t("OBJETOS", "ITEMS"), t("ARMAS", "WEAPONS"), t("HABILIDADES", "SKILLS")};
        // The items' kinds, after live_scan.h's ItemKind; the last ones only when the player has any.
        final String[] KINDS = {t("CURACIÓN", "RESTORE"), t("MEJORA", "ENHANCE"), t("APOYO", "SUPPORT"), t("MATERIAL", "MATERIAL"),
                t("CLAVE", "KEY ITEMS"), t("PECES", "FISH"), t("OTROS", "OTHER")};

        // The quests' states, after live_scan.h's QuestState, and the lists of them that the game's menu has.
        static final int RUNNING = 1, FAILED = 2, DONE = 3;
        final String[] QUESTS = {t("Misiones activas", "Active Quests"), t("Todas las misiones", "All Quests"), t("Misiones completadas", "Cleared Quests")};
        static final int ACTIVE = 0, ALL = 1, CLEARED = 2;

        final String[] SKILLS = {t("Programas de pod", "Pod Programs"), chipSet("A"), chipSet("B"), chipSet("C")};

        private static String chipSet(String letter) { return f("Chips %s", "Chip Set %s", letter); }

        private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG),
                line = new Paint(Paint.ANTI_ALIAS_FLAG);
        private volatile int tab;
        volatile boolean paused;  // the game is, or it shows a film or a scene
        Runnable whenSaid;       // called with each new state
        Runnable whenPaused;     // called on the activity's thread when that changes
        volatile boolean idle = true;  // nothing to show yet: the logo instead
        volatile android.graphics.Bitmap logo;
        Runnable whenIdle;  // called on the activity's thread when one of the two changes
        private int stolen;
        private android.os.HandlerThread mapThread;
        private android.os.Handler mapHandler;
        private String state = "";
        private final Live.State live = new Live.State();
        private float scroll, downY, lastY;
        private boolean dragging;
        private static final int GROUND = 0xFF4F4A42;  // what the game has behind its maps
        // How much the map shows, in widths of the game's minimap. Two fingers change it. One moves the map, which then
        // stays at that place; a double tap puts back both, around the player.
        static final float ACROSS = 1.6f, CLOSEST = 0.5f, WIDEST = 8;
        private final android.content.SharedPreferences kept;
        float across;
        private float span;        // between the two fingers, at the last event; 0: not zooming
        private boolean pinched;   // since the first finger came down: lifting them is no tap
        private long tapped = -1000;
        private float downX, lastX, midX, midY;  // the last two: between the two fingers
        private final MapSpot spot = new MapSpot();
        private Live.OwnMap.Quad[] shown;  // the frame that `spot` knows
        final Live.OwnMap own = new Live.OwnMap();
        final Live.Minimap minimap = new Live.Minimap();  // until there is one of our own
        private final Paint smooth = new Paint(Paint.FILTER_BITMAP_FLAG);
        private final android.graphics.RectF place = new android.graphics.RectF();

        Panel(Context c) {
            super(c);
            kept = c.getSharedPreferences("second_screen", Context.MODE_PRIVATE);
            if (kept.contains("pins")) kept.edit().remove("pins").apply();  // the panel's own, before it set the game's marker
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

        private long ready;  // since when the game has been in play, 0: it is not

        private volatile TabSymbols symbols;  // null: not known yet

        private final Runnable follow = new Runnable() {
            @Override
            public void run() {
                if (symbols == null && (symbols = TabSymbols.find(getContext())) != null) post(new Runnable() {
                    @Override
                    public void run() { invalidate(); }
                });
                boolean stopped = Live.isPaused(), scene = Live.isScene();
                boolean none = Live.isIdle();
                // The map's pictures take a moment: the logo stays until there is a map below it, though not for long.
                long time = android.os.SystemClock.uptimeMillis();
                if (none) ready = 0;
                else if (ready == 0) ready = time;
                if (!none && idle && tab == 0 && own.frame == null && time - ready < 1500) none = true;
                android.graphics.Bitmap art = logo != null || !none ? logo : Live.logo(getContext());
                if (none != idle || art != logo) {
                    idle = none;
                    logo = art;
                    if (whenIdle != null) post(whenIdle);
                }
                // Films and scenes look like the pause. Not behind the logo: the main menu's picture is a film too.
                boolean now = stopped || scene && !none;
                if (now != paused) {
                    paused = now;
                    if (whenPaused != null) post(whenPaused);
                }
                if (tab == 0 && !now && (own.update() || !own.seen && minimap.update())) post(mapMoved);
                mapHandler.postDelayed(this, tab == 0 && !now ? 16 : 100);
            }
        };

        // What is around the map, in a texture of its own: paths and lettering that would else be made anew for each of the
        // map's frames, up to 60 a second. Every invalidate() draws it again; only the map's own frames do without.
        private final android.graphics.RenderNode around = new android.graphics.RenderNode("around the map");
        private boolean aroundOld = true;

        private final Runnable mapMoved = new Runnable() {
            @Override
            public void run() { invalidateMap(); }
        };

        private void invalidateMap() { super.invalidate(); }

        @Override
        public void invalidate() {
            aroundOld = true;
            super.invalidate();
        }

        private void drawAround(Canvas c) {
            int w = getWidth(), h = getHeight();
            if (!c.isHardwareAccelerated()) {
                around(c);
                return;
            }
            if (aroundOld || !around.hasDisplayList() || around.getWidth() != w || around.getHeight() != h) {
                around.setPosition(0, 0, w, h);
                around.setUseCompositingLayer(true, null);
                around(around.beginRecording(w, h));
                around.endRecording();
                aroundOld = false;
            }
            ((android.graphics.RecordingCanvas) c).drawRenderNode(around);
        }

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
            if (whenSaid != null) whenSaid.run();
            fillRows();
            fillQuests();
            scroll = Math.max(0, Math.min(maxScroll(), scroll));
            invalidate();
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            letterTabs();
            fillQuests();
            // A swipe on the pod's button may begin at the edge: Android's Back gesture is not to take it. Only there, as
            // Android may allow no more than 200 dp of an edge.
            setSystemGestureExclusionRects(java.util.Collections.singletonList(new android.graphics.Rect((int) shortcutLeft(),
                    (int) shortcutTop(POD), w, (int) Math.ceil(shortcutTop(POD) + shortcutHeight()))));
        }

        void pick(int k) {
            tab = k;
            closeShortcut();
            closeNote();
            chosen = null;
            slot = -1;
            pod = null;
            scroll = 0;
            invalidate();
        }

        /** Ends what the fingers were at: they no longer reach the panel. */
        void letGo() {
            chosen = null;
            closeShortcut();
            removeCallbacks(markerHold);
            span = 0;
            pinched = dragging = true;
            invalidate();
        }

        void stolen() {
            if (stolen++ == 0) Log.w(GameActivity.TAG, "second screen: controller input reached the panel, not the game");
            invalidate();
        }

        // Sizes follow the shorter side, so one layout fits a nearly place lower screen and a wide external one.
        private float u() { return Math.min(getWidth(), getHeight()) / 100f; }

        private final float[] tabParts = parts(false);  // where each begins, of all of their width

        // All tabs are as wide, unless their names differ too much for it: then a longer name has a wider one.
        private float[] parts(boolean byName) {
            float[] out = new float[TABS.length + 1];
            for (int k = 0; k < TABS.length; k++) out[k + 1] = out[k] + (byName ? TABS[k].length() + 2.5f : 1);
            for (int k = 0; k <= TABS.length; k++) out[k] /= out[TABS.length];
            return out;
        }

        private float tabLeft(int k) { return 4 * u() + tabParts[k] * (getWidth() - 7.4f * u()); }

        private float tabRight(int k) { return tabLeft(k + 1) - 0.6f * u(); }

        private float tabTop() { return 4.4f * u(); }

        private float tabBottom() { return 10.2f * u(); }

        private float tabLine() { return 13 * u(); }  // the patterned line, which the open tab reaches down to

        private Lettering names, titles;  // on the tabs, and large below them

        private void letterTabs() {
            float u = u();
            names = null;
            for (int pass = 0; pass < 2 && u > 0; pass++) {
                System.arraycopy(parts(pass > 0), 0, tabParts, 0, tabParts.length);
                float[] room = new float[TABS.length];
                for (int k = 0; k < room.length; k++) room[k] = Math.max(1, tabRight(k) - tabLeft(k) - 4.6f * u);
                names = new Lettering(TABS, 2.6f * u, room, 11, 36);
                if (names.height > 1.9f * u) break;
            }
            titles = u > 0 ? new Lettering(TABS, 6.6f * u, Math.min(62 * u, getWidth() - 8 * u), 11, 50) : null;
            shortcutNames = u > 0 ? new Lettering(SHORTCUTS, 2.2f * u, (SHORTCUT - 5) * u, 11, 36) : null;
        }

        private float listTop() { return 35 * u(); }

        private float listBottom() { return getHeight() - (tab == 2 ? 16 : 8) * u(); }  // the money is below the items

        private static final float ROW = 8, NEED = 6;  // NEED: of an item that a quest asks for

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

        /** A quest on the QUESTS tab. */
        private static final class QuestRow {
            String name, number;
            int state;
            String[] text = {};
            java.util.List<String[]> needs = java.util.Collections.emptyList();  // of Live.State.needs
            float top, height;
        }

        private int questList = ACTIVE;  // as picked; when that one is empty, all are shown
        private final java.util.ArrayList<QuestRow> quests = new java.util.ArrayList<>();
        private final java.util.HashSet<String> turned = new java.util.HashSet<>();  // quests that a tap has opened

        // They only have their names, until they are tapped.
        private void fillQuests() {
            quests.clear();
            float u = u(), y = 0;
            text.setTextSize(3.6f * u);
            text.setLetterSpacing(0.04f);
            int list = shownList();
            for (int state = RUNNING; state <= DONE; state++)
                for (String[] q : live.quests) {
                    if (!q[2].equals(String.valueOf(state)) || !inList(state, list)) continue;
                    QuestRow row = new QuestRow();
                    row.name = q[0];
                    row.number = q[3];
                    row.state = state;
                    row.top = y;
                    if (turned.contains(q[3] + "/" + state)) {
                        if (!q[1].isEmpty()) row.text = wrap(q[1], getWidth() - 14 * u);
                        if (live.needs.containsKey(q[3])) row.needs = live.needs.get(q[3]);
                    }
                    y += row.height = ROW * u + (row.text.length == 0 ? 0 : (row.text.length * 5 + 2) * u) + (row.needs.isEmpty() ? 0 : (row.needs.size() * NEED + 2) * u);
                    quests.add(row);
                }
            if (tab == 1) scroll = Math.max(0, Math.min(maxScroll(), scroll));
        }

        // A failed quest is only among all of them: it is neither active nor cleared.
        private static boolean inList(int state, int list) {
            return list == ALL || state == (list == ACTIVE ? RUNNING : DONE);
        }

        private boolean hasQuests(int list) {
            for (String[] q : live.quests)
                for (int state = RUNNING; state <= DONE; state++)
                    if (q[2].equals(String.valueOf(state)) && inList(state, list)) return true;
            return false;
        }

        private int shownList() { return hasQuests(questList) ? questList : ALL; }

        private float listLeft(int k) { return 4 * u() + k * (getWidth() - 7 * u()) / QUESTS.length; }

        private String[] wrap(String s, float width) {
            java.util.ArrayList<String> out = new java.util.ArrayList<>();
            s = s.trim().replaceAll("\\s+", " ");
            // Where a line may end: Japanese and Chinese have no spaces between words.
            java.text.BreakIterator ends = java.text.BreakIterator.getLineInstance(Lang.gameLocale());
            ends.setText(s);
            int from = 0, last = 0;
            for (int at = ends.next(); at != java.text.BreakIterator.DONE; at = ends.next()) {
                if (last > from && text.measureText(s.substring(from, at).trim()) > width) {
                    out.add(s.substring(from, last).trim());
                    from = last;
                }
                last = at;
            }
            out.add(s.substring(from).trim());
            return out.toArray(new String[0]);
        }

        /** The kinds with a button: OTHER is for what the game's lists do not explain. */
        private int kinds() {
            for (String[] item : live.items) if (item[2].equals("6")) return KINDS.length;
            return KINDS.length - 1;
        }

        private float kindLeft(int k) { return 4 * u() + k * (getWidth() - 7 * u()) / (kinds() + 1); }

        private float itemsTop() { return 39 * u(); }

        private float maxScroll() {
            if (tab == 1) {
                QuestRow end = quests.isEmpty() ? null : quests.get(quests.size() - 1);
                return end == null ? 0 : Math.max(0, end.top + end.height - (listBottom() - itemsTop()));
            }
            if (tab == 3) return Math.max(0, weaponRows().size() * ROW * u() - (listBottom() - weaponsTop()));
            if (tab == 4) return Math.max(0, (skillRows().size() + podRows()) * ROW * u() + programsDown() - (listBottom() - itemsTop()));
            return Math.max(0, rows.size() * ROW * u() - (listBottom() - itemsTop()));
        }

        private float programsDown() { return podRows() > 0 ? 2.5f * u() : 0; }  // between the pods and the programs

        private float weaponsTop() { return 57.6f * u(); }

        private int slot = -1;  // the place in a set that is getting another weapon: 2 * set + 1 if heavy; -1: none

        /** The weapons, and the bare fists first while one is chosen for a place in a set. */
        private java.util.List<String[]> weaponRows() {
            if (slot < 0) return live.weapons;
            java.util.ArrayList<String[]> out = new java.util.ArrayList<>(live.weapons);
            out.add(0, new String[] {weaponName("0"), "-", "0"});
            return out;
        }

        private int skillList;  // of SKILLS
        private String pod;     // the number of the one that is getting another program, null: none

        /** The pod that a tapped program goes to: the chosen one, or the only one. */
        private String podToFill() { return pod == null && live.pods.size() == 1 ? live.pods.get(0)[2] : pod; }

        private String programName(String id) {
            for (String[] p : live.programs) if (p[2].equals(id)) return p[0];
            return id.equals("0") ? "-" : f("Programa %s", "Program %s", id);
        }

        /** Whether the pod that a tap would change has this program; with several pods and none chosen, whether any has it. */
        private boolean inPod(String program) {
            String one = podToFill();
            for (String[] p : live.pods) if ((one == null || p[2].equals(one)) && p[1].equals(program)) return true;
            return false;
        }

        /** The pods in the list of programs, above them. */
        private int podRows() { return skillList == 0 ? live.pods.size() : 0; }

        private float skillLeft(int k) { return 4 * u() + k * (getWidth() - 7 * u()) / SKILLS.length; }

        /** The programs, or the chips of the loadout that is shown, below a button to take it (one field). */
        private java.util.List<String[]> skillRows() {
            if (skillList == 0) return live.programs;
            java.util.ArrayList<String[]> out = new java.util.ArrayList<>();
            if (skillList - 1 != live.loadout && live.loadouts.charAt(skillList - 1) == '1') out.add(new String[] {t("Usar este set de chips", "Use this chip set")});
            for (String[] chip : live.chips) if (chip[2].charAt(skillList - 1) == '1') out.add(chip);
            return out;
        }

        @Override
        public boolean onTouchEvent(MotionEvent e) {
            float x = e.getX(), y = e.getY();
            if (tab == 0 && touchShortcuts(e)) return true;
            if (tab == 0 && pinch(e)) return true;
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    pinched = false;
                    downX = lastX = x;
                    downY = lastY = y;
                    dragging = false;
                    if (canPoint(x, y)) postDelayed(markerHold, HOLD);
                    break;
                case MotionEvent.ACTION_MOVE:
                    if (Math.abs(y - downY) > 2 * u() || tab == 0 && Math.abs(x - downX) > 2 * u()) dragging = true;
                    if (dragging) removeCallbacks(markerHold);
                    if (dragging && tab == 0) {
                        tapped = -1000;
                        if (!pinched && place.contains(downX, downY)) moveMap(lastX - x, lastY - y);
                    } else if (dragging) {
                        scroll = Math.max(0, Math.min(maxScroll(), scroll + lastY - y));
                        invalidate();
                    }
                    lastX = x;
                    lastY = y;
                    break;
                case MotionEvent.ACTION_UP:
                    removeCallbacks(markerHold);
                    if (!dragging && !pinched) tap(e.getX(), y);
                    break;
                case MotionEvent.ACTION_CANCEL:
                    removeCallbacks(markerHold);
                    break;
                default:
            }
            return true;
        }

        /** Of the map: the panel's pixels for one of its units. */
        private float mapScale() { return Math.min(place.width(), place.height()) / (228 * across); }

        /** Moves what is in the middle of the map, by the panel's pixels. */
        private void moveMap(float dx, float dy) {
            if (shown == null) return;  // no map, or only the game's minimap
            spot.move(dx / mapScale(), dy / mapScale());
            invalidateMap();
        }

        /**
         * Two fingers on the map: what is between them grows and shrinks with their distance. Around the player while the
         * map follows them, else around the fingers, and it goes along with them.
         */
        private boolean pinch(MotionEvent e) {
            int action = e.getActionMasked();
            if (e.getPointerCount() > 1) removeCallbacks(markerHold);
            if (e.getPointerCount() < 2 || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_CANCEL) {
                if (span > 0) kept.edit().putFloat("across", across).apply();
                span = 0;  // from the fingers that are left, at the next event
                return e.getPointerCount() > 1;
            }
            pinched = true;
            float now = (float) Math.hypot(e.getX(0) - e.getX(1), e.getY(0) - e.getY(1));
            now = Math.max(now, 4 * u());
            float x = (e.getX(0) + e.getX(1)) / 2, y = (e.getY(0) + e.getY(1)) / 2;
            if (span > 0) {
                float before = mapScale();
                across = Math.max(CLOSEST, Math.min(WIDEST, across * span / now));
                float grown = mapScale() / before;  // what was between the fingers is there again
                if (spot.moved()) moveMap((midX - place.centerX()) * grown - (x - place.centerX()), (midY - place.centerY()) * grown - (y - place.centerY()));
                invalidateMap();
            }
            span = now;
            midX = x;
            midY = y;
            return true;
        }

        private void tap(float x, float y) {
            if (y < tabLine()) {
                for (int k = 0; k < TABS.length; k++) {
                    if (x < tabLeft(k) || x >= tabLeft(k + 1)) continue;
                    if (k != tab) Live.soundMove();
                    pick(k);
                }
            } else if (tab == 2 && live.money != null && y >= 30 * u() && y < 38.5f * u()) {
                for (int k = 0; k <= kinds(); k++)
                    if (x >= kindLeft(k) && x < kindLeft(k + 1)) {
                        if (kind != k - 1) Live.soundConfirm();
                        kind = k - 1;
                        chosen = null;
                        scroll = 0;
                        fillRows();
                        invalidate();
                    }
            } else if (tab == 1 && !live.quests.isEmpty() && y >= 30 * u() && y < 38.5f * u()) {
                for (int k = 0; k < QUESTS.length; k++)
                    if (x >= listLeft(k) && x < listLeft(k + 1) && hasQuests(k)) {
                        if (questList != k) Live.soundConfirm();
                        questList = k;
                        scroll = 0;
                        fillQuests();
                        invalidate();
                    }
            } else if (tab == 1 && y >= itemsTop() && y < listBottom()) {
                float at = y - itemsTop() + scroll;
                for (QuestRow row : quests) {
                    if (at < row.top || at >= row.top + row.height) continue;
                    if (row.number != null) Live.soundConfirm();
                    for (String[] q : live.quests)
                        if (q[3].equals(row.number) && !turned.remove(q[3] + "/" + q[2])) turned.add(q[3] + "/" + q[2]);
                    break;
                }
                fillQuests();
                for (QuestRow row : quests)  // all of the one that was opened
                    if (at >= row.top && at < row.top + row.height)
                        scroll = Math.max(scroll, Math.min(row.top, row.top + row.height - (listBottom() - itemsTop())));
                invalidate();
            } else if (tab == 2 && y >= itemsTop() && y < listBottom()) {
                int k = (int) ((y - itemsTop() + scroll) / (ROW * u()));
                String[] row = k >= 0 && k < rows.size() ? rows.get(k) : null;
                String id = row != null && row.length > 4 && row[4].equals("1") ? row[3] : null;
                if (id != null) Live.soundConfirm();
                if (id != null && id.equals(chosen)) {
                    Live.useItem(Integer.parseInt(id));
                    chosen = null;
                } else {
                    chosen = id;
                }
                invalidate();
            } else if (tab == 3) {
                tapWeapons(x, y);
            } else if (tab == 4 && live.loadout >= 0 && y >= itemsTop() && y < listBottom()) {
                java.util.List<String[]> rows = skillRows();
                float at = y - itemsTop() + scroll;
                if (skillList == 0) tapPrograms(at);
                else if (at < ROW * u() && !rows.isEmpty() && rows.get(0).length == 1) {
                    Live.soundConfirm();
                    Live.useChips(skillList - 1);
                }
            } else if (tab == 4 && live.loadout >= 0 && y >= 30 * u() && y < 38.5f * u()) {
                for (int k = 0; k < SKILLS.length; k++)
                    if (x >= skillLeft(k) && x < skillLeft(k + 1)) {
                        if (skillList != k) Live.soundConfirm();
                        skillList = k;
                        pod = null;
                        scroll = 0;
                        invalidate();
                    }
            } else if (tab == 0 && place.contains(x, y)) {
                long now = android.os.SystemClock.uptimeMillis();
                if (now - tapped < 350) {
                    across = ACROSS;
                    spot.reset();
                    kept.edit().putFloat("across", across).apply();
                    closeNote();
                    invalidate();
                } else {
                    tapMap(x, y);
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
            long from = System.nanoTime();
            panel(c);
            if (tab != 0) return;
            own.drawNanos.addAndGet(System.nanoTime() - from);
            own.draws.incrementAndGet();
        }

        /** The ground, the tabs and, in the map's, its buttons. */
        private void around(Canvas c) {
            float u = u(), w = getWidth(), h = getHeight();
            c.drawColor(PAPER);
            line.setColor(FAINT);
            line.setStrokeWidth(0.15f * u);
            c.drawCircle(w * 0.1f, h * 0.35f, 38 * u, line);
            c.drawCircle(w * 0.95f, h * 0.9f, 30 * u, line);

            float mid = (tabTop() + tabBottom()) / 2;
            for (int k = 0; k < TABS.length; k++) {
                boolean on = k == tab;
                fill.setColor(on ? INK : BAR);
                c.drawRect(tabLeft(k), tabTop(), tabRight(k), on ? tabLine() : tabBottom(), fill);
                fill.setColor(on ? PAPER : INK);
                c.drawRect(tabLeft(k) + 0.8f * u, mid - 1.15f * u, tabLeft(k) + 3.1f * u, mid + 1.15f * u, fill);
                if (symbols != null) symbols.draw(c, k, tabLeft(k) + 0.8f * u, mid - 1.15f * u, 2.3f * u, on ? INK : BAR);
                if (names == null) continue;
                c.save();
                c.translate(tabLeft(k) + 3.9f * u, mid + names.height / 2);
                c.drawPath(names.words[k], fill);
                c.restore();
            }
            ornament(c, tabLine(), 1);
            ornament(c, h - 6 * u, 1);
            text.setLetterSpacing(0.04f);
            if (tab == 0) shortcuts(c);
        }

        private void panel(Canvas c) {
            float u = u(), w = getWidth(), h = getHeight();
            if (tab == 0) drawAround(c);
            else around(c);

            if (tab != 0 && titles != null) {  // the map takes the title's place
                c.save();
                c.translate(5.2f * u, 28.9f * u);
                fill.setColor(BAR);
                c.drawPath(titles.words[tab], fill);
                c.translate(-1.2f * u, -1.2f * u);
                fill.setColor(INK);
                c.drawPath(titles.words[tab], fill);
                c.restore();
            }

            text.setTextSize(4 * u);
            text.setLetterSpacing(0.04f);
            if (tab == 0) map(c);
            else if (tab == 1) quests(c);
            else if (tab == 2) items(c);
            else if (tab == 3) weapons(c);
            else skills(c);

            text.setColor(INK);
            String s = stolen > 0 ? f("Entradas del mando quitadas al juego: %d", "Controller input taken from the game: %d", stolen) : live.status;
            if (s.isEmpty() && tab == 3 && canChange()) s = slot < 0 ? t("Toca un hueco para cambiarlo", "Tap a slot to change it") : t("Ahora toca un arma", "Now tap a weapon");
            if (s.isEmpty() && tab == 4 && skillList == 0 && canChange() && live.pods.size() > 1) s = pod == null ? t("Toca un pod para cambiarlo", "Tap a pod to change it") : t("Ahora toca un programa", "Now tap a program");
            if (tab == 0) {
                fit(3.2f, s, place.width() - 8 * u);
                label(c, s);
                text.setTextSize(4 * u);
                if (opened >= 0) list(c);
            }
            else {
                android.graphics.RectF title = new android.graphics.RectF();
                if (titles != null) titles.words[tab].computeBounds(title, false);
                fit(3.2f, s, w - 12 * u - title.right);
                c.drawText(s, w - 4 * u - text.measureText(s), 28 * u, text);
            }
        }

        /** The status in a corner of the map. */
        private void label(Canvas c, String s) {
            if (s.isEmpty()) return;
            float u = u(), bottom = place.bottom - 2 * u, left = place.left + 2 * u;
            fill.setColor(PAPER);
            c.drawRect(left, bottom - 6 * u, left + text.measureText(s) + 4 * u, bottom, fill);
            c.drawText(s, left + 2 * u, bottom - 1.9f * u, text);
        }

        private void lines(Canvas c, String words) {
            float y = listTop() + 5 * u();
            for (String row : wrap(words, getWidth() - 8 * u())) {
                c.drawText(row, 4 * u(), y, text);
                y += 6.5f * u();
            }
        }

        // The map in a frame like the game's, with the buttons on its right.
        private void map(Canvas c) {
            float u = u(), left = 6 * u, top = 19 * u, right = shortcutLeft() - 3.6f * u, bottom = getHeight() - 10 * u;
            place.set(left, top, right, bottom);
            Live.OwnMap.Quad[] quads = own.frame;
            android.graphics.Bitmap picture = own.seen ? null : minimap.picture;
            if (quads != shown) {
                shown = quads;
                java.util.ArrayList<MapSpot.Piece> pieces = new java.util.ArrayList<>();
                if (quads != null) for (Live.OwnMap.Quad q : quads) if (q.piece != null) pieces.add(q.piece);
                spot.frame(pieces);
            }
            own.viewX = spot.x();
            own.viewY = spot.y();
            if (quads == null && picture == null) {
                noMap(c);
                return;
            }
            fill.setColor(BAR);
            c.drawRect(place, fill);
            if (quads != null) {
                fill.setColor(GROUND);
                c.drawRect(place, fill);
                drawQuads(c, quads, false);
                drawMarker(c);
                drawQuads(c, quads, true);  // the objectives are over everything else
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
            if (quads != null) note(c);
        }

        private void drawQuads(Canvas c, Live.OwnMap.Quad[] quads, boolean objectives) {
            c.save();
            c.clipRect(place);
            c.translate(place.centerX(), place.centerY());
            float scale = mapScale(), midX = spot.x(), midY = spot.y();
            c.scale(scale, scale);
            c.translate(-midX, -midY);
            for (Live.OwnMap.Quad q : quads) {
                boolean far = q.show == Live.OwnMap.FAR || q.show == Live.OwnMap.FAR_AREA;
                if (far != objectives || q.show == Live.OwnMap.MARKER) continue;
                float in = far ? inside(q.x - midX, q.y - midY, q, place.width() / 2 / scale, place.height() / 2 / scale) : 1;
                if (q.show == Live.OwnMap.FAR_AREA && in == 1) continue;  // its circle is in view
                if (q.show == Live.OwnMap.PLAIN && Math.max(q.halfWidth, q.halfHeight) < 32
                        && (Math.abs(q.x - midX) > place.width() / 2 / scale + 32 || Math.abs(q.y - midY) > place.height() / 2 / scale + 32)) continue;
                smooth.setAlpha(q.alpha);
                if (in < 1) {
                    c.save();
                    c.translate((q.x - midX) * (in - 1), (q.y - midY) * (in - 1));
                }
                // The large one has no smaller levels: only where the small one would be enlarged.
                if (q.sharp != null && q.grown * scale > 0.9f) c.drawBitmap(q.sharp, q.sharpPlace, smooth);
                else c.drawBitmap(q.picture, q.place, smooth);
                if (in < 1) c.restore();
            }
            smooth.setAlpha(255);
            c.restore();
        }

        // ---- on the map: the quest of an objective that is tapped, and the game's own marker ----

        private String noted;           // the quest that is told of ("0": the story), null: none
        private boolean notedMarker;    // or the marker
        private boolean notedListed;    // the game's list has had it since
        private boolean notedBelow;     // at the bottom of the map, as what was tapped is in its upper half
        private String[] noteLines = {};
        private String noteText = "";   // of what they were made, and how wide
        private float noteWidth;
        private final float[] objectives = new float[MapObjectives.FLOATS * 300];

        private float mapX(float x) { return (x - place.centerX()) / mapScale() + spot.x(); }

        private float mapY(float y) { return (y - place.centerY()) / mapScale() + spot.y(); }

        // Holding marks a moment in the log while a performance test is on (Marker).
        private boolean canPoint(float x, float y) { return tab == 0 && shown != null && place.contains(x, y) && !Live.canMark(); }

        /** A finger held on the map: the game's marker comes there, or goes when it is there already. The game plays its sound. */
        private final Runnable markerHold = new Runnable() {
            @Override
            public void run() {
                if (!canPoint(downX, downY) || dragging || pinched) return;
                float x = mapX(downX), y = mapY(downY);
                if (!Live.marker(!onMarker(x, y), x, y)) return;
                pinched = true;  // the rest of this touch is nothing
                tapped = -1000;
                closeNote();
                performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS);
            }
        };

        private Live.OwnMap.Quad marker() {
            if (shown != null) for (Live.OwnMap.Quad q : shown) if (q.show == Live.OwnMap.MARKER) return q;
            return null;
        }

        /** How much of its way from the middle of the view the marker is drawn at: 1 in view, less at the edge. */
        private float markerIn(Live.OwnMap.Quad q) {
            float scale = mapScale();
            return inside(q.x - spot.x(), q.y - spot.y(), q, place.width() / 2 / scale, place.height() / 2 / scale);
        }

        private boolean onMarker(float x, float y) {
            Live.OwnMap.Quad q = marker();
            if (q == null) return false;
            float in = markerIn(q), midX = spot.x(), midY = spot.y();
            return Math.hypot(midX + (q.x - midX) * in - x, midY + (q.y - midY) * in - y) < 5 * u() / mapScale();
        }

        private void closeNote() {
            noted = null;
            notedMarker = false;
            invalidateMap();
        }

        /** Tells of the objective there; of the next quest there when it has been told of, then of the marker there; else of nothing. */
        private void tapMap(float px, float py) {
            if (shown == null) return;
            float x = mapX(px), y = mapY(py), scale = mapScale(), reach = 5 * u() / scale;
            String before = noted;
            boolean told = notedMarker;
            closeNote();
            notedBelow = py < place.centerY();
            // The objectives are on top; the marker below them is next.
            java.util.List<Integer> quests = questsAt(x, y, scale, reach);
            int next = 0;
            for (int k = 0; k < quests.size(); k++) if (String.valueOf(quests.get(k)).equals(before)) next = k + 1;
            if (!told && next == quests.size()) notedMarker = onMarker(x, y);
            if (next < quests.size()) noted = String.valueOf(quests.get(next));
            notedListed = false;
            if (noted != null || notedMarker) Live.soundConfirm();
        }

        private java.util.List<Integer> questsAt(float x, float y, float scale, float reach) {
            MapObjectives.View view = new MapObjectives.View(spot.x(), spot.y(), place.width() / 2 / scale, place.height() / 2 / scale);
            java.util.ArrayList<float[]> signs = new java.util.ArrayList<>();
            boolean onSign = false;
            for (Live.OwnMap.Quad q : shown) {
                if (q.show == Live.OwnMap.PLAIN || q.show == Live.OwnMap.MARKER) continue;
                boolean area = q.show == Live.OwnMap.AREA;
                float in = area ? 1 : view.inside(q.x, q.y, q.halfWidth * 1.3f, q.halfHeight * 1.3f);
                float atX = view.x + (q.x - view.x) * in, atY = view.y + (q.y - view.y) * in;
                if (!area) signs.add(new float[] {atX, atY});
                onSign |= Math.hypot(atX - x, atY - y) < reach;
            }
            int count = Live.objectivesNow(objectives);
            java.util.List<Integer> found = MapObjectives.at(objectives, count, view, signs, x, y, reach);
            // Where they are is not known before the player has walked some steps: then only when there is no choice.
            if (found.isEmpty() && onSign && count == 0 && live.objectives.size() == 1)
                found.add(Integer.parseInt(live.objectives.keySet().iterator().next()));
            if (onSign || !found.isEmpty())
                Live.log("live: second screen: a tap on the map at " + Math.round(x) + " " + Math.round(y) + ": quests " + found + " of " + count + " objectives" + (onSign ? ", on a sign" : ""));
            return found;
        }

        /** The game's picture of it; until it has drawn that once, a pin as on a paper map. */
        private void drawMarker(Canvas c) {
            Live.OwnMap.Quad q = marker();
            if (q == null) return;
            float scale = mapScale(), in = markerIn(q), dx = q.x - spot.x(), dy = q.y - spot.y();
            c.save();
            c.clipRect(place);
            if (q.picture != null) {
                c.translate(place.centerX(), place.centerY());
                c.scale(scale, scale);
                c.translate(dx * in - q.x, dy * in - q.y);
                c.drawBitmap(q.picture, q.place, smooth);
            } else {
                c.translate(place.centerX() + dx * in * scale, place.centerY() + dy * in * scale);
                c.scale(u(), u());
                line.setStrokeWidth(0.9f);
                line.setColor(PAPER);
                c.drawPath(PIN, line);
                fill.setColor(notedMarker ? PICKED_PIN : INK);
                c.drawPath(PIN, fill);
                fill.setColor(PAPER);
                c.drawCircle(0, -3.6f, 0.75f, fill);
            }
            c.restore();
        }

        private static final int PICKED_PIN = 0xFFC8644A;
        private static final android.graphics.Path PIN = new android.graphics.Path();

        static {
            PIN.moveTo(0, 0);
            PIN.lineTo(-1.75f, -2.55f);
            PIN.arcTo(-2.05f, -5.65f, 2.05f, -1.55f, 149, 242, false);
            PIN.close();
        }

        /** The box with the name of what was tapped and what there is to do, on the half of the map away from it. */
        private void note(Canvas c) {
            notedMarker &= marker() != null;
            if (noted != null) {  // it is done once it is no longer on the list, which can come a moment after the map has it
                boolean listed = live.objectives.containsKey(noted);
                if (notedListed && !listed) noted = null;
                notedListed |= listed;
            }
            if (noted == null && !notedMarker) return;
            String name = "", words = "";
            if (notedMarker) {
                name = t("Tu marca", "Your marker");
                words = t("Mantén el dedo sobre ella para quitarla.", "Hold a finger on it to remove it.");
            } else {
                name = live.objectives.containsKey(noted) ? live.objectives.get(noted) : "";
                for (String[] q : live.quests)
                    if (q[3].equals(noted)) {
                        name = q[0];
                        words = q[1];
                    }
                if (name.isEmpty()) name = noted.equals("0") ? t("Historia principal", "Main story") : t("Misión", "Quest");
            }
            float u = u(), left = place.left + 2 * u, right = place.right - 2 * u, width = right - left - 4 * u;
            text.setTextSize(3.4f * u);
            if (!words.equals(noteText) || width != noteWidth) {
                noteText = words;
                noteWidth = width;
                noteLines = words.isEmpty() ? new String[0] : wrap(words, width);
            }
            int rows = Math.min(7, noteLines.length);
            float height = rows == 0 ? 8 * u : (11 + 4.6f * rows) * u;
            float top = !notedBelow ? place.top + 2 * u : place.bottom - height - (live.status.isEmpty() && stolen == 0 ? 2 : 9.5f) * u;
            fill.setColor(PAPER);
            c.drawRect(left, top, right, top + height, fill);
            line.setColor(INK);
            line.setStrokeWidth(0.4f * u);
            c.drawRect(left, top, right, top + height, line);
            text.setColor(INK);
            for (int k = 0; k < rows; k++) {
                String row = k == rows - 1 && rows < noteLines.length ? noteLines[k] + "…" : noteLines[k];
                c.drawText(row, left + 2 * u, top + (12.4f + 4.6f * k) * u, text);
            }
            if (rows > 0) {
                line.setStrokeWidth(0.3f * u);
                c.drawLine(left + 2 * u, top + 7.6f * u, right - 2 * u, top + 7.6f * u, line);
            }
            fit(4, name, width);
            c.drawText(name, left + 2 * u, top + 5.4f * u, text);
            text.setTextSize(4 * u);
        }

        // The buttons beside the map. A tap uses the item, or takes the other weapon set or the pod's next program; holding one
        // opens a list over the map, to choose from. A swipe on the pod's takes the next pod.
        final String[] SHORTCUTS = {t("POD", "POD"), t("ARMA", "WEAPON"), t("OBJETO", "ITEM")};
        static final int POD = 0, WEAPON = 1, ITEM = 2;
        private static final float SHORTCUT = 20;  // their width
        private static final float LIST = 50, LIST_ROW = 8.6f, SET_ROW = 17;
        private static final long HOLD = 450;     // ms
        private static final long AGAIN = 500;    // ms in which a second tap does not use another item
        private static final long ANSWER = 1500;  // ms that the game may take to show what was asked for
        private Lettering shortcutNames;
        private int pressed = -1;    // the button under the finger, -1: none
        private int opened = -1;     // the button whose list is open, -1: none
        private boolean ours;        // the touch began on the buttons or the list: nothing of it is for the map
        private boolean held;        // it has opened a list
        private float listScroll;
        private long used = -AGAIN;  // when the last item was
        private String aimed;        // the number of the pod that the button is for while the one that is out is not known, null: the first
        // What was asked for and is not in the state yet, so that a quick second tap goes on from there; null: nothing.
        private String askedSet, askedProgram, askedPod, askedOut;
        private long askedSetAt, askedProgramAt, askedOutAt;

        private float shortcutLeft() { return getWidth() - (4 + SHORTCUT) * u(); }

        private float shortcutTop(int k) { return 17.4f * u() + k * (shortcutHeight() + 2 * u()); }

        private float shortcutHeight() { return (getHeight() - 25.8f * u() - 4 * u()) / SHORTCUTS.length; }

        private int shortcutAt(float x, float y) {
            if (x < shortcutLeft()) return -1;  // up to the edge of the screen, where a swipe may begin
            for (int k = 0; k < SHORTCUTS.length; k++) if (y >= shortcutTop(k) && y < shortcutTop(k) + shortcutHeight()) return k;
            return -1;
        }

        private android.graphics.RectF listPlace() {
            float right = shortcutLeft() - 3.6f * u();
            return new android.graphics.RectF(Math.max(4.4f * u(), right - LIST * u()), shortcutTop(0), right, getHeight() - 8.4f * u());
        }

        /** Whether a touch there is for the buttons or their list. */
        boolean onShortcuts(float x, float y) {
            return tab == 0 && (shortcutAt(x, y) >= 0 || opened >= 0 && y >= tabLine());
        }

        private final Runnable hold = new Runnable() {
            @Override
            public void run() {
                if (pressed < 0) return;
                held = true;
                Live.soundConfirm();
                open(pressed);
                pressed = -1;
                performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS);
            }
        };

        private void open(int k) {
            opened = k;
            listScroll = 0;
            invalidate();
        }

        private void closeShortcut() {
            removeCallbacks(hold);
            pressed = opened = -1;
            invalidate();
        }

        /** Whether the touch is for the buttons or their list. */
        private boolean touchShortcuts(MotionEvent e) {
            float x = e.getX(), y = e.getY();
            int action = e.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                ours = onShortcuts(x, y);
                held = dragging = pinched = false;
                downX = lastX = x;
                downY = lastY = y;
                if (ours) {
                    tapped = -1000;  // not the first half of a double tap on the map
                    pressed = shortcutAt(x, y);
                    if (pressed >= 0) postDelayed(hold, HOLD);
                    invalidate();
                }
                return ours;
            }
            if (!ours) return false;
            if (action == MotionEvent.ACTION_MOVE) {
                if (Math.hypot(x - downX, y - downY) > 2 * u()) dragging = true;
                if (pressed == POD && Math.abs(x - downX) > 3 * u() && Math.abs(x - downX) > Math.abs(y - downY)) {
                    removeCallbacks(hold);
                    pressed = -1;
                    held = true;
                    if (live.pods.size() > 1) swipePod(x < downX ? 1 : -1);
                    else invalidate();
                } else if (pressed >= 0 && shortcutAt(x, y) != pressed) {  // slid off it
                    removeCallbacks(hold);
                    pressed = -1;
                    held = true;
                    invalidate();
                } else if (dragging && !held && opened >= 0 && listPlace().contains(downX, downY)) {
                    listScroll = Math.max(0, Math.min(listScrollMost(), listScroll + lastY - y));
                    invalidate();
                }
                lastY = y;
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                removeCallbacks(hold);
                int k = pressed;
                pressed = -1;
                invalidate();
                if (action == MotionEvent.ACTION_CANCEL || held) return true;
                if (k >= 0 && opened >= 0) {
                    Live.soundConfirm();
                    open(k == opened ? -1 : k);
                }
                else if (k >= 0) tapShortcut(k);
                else if (!dragging && listPlace().contains(downX, downY)) tapList(y);
                else if (!dragging) open(-1);
            }
            return true;
        }

        private void tapShortcut(int k) {
            long now = android.os.SystemClock.uptimeMillis();
            if (k == ITEM) {
                String[] item = shortcutItem();
                if (item == null || item[1].equals("0")) {
                    Live.soundConfirm();
                    open(ITEM);
                } else if (item[4].equals("1") && now - used >= AGAIN) {
                    used = now;
                    Live.soundConfirm();
                    Live.useItem(Integer.parseInt(item[3]));
                }
            } else if (k == WEAPON) {
                if (!canChange()) return;
                Live.soundConfirm();
                takeSet(setInUse() == 0 ? 1 : 0);
            } else {
                String[] program = nextProgram();
                if (program == null || canChange()) Live.soundConfirm();
                if (program != null) takeProgram(program[2]);
                else open(POD);
            }
        }

        private void takeSet(int k) {
            Live.useSet(k);
            askedSet = String.valueOf(k);
            askedSetAt = android.os.SystemClock.uptimeMillis();
            postInvalidateDelayed(ANSWER);  // back to what the game has, should it have refused
        }

        private void takeProgram(String id) {
            String[] p = aimedPod();
            if (p == null || !canChange()) return;
            Live.useProgram(Integer.parseInt(p[2]), Integer.parseInt(id));
            askedProgram = id;
            askedPod = p[2];
            askedProgramAt = android.os.SystemClock.uptimeMillis();
            postInvalidateDelayed(ANSWER);
        }

        /** The items that can be on the button. */
        private java.util.List<String[]> usableItems() {
            java.util.ArrayList<String[]> out = new java.util.ArrayList<>();
            for (String[] item : live.items) if (Integer.parseInt(item[2]) <= 2) out.add(item);
            return out;
        }

        /** The item on the button, with a count of "0" when the chosen one is used up; until one is chosen the first; null: none. */
        private String[] shortcutItem() {
            java.util.List<String[]> items = usableItems();
            String id = kept.getString("shortcut_item", null);
            if (id == null) return items.isEmpty() ? null : items.get(0);
            for (String[] item : items) if (item[3].equals(id)) return item;
            return new String[] {kept.getString("shortcut_item_name", f("Objeto %s", "Item %s", id)), "0", "0", id, "0"};
        }

        /** 0 or 1, -1: neither. */
        private int setInUse() {
            for (int k = 0; k < live.sets.size(); k++) {
                if (!live.sets.get(k)[2].equals("1")) continue;
                if (askedSet != null && android.os.SystemClock.uptimeMillis() - askedSetAt < ANSWER) return Integer.parseInt(askedSet);
                return k;
            }
            return -1;
        }

        /** The pod on the button: the one that is out. */
        private String[] aimedPod() {
            String out = aimed;
            for (String[] p : live.pods) if (p[3].equals("1")) out = p[2];
            if (askedOut != null && android.os.SystemClock.uptimeMillis() - askedOutAt < ANSWER) out = askedOut;
            for (String[] p : live.pods) if (p[2].equals(out)) return p;
            return live.pods.isEmpty() ? null : live.pods.get(0);
        }

        /** Takes the next pod, or the one before. */
        private void swipePod(int by) {
            int n = live.pods.size();
            if (canChange()) Live.soundConfirm();
            takePod(live.pods.get((live.pods.indexOf(aimedPod()) + by + n) % n)[2]);
        }

        private void takePod(String number) {
            boolean known = false;
            for (String[] p : live.pods) known |= p[3].equals("1");
            if (known) {
                Live.usePod(Integer.parseInt(number));
                askedOut = number;
                askedOutAt = android.os.SystemClock.uptimeMillis();
                postInvalidateDelayed(ANSWER);
            } else {
                aimed = number;  // only on the button
            }
            invalidate();
        }

        private String programOf(String[] p) {
            boolean waits = askedProgram != null && p[2].equals(askedPod) && android.os.SystemClock.uptimeMillis() - askedProgramAt < ANSWER;
            return waits ? askedProgram : p[1];
        }

        /** The one after the pod's own in the list; null: there is no other. As in the game's menu, another pod may have the same. */
        private String[] nextProgram() {
            String[] p = aimedPod();
            if (p == null) return null;
            int n = live.programs.size(), at = -1;
            for (int k = 0; k < n; k++) if (live.programs.get(k)[2].equals(programOf(p))) at = k;
            return n == 0 || n == 1 && at == 0 ? null : live.programs.get((at + 1) % n);
        }

        /** The name of another pod than p that has the program, null: none has. */
        private String otherPod(String program, String[] p) {
            for (String[] other : live.pods) if (other != p && programOf(other).equals(program)) return other[0];
            return null;
        }

        private float listRow() { return (opened == WEAPON ? SET_ROW : LIST_ROW) * u(); }

        private float listRowsTop() { return listPlace().top + 9.6f * u(); }

        private float listRowsBottom() { return listPlace().bottom - 6.5f * u(); }

        private int listPods() { return opened == POD && live.pods.size() > 1 ? live.pods.size() : 0; }

        private int listRows() {
            return opened == ITEM ? usableItems().size() : opened == WEAPON ? live.sets.size() : listPods() + live.programs.size();
        }

        private float listScrollMost() { return Math.max(0, listRows() * listRow() + listGap() - (listRowsBottom() - listRowsTop())); }

        private float listGap() { return listPods() > 0 ? 2.5f * u() : 0; }  // between the pods and the programs

        private float listRowTop(int k) { return listRowsTop() - listScroll + k * listRow() + (k >= listPods() ? listGap() : 0); }

        private void tapList(float y) {
            if (y < listRowsTop() || y >= listRowsBottom()) return;
            int row = -1;
            for (int k = 0; k < listRows(); k++) if (y >= listRowTop(k) && y < listRowTop(k) + listRow()) row = k;
            if (row < 0) return;
            if (opened == ITEM || canChange()) Live.soundConfirm();
            if (opened == ITEM) {
                String[] item = usableItems().get(row);
                kept.edit().putString("shortcut_item", item[3]).putString("shortcut_item_name", item[0]).apply();
            } else if (opened == WEAPON) {
                if (canChange() && row != setInUse()) takeSet(row);
            } else if (row < listPods()) {
                if (live.pods.get(row) != aimedPod()) takePod(live.pods.get(row)[2]);
                return;  // now its program
            } else {
                takeProgram(live.programs.get(row - listPods())[2]);
            }
            open(-1);
        }

        private void shortcuts(Canvas c) {
            float u = u(), left = shortcutLeft(), right = left + SHORTCUT * u, mid = (left + right) / 2, high = shortcutHeight();
            String[] item = shortcutItem(), p = aimedPod();
            int set = setInUse();
            for (int k = 0; k < SHORTCUTS.length; k++) {
                boolean on = k == pressed || k == opened;
                boolean any = k == ITEM ? item != null && !item[1].equals("0") : k == WEAPON ? !live.sets.isEmpty() : p != null;
                float top = shortcutTop(k), middle = top + high / 2;
                int colour = on ? PAPER : any ? INK : faint(INK);
                back(c, left, top, right, top + high, on);
                fill.setColor(colour);
                c.drawRect(left + 1.2f * u, top + 1.3f * u, left + 3.5f * u, top + 3.6f * u, fill);
                if (shortcutNames != null) {
                    c.save();
                    c.translate(left + 4.4f * u, top + 2.45f * u + shortcutNames.height / 2);
                    c.drawPath(shortcutNames.words[k], fill);
                    c.restore();
                }
                // The game's symbols for the skills, the weapons and the items, as on the tabs; ours until they are known.
                if (symbols != null) symbols.drawLarge(c, k == POD ? 4 : k == WEAPON ? 3 : 2, mid, middle - 2.6f * u, Math.round(9 * u), colour);
                else sign(c, k, mid, middle - 2.6f * u, colour);
                if (k == ITEM) {
                    word(c, item == null ? t("Sin objetos", "No items") : item[0], mid, middle + 4.9f * u, 2.6f, colour);
                    if (item != null) word(c, f("Quedan: %s", "%s left", item[1]), mid, middle + 9.2f * u, 2.8f, colour);
                } else if (k == WEAPON && any) {
                    word(c, set < 0 ? "-" : f("Set %d", "Set %d", set + 1), mid, middle + 3.9f * u, 3.2f, colour);
                    for (int j = 0; j < 2 && set >= 0; j++) {
                        String id = live.sets.get(set)[j];
                        if (!id.equals("-")) word(c, weaponName(id), mid, middle + (7.2f + 2.7f * j) * u, 2.2f, colour);
                    }
                } else if (k == POD && any) {
                    word(c, programName(programOf(p)), mid, middle + 4.9f * u, 2.6f, colour);
                    word(c, p[0], mid, middle + 9.2f * u, 2.8f, colour);
                    // As in the game's own box for the pods, with a single one too.
                    arrow(c, left + 1.3f * u, middle - 2.6f * u, 1, colour);
                    arrow(c, right - 1.3f * u, middle - 2.6f * u, -1, colour);
                    // A swipe goes to the others: a square for each pod.
                    int n = live.pods.size();
                    for (int j = 0; j < n && n > 1; j++) {
                        fill.setColor(live.pods.get(j) == p ? colour : faint(colour));
                        float x = right - (1.2f + 2 * (n - j) - 0.8f) * u;
                        c.drawRect(x, top + 1.9f * u, x + 1.2f * u, top + 3.1f * u, fill);
                    }
                }
            }
        }

        /** In the middle of a button, `size` in hundredths of the screen or as much smaller as it needs. */
        private void word(Canvas c, String s, float mid, float y, float size, int colour) {
            float u = u();
            text.setColor(colour);
            text.setTextSize(size * u);
            text.setTextSize(size * u * Math.min(1, (SHORTCUT - 1.6f) * u / Math.max(1, text.measureText(s))));
            c.drawText(s, mid - text.measureText(s) / 2, y, text);
        }

        /** The game's sign for more to a side: a notched arrowhead with a square behind it. x, y: its tip; back: 1 if the rest is to the right, -1 to the left. */
        private void arrow(Canvas c, float x, float y, int back, int colour) {
            android.graphics.Path p = new android.graphics.Path();
            p.moveTo(0, 0);
            for (float[] to : new float[][]{{11, -16.5f}, {13, -16.5f}, {13, -3}, {9, -3}, {9, 3}, {13, 3}, {13, 16.5f}, {11, 16.5f}}) p.lineTo(to[0], to[1]);
            p.close();
            p.addRect(17, -3.3f, 23.6f, 3.3f, android.graphics.Path.Direction.CW);
            float s = 0.11f * u();
            c.save();
            c.translate(x, y);
            c.scale(s * back, s);
            fill.setColor(colour);
            c.drawPath(p, fill);
            c.restore();
        }

        /** The buttons' pictures until the game's are known: a pod, two swords and a bottle. x, y: the middle. */
        private void sign(Canvas c, int kind, float x, float y, int colour) {
            float s = 0.064f * u();
            android.graphics.Path p = new android.graphics.Path();
            if (kind == ITEM) {
                strokes(p, -16, -46, 16, -46);
                strokes(p, -11, -46, -11, -22, -34, 6, -34, 44, 34, 44, 34, 6, 11, -22, 11, -46);
                strokes(p, 0, 0, 0, 34);
                strokes(p, -17, 17, 17, 17);
            } else if (kind == WEAPON) {
                for (int side = -1; side <= 1; side += 2) {
                    strokes(p, -42 * side, -44, 42 * side, 42);
                    strokes(p, 8 * side, 36, 36 * side, 8);
                }
            } else {
                p.addRect(-26, -40, 26, 6, android.graphics.Path.Direction.CW);
                strokes(p, -10, -24, 10, -24);
                for (int side = -1; side <= 1; side += 2) {
                    strokes(p, 26 * side, -20, 44 * side, -20, 44 * side, 14, 34 * side, 30);
                    strokes(p, 12 * side, 6, 12 * side, 22);
                }
            }
            c.save();
            c.translate(x, y);
            c.scale(s, s);
            line.setColor(colour);
            line.setStrokeWidth(7);
            c.drawPath(p, line);
            c.restore();
        }

        private static void strokes(android.graphics.Path p, float... points) {
            p.moveTo(points[0], points[1]);
            for (int k = 2; k < points.length; k += 2) p.lineTo(points[k], points[k + 1]);
        }

        /** The open button's list, over the right part of the map. */
        private void list(Canvas c) {
            float u = u();
            android.graphics.RectF at = listPlace();
            fill.setColor(PAPER);
            c.drawRect(at, fill);
            line.setColor(INK);
            line.setStrokeWidth(0.4f * u);
            c.drawRect(at, line);
            float left = at.left + 2 * u, right = at.right - 2 * u;
            String[] titles = {t("Programa de pod", "Pod program"), t("Set de armas", "Weapon set"), t("Objeto de este botón", "Item on this button")};
            String change = t("Toca uno para usarlo", "Tap one to switch to it");
            String[] help = {listPods() > 0 ? t("Toca un pod y luego su programa", "Tap a pod, then its program") : change, change,
                    t("Toca uno para ponerlo en el botón", "Tap one to put it on the button")};
            String[] none = {noPrograms(), noWeapons(), t("No hay objetos para usar.", "No items to use.")};
            fit(3.6f, titles[opened], right - left);
            c.drawText(titles[opened], left, at.top + 6 * u, text);
            line.setStrokeWidth(0.3f * u);
            c.drawLine(left, at.top + 7.6f * u, right, at.top + 7.6f * u, line);
            String below = listRows() == 0 ? none[opened] : help[opened];
            fit(2.7f, below, right - left);
            c.drawText(below, left, at.bottom - 2.4f * u, text);
            text.setTextSize(4 * u);
            listScroll = Math.max(0, Math.min(listScrollMost(), listScroll));
            c.save();
            c.clipRect(at.left, listRowsTop() - u, at.right, listRowsBottom());
            String[] item = shortcutItem(), pod = aimedPod();
            for (int k = 0; k < listRows(); k++) {
                float y = listRowTop(k);
                if (y + listRow() < listRowsTop() || y > listRowsBottom()) continue;
                if (opened == ITEM) {
                    String[] i = usableItems().get(k);
                    bar(c, left, right, y, i[3].equals(item[3]), i[0], i[1]);
                } else if (opened == WEAPON) {
                    boolean on = k == setInUse();
                    bar(c, left, right, y, on, weaponSet(k), on ? inUse() : "");
                    text.setTextSize(3.2f * u);
                    for (int j = 0; j < 2; j++) {
                        String id = live.sets.get(k)[j];
                        if (!id.equals("-")) c.drawText(weaponName(id), left + 6 * u, y + (11 + 4 * j) * u, text);
                    }
                    text.setTextSize(4 * u);
                } else if (k < listPods()) {
                    String[] p = live.pods.get(k);
                    bar(c, left, right, y, p == pod, p[0], programName(programOf(p)));
                } else {
                    String[] program = live.programs.get(k - listPods());
                    String other = pod == null ? null : otherPod(program[2], pod);
                    bar(c, left, right, y, pod != null && program[2].equals(programOf(pod)), program[0], other != null ? other : level(program[1]));
                }
            }
            c.restore();
        }

        /** How much of the way from the middle to an icon, atX, atY from it, is in view, all of the icon: 1 when its own place is. */
        private float inside(float atX, float atY, Live.OwnMap.Quad q, float halfWidth, float halfHeight) {
            float x = Math.abs(atX) / Math.max(1, halfWidth - q.halfWidth * 1.3f);
            float y = Math.abs(atY) / Math.max(1, halfHeight - q.halfHeight * 1.3f);
            return 1 / Math.max(1, Math.max(x, y));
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

        /** Behind an entry or a button. As in the game's menu, the chosen one is dark, between two thin lines. */
        private void back(Canvas c, float left, float top, float right, float bottom, boolean on) {
            fill.setColor(on ? PICKED : BAR);
            c.drawRect(left, top, right, bottom, fill);
            if (!on) return;
            float u = u();
            line.setColor(INK);
            line.setStrokeWidth(0.25f * u);
            c.drawLine(left, top - 0.65f * u, right, top - 0.65f * u, line);
            c.drawLine(left, bottom + 0.65f * u, right, bottom + 0.65f * u, line);
        }

        /** The game's marks: an arrow, a square and a tick; a cross for a failed quest. x, y: the left and the middle. */
        private void mark(Canvas c, int kind, float x, float y, int colour) {
            float u = u();
            fill.setColor(colour);
            line.setColor(colour);
            line.setStrokeWidth(0.5f * u);
            if (kind == ALL) {
                c.drawRect(x + 0.2f * u, y - 1.3f * u, x + 2.8f * u, y + 1.3f * u, fill);
            } else if (kind == ACTIVE) {
                c.drawRect(x, y - 0.4f * u, x + 1.7f * u, y + 0.4f * u, fill);
                android.graphics.Path head = new android.graphics.Path();
                head.moveTo(x + 1.6f * u, y - 1.3f * u);
                head.lineTo(x + 3.2f * u, y);
                head.lineTo(x + 1.6f * u, y + 1.3f * u);
                head.close();
                c.drawPath(head, fill);
            } else if (kind == CLEARED) {
                c.drawLine(x + 0.2f * u, y, x + 1.2f * u, y + 1.1f * u, line);
                c.drawLine(x + 1.2f * u, y + 1.1f * u, x + 3 * u, y - 1.1f * u, line);
            } else {
                c.drawLine(x + 0.4f * u, y - 1.1f * u, x + 2.6f * u, y + 1.1f * u, line);
                c.drawLine(x + 0.4f * u, y + 1.1f * u, x + 2.6f * u, y - 1.1f * u, line);
            }
        }

        private void quests(Canvas c) {
            float u = u(), w = getWidth();
            if (live.money == null && live.quests.isEmpty()) {
                lines(c, t("Aquí verás tus misiones cuando se cargue una partida. Puede tardar un minuto.", "Your quests will be shown here once a save is loaded. This can take a minute."));
                return;
            }
            // The game's three lists in one row; an empty one is faint, as in its menu.
            int list = shownList();
            for (int k = 0; k < QUESTS.length; k++) {
                boolean any = hasQuests(k), on = any && k == list;
                float left = listLeft(k), right = listLeft(k + 1) - u;
                if (any) {
                    back(c, left, 31 * u, right, 37 * u, on);
                } else {
                    fill.setColor(faint(BAR));
                    c.drawRect(left, 31 * u, right, 37 * u, fill);
                }
                int colour = on ? PAPER : any ? INK : faint(INK);
                mark(c, k, left + 1.2f * u, 34 * u, colour);
                text.setColor(colour);
                text.setTextSize(3.4f * u);
                text.setTextSize(3.4f * u * Math.min(1, (right - left - 6.2f * u) / text.measureText(QUESTS[k])));
                c.drawText(QUESTS[k], left + 5.2f * u, 35.2f * u, text);
            }
            text.setColor(INK);
            text.setTextSize(4 * u);
            if (quests.isEmpty()) c.drawText(t("Aún no hay misiones.", "No quests yet."), 4 * u, itemsTop() + 5 * u, text);
            c.save();
            c.clipRect(0, itemsTop(), w, listBottom());
            for (QuestRow row : quests) {
                float y = itemsTop() - scroll + row.top;
                if (y + row.height < itemsTop() || y > listBottom()) continue;
                fill.setColor(BAR);
                c.drawRect(4 * u, y, w - 4 * u, y + 6.8f * u, fill);
                mark(c, row.state == RUNNING ? ACTIVE : row.state == DONE ? CLEARED : -1, 5.3f * u, y + 3.4f * u, INK);
                text.setTextSize(4 * u);
                text.setTextSize(4 * u * Math.min(1, (w - 16 * u) / text.measureText(row.name)));
                c.drawText(row.name, 10 * u, y + 4.8f * u, text);
                text.setTextSize(3.6f * u);
                for (int k = 0; k < row.text.length; k++) c.drawText(row.text[k], 6 * u, y + (11 + 5 * k) * u, text);
                float below = y + (row.text.length == 0 ? ROW : ROW + 2 + 5 * row.text.length) * u;
                for (String[] need : row.needs) {
                    boolean enough = Integer.parseInt(need[1]) >= Integer.parseInt(need[2]);
                    fill.setColor(faint(BAR));
                    c.drawRect(6 * u, below, w - 6 * u, below + (NEED - 0.8f) * u, fill);
                    if (enough) mark(c, CLEARED, 7.3f * u, below + 2.6f * u, INK);
                    String numbers = need[1] + " / " + need[2];
                    text.setTextSize(3.6f * u);
                    float left = w - 8 * u - text.measureText(numbers);
                    c.drawText(numbers, left, below + 3.9f * u, text);
                    fit(3.6f, need[0], left - 14 * u);
                    c.drawText(need[0], 12 * u, below + 3.9f * u, text);
                    below += NEED * u;
                }
            }
            c.restore();
            text.setTextSize(4 * u);
        }

        private static int faint(int colour) { return (colour & 0xffffff) | ((colour >>> 24) * 2 / 5) << 24; }

        private void items(Canvas c) {
            float u = u(), w = getWidth();
            if (live.money == null) {
                lines(c, t("Aquí verás tus objetos cuando se cargue una partida. Puede tardar un minuto.", "Your items will be shown here once a save is loaded. This can take a minute."));
                return;
            }
            // The kinds, as many as the game's menu has, in one row.
            for (int k = 0; k <= kinds(); k++) {
                boolean on = k - 1 == kind;
                float left = kindLeft(k), right = kindLeft(k + 1) - u;
                back(c, left, 31 * u, right, 37 * u, on);
                text.setColor(on ? PAPER : INK);
                String name = k == 0 ? t("TODO", "ALL") : KINDS[k - 1];
                text.setTextSize(2.9f * u);
                text.setTextSize(2.9f * u * Math.min(1, (right - left - 1.2f * u) / text.measureText(name)));
                c.drawText(name, (left + right - text.measureText(name)) / 2, 35 * u, text);
            }
            text.setColor(INK);
            text.setTextSize(4 * u);
            if (rows.isEmpty()) c.drawText(t("No hay nada aquí.", "Nothing here."), 4 * u, itemsTop() + 5 * u, text);
            c.save();
            c.clipRect(0, itemsTop() - u, w, listBottom());  // the line above a chosen first one
            float y = itemsTop() - scroll;
            for (String[] row : rows) {
                if (y > itemsTop() - (ROW + 1) * u && y < listBottom()) {
                    if (row.length == 1) {
                        c.drawText(row[0], 4 * u, y + 5 * u, text);
                        line.setColor(INK);
                        line.setStrokeWidth(0.3f * u);
                        c.drawLine(4 * u, y + 6.5f * u, w - 4 * u, y + 6.5f * u, line);
                    } else {
                        boolean on = row[3].equals(chosen);
                        String right = on ? t("TOCA OTRA VEZ PARA USAR", "TAP AGAIN TO USE") + "   " + row[1] : row[1];
                        back(c, 4 * u, y, w - 4 * u, y + 6.8f * u, on);
                        fill.setColor(on ? PAPER : INK);
                        text.setColor(on ? PAPER : INK);
                        c.drawRect(5.5f * u, y + 2.2f * u, 8 * u, y + 4.7f * u, fill);
                        fit(4, right, 0.5f * w);
                        float wide = text.measureText(right);
                        c.drawText(right, w - 6 * u - wide, y + 4.8f * u, text);
                        fit(4, row[0], w - 18 * u - wide);
                        c.drawText(row[0], 10 * u, y + 4.8f * u, text);
                        text.setTextSize(4 * u);
                        text.setColor(INK);
                    }
                }
                y += ROW * u;
            }
            c.restore();
            String g = live.money + " G";
            c.drawText(g, w - 4 * u - text.measureText(g), getHeight() - 11 * u, text);
        }

        /** A name on the left and a word on the right of a bar, y: its top. */
        private void bar(Canvas c, float left, float right, float y, boolean on, String name, String end) {
            float u = u();
            back(c, left, y, right, y + 6.8f * u, on);
            fill.setColor(on ? PAPER : INK);
            text.setColor(on ? PAPER : INK);
            c.drawRect(left + 1.5f * u, y + 2.2f * u, left + 4 * u, y + 4.7f * u, fill);
            fit(3.4f, end, 0.5f * (right - left));
            float wide = end.isEmpty() ? 0 : text.measureText(end) + 2 * u;
            c.drawText(end, right - 2 * u - text.measureText(end), y + 4.7f * u, text);
            text.setTextSize(4 * u);
            text.setTextSize(4 * u * Math.min(1, (right - left - 8 * u - wide) / text.measureText(name)));
            c.drawText(name, left + 6 * u, y + 4.8f * u, text);
            text.setTextSize(4 * u);
            text.setColor(INK);
        }

        // Words that more than one of the tabs and lists has.
        private static String level(String n) { return f("Nv. %s", "Lv. %s", n); }

        private static String weaponSet(int k) { return f("Set de armas %d", "Weapon Set %d", k + 1); }

        private static String inUse() { return t("EN USO", "IN USE"); }

        private static String noWeapons() { return t("Aún no hay armas.", "No weapons yet."); }

        private static String noPrograms() { return t("Aún no hay programas.", "No programs yet."); }

        /** Sets the text's size, in hundredths of the screen, or as much smaller as s needs. */
        private void fit(float size, String s, float width) {
            text.setTextSize(size * u());
            text.setTextSize(size * u() * Math.min(1, width / Math.max(1, text.measureText(s))));
        }

        private String weaponName(String id) {
            for (String[] w : live.weapons) if (w[2].equals(id)) return w[0];
            return id.equals("0") ? live.fists.isEmpty() ? t("Puños", "Bare Fists") : live.fists : f("Arma %s", "Weapon %s", id);
        }

        private void weapons(Canvas c) {
            float u = u(), w = getWidth();
            if (live.loadout < 0) {
                lines(c, t("Aquí verás tus armas cuando se cargue una partida. Puede tardar un minuto.", "Your weapons will be shown here once a save is loaded. This can take a minute."));
                return;
            }
            for (int k = 0; k < live.sets.size(); k++) {
                String[] set = live.sets.get(k);
                boolean on = set[2].equals("1");
                float left = k == 0 ? 4 * u : w / 2 + u, right = k == 0 ? w / 2 - u : w - 4 * u;
                bar(c, left, right, 30.6f * u, on, weaponSet(k), on ? inUse() : canChange() ? t("USAR", "TAP TO USE") : "");
                for (int j = 0; j < 2; j++)
                    if (!set[j].equals("-")) bar(c, left, right, (39.6f + ROW * j) * u, slot == 2 * k + j, weaponName(set[j]), j == 0 ? t("Ligero", "Light") : t("Pesado", "Heavy"));
            }
            if (live.weapons.isEmpty()) c.drawText(noWeapons(), 4 * u, weaponsTop() + 5 * u, text);
            c.save();
            c.clipRect(0, weaponsTop(), w, listBottom());
            float y = weaponsTop() - scroll;
            for (String[] weapon : weaponRows()) {
                boolean worn = false;
                for (String[] set : live.sets) worn |= !weapon[2].equals("0") && (set[0].equals(weapon[2]) || set[1].equals(weapon[2]));
                if (y > weaponsTop() - ROW * u && y < listBottom())
                    bar(c, 4 * u, w - 4 * u, y, false, weapon[0], (worn ? t("EQUIPADA", "EQUIPPED") + "   " : "") + level(weapon[1]));
                y += ROW * u;
            }
            c.restore();
        }

        private boolean canChange() { return !live.sets.isEmpty() && live.sets.get(0)[3].equals("1"); }

        // A set's name: that set in hand. One of its places, then a weapon: the weapon goes there.
        private void tapWeapons(float x, float y) {
            if (!canChange()) return;
            float u = u();
            int k = x < getWidth() / 2f ? 0 : 1;
            if (y >= 30 * u && y < 38.4f * u) {
                if (!live.sets.get(k)[2].equals("1")) {
                    Live.soundConfirm();
                    Live.useSet(k);
                }
                slot = -1;
            } else if (y >= 39 * u && y < (39 + 2 * ROW) * u) {
                int j = y < (39.4f + ROW) * u ? 0 : 1;
                if (live.sets.get(k)[j].equals("-")) return;
                Live.soundConfirm();
                slot = slot == 2 * k + j ? -1 : 2 * k + j;
                scroll = 0;
            } else if (slot >= 0 && y >= weaponsTop() && y < listBottom()) {
                java.util.List<String[]> rows = weaponRows();
                int row = (int) ((y - weaponsTop() + scroll) / (ROW * u));
                if (row >= rows.size()) return;
                Live.soundConfirm();
                Live.equip(slot / 2, slot % 2, Integer.parseInt(rows.get(row)[2]));
                slot = -1;
                scroll = 0;
            }
            invalidate();
        }

        // A pod, then a program: the pod gets it. With one pod only the program.
        private void tapPrograms(float y) {
            if (!canChange()) return;
            float row = ROW * u(), below = y - podRows() * row - programsDown();
            if (y < podRows() * row) {
                Live.soundConfirm();
                String tapped = live.pods.get((int) (y / row))[2];
                pod = tapped.equals(pod) ? null : tapped;
            } else if (below >= 0 && below < live.programs.size() * row && podToFill() != null) {
                Live.soundConfirm();
                Live.useProgram(Integer.parseInt(podToFill()), Integer.parseInt(live.programs.get((int) (below / row))[2]));
                pod = null;
            }
            invalidate();
        }

        private void skills(Canvas c) {
            float u = u(), w = getWidth();
            if (live.loadout < 0) {
                lines(c, t("Aquí verás tus programas de pod y chips cuando se cargue una partida. Puede tardar un minuto.", "Your pod programs and chips will be shown here once a save is loaded. This can take a minute."));
                return;
            }
            for (int k = 0; k < SKILLS.length; k++) {
                boolean on = k == skillList;
                float left = skillLeft(k), right = skillLeft(k + 1) - u;
                back(c, left, 31 * u, right, 37 * u, on);
                text.setColor(on ? PAPER : INK);
                String name = k == live.loadout + 1 ? f("%s (en uso)", "%s (in use)", SKILLS[k]) : SKILLS[k];
                text.setTextSize(3.4f * u);
                text.setTextSize(3.4f * u * Math.min(1, (right - left - 2 * u) / text.measureText(name)));
                c.drawText(name, (left + right - text.measureText(name)) / 2, 35.2f * u, text);
            }
            text.setColor(INK);
            text.setTextSize(4 * u);
            java.util.List<String[]> rows = skillRows();
            if (rows.isEmpty()) c.drawText(skillList == 0 ? noPrograms() : t("Este set está vacío.", "This set is empty."), 4 * u, itemsTop() + 5 * u, text);
            c.save();
            c.clipRect(0, itemsTop() - u, w, listBottom());
            float y = itemsTop() - scroll;
            for (int k = 0; k < podRows(); k++) {
                String[] p = live.pods.get(k);
                bar(c, 4 * u, w - 4 * u, y, p[2].equals(pod), p[0], programName(p[1]));
                y += ROW * u;
            }
            y += programsDown();
            for (String[] row : rows) {
                if (y > itemsTop() - (ROW + 1) * u && y < listBottom())
                    if (row.length == 1) bar(c, 4 * u, w - 4 * u, y, true, row[0], t("TOCAR", "TAP"));
                    else bar(c, 4 * u, w - 4 * u, y, skillList == 0 && inPod(row[2]), row[0], skillList == 0 ? level(row[1]) : f("Coste %s", "Cost %s", row[1]));
                y += ROW * u;
            }
            c.restore();
        }
    }
}
