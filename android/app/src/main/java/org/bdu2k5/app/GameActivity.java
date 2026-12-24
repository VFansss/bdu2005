package org.bdu2k5.app;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import org.libsdl.app.SDLActivity;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/** The game, with the PSP's buttons on the screen. src/app/android.cpp is the other side of the native methods. */
public final class GameActivity extends SDLActivity {
    private static final int CENTER = 128;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private TouchOverlayView buttons;
    private JSONObject controls;
    private String minigame = "";

    private static native void nativeSetTouch(int buttons, int x, int y);
    private static native void nativeRequestExit();
    private static native boolean nativeTakePhysical();
    private static native String nativeMinigame();
    private static native String nativeSpeed();

    private final Runnable watchGame = new Runnable() {
        @Override
        public void run() {
            if (nativeTakePhysical()) buttons.setPhysical(true);
            buttons.setSpeed(nativeSpeed());
            String now = nativeMinigame();
            if (!now.equals(minigame)) {
                minigame = now;
                buttons.setShown(shownIn(now), isTouched(now));
            }
            handler.postDelayed(this, 100);
        }
    };

    /** config/controls.json, which build.gradle.kts puts in the assets. */
    private JSONObject readControls() {
        try (InputStream in = getAssets().open("controls.json")) {
            ByteArrayOutputStream text = new ByteArrayOutputStream();
            byte[] part = new byte[4096];
            for (int n; (n = in.read(part)) > 0; ) text.write(part, 0, n);
            return new JSONObject(new String(text.toByteArray(), StandardCharsets.UTF_8));
        } catch (IOException | JSONException e) {
            Log.e("bdu2k5", "controls.json", e);
            return new JSONObject();
        }
    }

    private boolean isTouched(String name) {
        JSONArray touch = controls.optJSONArray("touch");
        for (int i = 0; touch != null && i < touch.length(); i++) if (name.equals(touch.optString(i))) return true;
        return false;
    }

    private List<String> shownIn(String name) {
        JSONObject minigames = controls.optJSONObject("minigames");
        JSONArray own = minigames == null ? null : minigames.optJSONArray(name);
        List<String> names = new ArrayList<>();
        for (JSONArray list : new JSONArray[] {controls.optJSONArray("always"), own != null ? own : controls.optJSONArray("menus")})
            for (int i = 0; list != null && i < list.length(); i++) names.add(list.optString(i));
        if (own != null && getIntent().getBooleanExtra("debug", false)) names.add("defuse");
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
        controls = readControls();
        buttons.setShown(shownIn(minigame), false);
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
