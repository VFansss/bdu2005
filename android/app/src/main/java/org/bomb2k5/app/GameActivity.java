package org.bomb2k5.app;

import android.app.AlertDialog;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputFilter;
import android.text.InputType;
import android.view.MotionEvent;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.RelativeLayout;

import org.json.JSONArray;
import org.json.JSONObject;
import org.libsdl.app.SDLActivity;

import java.util.ArrayList;
import java.util.List;

/** The game, with the PSP's buttons on the screen. src/app/android.cpp is the other side of the native methods. */
public final class GameActivity extends SDLActivity {
    private static final int CENTER = 128;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private TouchOverlayView buttons;
    private JSONObject controls;
    private static final String SCENE = "Scene";  // the name in menu_touch.cpp
    private String minigame = "";

    private static native void nativeSetTouch(int buttons, int x, int y);
    private static native void nativeRequestExit();
    private static native boolean nativeTakePhysical();
    private static native String nativeMinigame();
    private static native String nativeSpeed();
    private static native String nativeTakeNameRequest();
    private static native void nativeAnswerName(String name);

    private final Runnable watchGame = new Runnable() {
        @Override
        public void run() {
            if (nativeTakePhysical()) buttons.setPhysical(true);
            buttons.setSpeed(nativeSpeed());
            String now = nativeMinigame();
            if (!now.equals(minigame)) {
                minigame = now;
                buttons.setShown(shownIn(now), isIn("touch", now), now.isEmpty(), now.equals(SCENE));
            }
            String request = nativeTakeNameRequest();
            if (request != null) {
                int space = request.indexOf(' ');
                askName(Integer.parseInt(request.substring(0, space)), request.substring(space + 1));
            }
            handler.postDelayed(this, 100);
        }
    };

    /** The name of a new profile, with the keyboard of the phone. The game waits in the meantime. */
    private void askName(int limit, String given) {
        nativeSetTouch(0, CENTER, CENTER);
        EditText field = new EditText(this);
        field.setSingleLine(true);
        field.setText(given);
        field.setSelection(field.length());
        field.setHint(R.string.name_default);
        field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_WORDS | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        field.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        // The game's letters are those of plain ASCII. player_name.cpp removes the others in any case.
        InputFilter plain = (text, start, end, before, from, to) -> {
            StringBuilder kept = new StringBuilder();
            for (int i = start; i < end; i++) if (text.charAt(i) >= ' ' && text.charAt(i) <= '~') kept.append(text.charAt(i));
            return kept.length() == end - start ? null : kept;
        };
        field.setFilters(new InputFilter[] {plain, new InputFilter.LengthFilter(limit)});
        FrameLayout frame = new FrameLayout(this);
        int side = Math.round(20 * getResources().getDisplayMetrics().density);
        frame.setPadding(side, 0, side, 0);
        frame.addView(field);
        AlertDialog dialog = new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(R.string.name_title)
                .setView(frame)
                .setPositiveButton(R.string.name_done, (d, which) -> nativeAnswerName(field.getText().toString()))
                .setNegativeButton(R.string.name_cancel, (d, which) -> nativeAnswerName(null))
                .setOnCancelListener(d -> nativeAnswerName(null))
                .create();
        dialog.setCanceledOnTouchOutside(false);
        dialog.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);
        field.setOnEditorActionListener((view, action, event) -> {
            if (action != EditorInfo.IME_ACTION_DONE && action != EditorInfo.IME_NULL) return false;
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
            return true;
        });
        dialog.show();
        field.requestFocus();
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        if (buttons != null) buttons.watch(event);
        return super.dispatchTouchEvent(event);
    }

    private boolean isIn(String list, String name) {
        JSONArray names = controls.optJSONArray(list);
        for (int i = 0; names != null && i < names.length(); i++) if (name.equals(names.optString(i))) return true;
        return false;
    }

    private List<String> shownIn(String name) {
        JSONObject minigames = controls.optJSONObject("minigames");
        JSONArray own = minigames == null ? null : minigames.optJSONArray(name);
        List<String> names = new ArrayList<>();
        JSONArray[] lists = name.equals(SCENE) ? new JSONArray[] {controls.optJSONArray("scenes")}
                : new JSONArray[] {controls.optJSONArray("always"), own != null ? own : controls.optJSONArray("menus")};
        for (JSONArray list : lists)
            for (int i = 0; list != null && i < list.length(); i++) names.add(list.optString(i));
        if (isIn("cancel", name)) names.add("cancel");
        if (own != null && !name.equals("Bomb") && getIntent().getBooleanExtra("debug", false)) names.add("defuse");
        return names;
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (mBrokenLibraries || mLayout == null) return;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        buttons = new TouchOverlayView(this, new TouchOverlayView.Listener() {
            @Override
            public void onInputChanged(int pressed, int x, int y) {
                nativeSetTouch(pressed, x, y);
            }

            @Override
            public void onMenuRequested() {
                nativeSetTouch(0, CENTER, CENTER);
                nativeRequestExit();
            }
        });
        controls = Portal.read(this, "controls.json");
        buttons.setShown(shownIn(minigame), false, true, false);
        mLayout.addView(buttons, new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        handler.postDelayed(watchGame, 100);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3", "main"};
    }

    @Override
    protected String[] getArguments() {
        List<String> arguments = new ArrayList<>();
        arguments.add("--disc");
        arguments.add(GameFiles.disc(this).getAbsolutePath());
        arguments.add("--data");
        arguments.add(getFilesDir().getAbsolutePath());
        arguments.add("--jit");
        arguments.add(getIntent().getBooleanExtra("jit", true) ? "1" : "0");
        if (getIntent().getBooleanExtra("debug", false)) arguments.add("--debug");
        return arguments.toArray(new String[0]);
    }

    @Override
    protected void onDestroy() {
        handler.removeCallbacksAndMessages(null);
        super.onDestroy();
        System.exit(0);  // only this process: the next game starts from a clean one
    }
}
