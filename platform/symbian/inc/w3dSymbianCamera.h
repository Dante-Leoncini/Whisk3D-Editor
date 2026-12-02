#ifndef W3D_SYMBIAN_CAMERA_H
#define W3D_SYMBIAN_CAMERA_H

#include "app/W3dPhotoCamera.h"

void W3dSymbianCameraOpen(int session, bool previewOnly);
void W3dSymbianCameraClose(int session);
void W3dSymbianCameraCapture(int session);
bool W3dSymbianCameraCanSwitch(int session);
bool W3dSymbianCameraSwitch(int session);
void W3dSymbianCameraSizes(std::vector<W3dCameraSize>& sizes);
void W3dSymbianCameraSetSize(int session, int width, int height);

#endif
