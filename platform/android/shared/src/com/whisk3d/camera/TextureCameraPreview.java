package com.whisk3d.camera;

import android.Manifest;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.graphics.ImageFormat;
import android.hardware.Camera;
import android.os.Build;
import android.os.SystemClock;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewGroup;
import android.widget.FrameLayout;

import java.io.IOException;
import java.util.List;

/** Camera frames for AR while SDL keeps drawing in the same activity. */
@SuppressWarnings("deprecation")
public final class TextureCameraPreview implements SurfaceHolder.Callback, Camera.PreviewCallback {
    private static final int FRAME = 1, CANCELED = 3, DENIED = 4, ERROR = 5, PERMISSION = 42;
    private static TextureCameraPreview active;
    private static native void nativeFrame(int session, int status, byte[] bytes, int width, int height, int rotation);
    private final Activity activity;
    private final int session;
    private SurfaceView surface;
    private Camera camera;
    private Camera.CameraInfo info;
    private int width, height;
    private long lastFrame;

    private TextureCameraPreview(Activity activity, int session) {
        this.activity = activity;
        this.session = session;
    }

    public static void request(final Activity activity, final int token) {
        activity.runOnUiThread(new Runnable() {
            @Override public void run() {
                if (token < 0) {
                    if (active != null && active.session == -token) active.stop(0);
                    return;
                }
                if (active != null) active.stop(CANCELED);
                active = new TextureCameraPreview(activity, token);
                if (Build.VERSION.SDK_INT >= 23 && !Api23.allowed(activity)) Api23.ask(activity);
                else active.showSurface();
            }
        });
    }

    public static boolean permissionResult(Activity activity, int code, int[] results) {
        if (code != PERMISSION) return false;
        if (active != null && active.activity == activity) {
            if (results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED) active.showSurface();
            else active.stop(DENIED);
        }
        return true;
    }

    public static void pause(Activity activity) {
        if (active != null && active.activity == activity && active.surface != null) active.stop(CANCELED);
    }

    private static class Api23 {
        static boolean allowed(Activity context) { return context.checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED; }
        static void ask(Activity context) { context.requestPermissions(new String[]{Manifest.permission.CAMERA}, PERMISSION); }
    }

    private void showSurface() {
        if (surface != null) return;
        // Camera1 needs a target on Android 2.3 as well. Only SDL presents the video image.
        surface = new SurfaceView(activity);
        surface.getHolder().setType(SurfaceHolder.SURFACE_TYPE_PUSH_BUFFERS);
        surface.getHolder().addCallback(this);
        activity.addContentView(surface, new FrameLayout.LayoutParams(1, 1, Gravity.TOP | Gravity.RIGHT));
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        if (active != this || camera != null) return;
        try {
            int count = Camera.getNumberOfCameras();
            if (count <= 0) { stop(ERROR); return; }
            info = new Camera.CameraInfo();
            int index = 0;
            for (; index < count; ++index) {
                Camera.getCameraInfo(index, info);
                if (info.facing == Camera.CameraInfo.CAMERA_FACING_BACK) break;
            }
            if (index == count) { index = 0; Camera.getCameraInfo(index, info); }
            camera = Camera.open(index);
            camera.setErrorCallback(new Camera.ErrorCallback() {
                @Override public void onError(int error, Camera source) { if (source == camera) stop(ERROR); }
            });
            Camera.Parameters params = camera.getParameters();
            Camera.Size best = chooseSize(params);
            params.setPreviewSize(best.width, best.height);
            params.setPreviewFormat(ImageFormat.NV21);
            List<String> modes = params.getSupportedFocusModes();
            if (modes != null && modes.contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_VIDEO))
                params.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_VIDEO);
            camera.setParameters(params);
            Camera.Size actual = camera.getParameters().getPreviewSize();
            width = actual.width;
            height = actual.height;
            camera.setPreviewDisplay(holder);
            camera.setPreviewCallbackWithBuffer(this);
            int size = width * height * ImageFormat.getBitsPerPixel(ImageFormat.NV21) / 8;
            camera.addCallbackBuffer(new byte[size]);
            camera.addCallbackBuffer(new byte[size]);
            camera.startPreview();
        } catch (IOException | RuntimeException failure) {
            stop(ERROR);
        }
    }

    private Camera.Size chooseSize(Camera.Parameters params) {
        final int target = Build.VERSION.SDK_INT <= 10 ? 320 * 240 : 640 * 480;
        Camera.Size best = params.getPreviewSize();
        List<Camera.Size> sizes = params.getSupportedPreviewSizes();
        if (sizes == null) return best;
        double bestScore = Double.MAX_VALUE;
        for (Camera.Size size : sizes) {
            if (size.width > 1280 || size.height > 960) continue;
            double score = Math.abs(size.width * size.height - target) / (double)target;
            score += Math.abs((double)size.width / size.height - 4.0 / 3.0);
            if (score < bestScore) { bestScore = score; best = size; }
        }
        return best;
    }

    @Override public void surfaceChanged(SurfaceHolder holder, int format, int w, int h) {}
    @Override public void surfaceDestroyed(SurfaceHolder holder) { if (active == this) stop(CANCELED); }

    private int frameRotation() {
        int display = activity.getWindowManager().getDefaultDisplay().getRotation();
        int degrees = display == Surface.ROTATION_90 ? 90 : display == Surface.ROTATION_180 ? 180 : display == Surface.ROTATION_270 ? 270 : 0;
        return (info.orientation + (info.facing == Camera.CameraInfo.CAMERA_FACING_FRONT ? degrees : -degrees) + 360) % 360;
    }

    @Override public void onPreviewFrame(byte[] bytes, Camera source) {
        if (source != camera || bytes == null) return;
        long now = SystemClock.elapsedRealtime();
        if (now - lastFrame >= (Build.VERSION.SDK_INT <= 10 ? 85 : 45)) {
            lastFrame = now;
            nativeFrame(session, FRAME, bytes, width, height, frameRotation());
        }
        if (source == camera) source.addCallbackBuffer(bytes);
    }

    private void stop(int status) {
        if (active == this) active = null;
        if (camera != null) {
            Camera previous = camera;
            camera = null;
            try { previous.setPreviewCallbackWithBuffer(null); previous.stopPreview(); }
            catch (RuntimeException ignored) {}
            previous.release();
        }
        if (surface != null && surface.getParent() instanceof ViewGroup) {
            ((ViewGroup)surface.getParent()).removeView(surface);
        }
        surface = null;
        if (status != 0) nativeFrame(session, status, null, 0, 0, 0);
    }
}
