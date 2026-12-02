package com.whisk3d.camera;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.Color;
import android.hardware.Camera;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;

@SuppressWarnings("deprecation")
public final class TextureCameraActivity extends Activity implements SurfaceHolder.Callback {
    private static final int PICTURE = 2, CANCELED = 3, DENIED = 4, ERROR = 5, REQUEST_CAMERA = 41;
    private static TextureCameraActivity active;
    private static int requestedSession;
    private static native void nativeCameraResult(int session, int status, byte[] jpeg, int rotation);

    public static void launch(final Activity host, final int session, final String[] labels) {
        host.runOnUiThread(new Runnable() {
            @Override public void run() {
                if (session < 0) {
                    if (requestedSession == -session) requestedSession = 0;
                    if (active != null && active.session == -session) active.finishWith(CANCELED, null, 0);
                    return;
                }
                requestedSession = session;
                try {
                    Intent capture = new Intent(host, TextureCameraActivity.class);
                    capture.putExtra("session", session);
                    capture.putExtra("labels", labels);
                    host.startActivity(capture);
                } catch (RuntimeException failure) {
                    requestedSession = 0;
                    nativeCameraResult(session, ERROR, null, 0);
                }
            }
        });
    }

    private static class Api23 {
        static boolean allowed(Activity context) {
            return context.checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED;
        }
        static void ask(Activity context) {
            context.requestPermissions(new String[]{Manifest.permission.CAMERA}, REQUEST_CAMERA);
        }
    }

    private Camera camera;
    private Camera.CameraInfo info;
    private CameraView preview;
    private ImageButton shutter, switchCamera;
    private Spinner resolution;
    private String switchError;
    private final Handler handler = new Handler();
    private final List<Camera.Size> sizes = new ArrayList<Camera.Size>();
    private int session, selection = -1, chosenWidth, chosenHeight;
    private int cameraIndex = -1, rearIndex = -1, frontIndex = -1;
    private boolean permission, foreground, surfaceReady, previewRunning, taking, focusing, finished;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        session = getIntent().getIntExtra("session", 0);
        if (session <= 0 || session != requestedSession) {
            finished = true;
            finish();
            return;
        }
        active = this;
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 19) getWindow().getDecorView().setSystemUiVisibility(5894);
        String[] labels = getIntent().getStringArrayExtra("labels");
        if (labels == null || labels.length != 5) labels = new String[]{"Cancel", "Take photo", "Camera resolution", "Switch camera", "Could not switch camera"};
        switchError = labels[4];
        buildView(labels);
        permission = Build.VERSION.SDK_INT < 23 || Api23.allowed(this);
        if (!permission) Api23.ask(this);
    }

    private int dp(int size) {
        return (int)(size * getResources().getDisplayMetrics().density + 0.5f);
    }

    private void buildView(String[] labels) {
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.BLACK);
        preview = new CameraView();
        preview.getHolder().setType(SurfaceHolder.SURFACE_TYPE_PUSH_BUFFERS);
        preview.getHolder().addCallback(this);
        root.addView(preview, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));

        LinearLayout settings = new LinearLayout(this);
        settings.setGravity(Gravity.CENTER);
        settings.setBackgroundColor(0xc0000000);
        TextView title = new TextView(this);
        title.setText(labels[2]);
        title.setTextColor(Color.WHITE);
        title.setPadding(dp(12), 0, dp(8), 0);
        settings.addView(title);
        resolution = new Spinner(this);
        resolution.setEnabled(false);
        settings.addView(resolution);
        root.addView(settings, new FrameLayout.LayoutParams(-1, -2, Gravity.TOP));

        FrameLayout controls = new FrameLayout(this);
        controls.setBackgroundColor(0xc0000000);
        Button cancel = new Button(this);
        cancel.setText(labels[0]);
        FrameLayout.LayoutParams cancelLayout = new FrameLayout.LayoutParams(-2, dp(52), Gravity.LEFT | Gravity.CENTER_VERTICAL);
        cancelLayout.leftMargin = dp(8);
        controls.addView(cancel, cancelLayout);
        cancel.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) { finishWith(CANCELED, null, 0); }
        });
        shutter = new ImageButton(this);
        shutter.setImageResource(android.R.drawable.ic_menu_camera);
        shutter.setContentDescription(labels[1]);
        shutter.setEnabled(false);
        controls.addView(shutter, new FrameLayout.LayoutParams(dp(68), dp(56), Gravity.CENTER));
        shutter.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) { shoot(); }
        });
        switchCamera = new ImageButton(this);
        switchCamera.setImageResource(android.R.drawable.ic_menu_rotate);
        switchCamera.setContentDescription(labels[3]);
        switchCamera.setVisibility(View.GONE);
        FrameLayout.LayoutParams switchLayout = new FrameLayout.LayoutParams(dp(52), dp(52), Gravity.RIGHT | Gravity.CENTER_VERTICAL);
        switchLayout.rightMargin = dp(8);
        controls.addView(switchCamera, switchLayout);
        switchCamera.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) { changeCamera(); }
        });
        root.addView(controls, new FrameLayout.LayoutParams(-1, dp(72), Gravity.BOTTOM));
        setContentView(root);
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        if (code != REQUEST_CAMERA) return;
        permission = results.length > 0 && results[0] == PackageManager.PERMISSION_GRANTED;
        if (permission) openIfReady();
        else finishWith(DENIED, null, 0);
    }
    @Override protected void onResume() {
        super.onResume();
        foreground = true;
        openIfReady();
    }
    @Override protected void onPause() {
        foreground = false;
        closeCamera();
        super.onPause();
    }
    @Override protected void onDestroy() {
        closeCamera();
        if (!finished) nativeCameraResult(session, CANCELED, null, 0);
        if (active == this) active = null;
        super.onDestroy();
    }
    @Override public void onBackPressed() { finishWith(CANCELED, null, 0); }

    @Override public void surfaceCreated(SurfaceHolder surface) {
        surfaceReady = true;
        openIfReady();
    }
    @Override public void surfaceChanged(SurfaceHolder surface, int format, int width, int height) {}
    @Override public void surfaceDestroyed(SurfaceHolder surface) {
        surfaceReady = false;
        closeCamera();
    }
    @Override public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        if (camera != null && !taking) restartPreview();
    }

    private void openIfReady() {
        if (!foreground || !permission || !surfaceReady || camera != null || finished) return;
        try {
            int count = Camera.getNumberOfCameras();
            if (count == 0) { finishWith(ERROR, null, 0); return; }
            if (cameraIndex < 0) {
                Camera.CameraInfo candidate = new Camera.CameraInfo();
                for (int i = 0; i < count; ++i) {
                    Camera.getCameraInfo(i, candidate);
                    if (rearIndex < 0 && candidate.facing == Camera.CameraInfo.CAMERA_FACING_BACK) rearIndex = i;
                    if (frontIndex < 0 && candidate.facing == Camera.CameraInfo.CAMERA_FACING_FRONT) frontIndex = i;
                }
                cameraIndex = rearIndex >= 0 ? rearIndex : 0;
            }
            openCamera(cameraIndex);
        } catch (IOException | RuntimeException failure) {
            finishWith(ERROR, null, 0);
        }
    }

    private void openCamera(int index) throws IOException {
        info = new Camera.CameraInfo();
        Camera.getCameraInfo(index, info);
        camera = Camera.open(index);
        camera.setErrorCallback(new Camera.ErrorCallback() {
            @Override public void onError(int error, Camera source) {
                if (source == camera) finishWith(ERROR, null, 0);
            }
        });
        camera.setPreviewDisplay(preview.getHolder());
        configureSizes(camera.getParameters());
        startPreview();
        switchCamera.setVisibility(rearIndex >= 0 && frontIndex >= 0 ? View.VISIBLE : View.GONE);
    }

    private void changeCamera() {
        if (camera == null || taking || rearIndex < 0 || frontIndex < 0) return;
        int next = cameraIndex == rearIndex ? frontIndex : rearIndex;
        int previousWidth = chosenWidth, previousHeight = chosenHeight;
        closeCamera();
        chosenWidth = chosenHeight = 0;
        try {
            openCamera(next);
            cameraIndex = next;
        } catch (IOException | RuntimeException failure) {
            closeCamera();
            chosenWidth = previousWidth;
            chosenHeight = previousHeight;
            try {
                openCamera(cameraIndex);
                Toast.makeText(this, switchError, Toast.LENGTH_SHORT).show();
            } catch (IOException | RuntimeException unavailable) {
                finishWith(ERROR, null, 0);
            }
        }
    }

    private void configureSizes(Camera.Parameters params) {
        sizes.clear();
        List<Camera.Size> supported = params.getSupportedPictureSizes();
        if (supported != null) {
            for (Camera.Size size : supported)
                if (size.width <= 8192 && size.height <= 8192) sizes.add(size);
        }
        if (sizes.isEmpty()) sizes.add(params.getPictureSize());
        Collections.sort(sizes, new Comparator<Camera.Size>() {
            @Override public int compare(Camera.Size a, Camera.Size b) {
                return b.width * b.height - a.width * a.height;
            }
        });
        int initial = sizes.size() - 1;
        for (int i = 0; i < sizes.size(); ++i) {
            Camera.Size size = sizes.get(i);
            if (size.width == chosenWidth && size.height == chosenHeight) { initial = i; break; }
            if (chosenWidth == 0 && size.width * size.height <= 2100000) { initial = i; break; }
        }
        selection = initial;
        ArrayList<String> labels = new ArrayList<String>();
        for (Camera.Size size : sizes) labels.add(size.width + " x " + size.height);
        ArrayAdapter<String> adapter = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, labels);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        resolution.setOnItemSelectedListener(null);
        resolution.setAdapter(adapter);
        resolution.setSelection(initial);
        resolution.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onNothingSelected(AdapterView<?> parent) {}
            @Override public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (camera == null || taking || position == selection || position < 0 || position >= sizes.size()) return;
                selection = position;
                restartPreview();
            }
        });
    }

    private int displayDegrees() {
        switch (getWindowManager().getDefaultDisplay().getRotation()) {
            case Surface.ROTATION_90: return 90;
            case Surface.ROTATION_180: return 180;
            case Surface.ROTATION_270: return 270;
            default: return 0;
        }
    }

    private int photoRotation() {
        int degrees = displayDegrees();
        return (info.orientation + (info.facing == Camera.CameraInfo.CAMERA_FACING_FRONT ? degrees : -degrees) + 360) % 360;
    }

    private void restartPreview() {
        try { startPreview(); }
        catch (RuntimeException failure) { finishWith(ERROR, null, 0); }
    }

    private void startPreview() {
        if (previewRunning) camera.stopPreview();
        previewRunning = false;
        Camera.Size picture = sizes.get(selection);
        Camera.Parameters p = camera.getParameters();
        p.setPictureSize(picture.width, picture.height);
        p.setPictureFormat(android.graphics.ImageFormat.JPEG);
        p.setRotation(0);
        List<String> focus = p.getSupportedFocusModes();
        if (focus != null && focus.contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE))
            p.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
        else if (focus != null && focus.contains(Camera.Parameters.FOCUS_MODE_AUTO))
            p.setFocusMode(Camera.Parameters.FOCUS_MODE_AUTO);

        Camera.Size viewSize = previewSize(p, picture);
        p.setPreviewSize(viewSize.width, viewSize.height);
        camera.setParameters(p);
        int rotation = photoRotation();
        camera.setDisplayOrientation(info.facing == Camera.CameraInfo.CAMERA_FACING_FRONT ? (360 - rotation) % 360 : rotation);
        preview.aspect(rotation % 180 == 0 ? viewSize.width : viewSize.height,
                       rotation % 180 == 0 ? viewSize.height : viewSize.width);
        camera.startPreview();
        previewRunning = true;
        chosenWidth = picture.width;
        chosenHeight = picture.height;
        shutter.setEnabled(true);
        resolution.setEnabled(true);
        switchCamera.setEnabled(true);
    }

    private Camera.Size previewSize(Camera.Parameters p, Camera.Size picture) {
        Camera.Size best = p.getPreviewSize();
        List<Camera.Size> available = p.getSupportedPreviewSizes();
        if (available == null) return best;
        double ratio = (double)picture.width / picture.height;
        double score = Double.MAX_VALUE;
        for (Camera.Size size : available) {
            double aspectError = Math.abs((double)size.width / size.height - ratio);
            double sizeError = Math.abs(size.width * size.height - 640 * 480) / (640.0 * 480.0);
            double cost = aspectError * 10 + sizeError * 0.15;
            if (cost < score) { best = size; score = cost; }
        }
        return best;
    }

    private void shoot() {
        if (!previewRunning || camera == null || taking) return;
        taking = true;
        shutter.setEnabled(false);
        resolution.setEnabled(false);
        switchCamera.setEnabled(false);
        try {
            if (Camera.Parameters.FOCUS_MODE_AUTO.equals(camera.getParameters().getFocusMode())) {
                focusing = true;
                handler.postDelayed(new Runnable() {
                    @Override public void run() { if (focusing) capture(); }
                }, 900);
                camera.autoFocus(new Camera.AutoFocusCallback() {
                    @Override public void onAutoFocus(boolean success, Camera source) {
                        if (source == camera && focusing) capture();
                    }
                });
            } else capture();
        } catch (RuntimeException failure) {
            capture();
        }
    }

    private void capture() {
        focusing = false;
        if (camera == null || !previewRunning || !taking) return;
        final int rotation = photoRotation();
        previewRunning = false;
        try {
            camera.takePicture(null, null, new Camera.PictureCallback() {
                @Override public void onPictureTaken(byte[] bytes, Camera source) {
                    if (source == camera) finishWith(bytes != null ? PICTURE : ERROR, bytes, rotation);
                }
            });
        } catch (RuntimeException failure) {
            finishWith(ERROR, null, 0);
        }
    }

    private void closeCamera() {
        handler.removeCallbacksAndMessages(null);
        taking = focusing = false;
        if (shutter != null) shutter.setEnabled(false);
        if (resolution != null) resolution.setEnabled(false);
        if (switchCamera != null) switchCamera.setEnabled(false);
        if (camera == null) return;
        Camera old = camera;
        camera = null;
        try { if (previewRunning) old.stopPreview(); } catch (RuntimeException ignored) {}
        previewRunning = false;
        old.release();
    }
    private void finishWith(int status, byte[] photo, int rotation) {
        if (finished) return;
        finished = true;
        if (requestedSession == session) requestedSession = 0;
        closeCamera();
        nativeCameraResult(session, status, photo, rotation);
        finish();
    }

    private final class CameraView extends SurfaceView {
        private int frameWidth, frameHeight;
        CameraView() { super(TextureCameraActivity.this); }
        void aspect(int w, int h) {
            frameWidth = w;
            frameHeight = h;
            requestLayout();
        }
        @Override protected void onMeasure(int measureW, int measureH) {
            int w = MeasureSpec.getSize(measureW), h = MeasureSpec.getSize(measureH);
            if (frameWidth > 0 && frameHeight > 0) {
                if (w * frameHeight > h * frameWidth) w = h * frameWidth / frameHeight;
                else h = w * frameHeight / frameWidth;
            }
            setMeasuredDimension(w, h);
        }
    }
}
