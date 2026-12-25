package org.bomb2k5.app;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.ColorFilter;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

/** The theme of the web page (web/themes/lab.css) for Android: same colours, same places. */
public final class Look {
    /** The bronze laboratory. */
    public static final int PAGE = 0xff443a30, PANEL = 0xff1f1f20, PANEL_ALT = 0xff302f2e, WELL = 0xff171717, TAB = 0xff322a22;
    public static final int TEXT = 0xfff6f1ea, TEXT_2 = 0xffe2d6c8, MUTED = 0xffbfb4a8, BORDER = 0xff6d6055, RULE = 0xff85745f;
    public static final int ACCENT = 0xffff9350, ACCENT_INK = 0xff2b1204;
    /** The amber display of the modules, in its black frame. */
    public static final int LCD = 0xffe6ab27, LCD_INK = 0xff2a1c04, LCD_OFF = 0xff4c4530, BEZEL = 0xff0d0e0f;
    public static final int OK = 0xff8fdc9a, ERROR = 0xffffab9c;
    /** The dusk inside the bomb, and its tubes. */
    private static final int[] DUSK = {0xff6a4a60, 0xff493f5c, 0xff35405e};
    private static final int TUBE = 0xff28585d, TUBE_DARK = 0xff173539, TUBE_LIGHT = 0xff3f7d80;
    static final int GLASS = 0xd9171c28;

    private Look() {}

    public static int dp(Context context, float value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    public static LinearLayout column(Context context) {
        LinearLayout column = new LinearLayout(context);
        column.setOrientation(LinearLayout.VERTICAL);
        return column;
    }

    public static void add(LinearLayout parent, View child, float top) {
        LinearLayout.LayoutParams layout = new LinearLayout.LayoutParams(-1, -2);
        layout.topMargin = dp(parent.getContext(), top);
        parent.addView(child, layout);
    }

    public static TextView text(Context context, CharSequence text, float size, int colour, boolean bold) {
        TextView view = new TextView(context);
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(colour);
        if (bold) view.setTypeface(Typeface.DEFAULT_BOLD);
        return view;
    }

    static TextView heading(Context context, CharSequence text, float size) {
        TextView view = text(context, text, size, TEXT, false);
        view.setTypeface(Typeface.create("sans-serif-black", Typeface.NORMAL));
        view.setAccessibilityHeading(true);
        return view;
    }

    public static GradientDrawable surface(Context context, int fill, int border) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(fill);
        shape.setCornerRadius(dp(context, 6));
        shape.setStroke(dp(context, 1), border);
        return shape;
    }

    /** The amber display: black frame, lit glass. */
    private static Drawable displayGlass(Context context, int fill, int rim) {
        LayerDrawable glass = new LayerDrawable(new Drawable[] {surface(context, BEZEL, rim), surface(context, fill, fill)});
        glass.setLayerInset(1, dp(context, 4), dp(context, 4), dp(context, 4), dp(context, 4));
        return glass;
    }

    public static TextView display(Context context, CharSequence text, float size) {
        TextView view = text(context, text, size, LCD_INK, true);
        view.setBackground(displayGlass(context, LCD, BEZEL));
        view.setPadding(dp(context, 11), dp(context, 7), dp(context, 11), dp(context, 7));
        return view;
    }

    private static Button plain(Context context, CharSequence text, float size, int ink, int inkOff) {
        Button button = new Button(context);
        button.setText(text);
        button.setAllCaps(false);
        button.setTextSize(size);
        button.setTypeface(Typeface.DEFAULT_BOLD);
        button.setTextColor(new ColorStateList(new int[][] {{-android.R.attr.state_enabled}, {}}, new int[] {inkOff, ink}));
        button.setMinimumHeight(dp(context, 48));
        button.setMinHeight(dp(context, 48));
        button.setPadding(dp(context, 14), dp(context, 10), dp(context, 14), dp(context, 10));
        button.setStateListAnimator(null);
        return button;
    }

    private static StateListDrawable states(Drawable off, Drawable focused, Drawable pressed, Drawable normal) {
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] {-android.R.attr.state_enabled}, off);
        states.addState(new int[] {android.R.attr.state_pressed}, pressed);
        states.addState(new int[] {android.R.attr.state_focused}, focused);
        states.addState(new int[] {}, normal);
        return states;
    }

    private static GradientDrawable ringed(Context context, int fill, int ring) {
        GradientDrawable shape = surface(context, fill, ring);
        shape.setStroke(dp(context, 3), ring);
        return shape;
    }

    static Button button(Context context, CharSequence text, boolean accent) {
        int fill = accent ? ACCENT : PANEL_ALT;
        Button button = plain(context, text, 15, accent ? ACCENT_INK : TEXT, MUTED);
        button.setBackground(states(surface(context, PANEL, BORDER), ringed(context, fill, TEXT),
                surface(context, accent ? 0xffffb283 : BORDER, BORDER), surface(context, fill, accent ? ACCENT : BORDER)));
        return button;
    }

    static Button playButton(Context context, CharSequence text) {
        Button button = plain(context, text, 22, LCD_INK, MUTED);
        button.setTypeface(Typeface.create("sans-serif-black", Typeface.NORMAL));
        button.setMinimumHeight(dp(context, 68));
        button.setBackground(states(displayGlass(context, LCD_OFF, BORDER), displayGlass(context, LCD, 0xffffffff),
                displayGlass(context, 0xfff4c04a, BORDER), displayGlass(context, LCD, BORDER)));
        return button;
    }

    /** A dashed box to touch; amber when `chosen`. */
    static Drawable dropzone(Context context, boolean chosen) {
        GradientDrawable box = new GradientDrawable();
        box.setColor(GLASS);
        box.setCornerRadius(dp(context, 5));
        box.setStroke(dp(context, 2), chosen ? LCD : 0xffbfb4c0, dp(context, 6), chosen ? 0 : dp(context, 4));
        GradientDrawable focused = new GradientDrawable();
        focused.setColor(PANEL);
        focused.setCornerRadius(dp(context, 5));
        focused.setStroke(dp(context, 3), TEXT);
        return states(box, focused, focused, box);
    }

    static TextView stepMark(Context context, String number, boolean now) {
        TextView mark = heading(context, number, 15);
        mark.setTextColor(BEZEL);
        mark.setGravity(Gravity.CENTER);
        GradientDrawable plate = ringed(context, 0xff7e868a, now ? 0xff4a8df0 : 0xff5f666a);
        plate.setCornerRadius(dp(context, 9));
        mark.setBackground(plate);
        mark.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        return mark;
    }

    abstract static class Drawn extends Drawable {
        final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

        @Override
        public void setAlpha(int alpha) {}

        @Override
        public void setColorFilter(ColorFilter filter) {}

        @SuppressWarnings("deprecation")
        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }

    /** The window where the game is: violet dusk, framed by striped tubes. */
    static final class Stage extends Drawn {
        private final float unit;

        Stage(Context context) {
            unit = context.getResources().getDisplayMetrics().density;
        }

        @Override
        public void draw(Canvas canvas) {
            Rect box = getBounds();
            canvas.save();
            canvas.clipRect(box);
            paint.setShader(null);
            paint.setStyle(Paint.Style.FILL);
            canvas.drawColor(TUBE);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(3 * unit);
            float slant = box.height() * 0.3f;
            for (float x = box.left - slant; x < box.right + slant; x += 12 * unit) {
                paint.setColor(TUBE_DARK);
                canvas.drawLine(x + slant, box.top, x, box.bottom, paint);
                paint.setColor(TUBE_LIGHT);
                canvas.drawLine(x + slant + 4 * unit, box.top, x + 4 * unit, box.bottom, paint);
            }
            canvas.restore();
            paint.setStyle(Paint.Style.FILL);
            float frame = 10 * unit;
            RectF inside = new RectF(box.left + frame, box.top + frame, box.right - frame, box.bottom - frame);
            paint.setShader(new LinearGradient(inside.left, inside.top, inside.left + inside.width() * 0.17f, inside.bottom,
                    DUSK, new float[] {0, 0.48f, 1}, Shader.TileMode.CLAMP));
            canvas.drawRoundRect(inside, 3 * unit, 3 * unit, paint);
        }
    }

    /** The white rings that turn around the choices in the game's menu. Still here. */
    static final class Rings extends Drawn {
        private static final float[][] THIN = {{194, 50}, {260, 40}, {319, 48}, {22, 53}, {90, 53}}, THICK = {{241, 17}, {9, 14}, {146, 16}};

        @Override
        public void draw(Canvas canvas) {
            Rect box = getBounds();
            float unit = Math.min(box.width(), box.height()) / 200f;
            paint.setStyle(Paint.Style.STROKE);
            paint.setColor(0x73ffffff);
            paint.setStrokeWidth(3 * unit);
            for (int angle = 0; angle < 360; angle += 4) arc(canvas, box, 78 * unit, angle, 1.4f);
            paint.setStrokeWidth(4 * unit);
            for (float[] a : THIN) arc(canvas, box, 91 * unit, a[0], a[1]);
            paint.setStrokeWidth(9 * unit);
            for (float[] a : THICK) arc(canvas, box, 87 * unit, a[0], a[1]);
        }

        private void arc(Canvas canvas, Rect box, float radius, float from, float sweep) {
            float x = box.exactCenterX(), y = box.exactCenterY();
            canvas.drawArc(x - radius, y - radius, x + radius, y + radius, from, sweep, false, paint);
        }
    }
}
