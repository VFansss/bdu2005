// SPDX-License-Identifier: AGPL-3.0-only
// Adapted from TouchOverlayView.java of hell2k: one set of buttons for each minigame instead of LITE/FULL.
// The buttons hide while real ones are used, and when the player touches the picture instead.
package org.bomb2k5.app;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;

import java.util.Collection;

public final class TouchOverlayView extends View {
    // PSP SceCtrlButtons bitmasks (matching src/host/kernel.hpp).
    private static final int BTN_SELECT   = 0x0001;
    private static final int BTN_START    = 0x0008;
    private static final int BTN_UP       = 0x0010;
    private static final int BTN_RIGHT    = 0x0020;
    private static final int BTN_DOWN     = 0x0040;
    private static final int BTN_LEFT     = 0x0080;
    private static final int BTN_L        = 0x0100;
    private static final int BTN_R        = 0x0200;
    private static final int BTN_TRIANGLE = 0x1000;
    private static final int BTN_CIRCLE   = 0x2000;
    private static final int BTN_CROSS    = 0x4000;
    private static final int BTN_SQUARE   = 0x8000;

    // Not buttons of the PSP: groups that are shown together.
    private static final int DPAD = BTN_UP | BTN_RIGHT | BTN_DOWN | BTN_LEFT;
    private static final int STICK = 0x10000;
    private static final int DEFUSE = 0x20000;
    private static final int DEFUSE_BUTTONS = BTN_L | BTN_R | BTN_SELECT;  // the command of debug mode

    private static final int CANCEL = 0x40000;  // Triangle, in the middle

    private static final float STICK_REACH = 36f;  // kReach in board_touch.cpp

    private static final int TAPS_TO_HIDE = 4;  // on the picture, without using a button in between
    private static final long LONG_TAP_MS = 500L;  // a finger that stays counts as one more tap each time
    private static final long FADE_MS = 350L;
    private static final long MENU_HOLD_MS = 650L;
    private static final long START_TAP_MS = 350L;    // on START - HOLD MENU: longer is a hold given up
    private static final long START_PRESS_MS = 100L;  // enough for the game to see it

    public interface Listener {
        void onInputChanged(int buttons, int lx, int ly);
        void onMenuRequested();
        /** The player put the buttons away, or took them back. */
        void onModeChanged(boolean onPicture);
        /** The stick that the finger is moving on the picture, or null: middle and knob, in pixels of 480x272. */
        float[] getFingerStick();
    }

    private final Listener listener;
    private final float dp;

    private final Paint fillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint activeFillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint strokePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint signPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint menuHoldFillPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path clipPath = new Path();

    private int shown = 0;
    private int kept = 0;              // those that stay when the others are away
    private float[] fingerStick = null;
    private boolean fingerDown = false;
    private boolean physical = false;  // the player uses real buttons
    private boolean canHide = false;   // only where the picture itself can be touched
    private boolean onPicture = false;  // the player touches the picture, and wants no buttons where it can be touched
    private boolean away = false;      // so now there are only START - HOLD MENU and the gamepad that brings the others back
    private boolean scene = false;     // only START, which skips it and says so
    private long awaySince = 0L;
    private int taps = 0;
    private long tapCounted = 0L;      // when the last one was, for a finger that stays
    private boolean onPictureNow = false;  // that finger came down on the picture
    private boolean startTapped = false;   // START of START - HOLD MENU is down
    private int touchedButtons = 0;        // by the fingers, without it
    private String speed = "";         // text at the top, empty for none
    private int currentButtons = 0;
    private int currentLx = 128;
    private int currentLy = 128;
    private int analogPointerId = -1;
    private int menuPointerId = -1;
    private long menuHoldStartMs = 0L;
    private boolean menuHoldTriggered = false;

    // Layout geometry (recomputed on size change).
    private final RectF menuRect = new RectF();
    private final RectF startMenuRect = new RectF();
    private final RectF padRect = new RectF();
    private final RectF speedRect = new RectF();
    private final RectF defuseRect = new RectF();
    private final RectF lRect = new RectF();
    private final RectF rRect = new RectF();
    private final RectF selectRect = new RectF();
    private final RectF startRect = new RectF();
    private final RectF cancelRect = new RectF();

    private float dpadCx, dpadCy, dpadRadius;
    private float analogCx, analogCy, analogRadius, analogThumbR;
    private float faceCx, faceCy, faceOrbit, faceBtnR;

    public TouchOverlayView(Context context, Listener listener) {
        super(context);
        this.listener = listener;
        this.dp = context.getResources().getDisplayMetrics().density;

        fillPaint.setStyle(Paint.Style.FILL);
        fillPaint.setColor(Color.argb(90, 20, 24, 34));

        activeFillPaint.setStyle(Paint.Style.FILL);
        activeFillPaint.setColor(Color.argb(180, 74, 158, 255));

        menuHoldFillPaint.setStyle(Paint.Style.FILL);
        menuHoldFillPaint.setColor(Color.argb(185, 195, 215, 245));

        strokePaint.setStyle(Paint.Style.STROKE);
        strokePaint.setStrokeWidth(1.5f * dp);
        strokePaint.setColor(Color.argb(175, 235, 240, 255));

        signPaint.setStyle(Paint.Style.STROKE);
        signPaint.setStrokeWidth(1.7f);  // of a sign 18 wide
        signPaint.setStrokeJoin(Paint.Join.ROUND);
        signPaint.setStrokeCap(Paint.Cap.ROUND);
        signPaint.setColor(Color.WHITE);

        textPaint.setColor(Color.WHITE);
        textPaint.setTextAlign(Paint.Align.CENTER);
        textPaint.setFakeBoldText(true);
    }

    private static int bit(String name) {
        switch (name) {
            case "dpad": return DPAD;
            case "stick": return STICK;
            case "l": return BTN_L;
            case "r": return BTN_R;
            case "cross": return BTN_CROSS;
            case "circle": return BTN_CIRCLE;
            case "square": return BTN_SQUARE;
            case "triangle": return BTN_TRIANGLE;
            case "start": return BTN_START;
            case "select": return BTN_SELECT;
            case "defuse": return DEFUSE;
            case "cancel": return CANCEL;
            default: return 0;
        }
    }

    /**
     * The buttons to show, with the names of config/controls.json. `touch`: the picture itself can be touched here.
     * `stay`: those that do not go away with the others. `loading`: between two places, where the buttons stay as they were.
     */
    public void setShown(Collection<String> names, Collection<String> stay, boolean touch, boolean loading, boolean skip) {
        canHide = touch;
        if (scene != skip) {
            scene = skip;
            invalidate();
        }
        if (!loading && !skip) setAway(onPicture && touch);
        kept = 0;
        for (String name : stay) kept |= bit(name);
        int now = 0;
        for (String name : names) now |= bit(name);
        if (now == shown) return;
        shown = now;
        if (!isShown(STICK)) analogPointerId = -1;
        send(touchedButtons & (isShown(CANCEL) ? shown | BTN_TRIANGLE : shown), isShown(STICK) ? currentLx : 128, isShown(STICK) ? currentLy : 128);
        invalidate();
    }

    /** Frame rate and translated code, at the top in every mode. Empty: nothing. */
    public void setSpeed(String text) {
        if (text.equals(speed)) return;
        speed = text;
        invalidate();
    }

    private void setAway(boolean now) {
        taps = 0;
        if (away == now) return;
        away = now;
        awaySince = SystemClock.uptimeMillis();
        invalidate();
    }

    /** How the player left it the last time. */
    public void restoreMode(boolean now) {
        onPicture = now;
        setAway(now);
        awaySince = 0L;  // without fading
    }

    private void setOnPicture(boolean now) {
        if (onPicture != now && listener != null) listener.onModeChanged(now);
        onPicture = now;
        setAway(now);
    }

    /** Real buttons hide these ones, except HOLD MENU, until the screen is touched again. */
    public void setPhysical(boolean used) {
        if (physical == used) return;
        physical = used;
        if (used) {
            analogPointerId = -1;
            send(0, 128, 128);
        }
        invalidate();
    }

    private boolean isPadVisible() { return !physical; }
    /** Without the other buttons START is in one with HOLD MENU: a tap is the first, holding it the second. */
    private boolean isStartInMenu() { return away && !scene && !physical; }

    private boolean isShown(int button) {
        return (shown & button) != 0 && (!away || (kept & button) != 0 || (button == BTN_START && scene));
    }

    private void tapStart() {
        startTapped = true;
        send(touchedButtons, currentLx, currentLy);
        postDelayed(() -> {
            startTapped = false;
            send(touchedButtons, currentLx, currentLy);
        }, START_PRESS_MS);
    }

    private void send(int touched, int lx, int ly) {
        touchedButtons = touched;
        int buttons = startTapped ? touched | BTN_START : touched;
        if (buttons == currentButtons && lx == currentLx && ly == currentLy) return;
        currentButtons = buttons;
        currentLx = lx;
        currentLy = ly;
        if (listener != null) listener.onInputChanged(buttons, lx, ly);
        invalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        boolean portrait = h > w;
        float margin = 14f * dp;
        float topY = (portrait ? 18f : 12f) * dp;
        float pillH = 34f * dp;
        float menuW = 94f * dp;
        float speedW = 150f * dp;
        padRect.set(margin, topY, margin + pillH, topY + pillH);
        speedRect.set((w - speedW) * 0.5f, topY, (w + speedW) * 0.5f, topY + pillH);
        defuseRect.set(padRect.right + 10f * dp, topY, padRect.right + 10f * dp + menuW, topY + pillH);
        menuRect.set(w - margin - menuW, topY, w - margin, topY + pillH);
        startMenuRect.set(w - margin - 146f * dp, topY, w - margin, topY + pillH);

        float shoulderW = 84f * dp;
        float shoulderH = 38f * dp;
        float shoulderY = topY + pillH + 10f * dp;
        lRect.set(margin, shoulderY, margin + shoulderW, shoulderY + shoulderH);
        rRect.set(w - margin - shoulderW, shoulderY, w - margin, shoulderY + shoulderH);

        float unit = Math.min(w, h);
        float ssW = 74f * dp;
        float ssH = 30f * dp;
        float ssGap = 16f * dp;

        if (portrait) {
            // In portrait, place SELECT/START cleanly at the bottom and raise the D-pad & face buttons
            // into the open band beneath the 16:9 PSP viewport so controls never feel cramped or overlap.
            float gameH = w * (272f / 480f);
            float gameBottom = h * 0.5f + gameH * 0.5f;
            float ssY = h - margin - ssH - 18f * dp;
            selectRect.set(w * 0.5f - ssW - ssGap * 0.5f, ssY, w * 0.5f - ssGap * 0.5f, ssY + ssH);
            startRect.set(w * 0.5f + ssGap * 0.5f, ssY, w * 0.5f + ssW + ssGap * 0.5f, ssY + ssH);
            cancelRect.set(w * 0.5f - ssW * 0.6f, ssY - ssH - ssGap * 0.5f, w * 0.5f + ssW * 0.6f, ssY - ssGap * 0.5f);

            dpadRadius = Math.max(50f * dp, Math.min(68f * dp, unit * 0.185f));
            faceBtnR = Math.max(23f * dp, Math.min(30f * dp, unit * 0.082f));
            faceOrbit = faceBtnR * 1.52f;

            float bandTop = gameBottom + 14f * dp;
            float bandBottom = ssY - 16f * dp;
            float clusterRadius = Math.max(dpadRadius, faceOrbit + faceBtnR);
            float controlsCy = (bandTop + bandBottom) * 0.5f;
            float minCy = bandTop + clusterRadius;
            float maxCy = bandBottom - clusterRadius;
            if (minCy <= maxCy) {
                controlsCy = Math.max(minCy, Math.min(maxCy, controlsCy));
            } else {
                controlsCy = bandBottom - clusterRadius;
            }

            dpadCx = margin + dpadRadius + 6f * dp;
            dpadCy = controlsCy;
            faceCx = w - margin - faceOrbit - faceBtnR - 6f * dp;
            faceCy = controlsCy;

            analogRadius = Math.max(26f * dp, Math.min(34f * dp, unit * 0.095f));
            analogThumbR = analogRadius * 0.44f;
            analogCx = dpadCx + dpadRadius + analogRadius + 8f * dp;
            analogCy = Math.min(bandBottom - analogRadius, controlsCy + dpadRadius * 0.45f);
        } else {
            dpadRadius = Math.max(52f * dp, Math.min(72f * dp, unit * 0.20f));
            dpadCx = margin + dpadRadius + 10f * dp;
            dpadCy = h - margin - dpadRadius - 12f * dp;

            analogRadius = Math.max(30f * dp, Math.min(40f * dp, unit * 0.11f));
            analogThumbR = analogRadius * 0.44f;
            analogCx = dpadCx + dpadRadius + analogRadius + 14f * dp;
            analogCy = h - margin - analogRadius - 8f * dp;

            faceBtnR = Math.max(24f * dp, Math.min(32f * dp, unit * 0.088f));
            faceOrbit = faceBtnR * 1.55f;
            faceCx = w - margin - faceOrbit - faceBtnR - 8f * dp;
            faceCy = h - margin - faceOrbit - faceBtnR - 8f * dp;

            float ssY = h - margin - ssH;
            selectRect.set(w * 0.5f - ssW - ssGap * 0.5f, ssY, w * 0.5f - ssGap * 0.5f, ssY + ssH);
            startRect.set(w * 0.5f + ssGap * 0.5f, ssY, w * 0.5f + ssW + ssGap * 0.5f, ssY + ssH);
            cancelRect.set(w * 0.5f - ssW * 0.6f, ssY - ssH - ssGap * 0.5f, w * 0.5f + ssW * 0.6f, ssY - ssGap * 0.5f);
        }
    }

    private RectF menuNow() { return isStartInMenu() ? startMenuRect : menuRect; }

    private float getMenuHoldProgress() {
        if (menuPointerId < 0) return 0f;
        long elapsed = Math.max(0L, SystemClock.uptimeMillis() - menuHoldStartMs);
        return Math.min(1f, elapsed / (float) MENU_HOLD_MS);
    }

    @Override
    protected void onDraw(Canvas c) {
        super.onDraw(c);
        float corner = 16f * dp;

        boolean minimalGamepadHud = physical || away;  // HOLD MENU stays, but dim
        if (!speed.isEmpty()) drawPill(c, speedRect, corner, speed, false, fillPaint, 10f * dp);

        // Neutral hold-to-exit MENU pill (modeled after smashset-forever: no distracting red,
        // fills smoothly left-to-right while held to prevent accidental taps).
        float holdProgress = getMenuHoldProgress();
        if (menuPointerId >= 0 && !menuHoldTriggered) {
            if (holdProgress >= 1f) {
                menuHoldTriggered = true;
                menuPointerId = -1;
                if (listener != null) listener.onMenuRequested();
            } else {
                postInvalidateOnAnimation();
            }
        }
        RectF menu = menuNow();
        Paint menuBg = new Paint(fillPaint);
        Paint menuStroke = new Paint(strokePaint);
        if (minimalGamepadHud && holdProgress <= 0f) {
            menuBg.setAlpha(55);
            menuStroke.setAlpha(95);
        }
        c.drawRoundRect(menu, corner, corner, menuBg);
        if (holdProgress > 0f) {
            c.save();
            clipPath.reset();
            clipPath.addRoundRect(menu, corner, corner, Path.Direction.CW);
            c.clipPath(clipPath);
            c.drawRect(menu.left, menu.top,
                    menu.left + menu.width() * holdProgress, menu.bottom, menuHoldFillPaint);
            c.restore();
        }
        c.drawRoundRect(menu, corner, corner, menuStroke);
        textPaint.setTextSize(10.5f * dp);
        textPaint.setColor(holdProgress > 0.45f
                ? Color.rgb(18, 22, 34)
                : (minimalGamepadHud ? Color.argb(150, 255, 255, 255) : Color.WHITE));
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float menuTextY = menu.centerY() - (fm.ascent + fm.descent) * 0.5f;
        c.drawText(holdProgress > 0f ? "HOLD..." : isStartInMenu() ? "START - HOLD MENU" : "HOLD MENU", menu.centerX(), menuTextY, textPaint);

        if (!isPadVisible()) return;

        if (isShown(BTN_START)) drawPill(c, startRect, 14f * dp, scene ? "SKIP" : "START", (currentButtons & BTN_START) != 0, fillPaint, 11f * dp);
        if (scene) return;
        if (isShown(CANCEL)) drawPill(c, cancelRect, 14f * dp, "CANCEL", (currentButtons & BTN_TRIANGLE) != 0, fillPaint, 11f * dp);
        drawPad(c, corner);
        if (!away) {
            drawFingerStick(c);
            return;
        }
        float left = 1f - (SystemClock.uptimeMillis() - awaySince) / (float) FADE_MS;
        if (left > 0f) {
            c.saveLayerAlpha(0f, 0f, getWidth(), getHeight(), Math.round(255f * left));
            away = false;  // drawn as they were
            drawPad(c, corner);
            away = true;
            c.restore();
            postInvalidateOnAnimation();
        }
        drawFingerStick(c);
        c.drawOval(padRect, fillPaint);
        c.drawOval(padRect, strokePaint);
        drawGamepad(c, padRect.centerX(), padRect.centerY(), 10.5f * dp);
    }

    /** Appears where the finger came down, in the puzzles where it is a stick. */
    private void drawFingerStick(Canvas c) {
        if (fingerStick == null) return;
        float scale = Math.min(getWidth() / 480f, getHeight() / 272f);  // the picture is in the middle, as large as it can be
        float left = (getWidth() - 480f * scale) * 0.5f;
        float top = (getHeight() - 272f * scale) * 0.5f;
        float x = left + fingerStick[0] * scale;
        float y = top + fingerStick[1] * scale;
        c.drawCircle(x, y, STICK_REACH * scale, fillPaint);
        c.drawCircle(x, y, STICK_REACH * scale, strokePaint);
        x = left + fingerStick[2] * scale;
        y = top + fingerStick[3] * scale;
        c.drawCircle(x, y, STICK_REACH * 0.4f * scale, activeFillPaint);
        c.drawCircle(x, y, STICK_REACH * 0.4f * scale, strokePaint);
    }

    private final Runnable followStick = new Runnable() {
        @Override
        public void run() {
            float[] now = listener.getFingerStick();
            if (now != null || fingerStick != null) invalidate();
            fingerStick = now;
            if (fingerDown || now != null) postOnAnimation(this);
        }
    };

    /** The sign of the button that brings the others back: the gamepad of the web page. `half`: half of its width. */
    private void drawGamepad(Canvas c, float x, float y, float half) {
        c.save();
        c.translate(x, y);
        c.scale(half / 9f, half / 9f);
        c.translate(-12f, -13f);
        Path body = new Path();
        body.moveTo(7.5f, 8f);
        body.lineTo(16.5f, 8f);
        body.cubicTo(19.4f, 8f, 21.6f, 10.7f, 20.87f, 13.57f);
        body.lineTo(20f, 17.07f);
        body.cubicTo(19.6f, 18.7f, 17.7f, 19.1f, 16.6f, 17.97f);
        body.lineTo(14.5f, 16f);
        body.lineTo(9.5f, 16f);
        body.lineTo(7.4f, 17.97f);
        body.cubicTo(6.3f, 19.1f, 4.4f, 18.7f, 4f, 17.07f);
        body.lineTo(3.13f, 13.57f);
        body.cubicTo(2.4f, 10.7f, 4.6f, 8f, 7.5f, 8f);
        body.close();
        c.drawPath(body, signPaint);
        c.drawLine(8f, 11f, 8f, 14f, signPaint);
        c.drawLine(6.5f, 12.5f, 9.5f, 12.5f, signPaint);
        c.drawPoint(15.5f, 12f, signPaint);
        c.drawPoint(17.5f, 13.5f, signPaint);
        c.restore();
    }

    /** Everything that hides when the player touches the picture. */
    private void drawPad(Canvas c, float corner) {
        if (isShown(DEFUSE)) drawPill(c, defuseRect, corner, "DEFUSE", (currentButtons & DEFUSE_BUTTONS) == DEFUSE_BUTTONS, fillPaint, 10.5f * dp);
        if (isShown(BTN_L)) drawPill(c, lRect, 12f * dp, "L", (currentButtons & BTN_L) != 0, fillPaint, 14f * dp);
        if (isShown(BTN_R)) drawPill(c, rRect, 12f * dp, "R", (currentButtons & BTN_R) != 0, fillPaint, 14f * dp);
        if (isShown(BTN_SELECT)) {
            drawPill(c, selectRect, 14f * dp, "SELECT", (currentButtons & BTN_SELECT) != 0, fillPaint, 11f * dp);
        }

        // D-Pad outer circle + directional arms
        if (isShown(DPAD)) {
            c.drawCircle(dpadCx, dpadCy, dpadRadius, fillPaint);
            c.drawCircle(dpadCx, dpadCy, dpadRadius, strokePaint);
            float armW = dpadRadius * 0.38f;
            float armLen = dpadRadius * 0.86f;
            drawDpadArm(c, dpadCx - armW * 0.5f, dpadCy - armLen, dpadCx + armW * 0.5f, dpadCy - armW * 0.45f, (currentButtons & BTN_UP) != 0, "\u25B2");
            drawDpadArm(c, dpadCx - armW * 0.5f, dpadCy + armW * 0.45f, dpadCx + armW * 0.5f, dpadCy + armLen, (currentButtons & BTN_DOWN) != 0, "\u25BC");
            drawDpadArm(c, dpadCx - armLen, dpadCy - armW * 0.5f, dpadCx - armW * 0.45f, dpadCy + armW * 0.5f, (currentButtons & BTN_LEFT) != 0, "\u25C0");
            drawDpadArm(c, dpadCx + armW * 0.45f, dpadCy - armW * 0.5f, dpadCx + armLen, dpadCy + armW * 0.5f, (currentButtons & BTN_RIGHT) != 0, "\u25B6");
        }

        if (isShown(STICK)) {
            c.drawCircle(analogCx, analogCy, analogRadius, fillPaint);
            c.drawCircle(analogCx, analogCy, analogRadius, strokePaint);
            float nubX = analogCx + ((currentLx - 128) / 128f) * (analogRadius - analogThumbR * 0.6f);
            float nubY = analogCy + ((currentLy - 128) / 128f) * (analogRadius - analogThumbR * 0.6f);
            c.drawCircle(nubX, nubY, analogThumbR, analogPointerId >= 0 ? activeFillPaint : fillPaint);
            c.drawCircle(nubX, nubY, analogThumbR, strokePaint);
        }

        // PSP Face Buttons (Triangle, Circle, Cross, Square)
        if (isShown(BTN_TRIANGLE)) drawFaceButton(c, faceCx, faceCy - faceOrbit, "\u25B3", Color.rgb(90, 220, 150), (currentButtons & BTN_TRIANGLE) != 0);
        if (isShown(BTN_CIRCLE)) drawFaceButton(c, faceCx + faceOrbit, faceCy, "\u25CB", Color.rgb(255, 110, 110), (currentButtons & BTN_CIRCLE) != 0);
        if (isShown(BTN_CROSS)) drawFaceButton(c, faceCx, faceCy + faceOrbit, "\u00D7", Color.rgb(120, 180, 255), (currentButtons & BTN_CROSS) != 0);
        if (isShown(BTN_SQUARE)) drawFaceButton(c, faceCx - faceOrbit, faceCy, "\u25A1", Color.rgb(235, 130, 215), (currentButtons & BTN_SQUARE) != 0);
    }

    private void drawPill(Canvas c, RectF r, float radius, String label, boolean active, Paint bg, float textSize) {
        c.drawRoundRect(r, radius, radius, active ? activeFillPaint : bg);
        c.drawRoundRect(r, radius, radius, strokePaint);
        textPaint.setTextSize(textSize);
        textPaint.setColor(Color.WHITE);
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float y = r.centerY() - (fm.ascent + fm.descent) * 0.5f;
        c.drawText(label, r.centerX(), y, textPaint);
    }

    private void drawDpadArm(Canvas c, float l, float t, float r, float b, boolean active, String glyph) {
        RectF rect = new RectF(l, t, r, b);
        c.drawRoundRect(rect, 6f * dp, 6f * dp, active ? activeFillPaint : fillPaint);
        textPaint.setTextSize(13f * dp);
        textPaint.setColor(active ? Color.WHITE : Color.argb(200, 230, 235, 245));
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float y = rect.centerY() - (fm.ascent + fm.descent) * 0.5f;
        c.drawText(glyph, rect.centerX(), y, textPaint);
    }

    private void drawFaceButton(Canvas c, float cx, float cy, String glyph, int accent, boolean active) {
        c.drawCircle(cx, cy, faceBtnR, active ? activeFillPaint : fillPaint);
        c.drawCircle(cx, cy, faceBtnR, strokePaint);
        textPaint.setTextSize(19f * dp);
        textPaint.setColor(active ? Color.WHITE : accent);
        Paint.FontMetrics fm = textPaint.getFontMetrics();
        float y = cy - (fm.ascent + fm.descent) * 0.5f;
        c.drawText(glyph, cx, y, textPaint);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int action = event.getActionMasked();
        int actionIndex = event.getActionIndex();

        // Handle top-bar actions (HOLD MENU).
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            float x = event.getX(actionIndex);
            float y = event.getY(actionIndex);
            if (menuNow().contains(x, y) && menuPointerId < 0) {
                menuPointerId = event.getPointerId(actionIndex);
                menuHoldStartMs = SystemClock.uptimeMillis();
                menuHoldTriggered = false;
                postInvalidateOnAnimation();
                return true;
            }
            if (physical) {  // the buttons come back, and this touch does not press what could not be seen
                setPhysical(false);
                return false;
            }
            if (away && !scene && padRect.contains(x, y)) {
                setOnPicture(false);
                return true;
            }
            // Capture analog pointer if touch starts inside the mini analog stick.
            if (isPadVisible() && isShown(STICK) && analogPointerId < 0) {
                float adx = x - analogCx;
                float ady = y - analogCy;
                float hitA = analogRadius * 1.35f;
                if (adx * adx + ady * ady <= hitA * hitA) {
                    analogPointerId = event.getPointerId(actionIndex);
                }
            }
        } else if (action == MotionEvent.ACTION_MOVE && menuPointerId >= 0) {
            int idx = event.findPointerIndex(menuPointerId);
            if (idx < 0 || !menuNow().contains(event.getX(idx), event.getY(idx))) {
                menuPointerId = -1;
                menuHoldTriggered = false;
                invalidate();
            } else {
                postInvalidateOnAnimation();
            }
        } else if (action == MotionEvent.ACTION_CANCEL
                || ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
                    && event.getPointerId(actionIndex) == menuPointerId)) {
            if (menuPointerId >= 0) {
                boolean tap = action != MotionEvent.ACTION_CANCEL && isStartInMenu()
                        && SystemClock.uptimeMillis() - menuHoldStartMs < START_TAP_MS;
                if (tap) tapStart();
                menuPointerId = -1;
                menuHoldTriggered = false;
                invalidate();
                if (!isPadVisible()) return true;
            }
        }

        if (!isPadVisible()) {
            return menuPointerId >= 0;
        }

        if (action == MotionEvent.ACTION_CANCEL) {
            analogPointerId = -1;
        } else if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
                && event.getPointerId(actionIndex) == analogPointerId) {
            analogPointerId = -1;
        }

        int buttons = 0;
        int lx = 128;
        int ly = 128;
        boolean hitAny = false;
        int count = event.getPointerCount();
        for (int i = 0; i < count; i++) {
            if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) && i == actionIndex) {
                continue;
            }
            if (action == MotionEvent.ACTION_CANCEL) {
                continue;
            }
            float x = event.getX(i);
            float y = event.getY(i);

            if (event.getPointerId(i) == analogPointerId) {
                hitAny = true;
                float dx = x - analogCx;
                float dy = y - analogCy;
                float dist = (float) Math.hypot(dx, dy);
                float maxDist = Math.max(1f, analogRadius);
                if (dist > maxDist) {
                    dx = (dx / dist) * maxDist;
                    dy = (dy / dist) * maxDist;
                }
                lx = Math.max(0, Math.min(255, Math.round(128f + (dx / maxDist) * 127f)));
                ly = Math.max(0, Math.min(255, Math.round(128f + (dy / maxDist) * 127f)));
                continue;
            }

            if (isShown(DEFUSE) && defuseRect.contains(x, y)) { buttons |= DEFUSE_BUTTONS; hitAny = true; continue; }
            if (isShown(BTN_L) && lRect.contains(x, y)) { buttons |= BTN_L; hitAny = true; continue; }
            if (isShown(BTN_R) && rRect.contains(x, y)) { buttons |= BTN_R; hitAny = true; continue; }
            if (isShown(BTN_SELECT) && selectRect.contains(x, y)) { buttons |= BTN_SELECT; hitAny = true; continue; }
            if (isShown(BTN_START) && startRect.contains(x, y)) { buttons |= BTN_START; hitAny = true; continue; }

            if (isShown(CANCEL) && cancelRect.contains(x, y)) { buttons |= BTN_TRIANGLE; hitAny = true; continue; }

            // D-Pad hit test (generous radius for comfortable thumb movement)
            if (isShown(DPAD)) {
                float dx = x - dpadCx;
                float dy = y - dpadCy;
                float dist2 = dx * dx + dy * dy;
                float maxR = dpadRadius * 1.18f;
                if (dist2 <= maxR * maxR) {
                    hitAny = true;
                    float deadzone = dpadRadius * 0.22f;
                    if (dist2 >= deadzone * deadzone) {
                        double angle = Math.atan2(dy, dx); // -PI..PI
                        if (angle > -Math.PI * 0.875 && angle < -Math.PI * 0.125) buttons |= BTN_UP;
                        if (angle > Math.PI * 0.125 && angle < Math.PI * 0.875) buttons |= BTN_DOWN;
                        if (angle > -Math.PI * 0.375 && angle < Math.PI * 0.375) buttons |= BTN_RIGHT;
                        if (angle > Math.PI * 0.625 || angle < -Math.PI * 0.625) buttons |= BTN_LEFT;
                    }
                    continue;
                }
            }

            // Face buttons hit test
            float hitR = faceBtnR * 1.35f;
            float hitR2 = hitR * hitR;
            if (isShown(BTN_TRIANGLE) && distSq(x, y, faceCx, faceCy - faceOrbit) <= hitR2) { buttons |= BTN_TRIANGLE; hitAny = true; }
            if (isShown(BTN_CIRCLE) && distSq(x, y, faceCx + faceOrbit, faceCy) <= hitR2) { buttons |= BTN_CIRCLE; hitAny = true; }
            if (isShown(BTN_CROSS) && distSq(x, y, faceCx, faceCy + faceOrbit) <= hitR2) { buttons |= BTN_CROSS; hitAny = true; }
            if (isShown(BTN_SQUARE) && distSq(x, y, faceCx - faceOrbit, faceCy) <= hitR2) { buttons |= BTN_SQUARE; hitAny = true; }
        }

        send(buttons, lx, ly);
        if (hitAny) {
            taps = 0;
            onPictureNow = false;
        } else if (action == MotionEvent.ACTION_DOWN) {
            onPictureNow = true;
            tapCounted = SystemClock.uptimeMillis();
            countTaps(1);
        }
        return hitAny || currentButtons != 0 || analogPointerId >= 0
                || action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL;
    }

    /** The player who keeps touching the picture, with taps or with a finger that stays, wants no buttons on it. */
    private void countTaps(int more) {
        if (!canHide || away) return;
        taps += more;
        if (taps >= TAPS_TO_HIDE) setOnPicture(true);
    }

    /** Every event of the window: those of a finger that came down on the picture do not come to this view. */
    public void watch(MotionEvent event) {
        int action = event.getActionMasked();
        fingerDown = action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL;
        if (action == MotionEvent.ACTION_DOWN) {
            removeCallbacks(followStick);
            postOnAnimation(followStick);
        }
        if (!onPictureNow || action == MotionEvent.ACTION_DOWN) return;
        long now = SystemClock.uptimeMillis();
        int stayed = (int) ((now - tapCounted) / LONG_TAP_MS);
        if (stayed > 0) {
            tapCounted = now;
            countTaps(stayed);
        }
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) onPictureNow = false;
    }

    private static float distSq(float x1, float y1, float x2, float y2) {
        float dx = x1 - x2;
        float dy = y1 - y2;
        return dx * dx + dy * dy;
    }
}
