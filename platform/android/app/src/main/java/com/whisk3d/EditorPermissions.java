package com.whisk3d;

import android.Manifest;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;
import java.io.File;
import java.io.IOException;

/** Permission requests started by a file-browser navigation or camera gesture. */
final class EditorPermissions {
    static final int FILE_PERMISSION = 0x573, FILE_SETTINGS = 0x574;
    private final Whisk3DActivity activity;
    private int pendingFolder;
    private boolean needsWrite;

    EditorPermissions(Whisk3DActivity activity) { this.activity = activity; }

    private boolean allowed(boolean write) {
        if (Build.VERSION.SDK_INT < 23) return true;
        if (Build.VERSION.SDK_INT >= 30) return Environment.isExternalStorageManager();
        return activity.checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED &&
            (!write || activity.checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED);
    }

    private static boolean within(String path, String root) {
        return path.equals(root) || path.startsWith(root + "/");
    }

    private boolean sharedFolder(String dir) {
        try {
            String path = new File(dir).getCanonicalPath();
            if (!within(path, Environment.getExternalStorageDirectory().getCanonicalPath()) &&
                !within(path, "/storage") && !within(path, "/mnt/media_rw")) return false;
            for (File appDir : activity.getExternalFilesDirs(null)) {
                if (appDir != null && within(path, appDir.getParentFile().getCanonicalPath())) return false;
            }
        } catch (IOException e) { return false; }
        return true;
    }

    boolean browse(String dir, final boolean write, final int token) {
        if (allowed(write) || !sharedFolder(dir)) return true;
        activity.runOnUiThread(() -> {
            if (activity.isFinishing()) return;
            if (allowed(write)) { Whisk3DActivity.nativeStorageGranted(token); return; }
            pendingFolder = token;
            needsWrite = write;
            if (Build.VERSION.SDK_INT >= 30) explain(true);
            else {
                String[] permissions = write ? new String[]{Manifest.permission.READ_EXTERNAL_STORAGE, Manifest.permission.WRITE_EXTERNAL_STORAGE}
                                             : new String[]{Manifest.permission.READ_EXTERNAL_STORAGE};
                activity.requestPermissions(permissions, FILE_PERMISSION);
            }
        });
        return false;
    }

    void permissionResult() {
        if (pendingFolder == 0) return;
        if (allowed(needsWrite)) settingsResult();
        else explain(true);
    }

    void settingsResult() {
        int token = pendingFolder;
        pendingFolder = 0;
        if (token != 0 && allowed(needsWrite)) Whisk3DActivity.nativeStorageGranted(token);
    }

    private void openSettings(boolean files) {
        Uri app = Uri.fromParts("package", activity.getPackageName(), null);
        if (files && Build.VERSION.SDK_INT >= 30) {
            try {
                activity.startActivityForResult(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, app), FILE_SETTINGS);
                return;
            } catch (ActivityNotFoundException e) {
                try {
                    activity.startActivityForResult(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION), FILE_SETTINGS);
                    return;
                } catch (ActivityNotFoundException ignored) { /* use the app details screen */ }
            }
        }
        Intent details = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, app);
        if (files) activity.startActivityForResult(details, FILE_SETTINGS);
        else activity.startActivity(details);
    }

    void explain(final boolean files) {
        activity.runOnUiThread(() -> {
            if (activity.isFinishing() || activity.isDestroyed()) return;
            new AlertDialog.Builder(activity)
                .setMessage(files ? R.string.file_permission_needed : R.string.camera_permission_needed)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.open_app_settings, (dialog, which) -> openSettings(files))
                .show();
        });
    }
}
