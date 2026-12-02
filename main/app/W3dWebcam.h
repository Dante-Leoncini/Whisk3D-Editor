#ifndef W3D_WEBCAM_H
#define W3D_WEBCAM_H
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
#define W3D_LINUX_WEBCAM 1
void W3dWebcamOpen(int session);
void W3dWebcamClose();
#endif
#endif
