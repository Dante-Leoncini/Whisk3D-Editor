// ============================================================================
//  EDITOR DE FALLOFF: lista de presets + curva editable. Ver FalloffEditor.h para
//  el contrato (es REUTILIZABLE: edita el W3dFalloff* de quien sea, como el
//  ColorPicker edita el color de quien sea). C++03 (compila en Symbian).
// ============================================================================
#include "w3dGraphics.h"
#include "W3dLang.h"                 // T(): los nombres de los presets en el idioma del sistema
#include "FalloffEditor.h"
#include "ViewPorts/LayoutInput.h"   // LayoutKey
#include "WhiskUI/core/UI.h"
#include "WhiskUI/text/bitmapText.h"
#include "WhiskUI/draw/icons.h"      // IconIndex / IconsUV / IconMesh
#include "objects/Textures.h"        // el atlas de la UI (iconos + texto)
#include <algorithm>
#include <cstdlib>

namespace gfx = w3dEngine;
extern bool g_redraw;
extern double W3dNowMs();

FalloffEditor* falloffEditor = NULL;

// cuantas muestras se toman de la curva para dibujarla. 48 alcanza para que un
// preset agudo (sharper) no se vea poligonal en un lienzo de ~120px.
static const int kSamples = 48;

FalloffEditor::FalloffEditor() : PopUpBase("Falloff") {
    target = NULL;
    selPoint = -1;
    focus = 0;
    editingPoint = false;
    drag = 0;
    dragHandle = -1;
    lastCanvasClick = -1000;
    lastCanvasX = lastCanvasY = 0;
    changed = false;
    frequency = false;
    curveOwner = NULL;
    curveChanged = curveClosed = NULL;
    rect = new Rec2D();
    rowCard = new Card(NULL, 10, 10);
    btnDelete = new Button("X");
    btnDelete->centered = true;
    btnDone = new Button(T("Done"));
    btnDone->centered = true;
    listY = rowH = 0;
    canvasX = canvasY = canvasW = canvasH = 0;
    btnY = 0;
}

FalloffEditor::~FalloffEditor() {
    delete rect;
    delete rowCard;
    delete btnDelete;
    delete btnDone;
}

bool FalloffEditor::IsCustom() const { return target && target->type == FoCustom; }

void FalloffEditor::Open(W3dFalloff* Target, int px, int py) {
    target = Target;
    if (target) original = *target;   // copia entera (tipo + puntos) para poder cancelar
    selPoint = -1;
    focus = target ? target->type : 0;
    if (target && target->bezier) focus = FoTotal;
    editingPoint = false;
    drag = 0;
    dragHandle = -1;
    changed = false;
    frequency = false;
    lastCanvasClick = -1000;
    curveOwner = NULL;
    curveChanged = curveClosed = NULL;
    x = px; y = py;
    Reflow();
    previous = NULL;
    PopUpActive = this;
    g_redraw = true;
}

void FalloffEditor::ForgetOwner() {
    // el dueno del W3dFalloff se esta destruyendo: soltar el puntero SIN tocarlo y
    // cerrar. Mismo contrato que ColorPicker::ForgetOwner (ver el bloque ahi: un
    // popup no puede sobrevivir al dato que edita).
    target = NULL;
    curveOwner = NULL;
    curveChanged = curveClosed = NULL;
    drag = 0; editingPoint = false;
    if (PopUpActive == this) PopUpActive = NULL;
}

void FalloffEditor::Reflow() {
    const int pad = borderGS + GlobalScale * 3;
    rowH = RowHeightGS + GlobalScale * 2;

    // ancho: que entre el nombre mas largo con su icono, y que el lienzo no quede
    // ridiculo. El nombre mas largo es "Inverse Square" (o su traduccion).
    int textWidth = 0;
    for (int i = 0; i < FoTotal; i++) {
        const char* n = T(W3dFalloffName(i));
        int len = 0; while (n && n[len]) len++;
        const int w = len * CharacterWidthGS;
        if (w > textWidth) textWidth = w;
    }
    int w = pad * 2 + IconSizeGS + gapGS + textWidth + gapGS * 2;
    // ...y que entre TAMBIEN la linea de ayuda del pie: si no, se dibuja cortada (el ancho lo
    // mandaba solo la lista y en castellano el texto es mas largo que el nombre mas largo).
    {
        const char* foot[2] = { T("Drag the points, click to add"), T("Custom: edit the curve") };
        for (int k = 0; k < 2; k++) {
            int len = 0; while (foot[k][len]) len++;
            const int wFoot = pad * 2 + RowHeightGS * 2 + gapGS + len * CharacterWidthGS + gapGS;
            if (wFoot > w) w = wFoot;
        }
    }
    const int minW = 130 * GlobalScale;
    if (w < minW) w = minW;

    listY = borderGS + RowHeightGS + gapGS;      // bajo el titulo
    canvasX = pad;
    canvasW = w - pad * 2;
    canvasH = (target && target->bezier ? 112 : 90) * GlobalScale;
    canvasY = listY + (target && target->bezier ? 0 : FoTotal * rowH) + gapGS;
    btnY = canvasY + canvasH + gapGS;
    if (frequency) {
        w = (std::min)(MenuScreenW, 260 * GlobalScale);
        canvasX = pad + 6 * CharacterWidthGS;
        canvasW = (std::max)(1, w - canvasX - pad);
        btnY += LetterHeightGS + gapGS;
    }

    int hTotal = btnY + RowHeightGS + pad;
    popUpWindow->Resize(w, hTotal);

    btnDelete->Resize(w - pad * 2);
    btnDelete->width = RowHeightGS * 2;
    btnDone->Resize(w - pad * 2);

    if (x + w > MenuScreenW) x = MenuScreenW - w;
    if (y + hTotal > MenuScreenH) y = MenuScreenH - hTotal;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
}

// ---------------------------------------------------------------------------
//  Mapeo lienzo <-> curva. El lienzo es un GRAFICO: x crece a la derecha
//  (distancia al centro del pincel) e y crece hacia ARRIBA (intensidad).
// ---------------------------------------------------------------------------
void FalloffEditor::CurveToScreen(float cx, float cy, int& sx, int& sy) const {
    sx = canvasX + (int)(cx * (float)canvasW);
    sy = canvasY + canvasH - (int)(cy * (float)canvasH);
}
void FalloffEditor::ScreenToCurve(int sx, int sy, float& cx, float& cy) const {
    cx = (canvasW > 0) ? (float)(sx - canvasX) / (float)canvasW : 0.0f;
    cy = (canvasH > 0) ? (float)(canvasY + canvasH - sy) / (float)canvasH : 0.0f;
    if (cx < 0.0f) cx = 0.0f; if (cx > 1.0f) cx = 1.0f;
    if (cy < 0.0f) cy = 0.0f; if (cy > 1.0f) cy = 1.0f;
}
bool FalloffEditor::InCanvas(int mx, int my) const {
    const int lx = mx - x, ly = my - y;
    return lx >= canvasX && lx < canvasX + canvasW && ly >= canvasY && ly < canvasY + canvasH;
}

// ---------------------------------------------------------------------------
//  Render
// ---------------------------------------------------------------------------
void CurveGraph::ToScreen(float x, float y, int& sx, int& sy) const {
    sx = left + (int)(x * width);
    sy = top + height - (int)(y * height);
}

void CurveGraph::FromScreen(int sx, int sy, float& x, float& y) const {
    x = (std::max)(0.0f, (std::min)(1.0f, (float)(sx - left) / width));
    y = (std::max)(0.0f, (std::min)(1.0f, (float)(top + height - sy) / height));
}

int CurveGraph::NearPoint(const W3dFalloff& curve, int sx, int sy) const {
    int best = -1, dist2 = 100 * GlobalScale * GlobalScale;
    for (size_t i = 0; i < curve.points.size(); ++i) {
        int px, py;
        ToScreen(curve.points[i].x, curve.points[i].y, px, py);
        const int d = (sx - px)*(sx - px) + (sy - py)*(sy - py);
        if (d < dist2) { best = (int)i; dist2 = d; }
    }
    return best;
}

int CurveGraph::NearHandle(const W3dFalloff& curve, int point, int sx, int sy) const {
    int best = -1, dist2 = 64 * GlobalScale * GlobalScale;
    if (point < 0 || point >= (int)curve.points.size()) return best;
    for (int side = 0; side < 2; ++side) {
        if (!curve.HasHandle(point, side)) continue;
        float x, y;
        curve.HandlePosition(point, side, x, y);
        int px, py; ToScreen(x, y, px, py);
        const int d = (sx - px)*(sx - px) + (sy - py)*(sy - py);
        if (d < dist2) { best = side; dist2 = d; }
    }
    return best;
}

void CurveGraph::Draw(const W3dFalloff& curve, Rec2D& shape, int selPoint, int segment, bool focusCanvas,
                      bool showPoints, int xDivisions, int yDivisions) const {
    const CurveGraph& box = *this;
    const W3dFalloff* target = &curve;
    Rec2D* rect = &shape;
    const int canvasX = left, canvasY = top, canvasW = width, canvasH = height;
    const float* white = ColorList[static_cast<int>(ColorID::white)];
    const float* accent = ColorList[static_cast<int>(ColorID::accent)];
    const float* grayUI = ColorList[static_cast<int>(ColorID::grayUI)];
    // ---- el LIENZO de la curva (las partes planas van sin textura) ----
    gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray);
    // fondo
    gfx::Color4f(0.10f, 0.10f, 0.10f, 1.0f);
    rect->SetSize((GLshort)canvasX, (GLshort)canvasY, (GLshort)canvasW, (GLshort)canvasH);
    rect->RenderObject(false);
    // grilla: los cuartos, para poder leer alturas sin numeros
    gfx::Color4f(1.0f, 1.0f, 1.0f, 0.10f);
    for (int g = 1; g < yDivisions; g++) {
        rect->SetSize((GLshort)canvasX, (GLshort)(canvasY + canvasH * g / yDivisions),
                      (GLshort)canvasW, (GLshort)GlobalScale);
        rect->RenderObject(false);
    }
    for (int g = 1; g < xDivisions; g++) {
        rect->SetSize((GLshort)(canvasX + canvasW * g / xDivisions), (GLshort)canvasY,
                      (GLshort)GlobalScale, (GLshort)canvasH);
        rect->RenderObject(false);
    }
    // la CURVA: se muestrea el falloff REAL (el mismo Eval que usa el pincel), asi que
    // lo que se ve es literalmente lo que se va a pintar -- presets incluidos.
    {
        static GLfloat pts[kSamples * 2];
        for (int i = 0; i < kSamples; i++) {
            const float t = (float)i / (float)(kSamples - 1);
            int sx, sy;
            box.ToScreen(t, target->Eval(t), sx, sy);
            pts[i*2+0] = (GLfloat)sx;
            pts[i*2+1] = (GLfloat)sy;
        }
        gfx::EnableArray(gfx::VertexArray);
        gfx::VertexPointer2f(0, pts);
        gfx::LineWidth(2.0f * (float)GlobalScale);
        gfx::Color4f(accent[0], accent[1], accent[2], 1.0f);
        gfx::DrawLineStrip(kSamples);
        if (target->bezier && segment >= 0 && segment + 1 < (int)target->points.size()) {
            const W3dFalloffPoint& a = target->points[segment];
            const W3dFalloffPoint& b = target->points[segment + 1];
            for (int i = 0; i < kSamples; ++i) {
                const float x = a.x + (b.x - a.x) * i / (kSamples - 1);
                const float value = target->SegmentMode(segment) == CurveSegmentConstant && i != kSamples - 1
                    ? a.y : target->Eval(x);
                int px, py;
                box.ToScreen(x, value, px, py);
                pts[i * 2] = (GLfloat)px; pts[i * 2 + 1] = (GLfloat)py;
            }
            gfx::Color4f(1, 0.72f, 0.32f, 1);
            gfx::VertexPointer2f(0, pts);
            gfx::DrawLineStrip(kSamples);
        }
        gfx::LineWidth(1.0f);
    }
    // los PUNTOS: solo en Custom (con un preset la curva es de solo lectura)
    if (target->type == FoCustom && showPoints) {
        const int side = 5 * GlobalScale;
        if (target->bezier && selPoint >= 0 && selPoint < (int)target->points.size()) {
            const W3dFalloffPoint& point = target->points[selPoint];
            int sx, sy;
            box.ToScreen(point.x, point.y, sx, sy);
            for (int handle = 0; handle < 2; ++handle) {
                if (!target->HasHandle(selPoint, handle)) continue;
                float hx, hy;
                target->HandlePosition(selPoint, handle, hx, hy);
                int px, py;
                box.ToScreen(hx, hy, px, py);
                const GLfloat line[] = {(GLfloat)sx, (GLfloat)sy, (GLfloat)px, (GLfloat)py};
                gfx::Color4f(1.0f, 0.72f, 0.32f, 1.0f);
                gfx::VertexPointer2f(0, line);
                gfx::DrawLines(2);
                rect->SetSize(px - side / 2, py - side / 2, side, side);
                rect->RenderObject(false);
            }
        }
        for (size_t i = 0; i < target->points.size(); i++) {
            int sx, sy;
            box.ToScreen(target->points[i].x, target->points[i].y, sx, sy);
            gfx::Color4f(0.0f, 0.0f, 0.0f, 1.0f);   // borde negro
            rect->SetSize((GLshort)(sx - side/2 - GlobalScale), (GLshort)(sy - side/2 - GlobalScale),
                          (GLshort)(side + GlobalScale*2), (GLshort)(side + GlobalScale*2));
            rect->RenderObject(false);
            const bool sel = ((int)i == selPoint);
            if (sel) gfx::Color4f(accent[0], accent[1], accent[2], 1.0f);
            else     gfx::Color4f(white[0], white[1], white[2], 1.0f);
            rect->SetSize((GLshort)(sx - side/2), (GLshort)(sy - side/2), (GLshort)side, (GLshort)side);
            rect->RenderObject(false);
        }
    }
    // marco del lienzo (accent si el teclado esta parado ahi)
    if (focusCanvas) gfx::Color4f(accent[0], accent[1], accent[2], 1.0f);
    else            gfx::Color4f(grayUI[0], grayUI[1], grayUI[2], 1.0f);
    rect->SetSize((GLshort)canvasX, (GLshort)canvasY, (GLshort)canvasW, (GLshort)GlobalScale);
    rect->RenderObject(false);
    rect->SetSize((GLshort)canvasX, (GLshort)(canvasY + canvasH - GlobalScale), (GLshort)canvasW, (GLshort)GlobalScale);
    rect->RenderObject(false);
    rect->SetSize((GLshort)canvasX, (GLshort)canvasY, (GLshort)GlobalScale, (GLshort)canvasH);
    rect->RenderObject(false);
    rect->SetSize((GLshort)(canvasX + canvasW - GlobalScale), (GLshort)canvasY, (GLshort)GlobalScale, (GLshort)canvasH);
    rect->RenderObject(false);

    gfx::Enable(gfx::Texture2D);
    gfx::EnableArray(gfx::TexCoordArray);
}

void CurveGraph::DrawLabels(const char* const* xLabels, int xCount, const char* const* yLabels, int yCount) const {
    gfx::BindTexture(Textures[0]->iID);
    const float* white = ColorList[static_cast<int>(ColorID::white)];
    gfx::Color4f(white[0], white[1], white[2], 1);
    for (int i = 0; i < xCount; ++i) {
        gfx::PushMatrix();
        const float margin = (float)width / (xCount - 1);
        const bool interior = i != 0 && i != xCount - 1;
        const float x = left + margin * i - (interior ? margin * 0.5f : 0);
        gfx::Translatef(x, (float)(top + height + gapGS), 0);
        RenderBitmapText(xLabels[i], i == 0 ? textAlign::left : i == xCount - 1 ? textAlign::right : textAlign::center,
                         (int)margin);
        gfx::PopMatrix();
    }
    for (int i = 0; i < yCount; ++i) {
        gfx::PushMatrix();
        gfx::Translatef((float)(left - gapGS), (float)(top + height * i / (yCount - 1) - LetterHeightGS / 2), 0);
        RenderBitmapText(yLabels[i], textAlign::right, 6 * CharacterWidthGS - gapGS);
        gfx::PopMatrix();
    }
}

void FalloffEditor::Render() {
    if (!target) return;
    initView();
    gfx::BindTexture(Textures[0]->iID);

    const float* gray   = ColorList[static_cast<int>(ColorID::gray)];
    const float* white  = ColorList[static_cast<int>(ColorID::white)];
    const float* accent = ColorList[static_cast<int>(ColorID::accent)];
    const float* grayUI = ColorList[static_cast<int>(ColorID::grayUI)];

    gfx::Color4f(gray[0], gray[1], gray[2], 1.0f);
    popUpWindow->Render(false);
    gfx::Color4f(accent[0], accent[1], accent[2], 1.0f);
    popUpWindow->RenderBorder(false);

    // titulo
    gfx::PushMatrix();
    gfx::Translatef((GLfloat)(borderGS + gapGS), (GLfloat)borderGS, 0);
    gfx::Color4f(white[0], white[1], white[2], 1.0f);
    RenderBitmapText(T(frequency ? "Filter Curve EQ" : target->bezier ? "RGB Curve" : "Falloff"),
                     textAlign::left, popUpWindow->width - bordersGS);
    gfx::PopMatrix();

    // ---- la LISTA de tipos ----
    const int pad = borderGS + GlobalScale * 3;
    for (int i = 0; !target->bezier && i < FoTotal; i++) {
        const int fy = listY + i * rowH;
        const bool active = (target->type == i);
        const bool focused = (focus == i);
        if (active || focused) {   // fondo de la fila activa / enfocada
            gfx::Color4f(white[0], white[1], white[2], focused ? 0.20f : 0.10f);
            rowCard->Resize(popUpWindow->width - pad * 2, rowH);
            gfx::PushMatrix();
            gfx::Translatef((GLfloat)pad, (GLfloat)fy, 0);
            rowCard->RenderObject(false);
            gfx::PopMatrix();
        }
        // icono del preset (si ya tiene arte; si no, solo el texto)
        const int ic = IconIndex(W3dFalloffIcon(i));
        const float* col = active ? accent : (focused ? white : grayUI);
        gfx::Color4f(col[0], col[1], col[2], 1.0f);
        if (ic >= 0 && ic < (int)IconsUV.size()) {
            gfx::PushMatrix();
            gfx::Translatef((GLfloat)(pad + gapGS), (GLfloat)(fy + (rowH - IconSizeGS) / 2), 0);
            W3dDrawStrip4(IconMesh, IconsUV[ic]->uvs);
            gfx::PopMatrix();
        }
        gfx::PushMatrix();
        gfx::Translatef((GLfloat)(pad + gapGS + IconSizeGS + gapGS),
                        (GLfloat)(fy + (rowH - LetterHeightGS) / 2), 0);
        gfx::Color4f(col[0], col[1], col[2], 1.0f);
        RenderBitmapText(T(W3dFalloffName(i)), textAlign::left, popUpWindow->width - pad * 2);
        gfx::PopMatrix();
    }

    const CurveGraph graph(canvasX, canvasY, canvasW, canvasH);
    graph.Draw(*target, *rect, selPoint, -1, focus == FoTotal, true, frequency ? 3 : 4);
    if (frequency) {
        const char* const hz[] = {"20 Hz", "200", "2 kHz", "20 kHz"};
        const char* const db[] = {"+30 dB", "+15", "0", "-15", "-30"};
        graph.DrawLabels(hz, 4, db, 5);
    }

    // ---- pie: con Custom, el boton de BORRAR el punto elegido; si no, la ayuda ----
    gfx::Enable(gfx::Texture2D);
    gfx::EnableArray(gfx::TexCoordArray);
    if (IsCustom()) {
        btnDelete->sx = x + canvasX; btnDelete->sy = y + btnY;
        gfx::PushMatrix();
        gfx::Translatef((GLfloat)canvasX, (GLfloat)btnY, 0);
        btnDelete->Render();
        gfx::PopMatrix();
        gfx::PushMatrix();
        gfx::Translatef((GLfloat)(canvasX + btnDelete->width + gapGS),
                        (GLfloat)(btnY + (RowHeightGS - LetterHeightGS) / 2), 0);
        gfx::Color4f(grayUI[0], grayUI[1], grayUI[2], 1.0f);
        if (!target->bezier)
            RenderBitmapText(T("Drag the points, click to add"), textAlign::left,
                             popUpWindow->width - canvasX - btnDelete->width - gapGS * 2);
        gfx::PopMatrix();
        if (target->bezier) {
            gfx::PushMatrix();
            gfx::Translatef((GLfloat)(canvasX + canvasW - btnDone->width), (GLfloat)btnY, 0);
            btnDone->Render();
            gfx::PopMatrix();
        }
    } else {
        gfx::PushMatrix();
        gfx::Translatef((GLfloat)canvasX, (GLfloat)(btnY + (RowHeightGS - LetterHeightGS) / 2), 0);
        gfx::Color4f(grayUI[0], grayUI[1], grayUI[2], 1.0f);
        RenderBitmapText(T("Custom: edit the curve"), textAlign::left, canvasW);
        gfx::PopMatrix();
    }
    endView();
}

// ---------------------------------------------------------------------------
//  Mouse / dedo
// ---------------------------------------------------------------------------
bool FalloffEditor::Click(int mx, int my) {
    if (!target) return false;
    if (drag != 0) {  // Symbian: click empieza, click termina
        Release();
        return true;
    }
    if (!Contains(mx, my)) return false;   // afuera: el caller cierra
    const int lx = mx - x, ly = my - y;

    // lista de tipos
    if (target->bezier && btnDone->Contains(mx, my)) { Close(); return true; }
    if (!target->bezier && ly >= listY && ly < listY + FoTotal * rowH) {
        const int i = (ly - listY) / rowH;
        if (i >= 0 && i < FoTotal) {
            target->type = i;
            focus = i;
            selPoint = -1;
            g_redraw = true;
        }
        return true;
    }
    // boton borrar punto (solo Custom)
    if (IsCustom() && ly >= btnY && ly < btnY + RowHeightGS &&
        lx >= canvasX && lx < canvasX + btnDelete->width) {
        if (selPoint > 0 && selPoint < (int)target->points.size() - 1) {
            target->CurveDelete(selPoint);
            selPoint = -1;
            changed = true;
            Publish();
            g_redraw = true;
        }
        return true;
    }
    // lienzo: agarrar un punto, o agregar uno nuevo donde se toco
    if (InCanvas(mx, my)) {
        focus = FoTotal;
        if (!IsCustom()) return true;      // preset: la curva es de solo lectura
        float cx, cy;
        ScreenToCurve(lx, ly, cx, cy);
        // radio de agarre generoso: con el dedo un punto de 5px no se toca nunca
        const float radius = (float)(10 * GlobalScale) / (float)(canvasW > 0 ? canvasW : 1);
        int i = target->NearCurve(cx, cy, radius);
        dragHandle = -1;
        if (target->bezier && selPoint >= 0 && selPoint < (int)target->points.size()) {
            int best = (8 * GlobalScale) * (8 * GlobalScale);
            for (int side = 0; side < 2; ++side) {
                const int neighbor = selPoint + (side ? 1 : -1);
                if (neighbor < 0 || neighbor >= (int)target->points.size()) continue;
                float hx, hy;
                target->HandlePosition(selPoint, side, hx, hy);
                int px, py;
                CurveToScreen(hx, hy, px, py);
                const int distance = (lx - px)*(lx - px) + (ly - py)*(ly - py);
                if (distance < best && i != selPoint) { best = distance; dragHandle = side; }
            }
            if (dragHandle >= 0) i = selPoint;
        }
        const double now = W3dNowMs();
        const bool twice = now - lastCanvasClick < 400 &&
            std::abs(lx - lastCanvasX) + std::abs(ly - lastCanvasY) < 10 * GlobalScale;
        lastCanvasClick = twice ? -1000 : now;
        lastCanvasX = lx; lastCanvasY = ly;
        if (i < 0 && (!target->bezier || (twice && target->points.size() < 128))) {
            i = target->CurveAdd(cx, cy);
            changed = true;
            Publish();
        }
        selPoint = i;
        drag = i >= 0 ? 1 : 0;
        g_redraw = true;
        return true;
    }
    return true;   // adentro del popup pero en un hueco: se consume igual
}

bool FalloffEditor::Motion(int mx, int my) {
    if (!target || drag != 1 || selPoint < 0) return false;
    float cx, cy;
    ScreenToCurve(mx - x, my - y, cx, cy);
    if (dragHandle >= 0) target->MoveHandle(selPoint, dragHandle, cx, cy);
    else target->CurveMove(selPoint, cx, cy);
    changed = true;
    g_redraw = true;
    return true;
}

void FalloffEditor::Publish() {
    if (!changed) return;
    changed = false;
    if (curveChanged) curveChanged(curveOwner);
}
void FalloffEditor::Release() { drag = 0; dragHandle = -1; Publish(); }
bool FalloffEditor::Dragging() { return drag != 0; }

// ---------------------------------------------------------------------------
//  Teclado (keypad de Symbian incluido)
// ---------------------------------------------------------------------------
bool FalloffEditor::Key(int key) {
    if (!target) return true;
    const int nRows = FoTotal + 1;    // las filas + el lienzo
    switch (key) {
        case LayoutKey::Up:
            if (editingPoint) {       // moviendo un punto: la flecha lo SUBE
                if (selPoint >= 0) {
                    const W3dFalloffPoint& p = target->points[selPoint];
                    target->CurveMove(selPoint, p.x, p.y + 0.05f);
                    changed = true; Publish();
                }
            } else if (!target->bezier) { focus--; if (focus < 0) focus = nRows - 1; }
            g_redraw = true; return true;
        case LayoutKey::Down:
            if (editingPoint) {
                if (selPoint >= 0) {
                    const W3dFalloffPoint& p = target->points[selPoint];
                    target->CurveMove(selPoint, p.x, p.y - 0.05f);
                    changed = true; Publish();
                }
            } else if (!target->bezier) { focus++; if (focus >= nRows) focus = 0; }
            g_redraw = true; return true;
        case LayoutKey::Left:
        case LayoutKey::Right: {
            const int dir = (key == LayoutKey::Right) ? +1 : -1;
            if (focus != FoTotal || !IsCustom()) return true;  // en la lista las flechas no hacen nada
            if (editingPoint) {
                if (selPoint >= 0) {
                    const W3dFalloffPoint& p = target->points[selPoint];
                    target->CurveMove(selPoint, p.x + 0.05f * dir, p.y);
                    changed = true; Publish();
                }
            } else {   // sin OK: cambiar DE punto
                const int n = (int)target->points.size();
                if (n > 0) {
                    if (selPoint < 0) selPoint = (dir > 0) ? 0 : n - 1;
                    else { selPoint += dir; if (selPoint < 0) selPoint = n - 1; if (selPoint >= n) selPoint = 0; }
                }
            }
            g_redraw = true; return true;
        }
        case LayoutKey::Enter:
            if (focus < FoTotal) { target->type = focus; selPoint = -1; }
            else if (IsCustom()) {
                // entrar/salir de mover el punto. Sin punto elegido, agarra el primero.
                if (selPoint < 0 && !target->points.empty()) selPoint = 0;
                editingPoint = !editingPoint;
            }
            g_redraw = true; return true;
        case LayoutKey::Accept:
            if (frequency) Close();
            return true;
        case LayoutKey::Cancel:
            if (editingPoint) { editingPoint = false; g_redraw = true; return true; }
            if (target) *target = original;    // C = cancelar: vuelve todo como estaba
            changed = true;
            Close();
            return true;
    }
    return true;   // modal: mientras esta abierto no le roban teclas
}

void FalloffEditor::Close() {
    Publish();
    void* owner = curveOwner;
    void (*close)(void*) = curveClosed;
    curveOwner = NULL;
    curveChanged = curveClosed = NULL;
    target = NULL;          // no sobrevivir al dato que se estaba editando
    drag = 0; editingPoint = false; selPoint = -1;
    if (PopUpActive == this) PopUpActive = previous;
    previous = NULL;
    if (close) close(owner);
    g_redraw = true;
}

// ---------------------------------------------------------------------------
//  LA PUERTA reutilizable
// ---------------------------------------------------------------------------
void FalloffEditorOpen(W3dFalloff* target, int px, int py, PopUpBase* previous) {
    if (!target) return;
    if (!falloffEditor) falloffEditor = new FalloffEditor();
    falloffEditor->Open(target, px, py);
    falloffEditor->previous = previous;
}

bool FalloffEditorActive(const W3dFalloff* target) {
    if (!falloffEditor || PopUpActive != falloffEditor) return false;
    return target ? (falloffEditor->target == target) : true;
}
void FalloffEditorOpenCurve(W3dFalloff* target, int px, int py, void* owner,
                           void (*change)(void*), void (*close)(void*)) {
    FalloffEditorOpen(target, px, py);
    if (!falloffEditor || !target) return;
    falloffEditor->curveOwner = owner;
    falloffEditor->curveChanged = change;
    falloffEditor->curveClosed = close;
}

void FalloffEditorOpenFrequency(W3dFalloff* target, int px, int py) {
    FalloffEditorOpen(target, px, py);
    if (!target) return;
    falloffEditor->frequency = true;
    falloffEditor->x = px;
    falloffEditor->y = py;
    falloffEditor->Reflow();
}
