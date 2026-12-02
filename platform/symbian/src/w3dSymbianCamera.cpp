#include "w3dSymbianCamera.h"
#include <ecam.h>
#include <fbs.h>
#include <algorithm>

extern unsigned int w3dGetTicks();

namespace {
struct CaptureSize {
    TSize size;
    TInt index;
};
bool Larger(const CaptureSize& a, const CaptureSize& b) {
    return a.size.iWidth * a.size.iHeight > b.size.iWidth * b.size.iHeight;
}

void CopyBitmap(const CFbsBitmap& bitmap, W3dCameraEvent& event) {
    const TSize size = bitmap.SizeInPixels();
    if (size.iWidth < 1 || size.iHeight < 1 || size.iWidth > 8192 || size.iHeight > 8192) return;
    event.width = size.iWidth;
    event.height = size.iHeight;
    const int stride = event.width * 4;
    event.bytes.resize((size_t)stride * event.height);
    for (int y = 0; y < event.height; ++y) {
        unsigned char* row = &event.bytes[(size_t)y * stride];
        TPtr8 line(row, 0, stride);
        bitmap.GetScanLine(line, TPoint(0, y), event.width, EColor16MU);
        for (int x = 0; x < stride; x += 4) {
            std::swap(row[x], row[x + 2]);
            row[x + 3] = 255;
        }
    }
}

class CameraSession : public MCameraObserver {
public:
    CameraSession(int token, int index, bool previewOnly) : camera(NULL), session(token), cameraIndex(index),
        previewOnly(previewOnly), reserved(false), powered(false), finding(false), taking(false),
        lastPreview(0), lastActivity(0), selection(0), format(CCamera::EFormatExif) {}
    ~CameraSession() {
        if (!camera) return;
        if (taking) camera->CancelCaptureImage();
        if (finding) camera->StopViewFinder();
        if (powered) camera->PowerOff();
        if (reserved) camera->Release();
        delete camera;
    }
    void StartL() {
        if (CCamera::CamerasAvailable() <= 0) User::Leave(KErrNotSupported);
        camera = CCamera::NewL(*this, cameraIndex);
        camera->Reserve();
    }
    void ReserveComplete(TInt error) {
        if (error != KErrNone) { Fail(error); return; }
        reserved = true;
        camera->PowerOn();
    }
    void PowerOnComplete(TInt error) {
        if (error != KErrNone) { Fail(error); return; }
        powered = true;
        TCameraInfo info;
        camera->CameraInfo(info);
        if (!(info.iOptionsSupported & TCameraInfo::EViewFinderBitmapsSupported)) { Fail(KErrNotSupported); return; }
        if (previewOnly) { StartViewFinder(); return; }
        const CCamera::TFormat candidates[] = {CCamera::EFormatExif, CCamera::EFormatJpeg, CCamera::EFormatFbsBitmapColor16M,
                                               CCamera::EFormatFbsBitmapColor64K};
        for (unsigned j = 0; j < sizeof(candidates) / sizeof(candidates[0]) && sizes.empty(); ++j) {
            if (!(info.iImageFormatsSupported & candidates[j])) continue;
            format = candidates[j];
            for (TInt i = 0; i < info.iNumImageSizesSupported; ++i) {
                CaptureSize option;
                option.index = i;
                camera->EnumerateCaptureSizes(option.size, i, format);
                if (option.size.iWidth > 0 && option.size.iHeight > 0 &&
                    option.size.iWidth <= 8192 && option.size.iHeight <= 8192) sizes.push_back(option);
            }
        }
        if (sizes.empty()) { Fail(KErrNotSupported); return; }
        std::sort(sizes.begin(), sizes.end(), Larger);
        selection = (int)sizes.size() - 1;
        for (size_t i = 0; i < sizes.size(); ++i)
            if (sizes[i].size.iWidth * sizes[i].size.iHeight <= 2100000) { selection = (int)i; break; }
        StartViewFinder();
    }
    void StartViewFinder() {
        TSize preview(320, 240);
        TRAPD(error, camera->StartViewFinderBitmapsL(preview));
        if (error != KErrNone) { Fail(error); return; }
        finding = true;
    }
    void ViewFinderFrameReady(CFbsBitmap& bitmap) {
        if (taking || (!previewOnly && sizes.empty())) return;
        const unsigned int now = w3dGetTicks();
        if (lastPreview && now - lastPreview < 85) return;
        lastPreview = now;
        W3dCameraEvent event;
        event.status = W3dCameraPreview;
        if (previewOnly) {
            if (!lastActivity || now - lastActivity >= 5000) { User::ResetInactivityTime(); lastActivity = now; }
        } else {
            event.cameraWidth = sizes[selection].size.iWidth;
            event.cameraHeight = sizes[selection].size.iHeight;
        }
        CopyBitmap(bitmap, event);
        if (!event.bytes.empty()) W3dCameraSubmit(session, event);
    }
    void Capture() {
        if (!powered || taking || sizes.empty()) return;
        if (finding) { camera->StopViewFinder(); finding = false; }
        TRAPD(error, camera->PrepareImageCaptureL(format, sizes[selection].index));
        if (error != KErrNone) { Fail(error); return; }
        taking = true;
        camera->CaptureImage();
    }
    void ImageReady(CFbsBitmap* bitmap, HBufC8* data, TInt error) {
        taking = false;
        W3dCameraEvent event;
        if (error == KErrNone) {
            if (bitmap) CopyBitmap(*bitmap, event);
            else if (data && data->Length()) {
                event.bytes.assign(data->Ptr(), data->Ptr() + data->Length());
                event.rotation = -1; // EXIF
            }
        }
        delete bitmap;
        delete data;
        if (event.bytes.empty()) { Fail(error); return; }
        event.status = W3dCameraPicture;
        W3dCameraSubmit(session, event);
    }
    void FrameBufferReady(MFrameBuffer*, TInt) {}
    void Fail(TInt error) {
        W3dCameraEvent event;
        event.status = error == KErrPermissionDenied || error == KErrAccessDenied ? W3dCameraDenied : W3dCameraError;
        W3dCameraSubmit(session, event);
    }

    CCamera* camera;
    int session, cameraIndex;
    bool previewOnly, reserved, powered, finding, taking;
    unsigned int lastPreview, lastActivity;
    int selection;
    CCamera::TFormat format;
    std::vector<CaptureSize> sizes;
};
CameraSession* active = NULL;

void OpenCamera(int session, int index, bool previewOnly) {
    delete active;
    active = new CameraSession(session, index, previewOnly);
    TRAPD(error, active->StartL());
    if (error != KErrNone) active->Fail(error);
}
}

void W3dSymbianCameraOpen(int session, bool previewOnly) { OpenCamera(session, 0, previewOnly); }
bool W3dSymbianCameraCanSwitch(int session) {
    return active && active->session == session && active->finding && !active->previewOnly && !active->taking && CCamera::CamerasAvailable() > 1;
}
bool W3dSymbianCameraSwitch(int session) {
    if (!W3dSymbianCameraCanSwitch(session)) return false;
    OpenCamera(session, active->cameraIndex == 0 ? 1 : 0, false);
    return true;
}
void W3dSymbianCameraClose(int session) {
    if (active && active->session == session) { delete active; active = NULL; }
}
void W3dSymbianCameraCapture(int session) {
    if (active && active->session == session) active->Capture();
}
void W3dSymbianCameraSizes(std::vector<W3dCameraSize>& sizes) {
    if (!active) return;
    for (size_t i = 0; i < active->sizes.size(); ++i) {
        const TSize& size = active->sizes[i].size;
        sizes.push_back(W3dCameraSize(size.iWidth, size.iHeight));
    }
}
void W3dSymbianCameraSetSize(int session, int width, int height) {
    if (!active || active->session != session || active->taking) return;
    for (size_t i = 0; i < active->sizes.size(); ++i) {
        if (active->sizes[i].size != TSize(width, height)) continue;
        active->selection = (int)i;
        break;
    }
}
