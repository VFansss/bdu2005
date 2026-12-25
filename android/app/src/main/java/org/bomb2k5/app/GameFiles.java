package org.bomb2k5.app;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import org.hell2k.app.IsoExtractor;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;

/** The player's copy of the game, in the app's private folder. The saves are beside it, in ms0. */
final class GameFiles {
    static final String DISC_ID = "ULUS-10016";

    /** The file is readable, but it is another disc. `id` is empty when it is no PSP disc at all. */
    static final class WrongDisc extends IOException {
        final String id;

        WrongDisc(String id) {
            super("wrong disc: " + id);
            this.id = id;
        }
    }

    private GameFiles() {}

    static File disc(Context context) {
        return new File(context.getFilesDir(), "disc");
    }

    static boolean isReady(Context context) {
        File disc = disc(context);
        return new File(disc, "PSP_GAME/SYSDIR/BOOT.BIN").isFile() && new File(disc, "PSP_GAME/USRDIR/GLOBAL.PSP").isFile();
    }

    /** Copies the disc beside the one in use, and replaces it only when everything has arrived. */
    static void importIso(Context context, Uri uri, IsoExtractor.ProgressListener progress) throws IOException {
        File fresh = new File(context.getFilesDir(), "disc_new");
        delete(fresh);
        try (ParcelFileDescriptor file = context.getContentResolver().openFileDescriptor(uri, "r")) {
            if (file == null) throw new IOException("the file cannot be opened");
            try (FileInputStream in = new FileInputStream(file.getFileDescriptor())) {
                String id = discId(in.getChannel());
                if (!id.equals(DISC_ID)) throw new WrongDisc(id);
                if (!fresh.mkdirs()) throw new IOException("no room for the game");
                IsoExtractor.extract(in.getChannel(), fresh, progress);
            }
            File disc = disc(context);
            delete(disc);
            if (!fresh.renameTo(disc)) throw new IOException("the copy cannot be put in place");
        } finally {
            delete(fresh);
        }
    }

    static void remove(Context context) {
        delete(disc(context));
    }

    /** From the volume descriptor, as in src/app/player_files.cpp. Empty: not a PSP disc. */
    private static String discId(FileChannel in) throws IOException {
        ByteBuffer sector = ByteBuffer.allocate(2048);
        while (sector.hasRemaining()) {
            if (in.read(sector, 16 * 2048L + sector.position()) < 0) return "";
        }
        String text = new String(sector.array(), StandardCharsets.ISO_8859_1);
        String id = text.substring(883, 893);
        return text.startsWith("CD001", 1) && id.matches("[A-Z]{4}-[0-9]{5}") ? id : "";
    }

    private static void delete(File file) {
        File[] children = file.listFiles();
        if (children != null) for (File child : children) delete(child);
        //noinspection ResultOfMethodCallIgnored
        file.delete();
    }
}
