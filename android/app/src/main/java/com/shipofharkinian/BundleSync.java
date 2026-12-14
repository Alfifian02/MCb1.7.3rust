package com.shipofharkinian;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Decides which of the files bundled in the APK really have to be copied to the game folder.
 *
 * The decision used to live in SharedPreferences, which Android wipes on uninstall, so every reinstall (or switching
 * to a differently signed build, which needs an uninstall) re-copied everything even though the files were sitting
 * in /storage/emulated/0/com.shipofharkinian. The files themselves are the source of truth, so compare them with
 * the APK: a file is up to date only if it exists and has the same size and CRC-32 as the APK's own entry (the CRC
 * is read from the zip directory, nothing is decompressed). This also picks up a new soh.o2r after an update
 * without anybody having to remember to bump a version number.
 *
 * Pure Java on purpose: no Android classes, so it can be unit tested on a normal JVM.
 */
final class BundleSync {
    private BundleSync() {}

    interface TargetMapper {
        File targetFor(String assetPath);
    }

    /**
     * Returns the asset paths whose target file is missing or differs from the APK. Anything that cannot be verified
     * (APK unreadable, entry not found, unknown size/CRC) counts as stale, so the worst case is the old behaviour of
     * copying the file again, never trusting a file we could not check.
     */
    static List<String> findStale(String apkPath, List<String> assetPaths, TargetMapper mapper) {
        ZipFile apk;
        try {
            apk = new ZipFile(apkPath);
        } catch (IOException e) {
            return new ArrayList<>(assetPaths);
        }

        List<String> stale = new ArrayList<>();
        try {
            for (String path : assetPaths) {
                ZipEntry entry = apk.getEntry("assets/" + path);
                if (entry == null || !matches(mapper.targetFor(path), entry)) {
                    stale.add(path);
                }
            }
        } finally {
            try {
                apk.close();
            } catch (IOException ignored) {
            }
        }
        return stale;
    }

    static boolean matches(File file, ZipEntry entry) {
        long size = entry.getSize();
        long crc = entry.getCrc();
        if (size < 0 || crc < 0 || !file.isFile() || file.length() != size) {
            return false;
        }
        try {
            return crc32(file) == crc;
        } catch (IOException e) {
            return false;
        }
    }

    static long crc32(File file) throws IOException {
        CRC32 crc = new CRC32();
        byte[] buffer = new byte[1 << 16];
        try (InputStream in = new FileInputStream(file)) {
            int n;
            while ((n = in.read(buffer)) > 0) {
                crc.update(buffer, 0, n);
            }
        }
        return crc.getValue();
    }

    /** Moves a fully written temp file over the target so an interrupted copy can never look like a finished one. */
    static void replace(File tmp, File target) throws IOException {
        if (tmp.renameTo(target)) {
            return;
        }
        if (target.exists() && !target.delete()) {
            throw new IOException("Could not replace " + target.getName());
        }
        if (!tmp.renameTo(target)) {
            throw new IOException("Could not move " + tmp.getName() + " to " + target.getName());
        }
    }
}
