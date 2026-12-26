package com.whisk3d;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.Intent;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.widget.Toast;
import com.whisk3d.storage.StorageCards;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.util.UUID;

/** Use the selected folder on a removable volume when direct sibling writes are denied. */
final class CardProjectSave {
    static final int PICK_FOLDER = 0x5317;
    private static final String STORAGE = "com.android.externalstorage.documents";
    private final Whisk3DActivity activity;
    private volatile String requestedFolder;

    CardProjectSave(Whisk3DActivity activity) { this.activity = activity; }

    // A read-only grant can force SDL to open a private working copy. Remember which
    // document it came from so Ctrl+S still updates the file on the card.
    static boolean rememberCard(Context context, File copy, Uri document) {
        if (!STORAGE.equals(document.getAuthority()) || !DocumentsContract.isDocumentUri(context, document)) return false;
        String id = DocumentsContract.getDocumentId(document);
        int colon = id.indexOf(':');
        if (colon <= 0 || id.length() == colon + 1 || "primary".equalsIgnoreCase(id.substring(0, colon))) return false;
        SharedPreferences prefs = context.getSharedPreferences("card_projects", Context.MODE_PRIVATE);
        SharedPreferences.Editor edit = prefs.edit();
        for (String key : prefs.getAll().keySet()) if (!new File(key).isFile()) edit.remove(key);
        edit.putString(copy.getAbsolutePath(), id).apply();
        return true;
    }

    private static int nameStart(String id) {
        return Math.max(id.indexOf(':'), id.lastIndexOf('/')) + 1;
    }
    private static String parentId(String id) {
        int slash = id.lastIndexOf('/');
        return id.substring(0, slash < 0 ? id.indexOf(':') + 1 : slash);
    }

    private String origin(File target) {
        return activity.getSharedPreferences("card_projects", Context.MODE_PRIVATE).getString(target.getAbsolutePath(), null);
    }

    private Uri folderGrant(String id) {
        for (UriPermission grant : activity.getContentResolver().getPersistedUriPermissions()) {
            Uri tree = grant.getUri();
            if (!grant.isWritePermission() || !grant.isReadPermission() ||
                    !STORAGE.equals(tree.getAuthority()) || tree.getPathSegments().size() < 2 || !"tree".equals(tree.getPathSegments().get(0))) continue;
            String root = DocumentsContract.getTreeDocumentId(tree);
            if (id.equals(root) || id.startsWith(root + (root.endsWith(":") ? "" : "/")))
                return DocumentsContract.buildDocumentUriUsingTree(tree, id);
        }
        return null;
    }

    int prepare(File target) {
        File folder = target.getAbsoluteFile().getParentFile();
        if (folder == null) return 0;
        String original = origin(target);
        String id = original == null ? StorageCards.cardDocumentId(activity, folder)
                : parentId(original);
        if (id == null) return 0;
        if (original == null) {
            try {
                File probe = File.createTempFile(".whisk-", ".tmp", folder);
                probe.delete();
                return 0;
            } catch (IOException | SecurityException denied) { /* Try the folder grant. */ }
        }
        if (folderGrant(id) != null) return original == null ? 1 : 3;
        if (requestedFolder != null && !requestedFolder.equals(id)) return -1;
        if (requestedFolder == null) {
            requestedFolder = id;
            activity.runOnUiThread(() -> {
                try {
                    Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                    pick.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION |
                            Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
                    if (Build.VERSION.SDK_INT >= 26) pick.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                            DocumentsContract.buildDocumentUri(STORAGE, id));
                    String label = id.endsWith(":") ? id : id.substring(nameStart(id));
                    Toast.makeText(activity, activity.getString(R.string.project_card_choose, label),
                            Toast.LENGTH_LONG).show();
                    activity.startActivityForResult(pick, PICK_FOLDER);
                } catch (RuntimeException e) { finish(false); }
            });
        }
        return 2;
    }

    void result(int resultCode, Intent data) {
        boolean granted = false;
        if (resultCode == Activity.RESULT_OK && data != null && data.getData() != null && requestedFolder != null) {
            try {
                int flags = data.getFlags() & (Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                activity.getContentResolver().takePersistableUriPermission(data.getData(), flags);
                granted = folderGrant(requestedFolder) != null;
            } catch (RuntimeException ignored) {}
            if (!granted) Toast.makeText(activity, R.string.project_card_wrong, Toast.LENGTH_LONG).show();
        }
        finish(granted);
    }

    private void finish(boolean granted) {
        requestedFolder = null;
        Whisk3DActivity.nativeCardFolderResult(granted);
    }

    private Uri child(Uri folder, String name) throws IOException {
        ContentResolver resolver = activity.getContentResolver();
        String parent = DocumentsContract.getDocumentId(folder);
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(folder, parent);
        String[] cols = {DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_DOCUMENT_ID};
        try (Cursor c = resolver.query(children, cols, null, null, null)) {
            if (c == null) throw new IOException("Cannot list card folder");
            while (c.moveToNext()) if (name.equalsIgnoreCase(c.getString(0)))
                return DocumentsContract.buildDocumentUriUsingTree(folder, c.getString(1));
        }
        return null;
    }

    boolean commit(File target, File archive) {
        ContentResolver resolver = activity.getContentResolver();
        Uri incoming = null, backup = null;
        String originalId = origin(target);
        String name = originalId == null ? target.getName() : originalId.substring(nameStart(originalId));
        try {
            String id = originalId == null ? StorageCards.cardDocumentId(activity, target.getAbsoluteFile().getParentFile())
                    : parentId(originalId);
            Uri folder = id == null ? null : folderGrant(id);
            if (folder == null) return false;
            String token = UUID.randomUUID().toString();
            incoming = DocumentsContract.createDocument(resolver, folder, "application/octet-stream", ".whisk-" + token + ".tmp");
            if (incoming == null) throw new IOException("Cannot create temporary document");
            try (FileInputStream in = new FileInputStream(archive);
                 OutputStream out = resolver.openOutputStream(incoming, "wt")) {
                if (out == null) throw new IOException("Cannot write temporary document");
                byte[] bytes = new byte[65536];
                for (int n; (n = in.read(bytes)) != -1;) out.write(bytes, 0, n);
            }
            Uri original = child(folder, name);
            if (original != null) {
                backup = DocumentsContract.renameDocument(resolver, original, ".whisk-" + token + ".bak");
                if (backup == null) throw new IOException("Cannot preserve original project");
            }
            Uri saved = DocumentsContract.renameDocument(resolver, incoming, name);
            if (saved == null || !saved.equals(child(folder, name))) throw new IOException("Cannot replace card project");
            incoming = null;
        } catch (IOException | RuntimeException e) {
            android.util.Log.e("Whisk3D", "Saving project to card", e);
            if (backup != null) {
                try { DocumentsContract.renameDocument(resolver, backup, name); }
                catch (Exception restore) { android.util.Log.e("Whisk3D", "Original preserved at " + backup, restore); }
            }
            return false;
        } finally {
            if (incoming != null) try { DocumentsContract.deleteDocument(resolver, incoming); } catch (Exception ignored) {}
        }
        if (backup != null) try { DocumentsContract.deleteDocument(resolver, backup); } catch (Exception ignored) {}
        return true;
    }
}
