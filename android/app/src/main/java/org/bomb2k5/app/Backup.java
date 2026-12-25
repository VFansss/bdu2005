package org.bomb2k5.app;

import org.hell2k.app.MemoryCardConfig;
import org.hell2k.app.SaveSummary;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipException;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/** Copies of the save as ZIP files, the same that the web page writes and reads. Runs without Android, for the tests. */
final class Backup {
    private static final List<String> FILES = Arrays.asList(MemoryCardConfig.SAVE_FILE, "PARAM.SFO", "ICON0.PNG");
    private static final int LARGEST = 1 << 20;

    private Backup() {}

    static File folder(File memoryStick) {
        return new File(memoryStick, "PSP/SAVEDATA/" + MemoryCardConfig.SAVE_FOLDER);
    }

    static SaveSummary summary(File memoryStick) {
        return SaveSummary.loadFile(new File(folder(memoryStick), MemoryCardConfig.SAVE_FILE));
    }

    static void write(File memoryStick, OutputStream to) throws IOException {
        File[] files = folder(memoryStick).listFiles((folder, name) -> !name.endsWith(".bak"));
        if (files == null || files.length == 0) throw new IOException("there is no save yet");
        try (ZipOutputStream zip = new ZipOutputStream(to)) {
            for (File file : files) {
                zip.putNextEntry(new ZipEntry(MemoryCardConfig.SAVE_FOLDER + "/" + file.getName()));
                Files.copy(file.toPath(), zip);
                zip.closeEntry();
            }
        }
    }

    /** The files of our save, whatever folder of the ZIP they are in. */
    static Map<String, byte[]> read(InputStream from) throws IOException {
        Map<String, byte[]> found = new HashMap<>();
        try (ZipInputStream zip = new ZipInputStream(from)) {
            for (ZipEntry entry; (entry = zip.getNextEntry()) != null; ) {
                String[] path = entry.getName().replace('\\', '/').toUpperCase(Locale.ROOT).split("/");
                if (path.length < 2 || !path[path.length - 2].equals(MemoryCardConfig.SAVE_FOLDER)) continue;
                String name = path[path.length - 1];
                if (!entry.isDirectory() && FILES.contains(name)) found.put(name, content(zip));
            }
        } catch (ZipException e) {
            throw new IOException("the ZIP file is damaged", e);
        }
        byte[] save = found.get(MemoryCardConfig.SAVE_FILE);
        if (save == null) throw new IOException("no Smart Bomb save in that file");
        if (SaveSummary.parse(save, 0) == null) throw new IOException("the save in that file is damaged");
        return found;
    }

    private static byte[] content(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] part = new byte[8192];
        for (int n; (n = in.read(part)) > 0; ) {
            out.write(part, 0, n);
            if (out.size() > LARGEST) throw new IOException("a file in it is too big for a save");
        }
        return out.toByteArray();
    }

    /** The save that was there stays beside it as .bak. */
    static void restore(File memoryStick, Map<String, byte[]> files) throws IOException {
        File folder = folder(memoryStick);
        Files.createDirectories(folder.toPath());
        File save = new File(folder, MemoryCardConfig.SAVE_FILE);
        if (save.isFile())
            Files.copy(save.toPath(), new File(folder, MemoryCardConfig.SAVE_FILE + ".bak").toPath(), StandardCopyOption.REPLACE_EXISTING);
        for (Map.Entry<String, byte[]> file : files.entrySet()) {
            File fresh = new File(folder, file.getKey() + ".new");
            Files.write(fresh.toPath(), file.getValue());
            Files.move(fresh.toPath(), new File(folder, file.getKey()).toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }
}
