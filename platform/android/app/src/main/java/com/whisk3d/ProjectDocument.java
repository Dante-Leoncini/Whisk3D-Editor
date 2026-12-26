package com.whisk3d;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Context;
import android.content.res.AssetFileDescriptor;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.system.ErrnoException;
import android.system.Os;
import android.system.StructStat;

import com.whisk3d.storage.StorageCards;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.UUID;

final class ProjectDocument {
    private static final String PROJECT_TYPE = "application/vnd.whisk3d.project+zip";

    private static String column(ContentResolver resolver, Uri uri, String name) {
        try (Cursor cursor = resolver.query(uri, new String[]{name}, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                int index = cursor.getColumnIndex(name);
                if (index >= 0) return cursor.getString(index);
            }
        } catch (RuntimeException ignored) { /* The provider may not expose this column. */ }
        return null;
    }

    private static boolean projectName(String name) {
        return name != null && name.toLowerCase(Locale.ROOT).endsWith(".w3d");
    }

    // A direct path preserves sibling assets of legacy projects. A provider's path
    // is only a hint: verify it identifies the file we were actually granted.
    private static File directFile(Context context, Uri uri, ParcelFileDescriptor granted) {
        File candidate = null;
        if ("com.android.externalstorage.documents".equals(uri.getAuthority()))
            candidate = StorageCards.document(context, uri.getLastPathSegment());
        if (candidate == null) {
            String path = column(context.getContentResolver(), uri, "_data");
            if (path == null && uri.getPath() != null) {
                String encodedPath = uri.getPath();
                int start = encodedPath.indexOf("/storage/");
                if (start < 0) start = encodedPath.indexOf("/sdcard/");
                if (start >= 0) path = encodedPath.substring(start);
            }
            if (path != null) candidate = new File(path);
        }
        if (candidate == null || !projectName(candidate.getName()) || !candidate.isFile() || !candidate.canRead())
            return null;
        try {
            StructStat file = Os.stat(candidate.getAbsolutePath());
            StructStat grant = Os.fstat(granted.getFileDescriptor());
            if (file.st_ino == grant.st_ino && file.st_dev == grant.st_dev) return candidate;
        } catch (ErrnoException ignored) { /* Stream the document instead. */ }
        return null;
    }

    // The first stored ZIP entry of a Whisk3D container is its MIME signature.
    private static boolean projectSignature(BufferedInputStream in) throws IOException {
        byte[] marker = ("mimetype" + PROJECT_TYPE).getBytes(StandardCharsets.US_ASCII);
        byte[] header = new byte[30 + marker.length];
        in.mark(header.length);
        int used = 0;
        while (used < header.length) {
            int count = in.read(header, used, header.length - used);
            if (count < 0) break;
            used += count;
        }
        in.reset();
        if (used != header.length || header[0] != 'P' || header[1] != 'K' || header[2] != 3 || header[3] != 4
                || header[8] != 0 || header[9] != 0 || header[26] != 8 || header[27] != 0
                || header[28] != 0 || header[29] != 0) return false;
        for (int i = 0; i < marker.length; i++) if (header[30 + i] != marker[i]) return false;
        return true;
    }

    static String resolve(Activity context, Uri uri, String type) throws IOException {
        if ("file".equals(uri.getScheme()) && projectName(uri.getPath())) {
            File file = new File(uri.getPath());
            if (file.isFile() && file.canRead()) return file.getAbsolutePath();
        }
        if (!"content".equals(uri.getScheme())) throw new IOException("Unreadable project URI");

        ContentResolver resolver = context.getContentResolver();
        String name = column(resolver, uri, OpenableColumns.DISPLAY_NAME);
        if (name == null) name = uri.getLastPathSegment();
        if (name != null) name = new File(name).getName();
        try (AssetFileDescriptor grant = resolver.openAssetFileDescriptor(uri, "r")) {
            if (grant == null) throw new IOException("No document descriptor");
            if (grant.getStartOffset() == 0) {
                File direct = directFile(context, uri, grant.getParcelFileDescriptor());
                if (direct != null && (grant.getDeclaredLength() == AssetFileDescriptor.UNKNOWN_LENGTH
                        || grant.getDeclaredLength() == direct.length())) return direct.getAbsolutePath();
            }
            try (BufferedInputStream in = new BufferedInputStream(grant.createInputStream())) {
                if (!projectName(name)) {
                    if (!PROJECT_TYPE.equals(type) && !"application/x-whisk3d".equals(type) && !projectSignature(in))
                        throw new IOException("Not a Whisk3D project");
                    name = "project.w3d";
                }
                // A new directory per open keeps same-name documents and interrupted copies separate.
                File dir = new File(context.getCacheDir(), "w3d-" + UUID.randomUUID());
                if (!dir.mkdir()) throw new IOException("Cannot create import directory");
                File copy = new File(dir, name);
                try (FileOutputStream out = new FileOutputStream(copy)) {
                    byte[] buffer = new byte[65536];
                    int count;
                    while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
                } catch (IOException e) {
                    copy.delete();
                    dir.delete();
                    throw e;
                }
                if (CardProjectSave.rememberCard(context, copy, uri)) return copy.getAbsolutePath();
                context.runOnUiThread(() -> android.widget.Toast.makeText(context,
                        R.string.project_open_copy, android.widget.Toast.LENGTH_LONG).show());
                return copy.getAbsolutePath();
            }
        }
    }

    private ProjectDocument() {}
}
