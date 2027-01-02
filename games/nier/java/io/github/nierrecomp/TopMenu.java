package io.github.nierrecomp;

import android.content.Context;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * The port's menu during play, a strip along the top of the game's screen: on Back or a swipe from the top edge (GameActivity).
 * Its tabs open the achievements (AchievementMenu) or the settings (GameMenu) at the right, below it. The game goes on meanwhile.
 */
final class TopMenu extends FrameLayout {
    static final int ACHIEVEMENTS = 0, SETTINGS = 1;
    static final int HIGH = 76;  // dp: the tabs and the line below them

    interface Opener { void open(int tab); }

    private final MenuLook.Tabs tabs;
    private final TextView count;

    /** @param width of the game's screen in pixels, @param height as well */
    TopMenu(Context c, int width, int height, final Opener opener, final Runnable close) {
        super(GameMenu.scaled(c, width, height));
        c = getContext();
        setClickable(true);  // nothing behind it gets a touch
        LinearLayout all = new LinearLayout(c);
        all.setOrientation(LinearLayout.VERTICAL);
        LinearLayout row = new LinearLayout(c);
        row.setGravity(Gravity.CENTER_VERTICAL);
        tabs = new MenuLook.Tabs(c, true);
        String[] names = {Lang.t("Logros", "Achievements"), Lang.t("Ajustes", "Settings")};
        for (int k = 0; k < names.length; k++) {
            final int which = k;
            tabs.add(names[k]).setOnClickListener(new OnClickListener() {
                @Override
                public void onClick(View v) { opener.open(which); }
            });
        }
        row.addView(tabs, new LinearLayout.LayoutParams(px(330), LinearLayout.LayoutParams.WRAP_CONTENT));
        count = MenuLook.text(c, "", 14, MenuLook.INK);
        count.setGravity(Gravity.END);
        row.addView(count, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        MenuLook.Bar x = new MenuLook.Bar(c, MenuLook.Bar.STRONG, 14, 34);
        x.set(Lang.t("Cerrar", "Close"), "");
        x.setMinimumWidth(px(90));
        x.setOnClickListener(new OnClickListener() {
            @Override
            public void onClick(View v) { close.run(); }
        });
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.leftMargin = px(14);
        row.addView(x, p);
        p = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        p.leftMargin = p.rightMargin = px(14);
        all.addView(row, p);
        all.addView(new MenuLook.Ornament(c));
        addView(MenuLook.page(c, all, Math.min(px(GameMenu.WIDE), height - high())));  // the grid as in the panels below it
    }

    /** In pixels. */
    int high() { return px(HIGH); }

    /** Which tab is marked, -1: none. */
    void mark(int tab) { tabs.open(tab); }

    /** That tab's view, the first's when none is. */
    View marked() { return tabs.marked(); }

    /** For while the achievements are open; -1: nothing is said. */
    void earned(int n) { count.setText(n < 0 ? "" : Lang.f("%d de %d conseguidos", "%d of %d earned", n, Achievements.COUNT)); }

    private int px(float dp) { return Math.round(dp * MenuLook.unit(getContext())); }
}
