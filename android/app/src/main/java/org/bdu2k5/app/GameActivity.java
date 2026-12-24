package org.bdu2k5.app;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.RelativeLayout;

import org.hell2k.app.TouchOverlayView;
import org.libsdl.app.SDLActivity;

import java.util.ArrayList;
import java.util.List;

/** The game, with the PSP's buttons on the screen. src/app/android.cpp is the other side of the native methods. */
public final class GameActivity extends SDLActivity {
    private static final int CENTER = 128;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private TouchOverlayView buttons;

    private static native void nativeSetTouch(int buttons, int x, int y);
    private static native void nativeRequestExit();
    private static native boolean nativeHasGamepad();

    private final Runnable watchGamepad = new Runnable() {
        @Override
        public void run() {
            buttons.setGamepadConnected(nativeHasGamepad());
            handler.postDelayed(this, 500);
        }
    };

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
        TouchOverlayView.ControlProfile all = new TouchOverlayView.ControlProfile();
        all.analog = true;
        buttons.setControlProfile(all);
        mLayout.addView(buttons, new RelativeLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        handler.postDelayed(watchGamepad, 500);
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
