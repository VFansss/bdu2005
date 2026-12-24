package org.hell2k.app;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.IOException;
import java.math.BigInteger;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.time.Instant;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** What is inside a save: docs/SAVEDATA.md. The same as web/saves.js, with which it exchanges the result of toJson. */
public final class SaveSummary {
    static final String[] PARTS = {"story", "challenges", "arcade", "records"};
    static final String[] LABELS = {"Story", "Challenges", "Arcade", "Records"};
    static final int[] TOTALS = {10, 10, 4, 35};
    private static final int SIZE = 6932, PROFILES = 3, PROFILE = 0x900;

    static final class Profile {
        String name = "";
        final int[] parts = new int[PARTS.length];
        boolean special;
    }

    /** What replacing a save with another one changes. */
    public static final class SaveDelta {
        final int[][] parts = new int[PROFILES][PARTS.length];
        public final List<String> regressions = new ArrayList<>();
        public boolean identical;
        public boolean isPureUpgrade;
    }

    public String updatedAt = "";
    public String sha256 = "";
    /** null: a free place. */
    final Profile[] profiles = new Profile[PROFILES];

    private SaveSummary() {}

    /** null when there is no save, or not one that the game would load. */
    public static SaveSummary loadFile(File file) {
        try {
            return file.isFile() && file.length() == SIZE ? parse(Files.readAllBytes(file.toPath()), file.lastModified()) : null;
        } catch (IOException e) {
            return null;
        }
    }

    public static SaveSummary parse(byte[] save, long savedAt) {
        if (save.length != SIZE || !new String(save, 0, 4, StandardCharsets.ISO_8859_1).equals("CORE")) return null;
        if (!Arrays.equals(digest("MD5", Arrays.copyOfRange(save, 20, SIZE)), Arrays.copyOfRange(save, 4, 20))) return null;
        SaveSummary summary = new SaveSummary();
        summary.updatedAt = Instant.ofEpochMilli(savedAt).toString();
        summary.sha256 = sha256Hex(save);
        for (int i = 0; i < PROFILES; i++) summary.profiles[i] = profile(save, 20 + i * PROFILE);
        return summary;
    }

    private static Profile profile(byte[] save, int at) {
        int end = at;
        while (end < at + 256 && save[end] != 0) end++;
        Profile profile = new Profile();
        profile.name = new String(save, at, end - at, StandardCharsets.UTF_8);
        if (profile.name.isEmpty() || profile.name.equals("_emptyslot")) return null;

        ByteBuffer words = ByteBuffer.wrap(save).order(ByteOrder.LITTLE_ENDIAN);
        Map<Integer, Integer> values = new HashMap<>();
        for (int i = at + 0x100; i < at + PROFILE; i += 8) values.put(words.getInt(i), words.getInt(i + 4));
        profile.special = value(values, "_ENDSTORY") != 0;
        int bombs = profile.special ? 1 : 0;  // each defused bomb opens the next one, and Challenge n opens with bomb n + 1
        for (int i = 2; i <= 10; i++) if (value(values, numbered("_STORY", i)) != 0) bombs++;
        int arcade = 0;
        for (String name : new String[] {"_ARCADE_EASY", "_ARCADE_MEDIUM", "_ARCADE_HARD", "_ENDARCADE"})
            if (value(values, name) != 0) arcade++;

        int records = 0;  // those that are no longer the ones the game starts with: points, or milliseconds
        int[] minutes = {10, 10, 10, 15, 15, 20, 20, 25, 25, 25};
        for (int i = 1; i <= 10; i++) {
            if (value(values, numbered("HISCORE_STORY", i)) != 1000) records++;
            if (value(values, numbered("HISCORE_CHALLENGE", i)) != minutes[i - 1] * 60000) records++;
        }
        for (String level : new String[] {"EASY", "MEDIUM", "HARD", "EXTREME"})
            if (value(values, "HISCORE_ARCADE" + level) != 1000) records++;
        for (int i = 1; i <= 11; i++) if (value(values, numbered("HISCORE_SPECIAL", i)) != (i <= 3 ? 1000 : 30 * 60000)) records++;

        profile.parts[0] = profile.parts[1] = Math.min(10, bombs);
        profile.parts[2] = arcade;
        profile.parts[3] = records;
        return profile;
    }

    private static String numbered(String name, int number) {
        return String.format(Locale.ROOT, "%s%02d", name, number);
    }

    private static int value(Map<Integer, Integer> values, String name) {
        int hash = 0;
        for (char c : name.toLowerCase(Locale.ROOT).toCharArray()) hash = hash * 0x183 + c;
        Integer value = values.get(hash);
        return value == null ? 0 : value;
    }

    private static byte[] digest(String kind, byte[] data) {
        try {
            return MessageDigest.getInstance(kind).digest(data);
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);  // every Android has both
        }
    }

    public static String sha256Hex(byte[] data) {
        return String.format(Locale.ROOT, "%064x", new BigInteger(1, digest("SHA-256", data)));
    }

    /** `before` may be null. */
    public static SaveDelta computeDelta(SaveSummary before, SaveSummary after) {
        SaveDelta delta = new SaveDelta();
        delta.identical = before != null && before.sha256.equals(after.sha256);
        boolean gain = before == null;
        for (int i = 0; i < PROFILES; i++) {
            Profile old = before == null ? null : before.profiles[i], now = after.profiles[i];
            if (old != null && now == null) delta.regressions.add("profile " + old.name);
            else if (old != null && !old.name.equals(now.name)) delta.regressions.add("profile " + old.name + " (it becomes " + now.name + ")");
            else if (now != null && before != null) {
                gain |= old == null;
                for (int part = 0; part < PARTS.length; part++) {
                    int change = now.parts[part] - (old == null ? 0 : old.parts[part]);
                    delta.parts[i][part] = change;
                    gain |= change > 0;
                    if (change < 0) delta.regressions.add(-change + " " + PARTS[part] + " of " + now.name);
                }
            }
        }
        delta.isPureUpgrade = gain && delta.regressions.isEmpty();
        return delta;
    }

    public String describe() {
        List<String> all = new ArrayList<>();
        for (Profile p : profiles) if (p != null) all.add(p.name + ", story " + p.parts[0] + " / 10");
        return all.isEmpty() ? "no profiles" : String.join("; ", all);
    }

    JSONObject toJson() throws JSONException {
        JSONArray list = new JSONArray();
        for (Profile p : profiles) {
            if (p == null) {
                list.put(JSONObject.NULL);
                continue;
            }
            JSONObject one = new JSONObject().put("name", p.name).put("special", p.special);
            for (int i = 0; i < PARTS.length; i++) one.put(PARTS[i], p.parts[i]);
            list.put(one);
        }
        return new JSONObject().put("updatedAt", updatedAt).put("sha256", sha256).put("profiles", list);
    }

    /** From the other device: nothing in it is taken for granted. */
    static SaveSummary fromJson(JSONObject json) {
        SaveSummary summary = new SaveSummary();
        summary.updatedAt = json.optString("updatedAt");
        summary.sha256 = json.optString("sha256");
        JSONArray list = json.optJSONArray("profiles");
        for (int i = 0; list != null && i < PROFILES; i++) {
            JSONObject one = list.optJSONObject(i);
            if (one == null) continue;
            Profile p = summary.profiles[i] = new Profile();
            String name = one.optString("name");
            p.name = name.substring(0, Math.min(32, name.length()));
            p.special = one.optBoolean("special");
            for (int part = 0; part < PARTS.length; part++) p.parts[part] = Math.max(0, Math.min(TOTALS[part], one.optInt(PARTS[part])));
        }
        return summary;
    }
}
