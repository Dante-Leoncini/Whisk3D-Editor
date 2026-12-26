package com.whisk3d.storage;

import android.content.Context;
import android.os.Build;
import android.os.Environment;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.Map;

/** Removable storage accessible through the editor's native file APIs. */
public final class StorageCards {
    private StorageCards() {}

    private static File canonical(File path) {
        try { return path.getCanonicalFile(); }
        catch (IOException e) { return path.getAbsoluteFile(); }
    }

    private static void addRoot(Map<File, File> roots, File root, File appDir) {
        if (root == null) return;
        File key = canonical(root);
        if (appDir != null || !roots.containsKey(key)) roots.put(key, appDir);
    }

    private static void legacyMounts(Map<File, File> roots) {
        // On Gingerbread the second card has a vendor-specific mount point.
        String secondary = System.getenv("SECONDARY_STORAGE");
        if (secondary != null) for (String path : secondary.split(":")) {
            if (path.startsWith("/") && new File(path).isDirectory()) addRoot(roots, new File(path), null);
        }
        try {
            BufferedReader mounts = new BufferedReader(new FileReader("/proc/mounts"));
            try {
                String line;
                while ((line = mounts.readLine()) != null) {
                    String[] fields = line.split(" ", 4);
                    if (fields.length < 3 || !fields[0].startsWith("/dev/block/")) continue;
                    String path = fields[1].replace("\\040", " ");
                    if ((path.startsWith("/mnt/") || path.startsWith("/storage/") || path.startsWith("/sdcard/"))
                            && path.toLowerCase(java.util.Locale.US).matches(".*/(sdcard[0-9]*|extsd(card)?|external_sd|sdcard-ext|external_sdcard)"))
                        addRoot(roots, new File(path), null);
                }
            } finally { mounts.close(); }
        } catch (IOException e) { /* The environment may be the only source on this device. */ }
    }

    private static Map<File, File> cards(Context context) {
        Map<File, File> roots = new LinkedHashMap<File, File>();
        File primary = canonical(Environment.getExternalStorageDirectory());
        boolean removable = Environment.isExternalStorageRemovable();
        if (removable && (Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState())
                || Environment.MEDIA_MOUNTED_READ_ONLY.equals(Environment.getExternalStorageState())))
            addRoot(roots, primary, null);
        if (Build.VERSION.SDK_INT >= 19) {
            String suffix = "/Android/data/" + context.getPackageName() + "/files";
            for (File dir : context.getExternalFilesDirs(null)) {
                if (dir == null || !dir.isDirectory()) continue;
                String path = dir.getAbsolutePath();
                if (path.endsWith(suffix))
                    addRoot(roots, new File(path.substring(0, path.length() - suffix.length())), dir);
            }
        } else legacyMounts(roots);
        if (!removable) roots.remove(primary);
        return roots;
    }

    public static String[] bookmarks(Context context) {
        ArrayList<String> entries = new ArrayList<String>();
        Map<File, File> cards = cards(context);
        for (Map.Entry<File, File> card : cards.entrySet()) {
            File root = card.getKey(), app = card.getValue();
            String label = cards.size() > 1 ? "microSD (" + root.getName() + ")" : "microSD";
            if (root.isDirectory() && root.canRead()) {
                entries.add(label);
                entries.add(root.getPath());
            }
            if (app != null && app.canWrite()) {
                entries.add(label + " (Whisk3D)");
                entries.add(app.getAbsolutePath());
            }
        }
        return entries.toArray(new String[entries.size()]);
    }

    public static String cardDocumentId(Context context, File directory) {
        File folder = canonical(directory);
        for (File card : cards(context).keySet()) {
            String base = card.getPath(), path = folder.getPath();
            if (path.equals(base) || path.startsWith(base + "/")) {
                String volume = card.equals(canonical(Environment.getExternalStorageDirectory())) ? "primary" : card.getName();
                return volume + ":" + (path.equals(base) ? "" : path.substring(base.length() + 1));
            }
        }
        return null;
    }

    /** DocumentsUI uses volume-id:relative/path for both primary storage and cards. */
    public static File document(Context context, String id) {
        if (id == null) return null;
        int colon = id.indexOf(':');
        if (colon <= 0) return null;
        String volume = id.substring(0, colon);
        File root = null;
        if ("primary".equalsIgnoreCase(volume)) root = canonical(Environment.getExternalStorageDirectory());
        else for (File card : cards(context).keySet())
            if (volume.equalsIgnoreCase(card.getName())) { root = card; break; }
        if (root == null) return null;
        File file = canonical(new File(root, id.substring(colon + 1)));
        return file.getPath().startsWith(root.getPath() + "/") && file.isFile() && file.canRead() ? file : null;
    }
}
