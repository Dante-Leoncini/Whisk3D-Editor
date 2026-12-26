#ifndef W3D_PHOTO_CAMERA_H
#define W3D_PHOTO_CAMERA_H

#include <vector>

void W3dCameraPermissionNotice();

enum W3dCameraStatus { W3dCameraPreview = 1, W3dCameraPicture, W3dCameraCanceled, W3dCameraDenied, W3dCameraError, W3dCameraSwitchFailed };

struct W3dCameraSize {
    int width, height;
    W3dCameraSize(int w, int h) : width(w), height(h) {}
};

struct W3dCameraEvent {
    W3dCameraStatus status;
    int width, height, rotation, cameraWidth, cameraHeight;
    std::vector<unsigned char> bytes;
    W3dCameraEvent() : status(W3dCameraError), width(0), height(0), rotation(0), cameraWidth(0), cameraHeight(0) {}
};

bool W3dCameraAvailable();
bool W3dCameraLiveInEditor();
bool W3dCameraPreviewAvailable();
int W3dCameraOpen(bool previewOnly = false);
void W3dCameraClose(int session);
void W3dCameraCapture(int session);
bool W3dCameraCanSwitch(int session);
bool W3dCameraSwitch(int session);
void W3dCameraSizes(int width, int height, std::vector<W3dCameraSize>& sizes);
void W3dCameraSetSize(int session, int width, int height);
bool W3dCameraPoll(int session, W3dCameraEvent& event);

// Platform callbacks transfer ownership of their pixels or encoded photo.
void W3dCameraSubmit(int session, W3dCameraEvent& event);

#endif
