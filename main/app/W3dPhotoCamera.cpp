#include "app/W3dPhotoCamera.h"
#include "app/W3dWebcam.h"
#include "W3dLang.h"
#include <algorithm>

#if defined(__ANDROID__)
#include <SDL2/SDL.h>
#include <jni.h>
#include <mutex>
#include "ar/W3dCameraPixels.h"
#elif defined(W3D_LINUX_WEBCAM)
#include <SDL2/SDL.h>
#include <mutex>
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <stdlib.h>
#elif defined(W3D_SYMBIAN)
#include "w3dSymbianCamera.h"
#endif

namespace {
int nextSession = 0;
int currentSession = 0;
bool pending = false;
bool previewSession = false;
W3dCameraEvent result;
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
std::mutex mutex;
#ifdef W3D_LINUX_WEBCAM
bool captureNextFrame = false; // protected by mutex
#endif
#endif

void Swap(W3dCameraEvent& a, W3dCameraEvent& b) {
    std::swap(a.status, b.status);
    std::swap(a.width, b.width);
    std::swap(a.height, b.height);
    std::swap(a.rotation, b.rotation);
    std::swap(a.cameraWidth, b.cameraWidth);
    std::swap(a.cameraHeight, b.cameraHeight);
    a.bytes.swap(b.bytes);
}
}

void W3dCameraSubmit(int session, W3dCameraEvent& event) {
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
    std::lock_guard<std::mutex> lock(mutex);
#endif
    if (session <= 0 || session != currentSession) return;
    if (pending && result.status != W3dCameraPreview) return;
#ifdef W3D_LINUX_WEBCAM
    if (captureNextFrame && event.status == W3dCameraPreview) {
        event.status = W3dCameraPicture;
        captureNextFrame = false;
    }
#endif
    Swap(event, result);
    pending = true;
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
    SDL_Event wake;
    SDL_zero(wake);
    wake.type = SDL_USEREVENT;
    SDL_PushEvent(&wake);
#else
    extern bool g_redraw;
    g_redraw = true;
#endif
}

bool W3dCameraPoll(int session, W3dCameraEvent& event) {
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
    std::lock_guard<std::mutex> lock(mutex);
#endif
    if (!pending || session != currentSession) return false;
    Swap(result, event);
    pending = false;
    return true;
}

void W3dCameraPermissionNotice() {
#if defined(__ANDROID__) && !defined(W3D_ANDROID_OLD)
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (env && env->PushLocalFrame(4) == 0) {
        jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
        jclass cls = activity ? env->GetObjectClass(activity) : NULL;
        jmethodID method = cls ? env->GetMethodID(cls, "w3dCameraPermissionMessage", "()V") : NULL;
        if (method) env->CallVoidMethod(activity, method);
        const bool shown = method && !env->ExceptionCheck();
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(NULL);
        if (shown) return;
    }
#endif
    extern void Notify(const std::string&, bool);
    Notify(T("Camera permission was denied"), true);
}

#if defined(__ANDROID__)
static bool AndroidPreview(int session) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject activity = env ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!activity) return false;
    jclass cls = env->GetObjectClass(activity);
    jmethodID method = cls ? env->GetMethodID(cls, "w3dTextureCameraPreview", "(I)V") : NULL;
    if (method) env->CallVoidMethod(activity, method, (jint)session);
    const bool ok = method && !env->ExceptionCheck();
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (cls) env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return ok;
}

extern "C" JNIEXPORT void JNICALL
Java_com_whisk3d_camera_TextureCameraPreview_nativeFrame(JNIEnv* env, jclass, jint session, jint status,
    jbyteArray nv21, jint w, jint h, jint rotation) {
    W3dCameraEvent event;
    event.status = (W3dCameraStatus)status;
    if (status != W3dCameraPreview) { W3dCameraSubmit(session, event); return; }
    if (!nv21 || w < 2 || h < 2 || w > 1920 || h > 1080 || (w & 1) || (h & 1) ||
        env->GetArrayLength(nv21) < w * h * 3 / 2) return;
    const bool sideways = rotation == 90 || rotation == 270;
    event.width = event.cameraWidth = sideways ? h : w;
    event.height = event.cameraHeight = sideways ? w : h;
    event.bytes.resize((size_t)w * h * 4);
    jbyte* data = env->GetByteArrayElements(nv21, NULL);
    if (!data) return;
    const unsigned char* luma = (const unsigned char*)data;
    const unsigned char* chroma = luma + w * h;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int destX = x, destY = y;
            switch (rotation) {
                case 90: destX = h - 1 - y; destY = x; break;
                case 180: destX = w - 1 - x; destY = h - 1 - y; break;
                case 270: destX = y; destY = w - 1 - x; break;
            }
            const int uv = (y / 2) * w + (x & ~1);
            W3dCameraYuvToRgba(&event.bytes[((size_t)destY * event.width + destX) * 4], luma[y * w + x], chroma[uv + 1], chroma[uv]);
        }
    }
    env->ReleaseByteArrayElements(nv21, data, JNI_ABORT);
    W3dCameraSubmit(session, event);
}

static bool AndroidCamera(int session) {
    JNIEnv* env = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject activity = env ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!activity) return false;
    jclass cls = env->GetObjectClass(activity);
    const jmethodID method = cls ? env->GetMethodID(cls, "w3dTextureCamera", "(I[Ljava/lang/String;)V") : NULL;
    const char* labels[] = {T("Cancel"), T("Take photo"), T("Camera resolution"), T("Switch camera"), T("Could not switch camera")};
    const int labelCount = sizeof(labels) / sizeof(labels[0]);
    jobjectArray strings = NULL;
    if (method && session > 0) {
        jclass stringClass = env->FindClass("java/lang/String");
        if (stringClass) {
            strings = env->NewObjectArray(labelCount, stringClass, NULL);
            for (int i = 0; strings && i < labelCount && !env->ExceptionCheck(); ++i) {
                jstring str = env->NewStringUTF(labels[i]);
                if (!str) break;
                env->SetObjectArrayElement(strings, i, str);
                env->DeleteLocalRef(str);
            }
            env->DeleteLocalRef(stringClass);
        }
    }
    if (method && !env->ExceptionCheck() && (session < 0 || strings))
        env->CallVoidMethod(activity, method, (jint)session, strings);
    const bool ok = method && !env->ExceptionCheck() && (session < 0 || strings);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (strings) env->DeleteLocalRef(strings);
    if (cls) env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    return ok;
}

extern "C" JNIEXPORT void JNICALL
Java_com_whisk3d_camera_TextureCameraActivity_nativeCameraResult(JNIEnv* env, jclass, jint session, jint status,
                                                               jbyteArray jpeg, jint rotation) {
    W3dCameraEvent event;
    event.status = (W3dCameraStatus)status;
    event.rotation = rotation;
    if (status == W3dCameraPicture && jpeg) {
        const jsize len = env->GetArrayLength(jpeg);
        if (len > 0 && len <= 64 * 1024 * 1024) {
            event.bytes.resize(len);
            env->GetByteArrayRegion(jpeg, 0, len, (jbyte*)&event.bytes[0]);
        }
    }
    if (status == W3dCameraPicture && event.bytes.empty()) event.status = W3dCameraError;
    W3dCameraSubmit(session, event);
}
#endif

#ifdef __EMSCRIPTEN__
EM_JS_DEPS(w3d_photo_camera, "$UTF8ToString");

extern "C" EMSCRIPTEN_KEEPALIVE void* w3dPhotoWebBuffer(int length) { return malloc(length); }
extern "C" EMSCRIPTEN_KEEPALIVE void w3dPhotoWebFree(void* buffer) { free(buffer); }

extern "C" EMSCRIPTEN_KEEPALIVE void w3dPhotoWebEvent(int session, int status, const unsigned char* bytes, int length,
                                                        int width, int height, int cameraWidth, int cameraHeight) {
    W3dCameraEvent event;
    event.status = (W3dCameraStatus)status;
    event.width = width; event.height = height;
    event.cameraWidth = cameraWidth; event.cameraHeight = cameraHeight;
    if (bytes && length > 0) event.bytes.assign(bytes, bytes + length);
    W3dCameraSubmit(session, event);
}

EM_JS(void, CameraWebClose, (int session), {
    var s = globalThis.w3dPhotoCamera;
    if (!s || s.token !== session) return;
    globalThis.w3dPhotoCamera = null;
    document.removeEventListener('visibilitychange', s.visibility);
    s.release();
    s.video.remove();
    if (s.input) s.input.remove();
    if (s.fallback) s.fallback.remove();
});
EM_JS(int, CameraWebLive, (), {
    return !!(navigator.mediaDevices && navigator.mediaDevices.getUserMedia);
});
EM_JS(void, CameraWebOpen, (int session, const char* shutterLabel, int previewOnly), {
    var video = document.createElement('video');
    video.muted = true; video.autoplay = true; video.playsInline = true;
    video.setAttribute('playsinline', "");
    video.style.cssText = 'position:fixed;left:-2px;top:-2px;width:1px;height:1px;opacity:0;pointer-events:none';
    document.body.appendChild(video);
    var s = {token:session, video:video, canvas:document.createElement('canvas'), devices:[]};
    globalThis.w3dPhotoCamera = s;
    s.send = function(status, array, w, h, cw, ch) {
        if (globalThis.w3dPhotoCamera !== s) return;
        var length = array ? array.length : 0;
        var ptr = length ? _w3dPhotoWebBuffer(length) : 0;
        if (ptr) HEAPU8.set(array, ptr);
        _w3dPhotoWebEvent(session, length && !ptr ? 5 : status, ptr, ptr ? length : 0, w, h, cw, ch);
        if (ptr) _w3dPhotoWebFree(ptr);
    };
    s.release = function() {
        clearInterval(s.timer);
        var stream = s.stream;
        s.stream = null;
        video.pause();
        video.srcObject = null;
        if (stream) stream.getTracks().forEach(function(track) { track.stop(); });
    };
    s.visibility = function() {
        if (!s.input && document.hidden) {
            s.release();
            s.send(3, null, 0, 0, 0, 0);
        }
    };
    document.addEventListener('visibilitychange', s.visibility);
    if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) {
        var input = document.createElement('input');
        input.type = 'file'; input.accept = 'image/*'; input.setAttribute('capture', 'environment');
        input.style.display = 'none'; document.body.appendChild(input); s.input = input;
        var button = document.createElement('button');
        button.type = 'button'; button.textContent = UTF8ToString(shutterLabel);
        button.style.cssText = 'position:fixed;z-index:10000;left:50%;top:50%;transform:translate(-50%,-50%);padding:12px 20px';
        document.body.appendChild(button); s.fallback = button;
        button.addEventListener('click', function() { input.click(); });
        input.addEventListener('cancel', function() { s.send(3, null, 0, 0, 0, 0); });
        input.addEventListener('change', function() {
            if (!input.files.length) { s.send(3, null, 0, 0, 0, 0); return; }
            var image = new Image(), url = URL.createObjectURL(input.files[0]);
            image.onload = function() {
                URL.revokeObjectURL(url);
                if (globalThis.w3dPhotoCamera !== s) return;
                s.canvas.width = image.naturalWidth; s.canvas.height = image.naturalHeight;
                s.canvas.getContext('2d').drawImage(image, 0, 0);
                s.save();
            };
            image.onerror = function() { URL.revokeObjectURL(url); s.send(5, null, 0, 0, 0, 0); };
            image.src = url;
        });
    }
    s.save = function() {
        s.canvas.toBlob(function(blob) {
            if (!blob) { s.send(5, null, 0, 0, 0, 0); return; }
            blob.arrayBuffer().then(function(bytes) { s.send(2, new Uint8Array(bytes), 0, 0, 0, 0); },
                function() { s.send(5, null, 0, 0, 0, 0); });
        }, 'image/jpeg', 0.94);
    };
    if (s.input) return;
    s.open = function(constraints, facing) {
        return navigator.mediaDevices.getUserMedia({audio:false,video:constraints})
        .then(function(stream) {
            if (globalThis.w3dPhotoCamera !== s || document.hidden) {
                stream.getTracks().forEach(function(track) { track.stop(); });
                if (document.hidden) s.send(3, null, 0, 0, 0, 0);
                return;
            }
            s.stream = stream; video.srcObject = stream;
            var track = stream.getVideoTracks()[0];
            var settings = track.getSettings ? track.getSettings() : {};
            s.facing = settings.facingMode || facing;
            s.deviceId = settings.deviceId;
            s.reportedFacing = !!settings.facingMode;
            track.addEventListener('ended', function() {
                if (s.stream === stream) s.send(5, null, 0, 0, 0, 0);
            });
            if (navigator.mediaDevices.enumerateDevices) navigator.mediaDevices.enumerateDevices().then(function(devices) {
                if (s.stream === stream) s.devices = devices.filter(function(device) { return device.kind === 'videoinput'; });
            }).catch(function() {});
            return video.play().then(function() {
                if (globalThis.w3dPhotoCamera !== s || s.stream !== stream) return;
                s.timer = setInterval(function() {
                    var cw = video.videoWidth, ch = video.videoHeight;
                    if (video.readyState < 2 || !cw || !ch || s.capturing) return;
                    var scale = Math.min(1, 480 / Math.max(cw, ch));
                    var w = Math.max(1, Math.round(cw * scale)), h = Math.max(1, Math.round(ch * scale));
                    if (s.canvas.width !== w) s.canvas.width = w;
                    if (s.canvas.height !== h) s.canvas.height = h;
                    var ctx = s.canvas.getContext('2d', {willReadFrequently:true});
                    ctx.drawImage(video, 0, 0, w, h);
                    s.send(1, ctx.getImageData(0, 0, w, h).data, w, h, cw, ch);
                }, 83);
            });
        });
    };
    s.open({facingMode:{ideal:'environment'},width:{ideal:previewOnly ? 640 : 1280},height:{ideal:previewOnly ? 480 : 720}}, 'environment').catch(function(error) {
            s.send(error.name === 'NotAllowedError' || error.name === 'SecurityError' ? 4 : 5, null, 0, 0, 0, 0);
    });
});
EM_JS(int, CameraWebCanSwitch, (int session), {
    var s = globalThis.w3dPhotoCamera;
    return !!(s && s.token === session && s.stream && !s.switching && !s.capturing && s.devices.length > 1);
});
EM_JS(void, CameraWebSwitch, (int session), {
    var s = globalThis.w3dPhotoCamera;
    if (!s || s.token !== session || !s.stream || s.capturing || s.switching) return;
    var previousId = s.deviceId, previousFacing = s.facing;
    var nextFacing = previousFacing === 'user' ? 'environment' : 'user';
    var reportedFacing = s.reportedFacing;
    var alternative = previousId && s.devices.find(function(device) { return device.deviceId && device.deviceId !== previousId; });
    var width = {ideal:s.video.videoWidth}, height = {ideal:s.video.videoHeight};
    s.switching = true;
    s.release();
    s.open({facingMode:{exact:nextFacing},width:width,height:height}, nextFacing).catch(function(error) {
        if (globalThis.w3dPhotoCamera !== s) return;
        if (reportedFacing || !alternative) throw error;
        s.release();
        return s.open({deviceId:{exact:alternative.deviceId},width:width,height:height}, nextFacing);
    }).catch(function() {
        if (globalThis.w3dPhotoCamera !== s) return;
        s.release();
        var old = previousId ? {deviceId:{exact:previousId},width:width,height:height} :
            {facingMode:{ideal:previousFacing},width:width,height:height};
        return s.open(old, previousFacing).then(function() { s.send(6, null, 0, 0, 0, 0); },
            function() { s.send(5, null, 0, 0, 0, 0); });
    }).then(function() { s.switching = false; });
});
EM_JS(void, CameraWebCapture, (int session), {
    var s = globalThis.w3dPhotoCamera;
    if (!s || s.token !== session || !s.stream || s.switching || !s.video.videoWidth || s.capturing) return;
    s.capturing = true;
    s.canvas.width = s.video.videoWidth; s.canvas.height = s.video.videoHeight;
    s.canvas.getContext('2d').drawImage(s.video, 0, 0);
    s.save();
});
EM_JS(void, CameraWebSetSize, (int session, int width, int height), {
    var s = globalThis.w3dPhotoCamera;
    if (!s || s.token !== session || !s.stream) return;
    var track = s.stream.getVideoTracks()[0];
    if (track && track.applyConstraints) track.applyConstraints({width:{ideal:width},height:{ideal:height}}).catch(function() {});
});
EM_JS(int, CameraWebMaxEdge, (), {
    var s = globalThis.w3dPhotoCamera;
    if (!s || !s.stream) return 0;
    var track = s.stream.getVideoTracks()[0];
    var caps = track.getCapabilities ? track.getCapabilities() : {};
    return Math.max(caps.width && caps.width.max || 0, caps.height && caps.height.max || 0);
});
#endif

bool W3dCameraAvailable() {
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__) || defined(W3D_SYMBIAN) || defined(W3D_LINUX_WEBCAM)
    return true;
#else
    return false;
#endif
}

bool W3dCameraLiveInEditor() {
#if defined(__EMSCRIPTEN__)
    return CameraWebLive() != 0;
#elif defined(W3D_SYMBIAN) || defined(W3D_LINUX_WEBCAM)
    return true;
#else
    return false;
#endif
}

bool W3dCameraPreviewAvailable() {
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
    return true;
#else
    return W3dCameraLiveInEditor();
#endif
}

int W3dCameraOpen(bool previewOnly) {
    const int session = ++nextSession;
    {
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
        std::lock_guard<std::mutex> lock(mutex);
#endif
        currentSession = session;
        previewSession = previewOnly;
#ifdef W3D_LINUX_WEBCAM
        captureNextFrame = false;
#endif
        pending = false;
        W3dCameraEvent empty;
        Swap(result, empty);
    }
#if defined(__ANDROID__)
    if (!(previewOnly ? AndroidPreview(session) : AndroidCamera(session))) { W3dCameraEvent event; W3dCameraSubmit(session, event); }
#elif defined(__EMSCRIPTEN__)
    CameraWebOpen(session, T("Take photo"), previewOnly ? 1 : 0);
#elif defined(W3D_SYMBIAN)
    W3dSymbianCameraOpen(session, previewOnly);
#elif defined(W3D_LINUX_WEBCAM)
    W3dWebcamOpen(session);
#else
    (void)previewOnly;
#endif
    return session;
}

void W3dCameraClose(int session) {
    if (!session) return;
    bool wasPreview;
    {
#if defined(__ANDROID__) || defined(W3D_LINUX_WEBCAM)
        std::lock_guard<std::mutex> lock(mutex);
#endif
        if (session != currentSession) return;
        wasPreview = previewSession;
        currentSession = 0;
        pending = false;
        W3dCameraEvent empty;
        Swap(result, empty);
    }
#if defined(__ANDROID__)
    if (wasPreview) AndroidPreview(-session);
    else AndroidCamera(-session);
#elif defined(W3D_LINUX_WEBCAM)
    W3dWebcamClose();
#elif defined(__EMSCRIPTEN__)
    CameraWebClose(session);
#elif defined(W3D_SYMBIAN)
    W3dSymbianCameraClose(session);
#endif
    (void)wasPreview;
}

void W3dCameraCapture(int session) {
#if defined(__EMSCRIPTEN__)
    CameraWebCapture(session);
#elif defined(W3D_SYMBIAN)
    W3dSymbianCameraCapture(session);
#elif defined(W3D_LINUX_WEBCAM)
    std::lock_guard<std::mutex> lock(mutex);
    if (session > 0 && session == currentSession && !previewSession) captureNextFrame = true;
#else
    (void)session;
#endif
}

bool W3dCameraCanSwitch(int session) {
#if defined(__EMSCRIPTEN__)
    return CameraWebCanSwitch(session) != 0;
#elif defined(W3D_SYMBIAN)
    return W3dSymbianCameraCanSwitch(session);
#else
    (void)session;
    return false;
#endif
}

bool W3dCameraSwitch(int session) {
    if (!W3dCameraCanSwitch(session)) return false;
    // Drop a frame that was submitted by the camera we are releasing.
    W3dCameraEvent oldFrame;
    W3dCameraPoll(session, oldFrame);
#if defined(__EMSCRIPTEN__)
    CameraWebSwitch(session);
    return true;
#elif defined(W3D_SYMBIAN)
    return W3dSymbianCameraSwitch(session);
#else
    return false;
#endif
}

void W3dCameraSizes(int width, int height, std::vector<W3dCameraSize>& sizes) {
    sizes.clear();
#ifdef W3D_SYMBIAN
    (void)width; (void)height;
    W3dSymbianCameraSizes(sizes);
#elif defined(W3D_LINUX_WEBCAM)
    if (width > 0 && height > 0) sizes.push_back(W3dCameraSize(width, height));
#else
    if (width < 1 || height < 1) return;
    const int edges[] = { 640, 1280, 1920, 2560, 3840 };
    const double ratio = (double)std::min(width, height) / std::max(width, height);
    int cap = 0;
#ifdef __EMSCRIPTEN__
    cap = CameraWebMaxEdge();
#endif
    for (unsigned i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        if (cap && edges[i] > cap) break;
        int shortEdge = (int)(edges[i] * ratio + 0.5);
        sizes.push_back(width >= height ? W3dCameraSize(edges[i], shortEdge) : W3dCameraSize(shortEdge, edges[i]));
    }
    bool haveActual = false;
    for (size_t i = 0; i < sizes.size(); ++i) haveActual = haveActual || (sizes[i].width == width && sizes[i].height == height);
    if (!haveActual) sizes.push_back(W3dCameraSize(width, height));
#endif
}

void W3dCameraSetSize(int session, int width, int height) {
#if defined(__EMSCRIPTEN__)
    CameraWebSetSize(session, width, height);
#elif defined(W3D_SYMBIAN)
    W3dSymbianCameraSetSize(session, width, height);
#else
    (void)session; (void)width; (void)height;
#endif
}
