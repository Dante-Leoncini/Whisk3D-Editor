#ifndef W3D_AR_VIEW_H
#define W3D_AR_VIEW_H

class Viewport3D;
class ViewportBase;
class CameraBase;
struct W3dView3D;

#if defined(W3D_SYMBIAN) || defined(__ANDROID__) || defined(__EMSCRIPTEN__) || defined(__linux__)
#ifndef W3D_QR_AR
#define W3D_QR_AR 1
#endif
#endif

#ifdef W3D_QR_AR
bool W3dArSupported();
bool W3dArActive(const Viewport3D* vp);
void W3dArToggle(Viewport3D* vp);
void W3dArStop();
void W3dArCheckVisible(const ViewportBase* root);
void W3dArUpdate(const Viewport3D* vp);
const CameraBase* W3dArCamera(const Viewport3D* vp);
bool W3dArPlayerCamera(const CameraBase*& pose);
// Anchor and pan are expressed in viewport-local pixels.
void W3dArNavigate(const Viewport3D* vp, float scale, float anchorX, float anchorY, float dx, float dy);
void W3dArProjection(const Viewport3D* vp, W3dView3D& view);
void W3dArDrawVideo(const Viewport3D* vp);
void W3dArDrawStatus(const Viewport3D* vp);
#else
inline bool W3dArSupported() { return false; }
inline bool W3dArActive(const Viewport3D*) { return false; }
inline void W3dArToggle(Viewport3D*) {}
inline void W3dArStop() {}
inline void W3dArCheckVisible(const ViewportBase*) {}
inline void W3dArUpdate(const Viewport3D*) {}
inline const CameraBase* W3dArCamera(const Viewport3D*) { return 0; }
inline bool W3dArPlayerCamera(const CameraBase*& pose) { pose = 0; return false; }
inline void W3dArNavigate(const Viewport3D*, float, float, float, float, float) {}
inline void W3dArProjection(const Viewport3D*, W3dView3D&) {}
inline void W3dArDrawVideo(const Viewport3D*) {}
inline void W3dArDrawStatus(const Viewport3D*) {}
#endif
#endif
