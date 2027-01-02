package io.github.nierrecomp;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.text.TextUtils;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.TextView;

/** The bar that says that an achievement was earned, at the bottom left of the game's screen for a few seconds (GameActivity). */
final class AchievementPopup extends LinearLayout {
    static final int TIME = 6000;  // ms
    private final Paint fill = new Paint();
    private final float u;

    /** @param width of the game's screen in pixels, @param height as well */
    AchievementPopup(Context c, int width, int height, String above, String name, android.graphics.Bitmap picture) {
        super(GameMenu.scaled(c, width, height));
        c = getContext();
        u = MenuLook.unit(c);
        setWillNotDraw(false);
        setGravity(Gravity.CENTER_VERTICAL);
        setPadding(px(20), px(9), px(22), px(9));
        setClickable(true);
        addView(new MenuLook.Medal(c, true, picture), new LayoutParams(px(48), px(48)));
        LinearLayout says = new LinearLayout(c);
        says.setOrientation(VERTICAL);
        says.addView(MenuLook.text(c, above, 12, MenuLook.INK));
        TextView n = MenuLook.text(c, name, 18, MenuLook.INK);
        n.setMaxWidth(px(300));
        n.setMaxLines(2);
        n.setEllipsize(TextUtils.TruncateAt.END);
        says.addView(n);
        LayoutParams p = new LayoutParams(LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        p.leftMargin = px(12);
        addView(says, p);
        setMinimumWidth(px(318));
    }

    @Override
    protected void onDraw(Canvas c) {
        c.drawColor(MenuLook.PAPER);
        fill.setColor(MenuLook.INK);
        c.drawRect(0, 0, 7 * u, getHeight(), fill);
        c.drawRect(10 * u, 0, 11.5f * u, getHeight(), fill);
        c.drawRect(getWidth() - 12 * u, getHeight() - 12 * u, getWidth() - 6 * u, getHeight() - 6 * u, fill);
    }

    private int px(float dp) { return Math.round(dp * MenuLook.unit(getContext())); }
}
