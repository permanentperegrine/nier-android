package io.github.nierrecomp;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.view.ViewTreeObserver;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import java.text.DateFormat;
import java.util.Date;
import java.util.List;

/**
 * The achievements at the right of the game's screen, below the strip that opens them (TopMenu), as wide as the settings and in
 * their look. Touching one shows what it is for. Those that would tell the story are in a part of their own, which is closed at
 * first and does not say how many there are.
 */
final class AchievementMenu extends FrameLayout {
    private static final int INK = MenuLook.INK;
    private static final Object HIDDEN = "hidden";

    private final Achievements of;
    private final int[] counters;  // Live.achievements(); -1: not known
    private final LinearLayout list;
    private final ScrollView scroll;
    private int open = -1;     // the one whose text is shown
    private boolean unfolded;  // the hidden ones
    private View last;         // of the open one

    AchievementMenu(Context c, int width, int height, Achievements of, int[] counters) {
        super(GameMenu.scaled(c, width, height));
        this.of = of;
        this.counters = counters;
        c = getContext();
        setClickable(true);
        LinearLayout all = new LinearLayout(c);
        all.setOrientation(LinearLayout.VERTICAL);
        MenuLook.Title title = new MenuLook.Title(c, 20);
        title.set(Lang.t("Logros", "Achievements"));
        all.addView(title, across(14, 12, 14, 4));
        list = new LinearLayout(c);
        list.setOrientation(LinearLayout.VERTICAL);
        scroll = MenuLook.scroll(c, list);
        LinearLayout.LayoutParams p = across(14, 0, 4, 6);
        p.height = 0;
        p.weight = 1;
        all.addView(scroll, p);
        addView(MenuLook.page(c, all));
        View edge = new View(c);  // against the game's picture
        edge.setBackgroundColor(INK);
        addView(edge, new LayoutParams(Math.max(1, px(1.4f)), LayoutParams.MATCH_PARENT));
        fill();
    }

    int wide() { return px(GameMenu.WIDE); }

    /** Something was earned meanwhile. */
    void again() { fill(); }

    /** Shows this one's text, as if it had been touched. */
    void show(int number) {
        open = number;
        fill();
        settle(number, 0);
    }

    private void fill() {
        list.removeAllViews();
        last = null;
        heading(Lang.t("Conseguidos", "Earned"));
        List<Achievements.One> done = of.done();
        if (done.isEmpty()) list.addView(MenuLook.text(getContext(), Lang.t("Aún ninguno", "None yet"), 13, INK), across(0, 4, 0, 6));
        for (Achievements.One a : done) row(a);
        List<Achievements.One> todo = of.open(false);
        if (!todo.isEmpty()) heading(Lang.t("Por conseguir", "Still to do"));
        for (Achievements.One a : todo) row(a);
        List<Achievements.One> hidden = of.open(true);
        if (hidden.isEmpty()) return;
        MenuLook.Bar b = new MenuLook.Bar(getContext(), MenuLook.Bar.HEAD, 14, 32);
        b.set(Lang.t("Ocultos", "Hidden"), "");
        b.setActivated(unfolded);
        b.setTag(HIDDEN);
        b.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                unfolded = !unfolded;
                open = -1;
                around(v);
            }
        });
        list.addView(b, across(0, 4, 0, 0));
        if (!unfolded) {
            list.addView(MenuLook.text(getContext(), Lang.t("Estos cuentan la historia.", "These give away the story."), 12, INK), across(32, 0, 0, 8));
            return;
        }
        for (Achievements.One a : hidden) row(a);
    }

    private void row(final Achievements.One a) {
        final boolean on = a.number == open, has = of.has(a.number);
        MenuLook.Bar b = new MenuLook.Bar(getContext(), MenuLook.Bar.ROW, 14, 32);
        b.hollow = !has;
        b.set(a.name, has ? date(a) : progress(a));
        b.setSelected(on);
        b.setActivated(on);
        b.setTag(a.number);
        b.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) {
                open = on ? -1 : a.number;
                around(v);
            }
        });
        list.addView(b, across(0, 0, 0, 0));
        if (!on) return;
        LinearLayout more = new LinearLayout(getContext());
        more.setGravity(Gravity.CENTER_VERTICAL);
        more.addView(new MenuLook.Medal(getContext(), has, AchievementPictures.of(a, has)), new LinearLayout.LayoutParams(px(48), px(48)));
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1);
        p.leftMargin = px(12);
        more.addView(MenuLook.text(getContext(), a.text(), 13, INK), p);
        last = more;
        list.addView(more, across(14, 2, 0, 6));
    }

    private String date(Achievements.One a) {
        long when = of.when(a.number);
        return when == 0 ? Lang.t("Antes", "Earlier") : DateFormat.getDateInstance(DateFormat.MEDIUM).format(new Date(when));
    }

    private String progress(Achievements.One a) {
        if (a.counter < 0 || a.counter >= counters.length || counters[a.counter] < 0) return "";
        return Math.min(counters[a.counter], a.goal) + " / " + a.goal;
    }

    private void around(View touched) {
        int before = touched.getTop() - scroll.getScrollY();
        Object tag = touched.getTag();
        fill();
        settle(tag, before);
    }

    // The row stays where it was on the screen, unless what is now below it needs the room.
    private void settle(final Object tag, final int before) {
        scroll.getViewTreeObserver().addOnPreDrawListener(new ViewTreeObserver.OnPreDrawListener() {
            @Override
            public boolean onPreDraw() {
                scroll.getViewTreeObserver().removeOnPreDrawListener(this);
                View now = list.findViewWithTag(tag);
                if (now == null) return true;
                int end = last != null ? last.getBottom() : now.getBottom();
                scroll.scrollTo(0, Math.min(now.getTop(), Math.max(now.getTop() - before, end - scroll.getHeight())));
                return true;
            }
        });
        scroll.invalidate();
    }

    private void heading(String s) {
        list.addView(MenuLook.text(getContext(), s, 12.5f, INK), across(0, 6, 0, 2));
        View line = new View(getContext());
        line.setBackgroundColor(INK);
        LinearLayout.LayoutParams p = across(0, 0, 0, 2);
        p.height = Math.max(1, px(1));
        list.addView(line, p);
    }

    private int px(float dp) { return Math.round(dp * MenuLook.unit(getContext())); }

    private LinearLayout.LayoutParams across(float left, float top, float right, float bottom) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.setMargins(px(left), px(top), px(right), px(bottom));
        return p;
    }
}
