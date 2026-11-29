// ============================================================================
//  Eyedropper.cpp - el cuentagotas (ver Eyedropper.h)
// ============================================================================
#include "ui/ViewPorts/Eyedropper.h"
#include "edit/WeightPaint.h"             // BrushGet: el color del pincel
#include "edit/BrushEngine.h"             // el pincel Clonar usa Ctrl + click (no es el cuentagotas)
#include "render/RenderOptions.h"         // g_redraw
#include "w3dGraphics.h"
#include <string.h>

#if !defined(W3D_SYMBIAN)
#include <SDL2/SDL.h>
#include "base/W3dInteractionState.h"     // TexturePaint / VertexPaint
#include "ViewPorts/UVEditor.h"           // uvMode == UVModeTexture: un editor UV pintando la textura
#include "ViewPorts/ViewPorts.h"          // rootViewport / FindViewportUnderMouse
#include "PopUp/ColorPicker.h"
#include "ViewPorts/PaintBar.h"           // el color tomado va primero en el historial (y queda elegido ahi)
#include "WhiskUI/widgets/PopupMenu.h"    // OpenMenu: sobre un menu se toma la pantalla
#include <math.h>
#include <vector>

namespace gfx = w3dEngine;

static bool  gCtrlArmed = false;          // Ctrl apretado, empezado en un modo de pintura
static float* gPickTarget = NULL;         // el boton del selector: el color va aca
static void (*gPickDone)() = NULL;
static bool  gPicking = false;            // el boton del mouse esta apretado (tomando)
static bool  gApplyPending = false;       // se solto: el proximo cuadro lee el pixel y lo aplica
static int   gMx = -1, gMy = -1;
// EL CIRCULO: apretar y ARRASTRAR agranda un circulo con centro donde se apreto; el color es el PROMEDIO de lo que
// queda adentro (un click simple: el pixel). Se va viendo mientras se arrastra; al soltar se confirma
static int   gPx = -1, gPy = -1;          // donde se apreto (el centro)
static unsigned gStamp = 0;               // sube en cada cuadro (la proyeccion de la malla se arma una vez por cuadro)
static bool  gLastTexel = false;          // el ultimo color salio de la TEXTURA (no de la pantalla)

// EL COLOR REAL de lo que se pinta en (mx, my) de pantalla (pedido del duenio, 2026-11-29: tomaba el circulo del pincel,
// el texel, la luz...): sobre la malla de la Pintura de Textura o la imagen del editor UV, el TEXEL de la textura, tal
// cual. false = otra cosa (la interfaz, otro objeto, el fondo): se toma lo que se ve en la pantalla
class Viewport3D;
bool WP3DEyedropTexel(Viewport3D* vp, int mx, int my, float rgba[4], unsigned stamp);   // (ViewPort3D.cpp)
bool UVEyedropTexel(UVEditor* uv, int mx, int my, float rgba[4]);                       // (UVEditor.cpp)
static bool TexelAt(int mx, int my, float rgba[4]) {
    if (!rootViewport) return false;
    if (PopUpActive && PopUpActive->Contains(mx, my)) return false;
    if (OpenMenu && OpenMenu->open && OpenMenu->Contains(mx, my)) return false;
    ViewportBase* vp = FindViewportUnderMouse(rootViewport, mx, my);
    if (!vp || !vp->isLeaf() || vp->OnBar(mx, my) || vp->OnToolbar(mx, my) || vp->OnBrushBar(mx, my)) return false;
    if (vp->ViewportKind() == 1) return WP3DEyedropTexel((Viewport3D*)vp, mx, my, rgba, gStamp);
    if (vp->ViewportKind() == 4) return UVEyedropTexel((UVEditor*)vp, mx, my, rgba);
    return false;
}
static const float kMinRadius = 4.0f;     // menos que esto (px de pantalla) es un click: el pixel
static float gSample[4] = { 0, 0, 0, 1 };
static bool  gHasSample = false;
static bool  gCursorOn = false;

// Ctrl ARMA el cuentagotas solo con el mouse sobre una vista que esta PINTANDO (el 3D en Texture o Vertex Paint, un
// editor UV pintando la textura). Despues, sin soltar Ctrl, se puede ir a cualquier otra. (Asi un Ctrl+click en el
// outliner, para elegir varios, sigue siendo eso aunque haya un editor UV pintando al lado)
static bool PaintContext() {
    ViewportBase* vp = rootViewport ? FindViewportUnderMouse(rootViewport, gMx, gMy) : NULL;
    if (!vp || !vp->isLeaf()) return false;
    if (vp->ViewportKind() == 1) return InteractionMode == TexturePaint || InteractionMode == VertexPaint;
    if (vp->ViewportKind() == 4) return ((UVEditor*)vp)->uvMode == UVModeTexture;
    return false;
}
bool EyedropActive() { return gCtrlArmed || gPickTarget != NULL || gPicking || gApplyPending; }
bool EyedropPickerArmed() { return gPickTarget != NULL; }
void EyedropArmPicker(float* target, void (*done)()) { gPickTarget = target; gPickDone = done; g_redraw = true; }
void EyedropCancel() { gPickTarget = NULL; gPickDone = NULL; gPicking = false; gApplyPending = false; gCtrlArmed = false; gPx = gPy = -1; }

// EL CURSOR NO CAMBIA (pedido del duenio: el icono del cuentagotas "esta horrible" y parpadeaba al hacer zoom con Ctrl +
// el boton del medio). Lo que avisa que se va a tomar un color es la MUESTRA al lado del cursor (EyedropAfterRender)
static void CursorUpdate(bool on) { gCursorOn = on; }

static void CtrlTick() {
    const bool ctrl = (SDL_GetModState() & KMOD_CTRL) != 0;
    // con el boton del MEDIO (o el derecho) apretado no se esta tomando un color: Ctrl + medio es el zoom
    const bool otherButton = (SDL_GetMouseState(NULL, NULL) & (SDL_BUTTON(SDL_BUTTON_MIDDLE) | SDL_BUTTON(SDL_BUTTON_RIGHT))) != 0;
    if (!ctrl || (otherButton && !gPicking)) gCtrlArmed = false;
    else if (BrushActive().kind == BrushKindClone) gCtrlArmed = false;   // (el CLONADO usa Ctrl + click: elegir de donde)
    else if (!gCtrlArmed && !gPicking && PaintContext()) gCtrlArmed = true;   // (empieza en un modo de pintura)
}

bool EyedropEvent(SDL_Event& e) {
    if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        const bool before = EyedropActive();
        CtrlTick();
        if (before != EyedropActive()) { CursorUpdate(EyedropActive()); g_redraw = true; }
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && (gPickTarget || gPicking)) { EyedropCancel(); CursorUpdate(false); g_redraw = true; return true; }
        return false;
    }
    if (e.type == SDL_MOUSEMOTION) {
        if (e.motion.which == SDL_TOUCH_MOUSEID) return false;
        gMx = e.motion.x; gMy = e.motion.y;
        CtrlTick();
        if (!EyedropActive()) { if (gCursorOn) CursorUpdate(false); return false; }
        CursorUpdate(true);
        g_redraw = true;            // (la muestra sigue al cursor)
        return gPicking;            // tomando: nadie mas ve el movimiento (no se pinta, no se arrastra)
    }
    if (e.type == SDL_MOUSEBUTTONDOWN) {
        if (e.button.which == SDL_TOUCH_MOUSEID) return false;
        if (e.button.button != SDL_BUTTON_LEFT) {   // (el medio -el zoom con Ctrl- o el derecho: no es tomar un color)
            if (gCtrlArmed && !gPicking) { gCtrlArmed = false; g_redraw = true; }
            return false;
        }
        CtrlTick();
        if (!gCtrlArmed && !gPickTarget) return false;
        gMx = e.button.x; gMy = e.button.y;
        gPx = gMx; gPy = gMy;   // (el centro del circulo si se arrastra)
        gPicking = true; g_redraw = true;
        CursorUpdate(true);
        return true;
    }
    if (e.type == SDL_MOUSEBUTTONUP) {
        if (e.button.which == SDL_TOUCH_MOUSEID || e.button.button != SDL_BUTTON_LEFT || !gPicking) return false;
        gMx = e.button.x; gMy = e.button.y;
        gPicking = false;
        gApplyPending = true;   // el proximo cuadro lee el pixel de ahi y lo aplica
        g_redraw = true;
        return true;
    }
    return false;
}

bool EyedropLastWasTexel() { return gLastTexel; }
bool EyedropSampleNow(int mx, int my, int screenH, float rgba[4]) {
    if (mx < 0 || my < 0 || my >= screenH) return false;
    unsigned char p[4] = { 0, 0, 0, 255 };
    gfx::ReadPixelsRGBA(mx, screenH - 1 - my, 1, 1, p);
    for (int k = 0; k < 3; k++) rgba[k] = p[k] / 255.0f;
    rgba[3] = 1.0f;
    return true;
}

// el radio del circulo de ahora (0 = un click: el pixel)
static float PickRadius() {
    if (!(gPicking || gApplyPending) || gPx < 0) return 0.0f;
    const float dx = (float)(gMx - gPx), dy = (float)(gMy - gPy), r = sqrtf(dx * dx + dy * dy);
    return r < kMinRadius ? 0.0f : r;
}
// EL PROMEDIO de lo que se ve adentro del circulo (cx, cy, r) de la pantalla (y abajo). Lee el rectangulo de una vez
// y, si es grande, salta pixeles (a lo sumo ~96 por lado): el promedio casi no cambia y no se lee de mas cada cuadro
static bool SampleCircle(int cx, int cy, float r, int screenW, int screenH, float rgba[4]) {
    const int ri = (int)ceilf(r);
    int x0 = cx - ri, y0 = cy - ri, x1 = cx + ri, y1 = cy + ri;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > screenW - 1) x1 = screenW - 1;
    if (y1 > screenH - 1) y1 = screenH - 1;
    if (x1 < x0 || y1 < y0) return false;
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    static std::vector<unsigned char> buf;
    buf.resize((size_t)w * h * 4);
    gfx::ReadPixelsRGBA(x0, screenH - 1 - y1, w, h, &buf[0]);   // (filas de abajo hacia arriba: la 0 es y1)
    // (una grilla de ~20 x 20 puntos como mucho: cada punto sobre la textura busca su texel)
    const int step = ri > 10 ? ri / 10 : 1;
    double acc[3] = { 0, 0, 0 }; long n = 0, nt = 0;
    const float r2 = r * r;
    for (int yy = y0; yy <= y1; yy += step)
        for (int xx = x0; xx <= x1; xx += step) {
            const float dx = (float)(xx - cx), dy = (float)(yy - cy);
            if (dx * dx + dy * dy > r2) continue;
            float t[4];
            if (TexelAt(xx, yy, t)) { acc[0] += t[0] * 255.0; acc[1] += t[1] * 255.0; acc[2] += t[2] * 255.0; n++; nt++; continue; }
            const unsigned char* p = &buf[((size_t)(y1 - yy) * w + (xx - x0)) * 4];
            acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2]; n++;
        }
    if (n == 0) return false;
    gLastTexel = nt > 0;
    for (int k = 0; k < 3; k++) rgba[k] = (float)(acc[k] / n / 255.0);
    rgba[3] = 1.0f;
    return true;
}

static void Apply() {
    if (!gHasSample) return;
    if (gPickTarget) {
        for (int k = 0; k < 3; k++) gPickTarget[k] = gSample[k];
        BrushState& br = BrushGet();
        if (gPickTarget == br.color) { br.palIdx = -1; PaintColorUsed(br.color); }   // (el selector sobre el pincel: igual)
        void (*done)() = gPickDone;
        gPickTarget = NULL; gPickDone = NULL;
        if (done) done();
    } else {
        BrushState& br = BrushGet();
        for (int k = 0; k < 3; k++) br.color[k] = gSample[k];
        br.color[3] = 1.0f;
        br.palIdx = -1;
        // EL HISTORIAL: el color tomado va primero y queda ELEGIDO ahi (antes seguia marcado el que se habia elegido
        // a mano, aunque el pincel ya tuviera el color tomado)
        PaintColorUsed(br.color);
        // (el selector abierto sobre el color del pincel: que muestre el nuevo)
        if (colorPicker && colorPicker->target == br.color) colorPicker->FromRGB();
    }
}

// la muestra al lado del cursor: un cuadrado con el color que va a tomar (borde negro y blanco). Arrastrando, tambien
// el CIRCULO que se promedia (negro y blanco, para verlo sobre cualquier fondo)
static void DrawSwatch(int screenW, int screenH, float radius) {
    const int gs = 2, sz = 14 * gs, ox = gMx + 10 * gs, oy = gMy + 10 * gs;
    gfx::Viewport(0, 0, screenW, screenH);
    gfx::Disable(gfx::ScissorTest);
    gfx::MatrixMode(gfx::Projection); gfx::LoadIdentity(); gfx::Ortho(0, screenW, screenH, 0, -1, 1);
    gfx::MatrixMode(gfx::ModelView); gfx::LoadIdentity();
    gfx::Disable(gfx::DepthTest); gfx::Disable(gfx::Lighting); gfx::Disable(gfx::Blend); gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray); gfx::DisableArray(gfx::ColorArray); gfx::DisableArray(gfx::NormalArray);
    gfx::EnableArray(gfx::VertexArray);
    float q[12] = { (float)ox, (float)oy, (float)(ox + sz), (float)oy, (float)(ox + sz), (float)(oy + sz),
                    (float)ox, (float)oy, (float)(ox + sz), (float)(oy + sz), (float)ox, (float)(oy + sz) };
    gfx::VertexPointer2f(0, q);
    gfx::Color4f(gSample[0], gSample[1], gSample[2], 1.0f);
    gfx::DrawTrianglesArray(6);
    float b[10] = { (float)ox, (float)oy, (float)(ox + sz), (float)oy, (float)(ox + sz), (float)(oy + sz), (float)ox, (float)(oy + sz), (float)ox, (float)oy };
    gfx::VertexPointer2f(0, b);
    gfx::LineWidth(3.0f); gfx::Color4f(0, 0, 0, 1); gfx::DrawLineStrip(5);
    gfx::LineWidth(1.0f); gfx::Color4f(1, 1, 1, 1); gfx::DrawLineStrip(5);
    if (radius > 0.0f) {
        static float c[2 * 65];
        for (int i = 0; i <= 64; i++) {
            const float a = (float)i / 64.0f * 6.2831853f;
            c[i * 2] = (float)gPx + cosf(a) * radius; c[i * 2 + 1] = (float)gPy + sinf(a) * radius;
        }
        gfx::VertexPointer2f(0, c);
        gfx::LineWidth(3.0f); gfx::Color4f(0, 0, 0, 1); gfx::DrawLineStrip(65);
        gfx::LineWidth(1.0f); gfx::Color4f(1, 1, 1, 1); gfx::DrawLineStrip(65);
    }
    gfx::Enable(gfx::Texture2D); gfx::EnableArray(gfx::TexCoordArray);
    gfx::Invalidate();
}

void EyedropAfterRender(int screenW, int screenH) {
    CtrlTick();
    const bool active = EyedropActive();
    if (gCursorOn != active) CursorUpdate(active);
    if (!active) return;
    // (antes de dibujar la muestra: lo de abajo). Apretado: el centro es donde se apreto; arrastrando, el promedio. Lo
    // que tiene que estar adentro de la ventana es ese centro (el circulo se puede soltar afuera)
    const bool held = (gPicking || gApplyPending) && gPx >= 0;
    const int ax = held ? gPx : gMx, ay = held ? gPy : gMy;
    if (ax < 0 || ay < 0 || ax >= screenW || ay >= screenH) return;
    const float radius = PickRadius();
    gStamp++;
    if (radius > 0.0f) gHasSample = SampleCircle(gPx, gPy, radius, screenW, screenH, gSample);
    else if (TexelAt(ax, ay, gSample)) { gHasSample = true; gLastTexel = true; }
    else { gHasSample = EyedropSampleNow(ax, ay, screenH, gSample); gLastTexel = false; }
    if (gApplyPending) {
        gApplyPending = false;
        Apply();
        gPx = gPy = -1;
        CtrlTick();
        if (!EyedropActive()) CursorUpdate(false);
        g_redraw = true;
        return;
    }
    DrawSwatch(screenW, screenH, radius);
}

#else   // Symbian: sin cuentagotas por ahora
void EyedropAfterRender(int, int) {}
void EyedropArmPicker(float*, void (*)()) {}
bool EyedropActive() { return false; }
bool EyedropPickerArmed() { return false; }
void EyedropCancel() {}
bool EyedropSampleNow(int, int, int, float*) { return false; }
bool EyedropLastWasTexel() { return false; }
#endif
