// ============================================================================
//  EL STENCIL de la pintura de textura. Ver Stencil.h. C++03 (Symbian).
// ============================================================================
#include "edit/Stencil.h"
#include "ViewPorts/ViewPort3D.h"            // el marco de la camara (camFrameOn, el zoom y el paneo de la vista de camara)
#include "ViewPorts/UVEditor.h"              // uvMode: el editor UV pintando
#include "ViewPorts/Gizmo.h"                 // Gizmo2DClient
#include "ViewPorts/NumInput.h"
#include "ViewPorts/Notifications.h"
#include "ViewPorts/PopUp/NamePopup.h"
#include "WhiskUI/Propieties/PropText.h"
#include "W3dLang.h"
#include "objects/Textures.h"
#include "io/EditedTexture.h"                // TexEditPixels: los pixeles de la imagen
#include "edit/WeightPaint.h"                // BrushDrawPolygon: el marco
#include "base/W3dInteractionState.h"        // TexturePaint
#include "render/RenderOptions.h"            // g_redraw
#include "WhiskUI/draw/glesdraw.h"           // W3dDrawStrip4
#include "w3dGraphics.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <vector>

namespace gfx = w3dEngine;

static Texture* gTex = NULL;
static std::vector<unsigned char> gPx;   // los pixeles (fila 0 = arriba), RGBA
static int  gW = 0, gH = 0;
static bool gPxTried = false;
static int  gMix = StencilMixNormal;
static bool gEditing = false;
static StencilXform gXf = { 0.5f, 0.5f, 0.8f, 0.0f, 1.0f };

const char* StencilMixName(int m) {
    static const char* const k[StencilMixes] = { "Normal", "Multiply", "Darken", "Lighten", "Screen", "Sum", "Subtract", "Overlay" };
    return (m >= 0 && m < StencilMixes) ? k[m] : "Normal";
}
static bool Alive(const Texture* t) {
    if (!t) return false;
    for (size_t i = 0; i < Textures.size(); i++) if (Textures[i] == t) return true;
    return false;
}
Texture* StencilTexture() { return Alive(gTex) ? gTex : NULL; }
void StencilSet(Texture* t) {
    if (StencilKeyActive()) StencilKeyCancel();
    if (t) TextureRetain(t);
    if (Alive(gTex)) TextureRelease(gTex);
    gTex = t;
    StencilRelease();
    StencilResetTransform();   // (de nuevo en el centro)
    if (!t) gEditing = false;
    g_redraw = true;
}
void StencilRelease() { std::vector<unsigned char>().swap(gPx); gW = gH = 0; gPxTried = false; }
void StencilResetTransform() { gXf.cx = 0.5f; gXf.cy = 0.5f; gXf.height = 0.8f; gXf.rot = 0.0f; gXf.widthFactor = 1.0f; g_redraw = true; }
static float gOpacity = 0.45f;
float& StencilOpacity() { return gOpacity; }
static bool Pixels() {
    if (!Alive(gTex)) return false;
    if (!gPx.empty()) return true;
    if (gPxTried) return false;
    gPxTried = true;
    TexPixels p;
    if (!TexEditPixels(gTex, p) || !p.px || p.w <= 0 || p.h <= 0) return false;
    gPx.assign(p.px, p.px + (size_t)p.w * p.h * 4);
    gW = p.w; gH = p.h;
    return true;
}
bool StencilOn() { return Pixels(); }
int& StencilMixMode() { return gMix; }
bool& StencilEditing() { return gEditing; }
StencilXform& StencilTransform() { return gXf; }

void StencilFrame(ViewportBase* vp, float& x0, float& y0, float& w, float& h) {
    x0 = 0.0f; y0 = 0.0f; w = vp ? (float)vp->width : 1.0f; h = vp ? (float)vp->height : 1.0f;
    if (vp && vp->ViewportKind() == 1) {
        Viewport3D* v = (Viewport3D*)vp;
        if (v->camFrameOn) {   // (el mismo marco que dibuja el passepartout: sigue el zoom y el paneo de la camara)
            const float W = (float)v->width, H = (float)v->height;
            const float cx = (v->camViewPanX * 0.5f + 0.5f) * W, cy = (0.5f - v->camViewPanY * 0.5f) * H;
            const float hw = v->camFrameNX * v->camViewZoom * W * 0.5f, hh = v->camFrameNY * v->camViewZoom * H * 0.5f;
            x0 = cx - hw; y0 = cy - hh; w = 2.0f * hw; h = 2.0f * hh;
        }
    }
    if (w < 1.0f) w = 1.0f;
    if (h < 1.0f) h = 1.0f;
}
// el centro, los ejes (u: a lo ancho, v: a lo alto) y el tamanio de la imagen en px locales
static void Geometry(ViewportBase* vp, float& cx, float& cy, float& ux, float& uy, float& Ws, float& Hs) {
    float x0, y0, w, h; StencilFrame(vp, x0, y0, w, h);
    cx = x0 + gXf.cx * w; cy = y0 + gXf.cy * h;
    Hs = gXf.height * h;
    int iw = gW, ih = gH;
    if ((iw <= 0 || ih <= 0) && Alive(gTex)) { iw = gTex->width; ih = gTex->height; }
    Ws = (iw > 0 && ih > 0) ? Hs * (float)iw / (float)ih : Hs;
    Ws *= gXf.widthFactor;
    ux = cosf(gXf.rot); uy = sinf(gXf.rot);
}
void StencilCorners(ViewportBase* vp, float* c, float& cx, float& cy) {
    float ux, uy, Ws, Hs; Geometry(vp, cx, cy, ux, uy, Ws, Hs);
    const float ax = ux * Ws * 0.5f, ay = uy * Ws * 0.5f;     // medio ancho
    const float bx = -uy * Hs * 0.5f, by = ux * Hs * 0.5f;    // medio alto (hacia abajo)
    c[0] = cx - ax - bx; c[1] = cy - ay - by;   // arriba-izq
    c[2] = cx + ax - bx; c[3] = cy + ay - by;   // arriba-der
    c[4] = cx - ax + bx; c[5] = cy - ay + by;   // abajo-izq
    c[6] = cx + ax + bx; c[7] = cy + ay + by;   // abajo-der
}
bool StencilSample(ViewportBase* vp, float lx, float ly, float rgba[4]) {
    if (!vp || !Pixels()) return false;
    float cx, cy, ux, uy, Ws, Hs; Geometry(vp, cx, cy, ux, uy, Ws, Hs);
    if (Ws < 0.5f || Hs < 0.5f) return false;
    const float dx = lx - cx, dy = ly - cy;
    const float u = (dx * ux + dy * uy) / Ws + 0.5f, v = (-dx * uy + dy * ux) / Hs + 0.5f;
    if (u < 0.0f || v < 0.0f || u >= 1.0f || v >= 1.0f) return false;
    // BILINEAL entre los 4 texels de alrededor (sin escalones si la imagen esta agrandada)
    const float fx = u * gW - 0.5f, fy = v * gH - 0.5f;
    int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    const float tx = fx - x0, ty = fy - y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > gW - 1) x1 = gW - 1; if (y1 > gH - 1) y1 = gH - 1;
    if (x0 > gW - 1) x0 = gW - 1; if (y0 > gH - 1) y0 = gH - 1;
    const unsigned char* p00 = &gPx[((size_t)y0 * gW + x0) * 4]; const unsigned char* p10 = &gPx[((size_t)y0 * gW + x1) * 4];
    const unsigned char* p01 = &gPx[((size_t)y1 * gW + x0) * 4]; const unsigned char* p11 = &gPx[((size_t)y1 * gW + x1) * 4];
    for (int k = 0; k < 4; k++) {
        const float a = p00[k] + (p10[k] - p00[k]) * tx, b = p01[k] + (p11[k] - p01[k]) * tx;
        rgba[k] = (a + (b - a) * ty) / 255.0f;
    }
    return rgba[3] > 0.002f;
}
void StencilBlend(const unsigned char* dst, const float* src, unsigned char* out) {
    for (int k = 0; k < 3; k++) {
        const float d = dst[k] / 255.0f, s = src[k];
        float r;
        switch (gMix) {
            case StencilMixMultiply: r = d * s; break;
            case StencilMixDarken:   r = d < s ? d : s; break;
            case StencilMixLighten:  r = d > s ? d : s; break;
            case StencilMixScreen:   r = 1.0f - (1.0f - d) * (1.0f - s); break;
            case StencilMixAdd:      r = d + s; break;
            case StencilMixSubtract: r = d - s; break;
            case StencilMixOverlay:  r = d < 0.5f ? 2.0f * d * s : 1.0f - 2.0f * (1.0f - d) * (1.0f - s); break;
            default:                 r = s; break;
        }
        if (r < 0.0f) r = 0.0f; if (r > 1.0f) r = 1.0f;
        out[k] = (unsigned char)(r * 255.0f + 0.5f);
    }
    out[3] = 255;
}

bool StencilTexelTarget(ViewportBase* vp, const TextureEditable* te, int x, int y, float lx, float ly, unsigned char out[4], float& alpha) {
    float s[4];
    if (!te || !StencilSample(vp, lx, ly, s)) return false;
    float c[4]; TexEditTexelColor(te, x, y, c);
    const unsigned char d[4] = { (unsigned char)(c[0] * 255.0f + 0.5f), (unsigned char)(c[1] * 255.0f + 0.5f),
                                 (unsigned char)(c[2] * 255.0f + 0.5f), (unsigned char)(c[3] * 255.0f + 0.5f) };
    StencilBlend(d, s, out);
    alpha = s[3];
    return true;
}
bool StencilHere(ViewportBase* vp) {
    if (!vp || !StencilTexture()) return false;
    if (vp->ViewportKind() == 1) return InteractionMode == TexturePaint;
    if (vp->ViewportKind() == 4) return ((UVEditor*)vp)->uvMode == UVModeTexture;
    return false;
}
void StencilDraw(ViewportBase* vp) {
    if (!StencilHere(vp) || !gTex->iID) return;
    float c[8], cx, cy; StencilCorners(vp, c, cx, cy);
    GLshort v[8];
    for (int i = 0; i < 8; i++) v[i] = (GLshort)floorf(c[i] + 0.5f);
    static const GLfloat uv[8] = { 0, 0, 1, 0, 0, 1, 1, 1 };
    gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    gfx::Enable(gfx::Texture2D);
    gfx::EnableArray(gfx::TexCoordArray);
    gfx::BindTexture(gTex->iID);
    // (semitransparente: se ve lo que hay debajo. Moviendolo, un poco mas: se ve donde va)
    const float op = gOpacity < 0.0f ? 0.0f : (gOpacity > 1.0f ? 1.0f : gOpacity);
    gfx::Color4f(1.0f, 1.0f, 1.0f, gEditing ? (op + 0.2f > 1.0f ? 1.0f : op + 0.2f) : op);
    W3dDrawStrip4(v, uv);
    if (!Textures.empty() && Textures[0]) gfx::BindTexture(Textures[0]->iID);   // (de vuelta al atlas de la UI)
    if (gEditing) {   // moviendolo: su marco (con el halo de siempre)
        const float poly[8] = { c[0], c[1], c[2], c[3], c[6], c[7], c[4], c[5] };
        BrushDrawPolygon(poly, 4);
    }
    gfx::Invalidate();
}

// ---------------------------------------------------------------------------------------------------- el gizmo ----
class StencilGizmoClient : public Gizmo2DClient {
public:
    ViewportBase* vp; StencilXform start; int mode, axis;
    StencilGizmoClient() : vp(0), mode(0), axis(0) { start = gXf; }
    bool Gizmo2DPivot(float& lx, float& ly) { if (!vp) return false; float c[8]; StencilCorners(vp, c, lx, ly); return true; }
    bool Gizmo2DStart(int m, int a) { start = gXf; mode = m; axis = a; return true; }
    void Gizmo2DApply(float dx, float dy, float ang, float f) {
        float x0, y0, w, h; StencilFrame(vp, x0, y0, w, h);
        gXf = start;
        if (mode == 0) { if (axis != 2) gXf.cx = start.cx + dx / w; if (axis != 1) gXf.cy = start.cy + dy / h; }
        else if (mode == 1) gXf.rot = start.rot + ang;
        else {
            const float width = start.height * start.widthFactor;
            if (axis != 1) gXf.height = (std::max)(0.01f, start.height * f);
            if (axis == 1) gXf.widthFactor = (std::max)(0.01f, width * f) / start.height;
            else if (axis == 2) gXf.widthFactor = width / gXf.height;
        }
        g_redraw = true;
    }
    void Gizmo2DConfirm() { g_redraw = true; }
    void Gizmo2DCancel() { gXf = start; g_redraw = true; }
};
static StencilGizmoClient gGizmo;
Gizmo2DClient* StencilGizmo(ViewportBase* vp) {
    if (!gEditing || !StencilHere(vp)) return NULL;
    gGizmo.vp = vp;
    return &gGizmo;
}

// --------------------------------------------------------------------------- el teclado (G / R / S, 1 / 2 / 3) ----
static bool gKey = false;
static bool gKeypad = false;
static int  gKeyMode = 0, gKeyX0 = 0, gKeyY0 = 0;
static float gKeyCx = 0.0f, gKeyCy = 0.0f;
static ViewportBase* gKeyVp = NULL;
static StencilXform gKeyStart;
bool StencilKeyStart(ViewportBase* vp, int mode, int mx, int my) {
    if (!StencilHere(vp)) return false;
    float c[8], cx, cy; StencilCorners(vp, c, cx, cy);
    gKey = true; gKeyMode = mode; gKeyX0 = mx; gKeyY0 = my; gKeyVp = vp; gKeyStart = gXf;
    gKeypad = false;
    gKeyCx = (float)vp->x + cx; gKeyCy = (float)vp->y + cy;
    g_redraw = true;
    return true;
}
bool StencilKeyActive() { return gKey; }
bool StencilKeyOwns(const ViewportBase* view) { return gKey && gKeyVp == view; }
void StencilKeyMotion(int mx, int my) {
    if (!gKey || !gKeyVp || gKeypad) return;
    float x0, y0, w, h; StencilFrame(gKeyVp, x0, y0, w, h);
    gXf = gKeyStart;
    if (gKeyMode == 0) { gXf.cx += (float)(mx - gKeyX0) / w; gXf.cy += (float)(my - gKeyY0) / h; }
    else if (gKeyMode == 1) {
        const float a0 = atan2f((float)gKeyY0 - gKeyCy, (float)gKeyX0 - gKeyCx), a1 = atan2f((float)my - gKeyCy, (float)mx - gKeyCx);
        gXf.rot = gKeyStart.rot + (a1 - a0);
    } else {
        const float d0 = sqrtf(((float)gKeyX0 - gKeyCx) * ((float)gKeyX0 - gKeyCx) + ((float)gKeyY0 - gKeyCy) * ((float)gKeyY0 - gKeyCy));
        const float d1 = sqrtf(((float)mx - gKeyCx) * ((float)mx - gKeyCx) + ((float)my - gKeyCy) * ((float)my - gKeyCy));
        if (d0 > 1.0f) { gXf.height = gKeyStart.height * d1 / d0; if (gXf.height < 0.01f) gXf.height = 0.01f; }
    }
    g_redraw = true;
}
void StencilKeyConfirm() { gKey = gKeypad = false; gKeyVp = NULL; g_redraw = true; }
void StencilKeyCancel() { if (gKey) gXf = gKeyStart; StencilKeyConfirm(); }

bool StencilKeypadActive() {
    return gKeypad && gKeyVp == viewPortActive && gEditing && StencilHere(gKeyVp);
}

bool StencilKeypadStart(int mode) {
    if (!gEditing || !StencilHere(viewPortActive)) return false;
    if (StencilKeyActive()) StencilKeyConfirm();
    gKeypad = StencilKeyStart(viewPortActive, mode, 0, 0);
    return gKeypad;
}

void StencilKeypadArrow(int dx, int dy) {
    if (!StencilKeypadActive()) return;
    if (gKeyMode == 0) {
        float x, y, w, h;
        StencilFrame(gKeyVp, x, y, w, h);
        gXf.cx += 2.0f * dx / w;
        gXf.cy += 2.0f * dy / h;
    } else if (gKeyMode == 1) {
        gXf.rot += (dx - dy) * (3.14159265f / 180.0f);
    } else {
        gXf.height *= powf(1.02f, (float)(dx - dy));
        if (gXf.height < 0.01f) gXf.height = 0.01f;
    }
    g_redraw = true;
}

static void OpenStencilExactValue(bool vertical);
static float gExactX = 0.0f;

static bool StencilExactValue(const std::string& text, float& value, bool vertical) {
    if (!StencilKeypadActive()) return false;
    if (W3dEvalExpr(text, value) && (gKeyMode != 2 || value > 0.0f)) return true;
    Notify(T("Invalid value"), true);
    OpenStencilExactValue(vertical);
    return false;
}

static void ApplyStencilExactY(const std::string& text) {
    float value;
    if (!StencilExactValue(text, value, true)) return;
    float x, y, w, h;
    StencilFrame(gKeyVp, x, y, w, h);
    gXf.cx = gKeyStart.cx + gExactX / w;
    gXf.cy = gKeyStart.cy + value / h;
    g_redraw = true;
}

static void ApplyStencilExactValue(const std::string& text) {
    float value;
    if (!StencilExactValue(text, value, false)) return;
    if (gKeyMode == 0) {
        gExactX = value;
        OpenStencilExactValue(true);
    } else if (gKeyMode == 1) {
        gXf.rot = gKeyStart.rot + value * (3.14159265f / 180.0f);
    } else {
        gXf.height = gKeyStart.height * value;
        if (gXf.height < 0.01f) gXf.height = 0.01f;
    }
    g_redraw = true;
}

static void OpenStencilExactValue(bool vertical) {
    float value;
    const char* label;
    if (gKeyMode == 0) {
        float x, y, w, h;
        StencilFrame(gKeyVp, x, y, w, h);
        value = vertical ? (gXf.cy - gKeyStart.cy) * h : (gXf.cx - gKeyStart.cx) * w;
        label = vertical ? "Y (px)" : "X (px)";
    } else if (gKeyMode == 1) {
        value = (gXf.rot - gKeyStart.rot) * (180.0f / 3.14159265f);
        label = T("Angle");
    } else {
        value = gXf.height / gKeyStart.height;
        label = T("Scale");
    }
    char initial[32];
    snprintf(initial, sizeof(initial), "%.6g", value);
    OpenNamePopup(T("Stencil"), T(gKeyMode == 0 && !vertical ? "Next" : "Apply"), initial,
                  vertical ? ApplyStencilExactY : ApplyStencilExactValue);
    namePopup->pName->field.numeric = true;
    namePopup->pName->name = label;
}

void StencilKeypadExactValue() {
    if (StencilKeypadActive()) OpenStencilExactValue(false);
}
