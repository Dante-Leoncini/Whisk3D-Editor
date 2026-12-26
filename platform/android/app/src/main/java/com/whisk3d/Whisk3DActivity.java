package com.whisk3d;

import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;

import org.libsdl.app.SDLActivity;

// Actividad principal de Whisk3D. Extiende SDLActivity (SDL2). Antes de arrancar,
// SDL carga las librerias nativas que devuelve getLibraries(): libSDL2.so + libmain.so.
public class Whisk3DActivity extends SDLActivity {
    private final CardProjectSave cardSave = new CardProjectSave(this);
    static native void nativeCardFolderResult(boolean granted);
    public int w3dPrepareCardSave(byte[] path) {
        return cardSave.prepare(new java.io.File(new String(path, java.nio.charset.StandardCharsets.UTF_8)));
    }
    public boolean w3dCommitCardSave(byte[] path, byte[] archive) {
        return cardSave.commit(new java.io.File(new String(path, java.nio.charset.StandardCharsets.UTF_8)),
                new java.io.File(new String(archive, java.nio.charset.StandardCharsets.UTF_8)));
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request == EditorPermissions.FILE_SETTINGS) editorPermissions.settingsResult();
        else if (request == CardProjectSave.PICK_FOLDER) cardSave.result(result, data);
        else super.onActivityResult(request, result, data);
    }

    private final EditorPermissions editorPermissions = new EditorPermissions(this);
    static native void nativeStorageGranted(int token);
    public boolean w3dBrowseFolder(byte[] path, boolean write, int token) {
        return editorPermissions.browse(new String(path, java.nio.charset.StandardCharsets.UTF_8), write, token);
    }
    public void w3dCameraPermissionMessage() { editorPermissions.explain(false); }

    public String[] w3dStorageBookmarks() {
        return com.whisk3d.storage.StorageCards.bookmarks(this);
    }

    public void w3dTextureCamera(int session, String[] labels) {
        com.whisk3d.camera.TextureCameraActivity.launch(this, session, labels);
    }

    public void w3dTextureCameraPreview(int session) {
        com.whisk3d.camera.TextureCameraPreview.request(this, session);
    }

    @Override protected void onPause() {
        com.whisk3d.camera.TextureCameraPreview.pause(this);
        super.onPause();
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        if (code == EditorPermissions.FILE_PERMISSION) { editorPermissions.permissionResult(); return; }
        if (!com.whisk3d.camera.TextureCameraPreview.permissionResult(this, code, results))
            super.onRequestPermissionsResult(code, permissions, results);
    }

    // EL VIDEO DEL RENDER (W3dVideo: el codificador del telefono). Lo llama el codigo nativo por JNI (Properties.cpp,
    // W3D_VIDEO_ANDROID): por la actividad, para que las clases se busquen con el class loader de la app
    private final W3dVideo video = new W3dVideo();
    public boolean videoOpen(String path, int w, int h, int fps, int kbps) { return video.open(path, w, h, fps, kbps); }
    public boolean videoFrame(byte[] rgba, int w, int h) { return video.frame(rgba, w, h); }
    public boolean videoClose(String wav, int kbpsAudio) { return video.close(wav, kbpsAudio); }
    public boolean audioAac(String wav, String output, int kbps) { return W3dVideo.aacOfWav(wav, output, kbps); }

    @Override
    protected String[] getLibraries() {
        return new String[]{
                "SDL2",
                "main",
        };
    }

    private final java.util.concurrent.ExecutorService projectReader =
            java.util.concurrent.Executors.newSingleThreadExecutor();
    private static native void nativeOpenProject(byte[] path);

    // Direct command-line launches (adb) still pass the project to SDL main.
    @Override protected String[] getArguments() {
        Intent intent = getIntent();
        if (intent != null && (intent.getData() == null || !Intent.ACTION_VIEW.equals(intent.getAction()))) {
            String path = intent.getStringExtra("w3d");
            if (path != null && !path.isEmpty()) return new String[]{path};
            Uri uri = intent.getData();
            if (uri != null && "file".equals(uri.getScheme()) && uri.getPath() != null)
                return new String[]{uri.getPath()};
        }
        return new String[0];
    }

    private void openViewedProject(Intent intent) {
        if (mBrokenLibraries || intent == null || !Intent.ACTION_VIEW.equals(intent.getAction())) return;
        final Uri uri = intent.getData();
        final String type = intent.getType();
        if (uri == null) return;
        projectReader.execute(() -> {
            try {
                String path = ProjectDocument.resolve(this, uri, type);
                if (!isDestroyed()) nativeOpenProject(path.getBytes(java.nio.charset.StandardCharsets.UTF_8));
            } catch (Exception e) {
                android.util.Log.w("Whisk3D", "Could not open project document", e);
                runOnUiThread(() -> android.widget.Toast.makeText(this,
                        R.string.project_open_error, android.widget.Toast.LENGTH_LONG).show());
            }
        });
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        openViewedProject(intent);
    }

    // la PANTALLA tiene recorte (notch / camara)? Lo pregunta el codigo nativo (W3dKeyboard.cpp) al arrancar: sin notch
    // la app va en pantalla completa (la barra de arriba ocupa espacio valioso); con notch se deja la barra, que es
    // donde esta la camara. Antes de Android 9 no hay API de recortes -> pantalla completa.
    public boolean hasNotch() {
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                android.view.DisplayCutout c = getWindowManager().getDefaultDisplay().getCutout();
                return c != null && !c.getBoundingRects().isEmpty();
            }
            if (Build.VERSION.SDK_INT >= 28) {
                android.view.WindowInsets wi = getWindow().getDecorView().getRootWindowInsets();
                if (wi == null) return true;   // sin datos todavia: no arriesgar a tapar la camara
                android.view.DisplayCutout c = wi.getDisplayCutout();
                return c != null && !c.getBoundingRects().isEmpty();
            }
        } catch (Throwable t) {
            return true;
        }
        return false;
    }

    // CERRAR DE VERDAD. Cuando main() termina (el usuario eligio "Cerrar" despues de Atras, o el sistema destruyo la
    // actividad) SDL cierra la actividad pero el PROCESO sigue vivo con los globales de C++ del .so: al volver a abrir,
    // main() arrancaria otra vez con la escena de antes cargada (se duplicaba). Asi que, cerrada la actividad, se
    // termina el proceso (despues de que Android termine de destruirla)
    @Override
    protected void onDestroy() {
        projectReader.shutdownNow();
        super.onDestroy();
        if (isFinishing()) {
            new android.os.Handler(android.os.Looper.getMainLooper()).post(new Runnable() {
                @Override
                public void run() { System.exit(0); }
            });
        }
    }

    // EL TECLADO DEL SISTEMA: cuanto de la superficie de SDL tapa, en pixeles (W3dKeyboard.cpp). En pantalla completa
    // Android no achica la ventana con el teclado: sin esto el editor no se enteraba y el campo quedaba debajo. Con la
    // ventana achicada da 0 (ya no tapa nada). Se avisa solo cuando cambia
    private static native void nativeKeyboardCovered(int px);
    private int coveredNotified = -1;
    private void watchKeyboard() {
        final android.view.View decor = getWindow().getDecorView();
        decor.getViewTreeObserver().addOnGlobalLayoutListener(new android.view.ViewTreeObserver.OnGlobalLayoutListener() {
            @Override
            public void onGlobalLayout() {
                if (mSurface == null) return;
                android.graphics.Rect r = new android.graphics.Rect();
                decor.getWindowVisibleDisplayFrame(r);
                int[] p = new int[2];
                mSurface.getLocationOnScreen(p);
                int h = mSurface.getHeight();
                int covered = p[1] + h - r.bottom;
                if (covered < h * 15 / 100) covered = 0;   // (la barra de navegacion no es el teclado)
                if (covered == coveredNotified) return;
                try { nativeKeyboardCovered(covered); coveredNotified = covered; } catch (Throwable t) { /* (sin libmain todavia) */ }
            }
        });
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        openViewedProject(getIntent());
        watchKeyboard();
        // Android 10+: sin la capa semitransparente de "contraste" que el sistema pone sobre la barra de navegacion
        // (con el tema claro salia blanquecina). El fondo de las barras es el negro de la ventana (styles.xml). La de
        // estado no lleva esa capa por defecto (y su setStatusBarContrastEnforced quedo obsoleto en Android 15).
        if (Build.VERSION.SDK_INT >= 29) {
            getWindow().setNavigationBarContrastEnforced(false);
        }
        // ANDROID 15+ con targetSdk 35/36: la ventana va SIEMPRE de borde a borde. Sin esto, con la barra de estado a
        // la vista (pantalla con notch) el editor se dibujaba DEBAJO de la barra y de la camara, y el teclado ya no
        // achicaba la ventana (adjustResize ahora solo avisa): W3dKeyboard.cpp lo detecta porque la ventana se achica.
        // Se le da al contenido el margen de las barras del sistema, del recorte y del teclado. En pantalla completa
        // las barras estan ocultas y su margen es 0.
        if (Build.VERSION.SDK_INT >= 35) {
            android.view.View content = getWindow().getDecorView().findViewById(android.R.id.content);
            if (content != null) {
                content.setOnApplyWindowInsetsListener(new android.view.View.OnApplyWindowInsetsListener() {
                    @Override
                    public android.view.WindowInsets onApplyWindowInsets(android.view.View v, android.view.WindowInsets wi) {
                        android.graphics.Insets m = wi.getInsets(android.view.WindowInsets.Type.systemBars()
                                | android.view.WindowInsets.Type.displayCutout() | android.view.WindowInsets.Type.ime());
                        v.setPadding(m.left, m.top, m.right, m.bottom);
                        return wi;
                    }
                });
            }
        }
    }

    // la VIBRACION (input/W3dVibrate.cpp la llama por JNI): el agarre de la biblioteca (pulsacion larga) avisa asi
    // que ya se puede arrastrar
    public void vibrate(int ms) {
        try {
            android.os.Vibrator v = (android.os.Vibrator) getSystemService(android.content.Context.VIBRATOR_SERVICE);
            if (v != null) v.vibrate(ms);
        } catch (Exception e) {}
    }
}
