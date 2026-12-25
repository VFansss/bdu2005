package org.bomb2k5.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.text.Html;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.CompoundButton;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

import org.hell2k.app.MemoryCardActivity;
import org.hell2k.app.MemoryCardConfig;
import org.hell2k.app.SaveCard;
import org.hell2k.app.SaveSummary;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.time.LocalDate;
import java.util.Map;

/**
 * The first screen: the web page of this project (web/index.html) as an app, with the same parts and words. When the game
 * is there it starts at once, and this screen is what the player finds on the way back.
 */
public final class LauncherActivity extends Activity {
    private static final int PICK_ISO = 1, SAVE_ZIP = 2, PICK_ZIP = 3;

    private SharedPreferences settings;
    private ScrollView page;
    private ScrollView options;
    private LinearLayout stage;
    private LinearLayout card;
    private TextView status;
    private TextView cardNote;
    private Button sync;
    private Button export;
    private TextView copied;
    private ProgressBar progress;
    private boolean copying;
    private String problem;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        settings = getSharedPreferences(MemoryCardConfig.PREFS_NAME, MODE_PRIVATE);
        build();
        if (state == null && GameFiles.isReady(this)) play();
        else if (state != null && state.getBoolean("options")) openOptions();
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putBoolean("options", options != null);
    }

    @Override
    public void onConfigurationChanged(Configuration now) {
        super.onConfigurationChanged(now);
        boolean open = options != null;
        build();
        refresh();
        if (open) openOptions();
    }

    // ---- parts ----

    private int dp(float value) {
        return Look.dp(this, value);
    }

    private boolean debug() {
        return settings.getBoolean("debug", false);
    }

    private TextView body(CharSequence text) {
        TextView view = Look.text(this, text, 15, Look.TEXT_2, false);
        view.setLineSpacing(0, 1.15f);
        return view;
    }

    private TextView html(int resource, Object... values) {
        return body(Html.fromHtml(getString(resource, values), Html.FROM_HTML_MODE_COMPACT));
    }

    private void section(LinearLayout parent, int title) {
        Look.add(parent, Look.heading(this, getString(title), 21), 34);
    }

    private Button button(int text, boolean accent, View.OnClickListener action) {
        Button button = Look.button(this, getString(text), accent);
        button.setOnClickListener(action);
        return button;
    }

    /** Two views side by side, or one under the other where the letters are large. */
    private LinearLayout pair(View first, View second) {
        LinearLayout row = new LinearLayout(this);
        boolean narrow = getResources().getConfiguration().fontScale > 1.3f;
        row.setOrientation(narrow ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams left = narrow ? new LinearLayout.LayoutParams(-1, -2) : new LinearLayout.LayoutParams(0, -2, 1);
        LinearLayout.LayoutParams right = narrow ? new LinearLayout.LayoutParams(-1, -2) : new LinearLayout.LayoutParams(0, -2, 1);
        if (narrow) right.topMargin = dp(10);
        else right.setMarginStart(dp(10));
        row.addView(first, left);
        row.addView(second, right);
        return row;
    }

    /** A column as wide as is comfortable to read, in the middle of large screens, clear of the system bars. */
    private ScrollView scrolling(LinearLayout column) {
        column.setPadding(dp(16), dp(18), dp(16), dp(28));
        FrameLayout middle = new FrameLayout(this);
        int width = Math.min(getResources().getDisplayMetrics().widthPixels, dp(640));
        middle.addView(column, new FrameLayout.LayoutParams(width, -2, Gravity.CENTER_HORIZONTAL));
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setClipToPadding(false);
        scroll.setBackgroundColor(Look.PAGE);
        scroll.addView(middle);
        scroll.setOnApplyWindowInsetsListener((view, insets) -> {
            int left = insets.getSystemWindowInsetLeft(), right = insets.getSystemWindowInsetRight();
            view.setPadding(left, insets.getSystemWindowInsetTop(), right, insets.getSystemWindowInsetBottom());
            View inside = middle.getChildAt(0);
            inside.getLayoutParams().width = Math.min(getResources().getDisplayMetrics().widthPixels - left - right, dp(640));
            inside.requestLayout();
            return insets;
        });
        return scroll;
    }

    // ---- the page ----

    private void build() {
        LinearLayout column = Look.column(this);
        column.addView(header());

        stage = Look.column(this);
        stage.setGravity(Gravity.CENTER_HORIZONTAL);
        stage.setPadding(dp(26), dp(30), dp(26), dp(28));
        stage.setBackground(new Look.Stage(this));
        Look.add(column, stage, 18);
        column.addView(bar());

        section(column, R.string.memory_card);
        Look.add(column, body(getString(Portal.text(this, "relayUrl").isEmpty() ? R.string.memory_card_info : R.string.memory_card_info_sync)), 6);
        card = Look.column(this);
        Look.add(column, card, 12);
        sync = button(R.string.sync, true, v -> startActivity(new Intent(this, MemoryCardActivity.class)));
        if (!Portal.text(this, "relayUrl").isEmpty()) Look.add(column, sync, 10);
        export = button(R.string.export_saves, false, v -> exportSaves());
        Look.add(column, pair(export, button(R.string.import_saves, false, v -> pick(PICK_ZIP))), 10);
        cardNote = Look.text(this, "", 14, Look.MUTED, false);
        Look.add(column, cardNote, 10);

        section(column, R.string.controls);
        LinearLayout controls = Look.column(this);
        for (int[] row : new int[][] {{R.string.control_touch, R.string.control_touch_info}, {R.string.control_picture, R.string.control_picture_info},
                {R.string.control_menu, R.string.control_menu_info}, {R.string.control_pad, R.string.control_pad_info}}) {
            LinearLayout one = new LinearLayout(this);
            one.addView(Look.text(this, getString(row[0]), 14, Look.TEXT, true), new LinearLayout.LayoutParams(0, -2, 2));
            LinearLayout.LayoutParams right = new LinearLayout.LayoutParams(0, -2, 3);
            right.setMarginStart(dp(12));
            TextView info = body(getString(row[1]));
            info.setTextSize(14);
            one.addView(info, right);
            one.setPadding(0, dp(10), 0, dp(10));
            controls.addView(one);
            controls.addView(rule());
        }
        Look.add(column, controls, 6);

        section(column, R.string.about);
        Look.add(column, html(R.string.about_text), 8);
        Look.add(column, html(R.string.about_license), 10);
        String donation = Portal.text(this, "donationUrl"), repository = Portal.text(this, "repository");
        if (!donation.isEmpty()) {
            Look.add(column, body(getString(R.string.donate_info)), 10);
            Look.add(column, button(R.string.donate, false, v -> open(donation)), 10);
        }
        Look.add(column, pair(button(R.string.releases, false, v -> open(repository + "/releases")),
                button(R.string.compatibility, false, v -> open(repository + "/blob/master/docs/COMPATIBILITY.md"))), 10);
        TextView version = Look.text(this, getString(R.string.version, BuildConfig.VERSION_NAME), 13, Look.MUTED, false);
        Look.add(column, version, 18);
        Look.add(column, Look.text(this, getString(R.string.disclaimer), 13, Look.MUTED, false), 6);

        page = scrolling(column);
        options = null;
        setContentView(page);
    }

    private View rule() {
        View line = new View(this);
        line.setBackgroundColor(Look.RULE);
        line.setLayoutParams(new LinearLayout.LayoutParams(-1, dp(1)));
        return line;
    }

    private View header() {
        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        ImageView logo = new ImageView(this);
        logo.setImageResource(R.drawable.logo);
        logo.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        header.addView(logo, new LinearLayout.LayoutParams(dp(56), dp(56)));
        LinearLayout names = Look.column(this);
        names.setPadding(dp(12), 0, dp(8), 0);
        TextView name = Look.heading(this, getString(R.string.app_name), 27);
        name.setIncludeFontPadding(false);
        names.addView(name);
        names.addView(Look.text(this, Portal.text(this, "gameTitle"), 14, Look.TEXT_2, true));
        header.addView(names, new LinearLayout.LayoutParams(0, -2, 1));
        header.addView(button(R.string.github, false, v -> open(Portal.text(this, "repository"))), new LinearLayout.LayoutParams(-2, -2));
        return header;
    }

    /** Under the stage, as on the page: what is going on, and the options. */
    private View bar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(dp(10), dp(10), dp(10), dp(10));
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(Look.PANEL_ALT);
        float r = dp(10);
        shape.setCornerRadii(new float[] {0, 0, 0, 0, r, r, r, r});
        bar.setBackground(shape);
        status = Look.display(this, "", 14);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        bar.addView(status, new LinearLayout.LayoutParams(0, -2, 1));
        LinearLayout.LayoutParams right = new LinearLayout.LayoutParams(-2, -2);
        right.setMarginStart(dp(10));
        bar.addView(button(R.string.options, false, v -> openOptions()), right);
        return bar;
    }

    private void refresh() {
        boolean ready = GameFiles.isReady(this);
        stage.removeAllViews();
        copied = null;
        progress = null;
        if (ready && !copying) buildReady();
        else buildSetup();
        status.setText(copying ? R.string.status_copying : problem != null ? R.string.status_problem : ready ? R.string.status_ready : R.string.status_choose);

        SaveSummary save = Backup.summary(MemoryCardConfig.memoryStick(this, debug()));
        card.removeAllViews();
        card.addView(SaveCard.build(this, getString(debug() ? R.string.card_debug : R.string.card), save, getString(R.string.no_save), null));
        export.setEnabled(save != null);
        sync.setEnabled(!debug());
        sync.setText(debug() ? R.string.sync_debug : R.string.sync);
        if (cardNote.getText().length() == 0) cardNote.setText(R.string.files_app);
    }

    private void buildSetup() {
        stage.addView(step("1", R.string.step_choose));
        LinearLayout drop = Look.column(this);
        drop.setGravity(Gravity.CENTER_HORIZONTAL);
        drop.setPadding(dp(16), dp(20), dp(16), dp(20));
        drop.setBackground(Look.dropzone(this, copying));
        TextView title = Look.text(this, getString(copying ? R.string.copying_title : R.string.choose), 17, Look.TEXT, true);
        title.setGravity(Gravity.CENTER);
        drop.addView(title);
        copied = Look.text(this, problem != null ? problem : getString(R.string.choose_info), 14, problem != null ? Look.ERROR : 0xffebe3ee, false);
        copied.setGravity(Gravity.CENTER);
        Look.add(drop, copied, 6);
        if (copying) {
            progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
            progress.setProgressTintList(ColorStateList.valueOf(Look.LCD));
            progress.setProgressBackgroundTintList(ColorStateList.valueOf(Look.TEXT));
            Look.add(drop, progress, 12);
        } else {
            drop.setClickable(true);
            drop.setFocusable(true);
            drop.setOnClickListener(v -> pick(PICK_ISO));
            drop.setAccessibilityDelegate(new View.AccessibilityDelegate() {
                @Override
                public void onInitializeAccessibilityNodeInfo(View host, android.view.accessibility.AccessibilityNodeInfo info) {
                    super.onInitializeAccessibilityNodeInfo(host, info);
                    info.setClassName(Button.class.getName());
                }
            });
        }
        Look.add(stage, drop, 12);

        Look.add(stage, step("2", R.string.play), 26);
        Button play = Look.playButton(this, getString(R.string.play));
        play.setEnabled(false);
        Look.add(stage, play, 12);
        Look.add(stage, centred(copying ? R.string.wait : R.string.choose_first, 14), 10);
        Look.add(stage, centred(R.string.private_iso, 13), 22);
    }

    private View step(String number, int title) {
        LinearLayout step = new LinearLayout(this);
        step.setGravity(Gravity.CENTER_VERTICAL);
        step.addView(Look.stepMark(this, number, number.equals("1")), new LinearLayout.LayoutParams(dp(36), dp(36)));
        TextView text = Look.heading(this, getString(title), 18);
        text.setPadding(dp(12), 0, 0, 0);
        step.addView(text);
        step.setLayoutParams(new LinearLayout.LayoutParams(-1, -2));
        return step;
    }

    private TextView centred(int text, float size) {
        TextView view = Look.text(this, getString(text), size, 0xffebe3ee, false);
        view.setGravity(Gravity.CENTER);
        return view;
    }

    /** One large Play, inside the rings of the game's menu. */
    private void buildReady() {
        FrameLayout round = new FrameLayout(this);
        ImageView rings = new ImageView(this);
        rings.setBackground(new Look.Rings());
        rings.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        int size = dp(270);
        round.addView(rings, new FrameLayout.LayoutParams(size, size, Gravity.CENTER));
        LinearLayout inside = Look.column(this);
        inside.setGravity(Gravity.CENTER_HORIZONTAL);
        Button play = Look.playButton(this, "▶  " + getString(R.string.play));
        play.setContentDescription(getString(R.string.play));
        play.setOnClickListener(v -> play());
        inside.addView(play, new LinearLayout.LayoutParams(dp(210), -2));
        Look.add(inside, centred(R.string.inputs, 13), 12);
        round.addView(inside, new FrameLayout.LayoutParams(-1, -2, Gravity.CENTER));
        stage.addView(round, new LinearLayout.LayoutParams(-1, size));
        Look.add(stage, problem == null ? centred(R.string.kept, 14) : problemText(), 12);
        Look.add(stage, pair(button(R.string.choose_again, false, v -> pick(PICK_ISO)), button(R.string.remove, false, v -> remove())), 14);
    }

    private TextView problemText() {
        TextView view = Look.text(this, problem, 14, Look.ERROR, true);
        view.setGravity(Gravity.CENTER);
        return view;
    }

    // ---- extra options ----

    private void openOptions() {
        LinearLayout column = Look.column(this);
        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.addView(Look.heading(this, getString(R.string.options), 25), new LinearLayout.LayoutParams(0, -2, 1));
        header.addView(button(R.string.done, true, v -> closeOptions()), new LinearLayout.LayoutParams(-2, -2));
        column.addView(header);
        Look.add(column, body(getString(R.string.options_info)), 4);

        GameSettings game = new GameSettings(this);
        LinearLayout group = group(column, R.string.group_play);
        choice(group, game, "frame_rate", R.string.rate, R.string.rate_info, new String[] {"60", "automatic", "30"},
                new String[] {"60 FPS", getString(R.string.automatic), "30 FPS"});
        choice(group, game, "resolution", R.string.resolution, R.string.resolution_info, new String[] {"auto", "1", "2", "3", "4"},
                new String[] {getString(R.string.fit), "1× (480×272)", "2× (960×544)", "3× (1440×816)", "4× (1920×1088)"});
        toggle(group, R.string.intro, R.string.intro_info, game.get("skip_intro", "0").equals("1"),
                (view, on) -> written(game.set("skip_intro", on ? "1" : "0")));
        group = group(column, R.string.group_runtime);
        toggle(group, R.string.fps, R.string.fps_info, game.get("fps_counter", "1").equals("1"),
                (view, on) -> written(game.set("fps_counter", on ? "1" : "0")));
        toggle(group, R.string.jit, R.string.jit_info, settings.getBoolean("jit", true),
                (view, on) -> settings.edit().putBoolean("jit", on).apply());
        toggle(group, R.string.debug, R.string.debug_info, debug(), (view, on) -> settings.edit().putBoolean("debug", on).apply());

        options = scrolling(column);
        setContentView(options);
    }

    private void closeOptions() {
        options = null;
        setContentView(page);
        refresh();
    }

    @SuppressWarnings({"deprecation", "RedundantSuppression"})
    @Override
    public void onBackPressed() {
        if (options != null) closeOptions();
        else super.onBackPressed();
    }

    private LinearLayout group(LinearLayout column, int title) {
        Look.add(column, Look.heading(this, getString(title), 17), 24);
        LinearLayout group = Look.column(this);
        group.setBackground(Look.surface(this, Look.PANEL, Look.BORDER));
        group.setPadding(dp(14), dp(4), dp(14), dp(4));
        Look.add(column, group, 8);
        return group;
    }

    private LinearLayout row(LinearLayout group, int title, int info) {
        if (group.getChildCount() > 0) group.addView(rule());
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(12), 0, dp(12));
        LinearLayout texts = Look.column(this);
        texts.addView(Look.text(this, getString(title), 16, Look.TEXT, true));
        Look.add(texts, Look.text(this, getString(info), 13, Look.MUTED, false), 3);
        LinearLayout.LayoutParams layout = new LinearLayout.LayoutParams(0, -2, 1);
        layout.setMarginEnd(dp(12));
        row.addView(texts, layout);
        group.addView(row);
        return row;
    }

    private void toggle(LinearLayout group, int title, int info, boolean on, CompoundButton.OnCheckedChangeListener action) {
        LinearLayout row = row(group, title, info);
        Switch view = new Switch(this);
        int[][] states = {{android.R.attr.state_checked}, {}};
        view.setThumbTintList(new ColorStateList(states, new int[] {Look.LCD, Look.TEXT_2}));
        view.setTrackTintList(new ColorStateList(states, new int[] {Look.LCD, Look.MUTED}));
        view.setContentDescription(getString(title) + ". " + getString(info));
        view.setMinimumHeight(dp(48));
        view.setMinimumWidth(dp(56));
        view.setChecked(on);
        view.setOnCheckedChangeListener(action);
        row.addView(view);
        row.setOnClickListener(v -> view.toggle());
        row.setFocusable(false);
        row.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
    }

    private void choice(LinearLayout group, GameSettings game, String name, int title, int info, String[] values, String[] names) {
        int now = Math.max(0, java.util.Arrays.asList(values).indexOf(game.get(name, values[0])));
        LinearLayout row = row(group, title, info);
        Button button = Look.button(this, names[now] + "  ▾", false);
        button.setContentDescription(getString(title) + ": " + names[now]);
        button.setOnClickListener(v -> {
            int chosen = Math.max(0, java.util.Arrays.asList(values).indexOf(game.get(name, values[0])));
            new AlertDialog.Builder(this).setTitle(title).setSingleChoiceItems(names, chosen, (dialog, which) -> {
                written(game.set(name, values[which]));
                button.setText(names[which] + "  ▾");
                button.setContentDescription(getString(title) + ": " + names[which]);
                dialog.dismiss();
            }).show();
        });
        row.addView(button, new LinearLayout.LayoutParams(-2, -2));
    }

    private void written(boolean done) {
        if (!done) new AlertDialog.Builder(this).setMessage(R.string.not_written).setPositiveButton(android.R.string.ok, null).show();
    }

    // ---- actions ----

    private void play() {
        problem = null;
        startActivity(new Intent(this, GameActivity.class)
                .putExtra("jit", settings.getBoolean("jit", true))
                .putExtra("debug", debug()));
    }

    private void open(String address) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(address)));
        } catch (ActivityNotFoundException e) {
            new AlertDialog.Builder(this).setMessage(getString(R.string.no_browser, address)).setPositiveButton(android.R.string.ok, null).show();
        }
    }

    private void remove() {
        new AlertDialog.Builder(this).setTitle(R.string.remove_title).setMessage(R.string.remove_info)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.remove, (dialog, which) -> {
                    GameFiles.remove(this);
                    problem = null;
                    refresh();
                }).show();
    }

    @SuppressWarnings("deprecation")
    private void ask(Intent intent, int request) {
        try {
            startActivityForResult(intent.addCategory(Intent.CATEGORY_OPENABLE), request);
        } catch (ActivityNotFoundException e) {
            new AlertDialog.Builder(this).setMessage(R.string.no_picker).setPositiveButton(android.R.string.ok, null).show();
        }
    }

    private void pick(int request) {
        ask(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*"), request);  // no type is agreed for .iso files
    }

    private void exportSaves() {
        String name = "bomb2k5-" + (debug() ? "debug-" : "") + "saves-" + LocalDate.now() + ".zip";
        ask(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/zip").putExtra(Intent.EXTRA_TITLE, name), SAVE_ZIP);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (request == PICK_ISO) {
            if (!copying) copy(uri);
            return;
        }
        File stick = MemoryCardConfig.memoryStick(this, debug());
        try {
            if (request == SAVE_ZIP) {
                try (OutputStream out = getContentResolver().openOutputStream(uri)) {
                    if (out == null) throw new IOException("the file cannot be written");
                    Backup.write(stick, out);
                }
                cardNote.setText(R.string.exported);
            } else if (request == PICK_ZIP) {
                try (InputStream in = getContentResolver().openInputStream(uri)) {
                    if (in == null) throw new IOException("the file cannot be opened");
                    importSaves(stick, Backup.read(in));
                }
            }
        } catch (IOException | SecurityException e) {
            cardNote.setText(getString(request == SAVE_ZIP ? R.string.not_exported : R.string.not_imported, e.getMessage()));
        }
    }

    /** Before a save is replaced, the player sees what changes. */
    private void importSaves(File stick, Map<String, byte[]> files) throws IOException {
        SaveSummary before = Backup.summary(stick);
        if (before == null) {
            restore(stick, files);
            return;
        }
        SaveSummary after = SaveSummary.parse(files.get(MemoryCardConfig.SAVE_FILE), System.currentTimeMillis());
        SaveSummary.SaveDelta delta = SaveSummary.computeDelta(before, after);
        String message = getString(R.string.replace_info, before.describe(), after.describe());
        if (!delta.regressions.isEmpty()) message += "\n\n" + getString(R.string.replace_loss, String.join(", ", delta.regressions));
        new AlertDialog.Builder(this).setTitle(R.string.replace_title).setMessage(message)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.replace, (dialog, which) -> {
                    try {
                        restore(stick, files);
                    } catch (IOException e) {
                        cardNote.setText(getString(R.string.not_imported, e.getMessage()));
                    }
                }).show();
    }

    private void restore(File stick, Map<String, byte[]> files) throws IOException {
        Backup.restore(stick, files);
        cardNote.setText(R.string.imported);
        refresh();
    }

    private void copy(Uri uri) {
        copying = true;
        problem = null;
        refresh();
        new Thread(() -> {
            String failed = null;
            try {
                GameFiles.importIso(this, uri, (files, allFiles, bytes, allBytes, name) -> runOnUiThread(() -> {
                    if (progress == null || copied == null) return;
                    int percent = (int) (bytes * 100 / Math.max(1, allBytes));
                    progress.setProgress(percent);
                    copied.setText(getString(R.string.copying, percent));
                }));
            } catch (GameFiles.WrongDisc e) {
                failed = e.id.isEmpty() ? getString(R.string.not_a_disc) : getString(R.string.other_disc, e.id);
            } catch (Exception e) {
                failed = getString(R.string.copy_failed, e.getMessage());
            }
            String shown = failed;
            runOnUiThread(() -> {
                copying = false;
                problem = shown;
                refresh();
            });
        }, "copy").start();
    }
}
