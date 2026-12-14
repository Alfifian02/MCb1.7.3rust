package com.shipofharkinian;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

public class BundleSyncTest {
    static int failures = 0;
    static void check(boolean c, String what) { if (!c) { failures++; System.out.println("FAIL: " + what); } else System.out.println("ok   : " + what); }

    static byte[] bytes(int n, long seed) { byte[] b = new byte[n]; new Random(seed).nextBytes(b); return b; }

    static File makeApk(Path dir, Map<String, byte[]> entries, boolean deflate) throws IOException {
        File apk = dir.resolve("base.apk").toFile();
        try (ZipOutputStream z = new ZipOutputStream(new FileOutputStream(apk))) {
            for (var e : entries.entrySet()) {
                ZipEntry ze = new ZipEntry("assets/" + e.getKey());
                if (!deflate) { // STORED needs size+crc upfront, like aapt does for .o2r
                    CRC32 c = new CRC32(); c.update(e.getValue());
                    ze.setMethod(ZipEntry.STORED); ze.setSize(e.getValue().length); ze.setCompressedSize(e.getValue().length); ze.setCrc(c.getValue());
                }
                z.putNextEntry(ze); z.write(e.getValue()); z.closeEntry();
            }
        }
        return apk;
    }

    static void write(File f, byte[] b) throws IOException { f.getParentFile().mkdirs(); Files.write(f.toPath(), b); }

    public static void main(String[] a) throws Exception {
        for (boolean deflate : new boolean[]{true, false}) {
            String m = deflate ? "[deflated apk] " : "[stored apk]   ";
            Path root = Files.createTempDirectory("bs");
            Path data = root.resolve("com.shipofharkinian");
            Map<String, byte[]> bundle = new LinkedHashMap<>();
            bundle.put("soh.o2r", bytes(4_000_000, 1));
            bundle.put("extractor/config.yml", "hello: world\n".repeat(200).getBytes());
            bundle.put("extractor/xml/a.xml", bytes(5000, 2));
            File apk = makeApk(root, bundle, deflate);
            List<String> all = new ArrayList<>(bundle.keySet());
            BundleSync.TargetMapper map = p -> p.startsWith("extractor/") ? new File(data.toFile(), "assets/" + p.substring(10)) : new File(data.toFile(), p);

            // 1) fresh install, nothing on disk
            check(BundleSync.findStale(apk.getPath(), all, map).size() == 3, m + "empty game folder -> all 3 stale");

            // put identical files on disk, exactly what a previous install left behind
            for (String p : all) write(map.targetFor(p), bundle.get(p));

            // 2) THE USER'S CASE: reinstall, prefs gone, files present and identical
            check(BundleSync.findStale(apk.getPath(), all, map).isEmpty(), m + "reinstall with identical files -> NOTHING to copy");

            // 3) one file missing
            map.targetFor("extractor/xml/a.xml").delete();
            check(BundleSync.findStale(apk.getPath(), all, map).equals(List.of("extractor/xml/a.xml")), m + "one missing file -> only that one");
            write(map.targetFor("extractor/xml/a.xml"), bundle.get("extractor/xml/a.xml"));

            // 4) updated soh.o2r with SAME size but different content (size-only check would miss this)
            byte[] updated = bundle.get("soh.o2r").clone(); updated[1234] ^= 1;
            write(map.targetFor("soh.o2r"), updated);
            check(BundleSync.findStale(apk.getPath(), all, map).equals(List.of("soh.o2r")), m + "same-size different content -> stale");
            write(map.targetFor("soh.o2r"), bundle.get("soh.o2r"));

            // 5) truncated / interrupted file
            byte[] cut = Arrays.copyOf(bundle.get("soh.o2r"), 1_000_000);
            write(map.targetFor("soh.o2r"), cut);
            check(BundleSync.findStale(apk.getPath(), all, map).equals(List.of("soh.o2r")), m + "truncated file -> stale");
            write(map.targetFor("soh.o2r"), bundle.get("soh.o2r"));

            // 6) path exists but is a directory
            map.targetFor("extractor/config.yml").delete(); map.targetFor("extractor/config.yml").mkdirs();
            check(BundleSync.findStale(apk.getPath(), all, map).equals(List.of("extractor/config.yml")), m + "directory where file belongs -> stale");
            map.targetFor("extractor/config.yml").delete(); write(map.targetFor("extractor/config.yml"), bundle.get("extractor/config.yml"));

            // 7) asset not present in the APK at all: cannot verify -> stale (old behaviour, never trust)
            List<String> withGhost = new ArrayList<>(all); withGhost.add("extractor/ghost.bin");
            write(map.targetFor("extractor/ghost.bin"), bytes(10, 3));
            check(BundleSync.findStale(apk.getPath(), withGhost, map).equals(List.of("extractor/ghost.bin")), m + "entry missing from APK -> stale");

            // 8) unreadable APK -> everything stale
            check(BundleSync.findStale(root.resolve("nope.apk").toString(), all, map).size() == 3, m + "unreadable APK -> all stale (safe fallback)");

            // 9) replace(): tmp moved over an existing target, content swapped, tmp gone
            File target = map.targetFor("soh.o2r"); File tmp = new File(target.getPath() + ".part");
            write(tmp, new byte[]{1,2,3});
            BundleSync.replace(tmp, target);
            check(!tmp.exists() && Arrays.equals(Files.readAllBytes(target.toPath()), new byte[]{1,2,3}), m + "replace() overwrites target atomically");

            // 10) leftover .part from an interrupted copy never counts as the real file
            write(map.targetFor("soh.o2r"), bundle.get("soh.o2r").length > 0 ? bytes(10, 9) : null);
            write(new File(map.targetFor("soh.o2r").getPath() + ".part"), bundle.get("soh.o2r"));
            check(BundleSync.findStale(apk.getPath(), all, map).equals(List.of("soh.o2r")), m + "stray .part file is ignored, real file judged on its own");
        }
        System.out.println(failures == 0 ? "\nALL PASSED" : "\n" + failures + " FAILED");
        System.exit(failures == 0 ? 0 : 1);
    }
}
