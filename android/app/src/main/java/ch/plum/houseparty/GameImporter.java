package ch.plum.houseparty;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.os.StatFs;
import android.provider.DocumentsContract;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;
import java.util.Enumeration;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Copies the player's own House Party installation (GOG folder) into the app's storage.
 *
 * The APK carries no game data. The recompiled code was built from one build of the game's
 * modules (SHA-256 below); they and HouseParty_Data (assets, IL2CPP metadata, the DLC bundles in
 * StreamingAssets) come from the player's copy, picked as a folder with the Storage Access
 * Framework. Files already present with the same size are kept, so an interrupted import
 * continues where it stopped. Parts the port does not use (the Chromium web view, the crash
 * handler, NVIDIA DLSS, GOG installer leftovers) are skipped.
 */
final class GameImporter {
    /** The modules the port was recompiled from: relative path, SHA-256. */
    static final String[][] MODULES = {
        { "GameAssembly.dll", "426135eb714ed1a83badf787df79cae7fa381e694164186701ca1cc6693a3aac" },
        { "UnityPlayer.dll", "43fb0aea1b80c74963dae88ec7fc1c3c1993d893ce94d12972000fcc9b653ad1" },
        { "HouseParty.exe", "d2f702cc463c8e7029f731e9a3a07224a9833a44dde9ed856c129527ee92dcf0" },
    };

    interface Progress { void update(String file, long done, long total, long bytesPerSecond); }

    static final class Result {
        final boolean ok; final String message;
        Result(boolean ok, String message) { this.ok = ok; this.message = message; }
    }

    private final ContentResolver cr;
    private final File dest;
    private final Progress progress;
    private volatile boolean cancelled;
    private long done, total, t0, lastUi;
    private final byte[] buf = new byte[1 << 20];

    GameImporter(ContentResolver cr, File dest, Progress progress) { this.cr = cr; this.dest = dest; this.progress = progress; }
    void cancel() { cancelled = true; }

    /** Not needed on Android (relative path, lower case). */
    static boolean skipped(String rel) {
        String l = rel.toLowerCase(Locale.ROOT);
        return l.startsWith("houseparty_data/plugins/x86_64/vuplexwebviewchromium/") || l.startsWith("__redist/")
            || l.startsWith("app/") || l.startsWith("commonappdata/") || l.startsWith("tmp/")
            || l.equals("unitycrashhandler64.exe") || l.equals("nvngx_dlss.dll") || l.equals("nvunityplugin.dll")
            || l.startsWith("goggame-") || l.endsWith(".part");
    }

    static boolean installed(File dir) {
        return new File(dir, "HouseParty.exe").isFile() && new File(dir, "UnityPlayer.dll").isFile()
            && new File(dir, "GameAssembly.dll").isFile()
            && new File(dir, "HouseParty_Data/globalgamemanagers").isFile()
            && new File(dir, "HouseParty_Data/il2cpp_data/Metadata/global-metadata.dat").isFile();
    }

    static String sha256(File f) throws IOException {
        try (InputStream in = new FileInputStream(f)) {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] b = new byte[1 << 16]; int n;
            while ((n = in.read(b)) > 0) md.update(b, 0, n);
            StringBuilder sb = new StringBuilder();
            for (byte x : md.digest()) sb.append(String.format(Locale.ROOT, "%02x", x));
            return sb.toString();
        } catch (java.security.NoSuchAlgorithmException e) { throw new IOException(e); }
    }

    static long freeBytes(File dir) {
        dir.mkdirs();
        return new StatFs(dir.getAbsolutePath()).getAvailableBytes();
    }

    private static final class Doc { String id, rel; long size; }

    private Cursor children(Uri tree, String docId) {
        return cr.query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId), new String[] {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE }, null, null, null);
    }

    /** The game folder: the picked one if it holds HouseParty.exe, else a sub folder that does. */
    private String findRoot(Uri tree, String docId, int depth) {
        List<String> dirs = new ArrayList<>();
        try (Cursor c = children(tree, docId)) {
            if (c == null) return null;
            while (c.moveToNext()) {
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2))) dirs.add(c.getString(0));
                else if ("HouseParty.exe".equalsIgnoreCase(c.getString(1))) return docId;
            }
        }
        if (depth >= 2) return null;
        for (String d : dirs) { String r = findRoot(tree, d, depth + 1); if (r != null) return r; }
        return null;
    }

    private void list(Uri tree, String docId, String prefix, List<Doc> out) {
        List<String[]> dirs = new ArrayList<>();
        try (Cursor c = children(tree, docId)) {
            if (c == null) return;
            while (c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                String rel = prefix + name;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (!skipped(rel + "/")) dirs.add(new String[] { id, rel + "/" });
                } else if (!skipped(rel)) {
                    Doc d = new Doc(); d.id = id; d.rel = rel; d.size = c.isNull(3) ? 0 : c.getLong(3);
                    out.add(d);
                }
            }
        }
        for (String[] d : dirs) list(tree, d[0], d[1], out);
    }

    Result importTree(Uri tree) {
        try {
            String root = findRoot(tree, DocumentsContract.getTreeDocumentId(tree), 0);
            if (root == null)
                return new Result(false, "In diesem Ordner fehlt HouseParty.exe. Wähle den House-Party-Ordner deiner GOG-Installation.");
            List<Doc> files = new ArrayList<>();
            list(tree, root, "", files);
            // modules first: a different game version stops before gigabytes are copied
            files.sort((a, b) -> Integer.compare(order(a.rel), order(b.rel)));
            total = 0;
            long need = 0;
            for (Doc d : files) {
                total += d.size;
                File f = new File(dest, d.rel);
                if (!(f.isFile() && f.length() == d.size)) need += d.size;
            }
            if (need > freeBytes(dest) - (500L << 20))
                return new Result(false, String.format(Locale.ROOT, "Zu wenig freier Speicher: %.1f GB nötig, %.1f GB frei.", need / 1e9, freeBytes(dest) / 1e9));
            t0 = System.nanoTime(); done = 0;
            for (Doc d : files) {
                if (cancelled) return new Result(false, "Import abgebrochen.");
                File out = new File(dest, d.rel);
                if (out.isFile() && out.length() == d.size) { done += d.size; tick(d.rel); }
                else try (InputStream in = cr.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d.id))) {
                    copy(in, out, d.rel);
                }
                String want = moduleHash(d.rel);
                if (want != null) {
                    String h = sha256(out);
                    if (!h.equals(want)) {
                        out.delete();
                        return new Result(false, d.rel + " stammt aus einer anderen Spielversion (SHA-256 " + h.substring(0, 12)
                                + "…). Der Port wurde aus House Party 1.5.2.14040 (GOG) übersetzt.");
                    }
                }
            }
            return new Result(true, String.format(Locale.ROOT, "Import fertig: %d Dateien, %.2f GB.", files.size(), total / 1e9));
        } catch (Exception e) {
            return new Result(false, "Import fehlgeschlagen: " + e.getMessage());
        }
    }

    /** Where the Plum Hub client puts the data pack when it may not write to the OBB folder. */
    static final File HUB_FALLBACK = new File("/sdcard/recomp");

    /** A Plum Hub data pack (ZIP of the game folder) in one of dirs that this app can read, or null. */
    static File findPack(File... dirs) {
        for (File dir : dirs) {
            File[] fs = dir == null ? null : dir.listFiles();
            if (fs == null) continue;
            for (File f : fs) {
                String n = f.getName().toLowerCase(Locale.ROOT);
                if (f.isFile() && f.canRead() && n.endsWith(".zip") && (dir != HUB_FALLBACK || n.startsWith("houseparty"))) return f;
            }
        }
        return null;
    }

    /** Unpacks a data pack into dest (modules first, checked by SHA-256). zip may be a /proc/self/fd
     *  path of a document the user picked. afterwards runs on success (deletes the ZIP so the game data
     *  does not take the space twice). */
    Result extractPack(File zip, Runnable afterwards) {
        try (ZipFile z = new ZipFile(zip)) {
            List<ZipEntry> es = new ArrayList<>();
            for (Enumeration<? extends ZipEntry> en = z.entries(); en.hasMoreElements(); ) {
                ZipEntry e = en.nextElement();
                String rel = e.getName();
                if (e.isDirectory() || rel.contains("..") || rel.startsWith("/") || skipped(rel)) continue;
                es.add(e);
            }
            if (z.getEntry("HouseParty.exe") == null)
                return new Result(false, "Das Datenpaket enthält kein HouseParty.exe.");
            es.sort((a, b) -> Integer.compare(order(a.getName()), order(b.getName())));
            total = 0;
            long need = 0;
            for (ZipEntry e : es) {
                total += e.getSize();
                File f = new File(dest, e.getName());
                if (!(f.isFile() && f.length() == e.getSize())) need += e.getSize();
            }
            if (need > freeBytes(dest) - (500L << 20))
                return new Result(false, String.format(Locale.ROOT, "Zu wenig freier Speicher zum Entpacken: %.1f GB nötig, %.1f GB frei.", need / 1e9, freeBytes(dest) / 1e9));
            t0 = System.nanoTime(); done = 0;
            for (ZipEntry e : es) {
                if (cancelled) return new Result(false, "Entpacken abgebrochen.");
                String rel = e.getName();
                File out = new File(dest, rel);
                if (out.isFile() && out.length() == e.getSize()) { done += e.getSize(); tick(rel); }
                else try (InputStream in = z.getInputStream(e)) { copy(in, out, rel); }
                String want = moduleHash(rel);
                if (want != null) {
                    String h = sha256(out);
                    if (!h.equals(want)) {
                        out.delete();
                        return new Result(false, rel + " stammt aus einer anderen Spielversion (SHA-256 " + h.substring(0, 12) + "…).");
                    }
                }
            }
        } catch (Exception e) {
            return new Result(false, "Entpacken fehlgeschlagen: " + e.getMessage());
        }
        if (!installed(dest)) return new Result(false, "Das Datenpaket ist unvollständig.");
        if (afterwards != null) try { afterwards.run(); } catch (RuntimeException ignored) { }
        return new Result(true, String.format(Locale.ROOT, "Datenpaket entpackt: %.2f GB.", total / 1e9));
    }

    private static String moduleHash(String rel) {
        for (String[] m : MODULES) if (m[0].equalsIgnoreCase(rel)) return m[1];
        return null;
    }

    private static int order(String rel) {
        for (int i = 0; i < MODULES.length; i++) if (MODULES[i][0].equalsIgnoreCase(rel)) return i;
        return MODULES.length;
    }

    private void copy(InputStream in, File out, String rel) throws IOException {
        out.getParentFile().mkdirs();
        File part = new File(out.getPath() + ".part");
        try (OutputStream o = new FileOutputStream(part)) {
            int k;
            while ((k = in.read(buf)) > 0) {
                if (cancelled) throw new IOException("abgebrochen");
                o.write(buf, 0, k); done += k; tick(rel);
            }
        }
        if (!part.renameTo(out)) { out.delete(); if (!part.renameTo(out)) throw new IOException("kann nicht schreiben: " + out); }
    }

    private void tick(String rel) {
        long now = System.nanoTime();
        if (now - lastUi < 200_000_000L && done < total) return;
        lastUi = now;
        double s = (now - t0) / 1e9;
        progress.update(rel, done, total, s > 0.5 ? (long) (done / s) : 0);
    }
}
