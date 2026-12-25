package org.hell2k.app;

import android.content.Context;

import org.bomb2k5.app.Portal;

import java.io.File;

/**
 * What hell2k's Memory Card needs to know about this game and this app. The four classes in this folder take the place
 * of hell2k's own; the rest of the Memory Card comes from the submodule while building (build.gradle.kts).
 */
public final class MemoryCardConfig {
    /** In the encryption labels: the same as `name` in web/saves.js, or page and app do not understand each other. */
    static final String NAME = "bomb2k5";
    public static final String PREFS_NAME = "settings";
    public static final String SAVE_FOLDER = "ULUS10016";
    public static final String SAVE_FILE = "BOMBSAVE.BIN";

    private MemoryCardConfig() {}

    static String relayUrl(Context context) {
        return Portal.text(context, "relayUrl");
    }

    /** The Memory Stick with the player's saves, never the one of debug mode. */
    static File memoryStick(Context context) {
        return memoryStick(context, false);
    }

    public static File memoryStick(Context context, boolean debug) {
        File folder = new File(context.getFilesDir(), debug ? "ms0_debug" : "ms0");
        //noinspection ResultOfMethodCallIgnored
        folder.mkdirs();
        return folder;
    }

    static boolean syncAvailable(Context context) {
        return !relayUrl(context).isEmpty()
                && !context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).getBoolean("debug", false);
    }
}
