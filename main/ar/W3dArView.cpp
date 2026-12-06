#include "ar/W3dArView.h"

#ifdef W3D_QR_AR
#include "app/W3dPhotoCamera.h"
#include "ar/W3dQrTracking.h"
#include "ar/W3dCameraTexture.h"
#include "render/SceneRender.h"
#include "ui/ViewPorts/ViewPort3D.h"
#include "WhiskUI/draw/glesdraw.h"
#include "WhiskUI/text/bitmapText.h"
#include "WhiskUI/text/font.h"
#include "WhiskUI/widgets/card.h"
#include "w3dGraphics.h"
#include "w3dTexture.h"
#include "W3dLang.h"
#include "W3dNotice.h"
#include <algorithm>

extern bool g_redraw;

namespace {
namespace gfx = w3dEngine;
const Viewport3D* owner = NULL;
W3dQrTracking* tracker = NULL;
int session = 0, width = 0, height = 0;
int missedFrames = 0;
W3dCameraTexture texture;
CameraBase camera;
bool tracked = false;
float zoom = 1.0f, panX = 0.0f, panY = 0.0f;

void Frame(const Viewport3D* vp, float& aspect, float& nx, float& ny) {
    const float viewAspect = vp->width > 0 && vp->height > 0 ? (float)vp->width / vp->height : 1.0f;
    aspect = height > 0 ? (float)width / height : viewAspect;
    nx = std::max(1.0f, aspect / viewAspect);
    ny = std::max(1.0f, viewAspect / aspect);
}

bool ContainsView(const ViewportBase* node) {
    if (!node || node->isLeaf()) return node == owner;
    if (node->ContainerKind() == 1) {
        const ViewportRow* row = static_cast<const ViewportRow*>(node);
        return ContainsView(row->childA) || ContainsView(row->childB);
    }
    const ViewportColumn* column = static_cast<const ViewportColumn*>(node);
    return ContainsView(column->childA) || ContainsView(column->childB);
}
}

bool W3dArSupported() { return W3dCameraPreviewAvailable(); }
bool W3dArActive(const Viewport3D* vp) { return owner && owner == vp; }

void W3dArCheckVisible(const ViewportBase* root) {
    if (owner && !ContainsView(root)) W3dArStop();
}

void W3dArStop() {
    if (!owner) return;
    W3dCameraClose(session);
    texture.Reset();
    delete tracker;
    tracker = NULL;
    owner = NULL;
    session = width = height = missedFrames = 0;
    tracked = false;
    zoom = 1.0f;
    panX = panY = 0.0f;
    g_redraw = true;
}

void W3dArToggle(Viewport3D* vp) {
    const bool wasActive = W3dArActive(vp);
    W3dArStop();
    if (wasActive || !vp || !W3dArSupported()) return;
    tracker = new W3dQrTracking();
    if (!tracker) return;
    owner = vp;
    session = W3dCameraOpen(true);
    g_redraw = true;
}

void W3dArUpdate(const Viewport3D* vp) {
    if (!W3dArActive(vp)) return;
    W3dCameraEvent event;
    if (!W3dCameraPoll(session, event)) return;
    if (event.status != W3dCameraPreview) {
        if (event.status != W3dCameraCanceled)
            Notify(T(event.status == W3dCameraDenied ? "Camera permission was denied" : "Could not open AR camera"), true);
        W3dArStop();
        return;
    }
    if (event.width < 1 || event.height < 1 || event.bytes.size() != (size_t)event.width * event.height * 4) return;
    if (!texture.Update(event.bytes, event.width, event.height)) return;
    width = event.width;
    height = event.height;
    if (tracker->Update(event.bytes, width, height, camera)) {
        tracked = true;
        missedFrames = 0;
    } else if (tracked && ++missedFrames >= 3) {
        tracked = false;
    }
}

const CameraBase* W3dArCamera(const Viewport3D* vp) { return W3dArActive(vp) && tracked ? &camera : NULL; }

bool W3dArPlayerCamera(const CameraBase*& pose) {
    pose = W3dArCamera(owner);
    return owner != NULL;
}

void W3dArNavigate(const Viewport3D* vp, float scale, float anchorX, float anchorY, float dx, float dy) {
    if (!W3dArActive(vp) || vp->width <= 0 || vp->height <= 0) return;
    const float nextZoom = std::max(0.2f, std::min(20.0f, zoom * scale));
    const float ratio = nextZoom / zoom;
    const float x = 2.0f * anchorX / vp->width - 1.0f;
    const float y = 1.0f - 2.0f * anchorY / vp->height;
    // Keep the point under the zoom anchor fixed, then move it with the drag.
    panX = x + (panX - x) * ratio + 2.0f * dx / vp->width;
    panY = y + (panY - y) * ratio - 2.0f * dy / vp->height;
    zoom = nextZoom;
    g_redraw = true;
}

void W3dArProjection(const Viewport3D* vp, W3dView3D& view) {
    if (!W3dArCamera(vp)) return;
    view.fov = camera.fov;
    view.nearC = camera.nearZ;
    view.farC = camera.farZ;
    view.ortho = false;
    view.panX = panX;
    view.panY = panY;
    view.zoom = zoom;
    Frame(vp, view.imageAspect, view.frameNX, view.frameNY);
    view.imageHeightPx = view.frameNY * vp->height * zoom;
}

void W3dArDrawVideo(const Viewport3D* vp) {
    if (!texture.Id()) return;
    float aspect, nx, ny;
    Frame(vp, aspect, nx, ny);
    const GLshort w = (GLshort)vp->width, h = (GLshort)vp->height;
    const GLshort rect[] = {0,0, w,0, 0,h, w,h};
    // Keep the camera's aspect crop independent of the virtual scene controls.
    const float u = 0.5f - 0.5f / nx, v = 0.5f - 0.5f / ny;
    const GLfloat uv[] = {u,v, 1-u,v, u,1-v, 1-u,1-v};
    gfx::MixTexturesOff();
    gfx::TexEnvReplace(false);
    gfx::AlphaTest(0.0f);
    gfx::Color4f(1, 1, 1, 1);
    gfx::BindTexture(texture.Id());
    gfx::TexWrap(false);
    W3dDrawStrip4(rect, uv);
    gfx::DrawPending();
}

void W3dArDrawStatus(const Viewport3D* vp) {
    const char* label = T(!width ? "Opening camera" : tracker && tracker->HasAnchor() ?
                         "Marker out of view" : "Point the camera at a marker");
    const int panelWidth = std::min(vp->width - 4 * gapGS, UTF8_Length(label) * CharacterWidthGS + 2 * gapGS);
    if (panelWidth <= 0) return;
    static Card panel;
    panel.Resize(panelWidth, LetterHeightGS + 2 * gapGS);
    gfx::PushMatrix();
    gfx::Translatef((GLfloat)(gapGS * 2), (GLfloat)(vp->BarTopOffset() + gapGS), 0);
    SetColorID(ColorID::background, 0.9f);
    panel.RenderObject(false);
    gfx::Translatef((GLfloat)gapGS, (GLfloat)gapGS, 0);
    SetColorID(ColorID::white, 1.0f);
    RenderBitmapText(label, textAlign::left, panelWidth - 2 * gapGS);
    gfx::PopMatrix();
}
#endif
