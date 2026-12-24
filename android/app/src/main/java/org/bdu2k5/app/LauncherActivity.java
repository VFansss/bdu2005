package org.bdu2k5.app;

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

/** Asks for the player's copy of the game the first time. Later it starts the game at once, and is there on the way back. */
public final class LauncherActivity extends Activity {
    private static final int PICK_ISO = 1;

    private SharedPreferences settings;
    private TextView status;
    private ProgressBar progress;
    private Button play;
    private Button choose;
    private boolean copying;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        settings = getSharedPreferences("settings", MODE_PRIVATE);
        build();
        refresh(null);
        if (state == null && GameFiles.isReady(this)) play();
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private TextView text(LinearLayout parent, float size, int resource) {
        TextView view = new TextView(this);
        view.setTextSize(size);
        if (resource != 0) view.setText(resource);
        parent.addView(view, spaced());
        return view;
    }

    private LinearLayout.LayoutParams spaced() {
        LinearLayout.LayoutParams layout = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        layout.topMargin = dp(12);
        return layout;
    }

    private void build() {
        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setPadding(dp(24), dp(12), dp(24), dp(24));
        text(column, 28, R.string.app_name);
        text(column, 16, R.string.intro);
        status = text(column, 16, 0);
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        column.addView(progress, spaced());
        play = new Button(this);
        play.setText(R.string.play);
        play.setOnClickListener(v -> play());
        column.addView(play, spaced());
        choose = new Button(this);
        choose.setOnClickListener(v -> choose());
        column.addView(choose, spaced());
        option(column, "jit", true, R.string.jit, R.string.jit_info);
        option(column, "debug", false, R.string.debug, R.string.debug_info);

        // As wide as is comfortable to read, in the middle of large screens.
        LinearLayout middle = new LinearLayout(this);
        middle.setGravity(Gravity.CENTER_HORIZONTAL);
        int width = Math.min(getResources().getDisplayMetrics().widthPixels, dp(560));
        middle.addView(column, new LinearLayout.LayoutParams(width, LinearLayout.LayoutParams.WRAP_CONTENT));
        ScrollView page = new ScrollView(this);
        page.setFillViewport(true);
        page.addView(middle);
        page.setOnApplyWindowInsetsListener((view, insets) -> {
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            return insets;
        });
        setContentView(page);
    }

    private void option(LinearLayout parent, String name, boolean normally, int title, int info) {
        Switch view = new Switch(this);
        view.setText(title);
        view.setTextSize(16);
        view.setMinHeight(dp(48));
        view.setChecked(settings.getBoolean(name, normally));
        view.setOnCheckedChangeListener((v, on) -> settings.edit().putBoolean(name, on).apply());
        parent.addView(view, spaced());
        TextView explanation = new TextView(this);
        explanation.setText(info);
        parent.addView(explanation);
    }

    private void refresh(String problem) {
        boolean ready = GameFiles.isReady(this);
        status.setText(problem != null ? problem : getString(ready ? R.string.ready : R.string.not_ready));
        progress.setVisibility(copying ? View.VISIBLE : View.GONE);
        play.setVisibility(ready ? View.VISIBLE : View.GONE);
        play.setEnabled(!copying);
        choose.setText(ready ? R.string.choose_again : R.string.choose);
        choose.setEnabled(!copying);
    }

    private void play() {
        startActivity(new Intent(this, GameActivity.class)
                .putExtra("jit", settings.getBoolean("jit", true))
                .putExtra("debug", settings.getBoolean("debug", false)));
    }

    @SuppressWarnings("deprecation")
    private void choose() {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE)
                .setType("*/*"), PICK_ISO);  // no type is agreed for .iso files
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request == PICK_ISO && result == RESULT_OK && data != null && data.getData() != null) copy(data.getData());
    }

    private void copy(Uri uri) {
        copying = true;
        refresh(getString(R.string.copying, 0));
        new Thread(() -> {
            String problem = null;
            try {
                GameFiles.importIso(this, uri, (files, allFiles, bytes, allBytes, name) -> runOnUiThread(() -> {
                    int percent = (int) (bytes * 100 / Math.max(1, allBytes));
                    progress.setProgress(percent);
                    status.setText(getString(R.string.copying, percent));
                }));
            } catch (GameFiles.WrongDisc e) {
                problem = e.id.isEmpty() ? getString(R.string.not_a_disc) : getString(R.string.other_disc, e.id);
            } catch (Exception e) {
                problem = getString(R.string.copy_failed, e.getMessage());
            }
            String shown = problem;
            runOnUiThread(() -> {
                copying = false;
                refresh(shown);
            });
        }, "copy").start();
    }
}
