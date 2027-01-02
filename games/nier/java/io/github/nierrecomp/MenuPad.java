package io.github.nierrecomp;

import android.graphics.Rect;
import android.os.Handler;
import android.os.Looper;
import android.view.FocusFinder;
import android.view.View;
import android.view.ViewGroup;

import java.util.ArrayList;

/**
 * The menu during play by controller: the entry that it is at, which is the one with the focus. The menu's windows do not get keys,
 * as the game would lose the focus then, so the runtime says what was pressed (menu_pad.h) and this moves the focus.
 */
final class MenuPad {
    // MenuPad::Word of menu_pad.h
    static final int STILL = 0, UP = 1, DOWN = 2, LEFT = 3, RIGHT = 4, OK = 5, AWAY = 6, TAB_BEFORE = 7, TAB_NEXT = 8, PAGE_BEFORE = 9, PAGE_NEXT = 10;
    private static final int[] WAYS = {0, View.FOCUS_UP, View.FOCUS_DOWN, View.FOCUS_LEFT, View.FOCUS_RIGHT};
    private static final int WAIT = 400, EVERY = 90;  // ms: a direction that is held

    /** The menu's parts, null while they are not there. */
    interface Menu {
        TopMenu strip();
        ViewGroup panel();
        void away();          // out of the panel, or of the menu
        void tab(int by);     // the one before or after
        void page(int by);    // the same within the panel
    }

    private final Menu menu;
    private final Handler clock = new Handler(Looper.getMainLooper());
    private View at;
    private int way, place = -1;  // place: of the entry that was pressed last, among the panel's

    MenuPad(Menu menu) { this.menu = menu; }

    void word(int w) {
        if (w <= RIGHT) {
            clock.removeCallbacks(again);
            way = w;
            if (w == STILL) return;
            move(WAYS[w]);
            clock.postDelayed(again, WAIT);
        } else if (w == OK) ok();
        else if (w == AWAY) menu.away();
        else if (w == TAB_BEFORE || w == TAB_NEXT) menu.tab(w == TAB_NEXT ? 1 : -1);
        else if (w == PAGE_BEFORE || w == PAGE_NEXT) menu.page(w == PAGE_NEXT ? 1 : -1);
    }

    void stop() {
        clock.removeCallbacks(again);
        at = null;
    }

    private final Runnable again = new Runnable() {
        @Override
        public void run() {
            move(WAYS[way]);
            clock.postDelayed(this, EVERY);
        }
    };

    /** To the strip: its tab that is open, else the first. */
    void toStrip() {
        if (menu.strip() != null) to(menu.strip().marked());
    }

    /** To where one begins in the panel: its tab that is open, else the first entry. */
    void toPanel() {
        if (menu.panel() == null) return;
        ArrayList<View> all = entries(menu.panel());
        for (View v : all)
            if (v.isSelected()) {
                to(v);
                return;
            }
        if (!all.isEmpty()) to(all.get(0));
    }

    /** The list was made anew: the entry in the place of the one that was there gets the focus. */
    void renewed() {
        if (at == null || at.isAttachedToWindow()) return;
        Object tag = at.getTag();
        View now = tag == null || menu.panel() == null ? null : menu.panel().findViewWithTag(tag);
        if (now == null && menu.panel() != null && place >= 0) {
            ArrayList<View> all = entries(menu.panel());
            if (place < all.size()) now = all.get(place);
        }
        if (now != null) to(now);
        else toPanel();
    }

    private void ok() {
        if (at == null || !at.isAttachedToWindow()) return;
        ViewGroup panel = menu.panel();
        place = panel == null ? -1 : entries(panel).indexOf(at);
        at.performClick();
        renewed();
    }

    private void move(int direction) {
        ViewGroup strip = menu.strip(), panel = menu.panel();
        if (at == null || !at.isAttachedToWindow()) {
            if (panel != null) toPanel();
            else toStrip();
            return;
        }
        boolean up = direction == View.FOCUS_UP, down = direction == View.FOCUS_DOWN, inPanel = panel != null && within(at, panel);
        View next = next(inPanel ? panel : strip, direction);
        if (next != null && !up && !down && !beside(at, next)) next = null;
        if (next != null) to(next);
        else if (up && inPanel) toStrip();
        else if (down && !inPanel) toPanel();
    }

    // FocusFinder leaves out what takes no focus by touch while the screen was last touched, so all of it does for this moment.
    private View next(ViewGroup root, int direction) {
        if (root == null) return null;
        ArrayList<View> all = entries(root);
        for (View v : all) v.setFocusableInTouchMode(true);
        View next = FocusFinder.getInstance().findNextFocus(root, at, direction);
        for (View v : all) v.setFocusableInTouchMode(v == at);
        return next == at ? null : next;
    }

    // Only this one takes the focus by touch: one that did not have it yet would need a second touch to be pressed.
    private void to(View v) {
        if (v == null) return;
        View before = at;
        at = v;
        v.setFocusableInTouchMode(true);
        v.requestFocus();
        if (before == null || before == v) return;
        ViewGroup strip = menu.strip(), panel = menu.panel();
        if (strip != null && panel != null && within(before, strip) != within(v, strip)) rest(within(v, strip) ? panel : strip);
        before.setFocusableInTouchMode(false);
    }

    // Each part is a window with a focus of its own. Android gives a window's first entry the focus when it is taken from another,
    // so the part itself gets it, where it is not seen.
    private static void rest(ViewGroup part) {
        part.setDefaultFocusHighlightEnabled(false);
        part.setDescendantFocusability(ViewGroup.FOCUS_BEFORE_DESCENDANTS);
        part.setFocusableInTouchMode(true);
        part.requestFocus();
    }

    private static ArrayList<View> entries(ViewGroup root) {
        ArrayList<View> all = new ArrayList<>();
        root.addFocusables(all, View.FOCUS_DOWN, View.FOCUSABLES_ALL);
        all.remove(root);  // it takes touches, for which Android counts it too
        return all;
    }

    private static boolean within(View v, View root) {
        for (Object p = v; p instanceof View; p = ((View) p).getParent()) if (p == root) return true;
        return false;
    }

    private static boolean beside(View a, View b) {
        Rect one = new Rect(), other = new Rect();
        a.getDrawingRect(one);
        b.getDrawingRect(other);
        int[] p = new int[2];
        a.getLocationInWindow(p);
        one.offset(p[0], p[1]);
        b.getLocationInWindow(p);
        other.offset(p[0], p[1]);
        return one.top < other.bottom && other.top < one.bottom;
    }
}
