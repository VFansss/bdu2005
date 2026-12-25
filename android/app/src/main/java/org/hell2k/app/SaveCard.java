package org.hell2k.app;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.Gravity;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.bomb2k5.app.Look;

import java.time.Instant;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.time.format.DateTimeParseException;
import java.util.Locale;

/** The three profiles of a save with their progress, as on the web page. */
public final class SaveCard {
    /** Red, blue and green wires; the records have the black and yellow of the warning tape. */
    private static final int[] COLOURS = {0xffe2402f, 0xff4a8df0, 0xff7cc243, 0xffefb52c};

    private SaveCard() {}

    /** `delta`: what replacing the save of this device with this one changes, or null. */
    public static LinearLayout build(Context context, String title, SaveSummary save, String emptyNote, SaveSummary.SaveDelta delta) {
        LinearLayout card = Look.column(context);
        int inset = Look.dp(context, 14);
        card.setPadding(inset, inset, inset, inset);
        card.setBackground(Look.surface(context, Look.PANEL, Look.BORDER));
        card.addView(Look.text(context, title, 15, Look.TEXT_2, true));
        if (save == null) {
            Look.add(card, Look.text(context, emptyNote, 14, Look.MUTED, false), 8);
            return card;
        }
        String date = date(save.updatedAt);
        if (!date.isEmpty()) Look.add(card, Look.text(context, "Saved: " + date, 13, Look.MUTED, false), 4);
        for (int i = 0; i < save.profiles.length; i++) {
            SaveSummary.Profile profile = save.profiles[i];
            if (profile == null) {
                TextView free = Look.text(context, "Profile " + (i + 1) + " is free", 13, Look.MUTED, false);
                Look.add(card, free, 14);
                continue;
            }
            LinearLayout head = new LinearLayout(context);
            head.setGravity(Gravity.CENTER_VERTICAL);
            head.addView(Look.text(context, profile.name, 17, Look.TEXT, true), new LinearLayout.LayoutParams(0, -2, 1));
            if (profile.special) head.addView(Look.display(context, "Story finished", 12));
            Look.add(card, head, 14);
            for (int part = 0; part < SaveSummary.PARTS.length; part++)
                Look.add(card, bar(context, part, profile.parts[part], delta == null ? 0 : delta.parts[i][part]), 7);
        }
        return card;
    }

    private static String date(String text) {
        try {
            return DateTimeFormatter.ofPattern("MMM d, yyyy, h:mm a", Locale.US).withZone(ZoneId.systemDefault()).format(Instant.parse(text));
        } catch (DateTimeParseException e) {
            return "";
        }
    }

    private static View bar(Context context, int part, int have, int change) {
        LinearLayout row = Look.column(context);
        LinearLayout texts = new LinearLayout(context);
        texts.addView(Look.text(context, SaveSummary.LABELS[part], 13, Look.TEXT, false), new LinearLayout.LayoutParams(0, -2, 1));
        if (change != 0) {
            TextView difference = Look.text(context, (change > 0 ? "+" : "") + change, 13, change > 0 ? Look.OK : Look.ERROR, true);
            difference.setPadding(0, 0, Look.dp(context, 10), 0);
            texts.addView(difference);
        }
        TextView figures = Look.text(context, have + " / " + SaveSummary.TOTALS[part], 13, Look.TEXT, true);
        texts.addView(figures);
        row.addView(texts);
        LinearLayout.LayoutParams size = new LinearLayout.LayoutParams(-1, Look.dp(context, 7));
        size.topMargin = Look.dp(context, 3);
        row.addView(new Bar(context, COLOURS[part], (float) have / SaveSummary.TOTALS[part], part == 3), size);
        return row;
    }

    private static final class Bar extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path outline = new Path();
        private final int colour;
        private final float part;
        private final boolean striped;

        Bar(Context context, int colour, float part, boolean striped) {
            super(context);
            this.colour = colour;
            this.part = part;
            this.striped = striped;
        }

        @Override
        protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            outline.reset();
            outline.addRoundRect(0, 0, w, h, h / 2f, h / 2f, Path.Direction.CW);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            canvas.clipPath(outline);
            canvas.drawColor(Look.PANEL_ALT);
            float end = getWidth() * part, step = Look.dp(getContext(), 15), stripe = Look.dp(getContext(), 9);
            paint.setColor(colour);
            if (!striped) canvas.drawRect(0, 0, end, getHeight(), paint);
            else for (float x = 0; x < end; x += step) canvas.drawRect(x, 0, Math.min(end, x + stripe), getHeight(), paint);
        }
    }
}
