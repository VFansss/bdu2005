package org.bomb2k5.app;

import android.content.Context;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.LinkedHashMap;
import java.util.Map;

/** settings.txt, which the game reads and writes too (src/app/settings.cpp). Lines not known here are kept. */
final class GameSettings {
    private final File file;
    private final Map<String, String> values = new LinkedHashMap<>();

    GameSettings(Context context) {
        file = new File(context.getFilesDir(), "settings.txt");
        try {
            for (String line : new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8).split("\r?\n")) {
                int equal = line.indexOf('=');
                if (equal > 0) values.put(line.substring(0, equal), line.substring(equal + 1));
            }
        } catch (IOException e) {
            // The first time there is none: the game's defaults hold.
        }
    }

    String get(String name, String normally) {
        String value = values.get(name);
        return value == null ? normally : value;
    }

    /** False when the device refuses to write. */
    boolean set(String name, String value) {
        values.put(name, value);
        StringBuilder text = new StringBuilder();
        values.forEach((key, one) -> text.append(key).append('=').append(one).append('\n'));
        try {
            Files.write(file.toPath(), text.toString().getBytes(StandardCharsets.UTF_8));
            return true;
        } catch (IOException e) {
            return false;
        }
    }
}
