// ============================================================================
//  Eyedropper.cpp - el cuentagotas (ver Eyedropper.h)
// ============================================================================
#include "ui/ViewPorts/Eyedropper.h"
#include "edit/WeightPaint.h"             // BrushGet: el color del pincel
#include "edit/BrushEngine.h"             // el pincel Clonar usa Ctrl + click (no es el cuentagotas)
#include "render/RenderOptions.h"         // g_redraw
#include "w3dGraphics.h"
#include <string.h>

#include "app/controls.h"
#include "config/W3dLang.h"
#include "ViewPorts/TransformUI.h"
#include "WhiskUI/core/UI.h"
#include "WhiskUI/theme/colors.h"
#include "WhiskUI/text/bitmapText.h"
#include "WhiskUI/widgets/Button.h"
#include "objects/Textures.h"
#include <algorithm>
#include <cstdio>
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

// EL COLOR REAL de lo que se pinta en (mx, my) de pantalla (tomaba el circulo del pincel,
// el texel, la luz...): sobre la malla de la Pintura de Textura o la imagen del editor UV, el TEXEL de la textura, tal
// cual. false = otra cosa (la interfaz, otro objeto, el fondo): se toma lo que se ve en la pantalla
class Viewport3D;
bool WP3DEyedropTexel(Viewport3D* vp, int mx, int my, float rgba[4], unsigned stamp);   // (ViewPort3D.cpp)
bool UVEyedropTexel(UVEditor* uv, int mx, int my, float rgba[4]);                       // (UVEditor.cpp)
static bool TexelAt(int mx, int my, float rgba[4]) {
    if (!rootViewport) return false;
    if (PopUpActive && !EyedropHidesPicker() && PopUpActive->Contains(mx, my)) return false;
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
enum PickInput { PickMouse, PickTouch, PickKeypad };
enum PickPhase { Locate, Trace, Adjust };
static PickInput gInput = PickMouse;
static PickPhase gPhase = Locate;
static int gRadius = 0;
static bool gTouchDown = false;
static SDL_FingerID gFinger = 0;
enum TouchControl { NoControl, RadiusControl, AcceptControl, CancelControl };
static TouchControl gControl = NoControl;
#ifdef W3D_SYMBIAN
static bool gSavedCursorVisible = false;
extern bool W3dSymbianMouseBT();
#endif
extern int MenuScreenW, MenuScreenH;
extern int W3dActiveFingers();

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
bool EyedropHidesPicker() { return gPickTarget && gInput != PickMouse; }

static int ClampPixel(int pixel, int size) {
    return (std::max)(0, (std::min)(size - 1, pixel));
}

void EyedropCancel() {
#ifdef W3D_SYMBIAN
    if (gPickTarget && gInput == PickKeypad) mouseVisible = gSavedCursorVisible;
#endif
    gPickTarget = NULL;
    gPickDone = NULL;
    gPicking = gApplyPending = gCtrlArmed = gTouchDown = false;
    gInput = PickMouse;
    gPhase = Locate;
    gControl = NoControl;
    gRadius = 0;
    gPx = gPy = -1;
    g_redraw = true;
}

void EyedropArmPicker(float* target, void (*done)()) {
    EyedropCancel();
    if (!target) return;
    gPickTarget = target;
    gPickDone = done;
    if (W3dActiveFingers() > 0) {
        gInput = PickTouch;
        gMx = gMy = -1;
        return;
    }
    SDL_GetMouseState(&gMx, &gMy);
#ifdef W3D_SYMBIAN
    if (!W3dSymbianMouseBT()) {
        gInput = PickKeypad;
        gSavedCursorVisible = mouseVisible;
        if (!mouseVisible) {
            gMx = MenuScreenW / 2;
            gMy = MenuScreenH / 2;
        }
        mouseX = (GLshort)gMx;
        mouseY = (GLshort)gMy;
        mouseVisible = true;
    }
#endif
}

static int MaxRadius() {
    return (std::max)(1, (std::min)(128, (std::min)(MenuScreenW, MenuScreenH) / 3));
}

static void LockSample() {
    gPx = gMx;
    gPy = gMy;
    gPhase = Adjust;
    gRadius = 0;
    g_redraw = true;
}

bool EyedropKey(int key) {
    if (!gPickTarget) return false;
    if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) {
        EyedropCancel();
        return true;
    }
    if (gInput == PickMouse) return false;
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        if (gPhase == Adjust) gApplyPending = true;
        else if (gInput == PickKeypad) LockSample();
    } else {
        const int dx = (key == SDLK_RIGHT) - (key == SDLK_LEFT);
        const int dy = (key == SDLK_DOWN) - (key == SDLK_UP);
        if (gPhase == Adjust && dx) {
            gRadius = (std::max)(0, (std::min)(MaxRadius(), gRadius + dx));
        } else if (gInput == PickKeypad && gPhase == Locate && (dx || dy)) {
            const int step = 3 * GlobalScale;
            gMx = ClampPixel(gMx + dx * step, MenuScreenW);
            gMy = ClampPixel(gMy + dy * step, MenuScreenH);
#ifdef W3D_SYMBIAN
            mouseX = (GLshort)gMx;
            mouseY = (GLshort)gMy;
#endif
        }
    }
    g_redraw = true;
    return true;
}

struct AdjustBar {
    int left, right, top, bottom, acceptX, cancelX;
    AdjustBar(int width, int height) {
        const int padding = gapGS;
        left = padding;
        bottom = height - padding;
        top = bottom - UIButtonHeight();
        cancelX = width - padding - UIButtonHeight();
        acceptX = cancelX - padding - UIButtonHeight();
        right = acceptX - padding;
    }
    TouchControl At(int x, int y) const {
        if (y < top || y >= bottom) return NoControl;
        if (x >= left && x < right) return RadiusControl;
        if (x >= acceptX && x < cancelX - gapGS) return AcceptControl;
        if (x >= cancelX && x < cancelX + UIButtonHeight()) return CancelControl;
        return NoControl;
    }
};
static void SetRadiusFromPointer(int x, const AdjustBar& bar) {
    const int width = bar.right - bar.left;
    if (width <= 1) return;
    const int pixel = ClampPixel(x - bar.left, width);
    gRadius = (pixel * MaxRadius() + (width - 1) / 2) / (width - 1);
}

bool EyedropFinger(const SDL_Event& event, int x, int y, bool firstFinger) {
    const bool down = event.type == SDL_FINGERDOWN, up = event.type == SDL_FINGERUP;
    if (!gPickTarget) return false;
    if (!gTouchDown && !down) return false; // Soltar el boton que activo el cuentagotas.
    if (down && (!firstFinger || gTouchDown)) return true;
    if (!down && gFinger != event.tfinger.fingerId) return true;

    const AdjustBar bar(MenuScreenW, MenuScreenH);
    if (down) {
#ifdef W3D_SYMBIAN
        if (gInput == PickKeypad) mouseVisible = false;
#endif
        gInput = PickTouch;
        gFinger = event.tfinger.fingerId;
        gTouchDown = true;
        gControl = gPhase == Adjust ? bar.At(x, y) : NoControl;
        if (gPhase != Adjust) gPhase = Trace;
    }
    if (gPhase == Trace) {
        gMx = ClampPixel(x, MenuScreenW);
        gMy = ClampPixel(y, MenuScreenH);
        if (up) LockSample();
    } else if (gControl == RadiusControl) {
        SetRadiusFromPointer(x, bar);
    } else if (up && bar.At(x, y) == gControl) {
        if (gControl == AcceptControl) gApplyPending = true;
        if (gControl == CancelControl) EyedropCancel();
    }
    if (up) {
        gTouchDown = false;
        gControl = NoControl;
    }
    g_redraw = true;
    return true;
}

static void CtrlTick() {
    const bool ctrl = (SDL_GetModState() & KMOD_CTRL) != 0;
    // con el boton del MEDIO (o el derecho) apretado no se esta tomando un color: Ctrl + medio es el zoom
    const bool otherButton = (SDL_GetMouseState(NULL, NULL) & (SDL_BUTTON(SDL_BUTTON_MIDDLE) | SDL_BUTTON(SDL_BUTTON_RIGHT))) != 0;
    if (gPickTarget || !ctrl || (otherButton && !gPicking)) gCtrlArmed = false;
    else if (BrushActive().kind == BrushKindClone) gCtrlArmed = false;   // (el CLONADO usa Ctrl + click: elegir de donde)
    else if (!gCtrlArmed && !gPicking && PaintContext()) gCtrlArmed = true;   // (empieza en un modo de pintura)
}

bool EyedropEvent(SDL_Event& e) {
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
        if (EyedropActive()) EyedropCancel();
        return false;
    }
    if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        if (e.type == SDL_KEYDOWN && EyedropKey(e.key.keysym.sym)) return true;
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && gPicking) {
            EyedropCancel();
            return true;
        }
        const bool before = EyedropActive();
        CtrlTick();
        if (before != EyedropActive()) g_redraw = true;
        return false;
    }
    if (e.type == SDL_MOUSEMOTION) {
        if (e.motion.which == SDL_TOUCH_MOUSEID) return EyedropPickerArmed();
        if (EyedropHidesPicker()) return true;
        gMx = (int)e.motion.x;
        gMy = (int)e.motion.y;
        CtrlTick();
        if (!EyedropActive()) return false;
        g_redraw = true;
        return gPicking;
    }
    if (e.type != SDL_MOUSEBUTTONDOWN && e.type != SDL_MOUSEBUTTONUP) return false;
    if (e.button.which == SDL_TOUCH_MOUSEID) return EyedropPickerArmed();
    if (EyedropHidesPicker()) return true;
    if (e.button.button != SDL_BUTTON_LEFT) {
        if (e.type == SDL_MOUSEBUTTONDOWN && gCtrlArmed && !gPicking) {
            gCtrlArmed = false;
            g_redraw = true;
        }
        return false;
    }
    if (e.type == SDL_MOUSEBUTTONDOWN) {
        CtrlTick();
        if (!gCtrlArmed && !gPickTarget) return false;
        gPx = gMx = (int)e.button.x;
        gPy = gMy = (int)e.button.y;
        gPicking = true;
    } else {
        if (!gPicking) return false;
        gMx = (int)e.button.x;
        gMy = (int)e.button.y;
        gPicking = false;
        gApplyPending = true;
    }
    g_redraw = true;
    return true;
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
    if (gInput != PickMouse) return gPhase == Adjust ? (float)gRadius : 0.0f;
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
        EyedropCancel();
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
static void OverlayProjection(int screenW, int screenH) {
    gfx::Viewport(0, 0, screenW, screenH);
    gfx::Disable(gfx::ScissorTest);
    gfx::MatrixMode(gfx::Projection); gfx::LoadIdentity(); gfx::Ortho(0, screenW, screenH, 0, -1, 1);
    gfx::MatrixMode(gfx::ModelView); gfx::LoadIdentity();
    gfx::Disable(gfx::DepthTest); gfx::Disable(gfx::Lighting); gfx::Disable(gfx::Fog);
    gfx::Disable(gfx::Blend); gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray); gfx::DisableArray(gfx::ColorArray); gfx::DisableArray(gfx::NormalArray);
    gfx::EnableArray(gfx::VertexArray);
}

static void DrawSwatch(int screenW, int screenH, int cx, int cy, float radius) {
    const int gs = GlobalScale, sz = 18 * gs;
    const int offset = 12 * gs + (gPhase == Adjust ? (int)ceilf(radius) : 0);
    int ox, oy;
    if (gInput == PickTouch) {
        ox = cx - sz / 2;
        oy = cy - offset - sz;
        if (oy < 0) oy = cy + offset;
    } else {
        ox = gMx + offset;
        oy = gMy + offset;
    }
    const int contentBottom = gPhase == Adjust ? AdjustBar(screenW, screenH).top - RowHeightGS : screenH;
    ox = ClampPixel(ox, screenW - sz + 1);
    oy = ClampPixel(oy, contentBottom - sz + 1);
    float q[12] = { (float)ox, (float)oy, (float)(ox + sz), (float)oy, (float)(ox + sz), (float)(oy + sz),
                    (float)ox, (float)oy, (float)(ox + sz), (float)(oy + sz), (float)ox, (float)(oy + sz) };
    gfx::VertexPointer2f(0, q);
    gfx::Color4f(gSample[0], gSample[1], gSample[2], 1.0f);
    gfx::DrawTrianglesArray(6);
    float b[10] = { (float)ox, (float)oy, (float)(ox + sz), (float)oy, (float)(ox + sz), (float)(oy + sz), (float)ox, (float)(oy + sz), (float)ox, (float)oy };
    gfx::VertexPointer2f(0, b);
    gfx::LineWidth(3.0f); gfx::Color4f(0, 0, 0, 1); gfx::DrawLineStrip(5);
    gfx::LineWidth(1.0f); gfx::Color4f(1, 1, 1, 1); gfx::DrawLineStrip(5);
    if (radius > 0.0f || gPhase == Adjust) {
        const float outlineRadius = radius > 0.0f ? radius + 0.5f : 1.5f * gs;
        float c[2 * 65];
        for (int i = 0; i <= 64; i++) {
            const float a = (float)i / 64.0f * 6.2831853f;
            c[i * 2] = cx + cosf(a) * outlineRadius;
            c[i * 2 + 1] = cy + sinf(a) * outlineRadius;
        }
        gfx::VertexPointer2f(0, c);
        gfx::LineWidth(3.0f); gfx::Color4f(0, 0, 0, 1); gfx::DrawLineStrip(65);
        gfx::LineWidth(1.0f); gfx::Color4f(1, 1, 1, 1); gfx::DrawLineStrip(65);
    }
}

static void DrawButton(Button& button, int x, int y, int width) {
    button.Resize(width);
    gfx::PushMatrix();
    gfx::Translatef((float)x, (float)y, 0);
    button.Render();
    gfx::PopMatrix();
}

static void DrawAdjustBar(int screenW, int screenH) {
    const AdjustBar bar(screenW, screenH);
    const int infoTop = bar.top - RowHeightGS;
    Rec2D background;
    background.SetSize(0, infoTop, screenW, screenH - infoTop);
    SetColorID(ColorID::headerColor);
    background.RenderObject(false);

    gfx::Enable(gfx::Texture2D);
    gfx::EnableArray(gfx::TexCoordArray);
    gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    gfx::BindTexture(Textures[0]->iID);
    gfx::PushMatrix();
    gfx::Translatef((float)bar.left, (float)(infoTop + (RowHeightGS - LetterHeightGS) / 2), 0);
    SetColorID(ColorID::white);
    RenderBitmapText(T(gInput == PickKeypad ? "Arrows: radius. OK: accept" : "Adjust the area and confirm"),
                     textAlign::left, screenW - 2 * bar.left);
    gfx::PopMatrix();

    static Button radius("");
    static Button accept("", IconType::notifOk);
    static Button cancel("", IconType::notifError);
    radius.adapt = false;
    radius.centered = true;
    radius.bar = (float)gRadius / MaxRadius();
    char radiusText[24];
    snprintf(radiusText, sizeof radiusText, "%d px", gRadius);
    radius.text = std::string(T("Radius")) + " " + radiusText;
    accept.square = cancel.square = accept.centered = cancel.centered = true;
    accept.tint = TbGreenBg();
    accept.textColor = ColorList[ColorID::accent];
    cancel.tint = TbRedBg();
    cancel.textColor = TbRed();
    if (bar.right > bar.left) DrawButton(radius, bar.left, bar.top, bar.right - bar.left);
    DrawButton(accept, bar.acceptX, bar.top, UIButtonHeight());
    DrawButton(cancel, bar.cancelX, bar.top, UIButtonHeight());
    gfx::Disable(gfx::Blend);
}

void EyedropAfterRender(int screenW, int screenH) {
    CtrlTick();
    if (!EyedropActive()) return;
    const bool locked = gPhase == Adjust || (gInput == PickMouse && (gPicking || gApplyPending));
    const int x = locked ? gPx : gMx, y = locked ? gPy : gMy;
    const float radius = PickRadius();
    gHasSample = false;
    if (x >= 0 && y >= 0 && x < screenW && y < screenH) {
        gfx::DrawPending(); // El fondo completo debe estar disponible antes de leerlo.
        gStamp++;
        if (radius > 0.0f) gHasSample = SampleCircle(x, y, radius, screenW, screenH, gSample);
        else if (TexelAt(x, y, gSample)) { gHasSample = true; gLastTexel = true; }
        else { gHasSample = EyedropSampleNow(x, y, screenH, gSample); gLastTexel = false; }
    }
    if (gApplyPending) {
        gApplyPending = false;
        Apply();
        if (gPhase != Adjust) gPx = gPy = -1;
        g_redraw = true;
        return;
    }
    if (!gHasSample && gPhase != Adjust) return;
    OverlayProjection(screenW, screenH);
    if (gHasSample) DrawSwatch(screenW, screenH, x, y, radius);
    if (gPhase == Adjust) DrawAdjustBar(screenW, screenH);
    gfx::Enable(gfx::Texture2D);
    gfx::EnableArray(gfx::TexCoordArray);
    gfx::Invalidate();
}
