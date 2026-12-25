package org.bomb2k5.app;

import android.content.Context;
import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/** config/web-portal.json, which page and app share, and the other settings that build.gradle.kts puts in the assets. */
public final class Portal {
    private static JSONObject portal;

    private Portal() {}

    static JSONObject read(Context context, String file) {
        try (InputStream in = context.getAssets().open(file)) {
            ByteArrayOutputStream text = new ByteArrayOutputStream();
            byte[] part = new byte[4096];
            for (int n; (n = in.read(part)) > 0; ) text.write(part, 0, n);
            return new JSONObject(new String(text.toByteArray(), StandardCharsets.UTF_8));
        } catch (IOException | JSONException e) {
            Log.e("bomb2k5", file, e);
            return new JSONObject();
        }
    }

    public static synchronized String text(Context context, String name) {
        if (portal == null) portal = read(context, "web-portal.json");
        return portal.optString(name);
    }
}
