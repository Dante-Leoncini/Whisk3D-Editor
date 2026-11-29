// ============================================================================
//  EL PINCEL DE SELECCION (tecla C). Ver CircleSelect.h. C++03 (Symbian).
// ============================================================================
#include "edit/CircleSelect.h"
#include "w3dGraphics.h"
#include "WhiskUI/core/UI.h"      // GlobalScale
#include <vector>
#include <math.h>

namespace gfx = w3dEngine;
extern bool g_redraw;

static bool  gOn = false;          // el modo
static bool  gDown = false;        // seleccionando (boton apretado)
static bool  gDeselect = false;    // el trazo saca en vez de sumar (Shift)
static int   gX = 0, gY = 0;       // el cursor (pantalla)
static int   gRadius = 0;          // 0 = el de fabrica (depende de la escala de la interfaz)

int CircleSelectRadius() {
    if (gRadius <= 0) gRadius = 25 * (int)GlobalScale;
    return gRadius;
}
bool CircleSelectActive()   { return gOn; }
bool CircleSelectPainting() { return gOn && gDown; }

void CircleSelectStart(int mx, int my) {
    gOn = true; gDown = false; gX = mx; gY = my;
    CircleSelectRadius();
    g_redraw = true;
}
void CircleSelectEnd() {
    if (!gOn) return;
    gOn = false; gDown = false;
    g_redraw = true;
}
void CircleSelectWheel(float steps) {
    if (!gOn) return;
    int r = CircleSelectRadius();
    // de a ~15% por paso (rapido para radios grandes, fino para los chicos)
    int d = r * 15 / 100; if (d < 2) d = 2;
    r += steps > 0.0f ? d : -d;
    const int lo = 3 * (int)GlobalScale, hi = 400 * (int)GlobalScale;
    if (r < lo) r = lo;
    if (r > hi) r = hi;
    gRadius = r;
    g_redraw = true;
}
void CircleSelectMove(int mx, int my) {
    if (!gOn) return;
    if (gDown) {
        // el TRAZO: toques cada medio radio entre la posicion anterior y la nueva (un movimiento rapido no deja huecos)
        const int r = CircleSelectRadius();
        const float dx = (float)(mx - gX), dy = (float)(my - gY);
        const float len = (float)sqrt((double)(dx * dx + dy * dy));
        const float step = (float)(r > 2 ? r / 2 : 1);
        const int n = (int)(len / step);
        for (int i = 1; i <= n; i++)
            CircleSelectApply3D(gX + (int)(dx * (float)i / (float)(n + 1)), gY + (int)(dy * (float)i / (float)(n + 1)), r, gDeselect, false);
        CircleSelectApply3D(mx, my, r, gDeselect, false);
    }
    gX = mx; gY = my;
    g_redraw = true;
}
void CircleSelectDown(int mx, int my, bool deselect) {
    if (!gOn) return;
    gDown = true; gDeselect = deselect; gX = mx; gY = my;
    CircleSelectApply3D(mx, my, CircleSelectRadius(), deselect, true);
    g_redraw = true;
}
void CircleSelectUp() {
    gDown = false;
    g_redraw = true;
}

void CircleSelectDraw(int vpX, int vpY) {
    if (!gOn) return;
    const int r = CircleSelectRadius();
    const float cx = (float)(gX - vpX), cy = (float)(gY - vpY);
    static std::vector<float> v;
    v.clear();
    const int seg = 48;
    for (int i = 0; i < seg; i++) {
        const float a0 = 6.2831853f * (float)i / (float)seg, a1 = 6.2831853f * (float)(i + 1) / (float)seg;
        v.push_back(cx + (float)r * (float)cos(a0)); v.push_back(cy + (float)r * (float)sin(a0));
        v.push_back(cx + (float)r * (float)cos(a1)); v.push_back(cy + (float)r * (float)sin(a1));
    }
    gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray);
    gfx::DisableArray(gfx::ColorArray);
    gfx::DisableArray(gfx::NormalArray);
    gfx::EnableArray(gfx::VertexArray);
    gfx::Enable(gfx::Blend);
    gfx::BlendAlpha();
    gfx::LineWidth(1.0f);
    // blanco; seleccionando, verde (suma) o rojo (saca)
    if (!gDown)          gfx::Color4f(1.0f, 1.0f, 1.0f, 0.85f);
    else if (gDeselect)  gfx::Color4f(1.0f, 0.40f, 0.35f, 1.0f);
    else                 gfx::Color4f(0.35f, 1.0f, 0.45f, 1.0f);
    gfx::VertexPointer2f(0, &v[0]);
    gfx::DrawLines((int)(v.size() / 2));
    gfx::Disable(gfx::Blend);
    gfx::Invalidate();
}
