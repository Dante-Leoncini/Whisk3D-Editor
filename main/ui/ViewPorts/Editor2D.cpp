#include "ViewPorts/TextEdit.h"
#include "ViewPorts/SpatialAnimation.h"
#include "ViewPorts/Editor2D.h"
#include "W3dColors.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropFloat.h"
#include "WhiskUI/Propieties/PropButtonRow.h"
#include "ViewPorts/ViewportDrawing.h"
#include "io/StripMedia.h"
#include "GeometryUI/GeometryUI.h"
#include "objects/Textures.h"        // Textures[0] = atlas de iconos (para la barra)
#include "w3dGraphics.h"             // w3dEngine (abstraccion grafica)
#include "WhiskUI/draw/glesdraw.h"   // W3dScreenHeight
#include "WhiskUI/theme/colors.h"    // ColorList / ColorID
#include "render/RayTracer.h"
#include "render/RenderOptions.h"    // g_redraw (render event-driven)
#include "PopUp/PopUpBase.h"         // PopUpActive (los popups modales tienen prioridad)
#include "objects/Objects.h"         // SceneCollection / ActiveObj (los UI viven en la escena)
#include "objects/W3dStrip.h"
#include "base/W3dInteractionState.h"
#include "animation/Animation.h"
#include "WhiskUI/objects/Text2D.h"          // el elemento de texto
#include "WhiskUI/objects/Image2D.h"         // el elemento de imagen (resize por puntos de agarre)
#include "WhiskUI/objects/Rect2D.h"          // el elemento rectangulo
#include "WhiskUI/objects/Container2D.h"     // el contenedor (rect invisible)
#include "WhiskUI/objects/Slice9.h"          // imagen con bordes fijos (guias de sus cortes)
#include "WhiskUI/io/Font2D.h"               // fuentes del editor 2D (atlas)
#include "Undo.h"                    // Ctrl+Z de los transforms/drags del editor 2D
#include "WhiskUI/text/W3dTextAtlas.h"
#include "W3dLang.h"                 // T()
#include "objects/ObjectMode.h"      // W3dDuplicateOne (duplicar la seleccion 2D)
#include "PopUp/ConfirmPopup.h"      // OpenConfirmDelete (X / menu Objeto)
#include "WhiskUI/draw/icons.h"      // IconType (boton del pivote)
#include "ViewPorts/TransformUI.h"   // UI compartida del transform (barra de info / numerico / tilde-cruz-ejes)
#include "ViewPorts/NumInput.h"      // entrada numerica compartida (NumInputActive/Reset)
#include "script/SimGame.h"          // SimActive(): solo alimentar los binds cuando el juego corre
#include "script/BindsGame.h"        // alimentar mapeo + posiciones resueltas -> areaSegura()/cajaUI()
#include <math.h>
#include <algorithm>
#include <vector>

namespace gfx = w3dEngine;

#include "WhiskUI/objects/UI.h"
#include "base/W3dNoNearFar.h"

// el tamano de la "ventana" que simula el lienzo: el del UI que se esta editando
// ("como el render" en vivo, o su tamano propio si esta en modo responsive).
static void CanvasSize(float* w, float* h) { UI2D_CanvasSize(w, h); }

// los 8 puntos de agarre de un rect: 0=arr-izq 1=arriba 2=arr-der 3=der 4=aba-der
// 5=abajo 6=aba-izq 7=izq (esquinas y centros de borde)
static void GrabPoints(float x0, float y0, float x1, float y1, float* px, float* py) {
    float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    px[0]=x0; py[0]=y0;  px[1]=cx; py[1]=y0;  px[2]=x1; py[2]=y0;  px[3]=x1; py[3]=cy;
    px[4]=x1; py[4]=y1;  px[5]=cx; py[5]=y1;  px[6]=x0; py[6]=y1;  px[7]=x0; py[7]=cy;
}

static void RotatePointFwd(float* px, float* py, float cx, float cy, float degrees);

// dibuja los 8 puntos (cuadraditos rellenos) sobre el rect, rotados con el elemento
// (rot alrededor de cx,cy). Asume estado de lineas 2D.
static void DrawGrabPoints(float x0, float y0, float x1, float y1, const float* col,
                                  float rot = 0.0f, float cx = 0.0f, float cy = 0.0f) {
    float hx[8], hy[8];
    GrabPoints(x0, y0, x1, y1, hx, hy);
    float r = 2.5f * (float)GlobalScale;   // "un punto mas grande": bien visible
    gfx::Color4f(col[0], col[1], col[2], 1.0f);
    for (int i = 0; i < 8; i++) {
        if (rot != 0.0f) RotatePointFwd(&hx[i], &hy[i], cx, cy, rot);
        float V[12] = { hx[i]-r,hy[i]-r, hx[i]+r,hy[i]-r, hx[i]+r,hy[i]+r,
                        hx[i]-r,hy[i]-r, hx[i]+r,hy[i]+r, hx[i]-r,hy[i]+r };
        gfx::VertexPointer2f(0, V);
        gfx::DrawTrianglesArray(6);
    }
}

// rota (px,py) alrededor de (cx,cy) 'grados' (Y hacia abajo: positivo = horario)
static void RotatePoint(float* px, float* py, float cx, float cy, float degrees) {
    RotatePointFwd(px, py, cx, cy, degrees);
}
static void RotatePointFwd(float* px, float* py, float cx, float cy, float degrees) {
    if (degrees == 0.0f) return;
    float rad = degrees * 0.01745329f;
    float c = cosf(rad), s = sinf(rad);
    float dx = *px - cx, dy = *py - cy;
    *px = cx + dx * c - dy * s;
    *py = cy + dx * s + dy * c;
}

// el layout del PADRE del elemento (si esta en filas/columnas su posicion no se edita)
static int LayoutOfParent(Object* o) {
    Object* p = o ? o->Parent : NULL;
    if (!p) return 0;
    if (p->getType() == ObjectType::ui) return ((UI*)p)->layoutChildren;
    if (UI2D_IsElement2D(p))           return ((Element2D*)p)->layoutChildren;
    return 0;
}

static bool CanTransformElement2D(Object* object) {
    return UI2D_IsElement2D(object) && LayoutOfParent(object) == 0;
}

static bool HasSelection2D(bool includeCanvas) {
    for (size_t i = 0; i < ObjSelects.size(); ++i) {
        Object* object = ObjSelects[i];
        if (object->select && (UI2D_IsElement2D(object) || (includeCanvas && object->getType() == ObjectType::ui))) return true;
    }
    return false;
}

// linea punteada 2D (guiones a mano: GLES no tiene stipple), como la del 3D/UV
static void DrawDashedLine(float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 2.0f) return;
    float ux = dx / len, uy = dy / len;
    const float stroke = 6.0f, hole = 5.0f, step = stroke + hole;
    float v[4 * 128];
    int n = 0;
    for (float t = 0.0f; t < len && n < 128; t += step) {
        float t2 = t + stroke; if (t2 > len) t2 = len;
        v[n*4+0] = ax + ux*t;  v[n*4+1] = ay + uy*t;
        v[n*4+2] = ax + ux*t2; v[n*4+3] = ay + uy*t2;
        n++;
    }
    gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray);
    SetColorID(ColorID::accent, 0.9f);
    gfx::LineWidth(1.0f);
    gfx::VertexPointer2f(0, v);
    gfx::DrawLines(n * 2);
}

// saca UN objeto de la seleccion (para el toggle con Shift+click)
static void Deselect2D(Object* o) {
    if (!o || !o->select) return;
    o->Deselect();
    if (ActiveObj == o) ActiveObj = ObjSelects.empty() ? NULL : ObjSelects.back();
}

static bool PositionOfMediaStrip(const UI2DPos& position) {
    return W3dStripIsImagePlane(position.obj) && W3dStripOf(position.obj);
}

static bool HitsElement(const UI2DPos& p, float x, float y) {
    if (x < p.cx0 || x > p.cx1 || y < p.cy0 || y > p.cy1) return false;
    const bool strip = PositionOfMediaStrip(p);
    const float margin = strip ? 0.0f : 4.0f;
    RotatePoint(&x, &y, p.sx, p.sy, -*UI2D_Rot2dOf(p.obj));
    return x >= p.bx0 - margin && x <= p.bx1 + margin && y >= p.by0 - margin && y <= p.by1 + margin;
}

Editor2D::Editor2D() {
    zoom = 1.0f; zoomInitialized = false;
    panX = 0.0f; panY = 0.0f;
    lastMx = 0; lastMy = 0;
    cursor2DX = 320.0f; cursor2DY = 240.0f;   // (se recentra solo hasta que lo coloques)
    cursorPlaced = false;
    pivotMode = transformPivot = Pivot2DMedian;
    orientation = Orient2DGlobal;
    showOverlays = showGizmo = true;
    showCursor = false;
    snap = touchTransform = false;
    transformAngle = scaleAngle = dragRotation = 0.0f;
    xform = 0; xformAxis = 0; xformMx = xformMy = 0;
    xformPivX = xformPivY = 0.0f;
    drag = 0; dragHandle = -1; dragObj = NULL;
    dragOrigW = dragOrigH = 0.0f; dragMx = dragMy = 0;
    dragStep = false;
    accumX = accumY = accumAng = 0.0f; accumFactor = 1.0f;
    actionFirstMov = false;
    moveAfterDuplicate = false;
    gameView = false;   // se entra con numpad 0 (o menu View); ver Editor2D.h
    lastFx = lastFy = 0.0f; lastEsc = 1.0f;
    lastCanvasW = lastCanvasH = 0.0f;
    BarCreate();   // el boton [0] de la barra (menu de tipo/split), como todos los viewports
    // botones de barra, cada uno con su ROL estable (BarRole2D): el dispatch (LayoutClickBar2D)
    // los busca por rol, NO por indice -> agregar/reordenar botones no rompe nada.
    Button* modeButton = new Button(T("Object"),IconType::object); modeButton->role=BR2D_Mode; modeButton->dropdown=true; BarButtons.push_back(modeButton);
    SpatialAnimationCreateBar(this);
    const int roles[] = { BR2D_Select, BR2D_Add, BR2D_Object, BR2D_View, BR2D_Overlays, BR2D_Pivot, BR2D_Orientation };
    const int icons[] = { IconType::selection, IconType::plus, IconType::object, IconType::monitor,
                          IconType::visible, IconType::pivotMedian, IconType::move };
    const char* labels[] = { "Select", "Add", "Object", "View", "Overlays", "Pivot", "Transform Orientation" };
    for (int i = 0; i < 7; ++i) {
        Button* button = new Button("", icons[i]);
        button->role = roles[i];
        button->help = labels[i];
        button->dropdown = true;
        BarButtons.push_back(button);
    }

    ToolbarCreateTransform2D(ToolButtons);
    SpatialAnimationCreateToolbar(this);
    const int toolRoles[] = { TBR_2DUndo, TBR_2DRedo, TBR_2DHist, TBR_2DHist+1, TBR_2DHist+2,
                              TBR_2DSnap, TBR_2DOrientation, TBR_2DDuplicate, TBR_2DDelete };
    const int toolIcons[] = { IconType::undo, IconType::redo, IconType::move, IconType::rotate, IconType::scale,
                              IconType::snap, IconType::move, IconType::copy, IconType::trash };
    const char* toolLabels[] = { "Undo", "Redo", "Move", "Rotate", "Scale", "Snap", "Transform Orientation",
                                 "Duplicate Objects", "Delete" };
    for (size_t i = 0; i < sizeof(toolRoles) / sizeof(toolRoles[0]); ++i) {
        Button* button = new Button("", toolIcons[i]);
        button->role = toolRoles[i];
        button->help = toolLabels[i];
        button->centered = true;
        button->dropdown = button->role == TBR_2DOrientation;
        button->square = !button->dropdown;
        ToolButtons.push_back(button);
    }
}

// ---- TOOLBAR inferior (compartida): historial G/R/S por editor ----
// MRU PROPIO del Editor 2D (compartido entre todos los viewports 2D, como el del 3D por modo).
static std::vector<int> gToolHist2D;
static std::vector<int>& Toolbar2DHist(){
    if (gToolHist2D.empty()){ gToolHist2D.push_back(TBMove); gToolHist2D.push_back(TBRotate); gToolHist2D.push_back(TBScale); }
    return gToolHist2D;
}

// oculta en VISTA DE JUEGO y durante el PLAY del juego (preview limpio, como la del 3D)
bool Editor2D::ToolbarVisible() const {
    extern bool SimActive();
    extern bool AnimIsGame; // animation/Animation.cpp: la anim activa es un "juego"
    if (gameView) return false;
    if (AnimIsGame && SimActive()) return false;
    return true;
}

static const char* OrientationLabel2D(int orientation) {
    return T(orientation == Orient2DLocal ? "Local" : orientation == Orient2DView ? "View" : "Global");
}

void Editor2D::ToolbarSync(){
    if(SpatialAnimationToolbarSync(this))return;
    bool canTransform = false;
    if (!xform) {
        for (size_t i = 0; i < ObjSelects.size() && !canTransform; ++i) {
            Object* object = ObjSelects[i];
            canTransform = object->select && CanTransformElement2D(object);
        }
    }
    const std::vector<int>& history = Toolbar2DHist();
    for (size_t i = 0; i < ToolButtons.size(); ++i) {
        Button* button = ToolButtons[i];
        const int role = button->role, index = role - TBR_2DHist;
        if (index >= 0 && index < (int)history.size()) {
            button->visible = !xform && canTransform;
            button->icon = ToolbarActionIcon(history[index]);
            button->help = history[index] == TBMove ? "Move" : history[index] == TBRotate ? "Rotate" : "Scale";
        } else if (role == TBR_2DDelete || role == TBR_2DDuplicate) {
            button->visible = !xform && HasSelection2D(role == TBR_2DDelete);
        } else if (role == TBR_2DUndo || role == TBR_2DRedo) {
            button->visible = !xform;
            const bool enabled = role == TBR_2DUndo ? UndoHasSomething() : UndoHasRedo();
            button->textColor = enabled ? NULL : ColorList[ColorID::grayUI];
        } else if (role == TBR_2DSnap || role == TBR_2DOrientation) {
            button->visible = role == TBR_2DSnap ? xform != 2 : xform == 1 || xform == 3;
            if (role == TBR_2DSnap) {
                button->tint = snap ? TbGreenBg() : NULL;
                button->textColor = snap ? ColorList[ColorID::accent] : NULL;
            } else button->text = OrientationLabel2D(orientation);
        }
    }
    ToolbarSyncTransform2D(ToolButtons, xform != 0, xform == 2 ? -1 : xformAxis);
}

void Editor2D::ToolbarActionRole(int role){
    if(SpatialAnimationToolbarAction(this,role))return;
    if (role == TBR_2DUndo || role == TBR_2DRedo) {
        if (role == TBR_2DUndo) UndoUndo();
        else UndoRedo();
        extern void RebindMaterialMeshPart();
        RebindMaterialMeshPart();
        g_redraw = true;
        return;
    }
    if (role == TBR_2DDelete) { Editor2DDeleteSelection(); return; }
    if (role == TBR_2DDuplicate) { Editor2DDuplicateSelection(this); return; }
    if (role == TBR_2DSnap) {
        snap = !snap;
        if (drag) ApplyDrag(lastMx, lastMy);
        else ApplyXform2D(lastMx, lastMy);
        g_redraw = true;
        return;
    }
    if (role == TBR_2DOrientation) {
        if (Button* button = BarRoleBtn(ToolButtons, role)) LayoutMenuOrientation2D(this, button->sx, button->sy, true);
        return;
    }
    if (xform) { ToolbarActionTransform2D(this, role); return; }
    const int index = role - TBR_2DHist;
    const std::vector<int>& history = Toolbar2DHist();
    if (index < 0 || index >= (int)history.size()) return;
    const int id = history[index];
    StartXform2D(id == TBMove ? 1 : id == TBRotate ? 2 : 3);
}

static void CloseEditor2DRedo(Editor2D* editor);

Editor2D::~Editor2D() {
    CloseEditor2DRedo(this);
    UI2D_OverrideWindowRemove(this);   // no dejar un override colgado de un viewport muerto
}

// VISTA DE JUEGO: el LIENZO del juego es el rect util de ESTE viewport (viewport menos su
// barra), como la ventana real del runtime en la rama sameAsRender de w3drun ("el editor 2D
// ES el verdadero render para un juego"). Se materializa con el override de UI2D_WindowSize,
// asi el DIBUJO (CanvasSize/ParamsCanvas), el INPUT (SimJuego MapToGame), los BINDS
// (screen()/posPx/cajaUI leen UI2D_CanvasSize) y Properties ven TODOS el mismo lienzo.
// Se re-fija en cada Render (sigue los resize del viewport) y al alimentar input; se limpia al
// salir del modo. Con la UI de tamano FIJO (sameAsRender=false) NO hay override: ese lienzo
// fijo se letterboxea en el viewport, que ya era el comportamiento correcto.
void Editor2D::UpdateOverrideCanvas() {
    UI* u = UI2D_EditorUI();
    bool dynamic = (!u || u->sameAsRender);   // sin UI en escena el lienzo tambien es "de ventana"
    if (gameView && dynamic) {
        int uy, uh; UsefulRect(&uy, &uh);
        UI2D_OverrideWindow(this, (float)width, (float)uh);
    } else {
        UI2D_OverrideWindowRemove(this);
    }
}

void Editor2D::Resize(int newW, int newH) {
    ViewportBase::Resize(newW, newH);
    ResizeBorder(newW, newH); // el borde sigue el tamano (como Outliner/Properties)
}

// el rect UTIL del viewport: todo MENOS su barra de menu, en coords LOCALES (0 = borde de
// arriba del viewport). OJO: BarTopOffset() NO alcanza, devuelve 0 cuando la barra esta ABAJO
// y esa barra igual tapa el lienzo (se dibuja despues del contenido).
void Editor2D::UsefulRect(int* uy, int* uh) const {
    int arri = 0, abaj = 0;
    if (barCard) { if (barDown) abaj = BarHeight(); else arri = BarHeight(); }
    int h = height - arri - abaj; if (h < 1) h = 1;
    *uy = arri; *uh = h;
}

// centro del marco en pantalla (cx,cy) y escala s (pixeles de viewport por pixel de lienzo).
// La escala es el ZOOM directo: cambiar el tamano del lienzo o de un elemento NO re-escala
// la vista (antes se auto-ajustaba y arrastrar un borde hacia un desastre).
// UNICO punto de verdad del mapeo: la VISTA DE JUEGO se resuelve entera aca (Render, el
// hit-test, los drags, el encuadre y el toque del Play salen todos de estos tres valores).
void Editor2D::ParamsCanvas(float& cx, float& cy, float& s) const {
    if (gameView) {
        // VISTA DE JUEGO: el lienzo ENCAJADO (letterbox) y centrado en el rect util, sin
        // zoom ni paneo. Es la MISMA cuenta que hace el runtime en W3dGameRender
        // (libs/Whisk3DCore/game/w3drun.cpp) con la ventana real: esc = min(ancho/lw, alto/lh).
        // Con la UI "igual que el render" el override de UpdateOverrideCanvas hace que
        // CanvasSize devuelva justo el rect util -> esta cuenta degenera a esc=1 y el lienzo
        // LLENA el viewport (la rama sameAsRender de w3drun). Con la UI de tamano FIJO no hay
        // override y esta misma cuenta hace el letterbox de siempre (tambien igual que w3drun).
        // OJO: la escala puede no ser entera, o sea que se pierde el pixel-perfect de la fuente
        // pixel. Es CORRECTO: en el dispositivo tampoco es entera (no es un bug de la fuente).
        int uy, uh; UsefulRect(&uy, &uh);
        float lw, lh; CanvasSize(&lw, &lh);
        if (lw < 1.0f) lw = 1.0f;
        if (lh < 1.0f) lh = 1.0f;
        float e = (float)width / lw;
        float ey = (float)uh / lh;
        if (ey < e) e = ey;
        if (e < 0.0001f) e = 0.0001f;
        cx = width * 0.5f;
        cy = (float)uy + uh * 0.5f;
        s  = e;
        return;
    }
    const int top = BarTopOffset();
    int ch = height - top; if (ch < 1) ch = 1;
    cx = width * 0.5f + panX;
    cy = top + ch * 0.5f + panY;
    s  = zoom;
}

void Editor2D::UpdateCanvasMapping() {
    CanvasSize(&lastCanvasW, &lastCanvasH);
    // primer render: zoom 1:1 (PIXEL-PERFECT: un px del lienzo = un px de pantalla; la
    // fuente pixel y los bordes se ven EXACTOS). Solo si el lienzo no entra, el fit.
    if (!zoomInitialized && lastCanvasH > 0.0f) {
        int ch = height - BarTopOffset(); if (ch < 1) ch = 1;
        zoom = 1.0f;
        if (lastCanvasH > ch * 0.95f || lastCanvasW > width * 0.95f)
            zoom = ch * 0.8f / lastCanvasH;
        zoomInitialized = true;
    }
    float cx, cy, s;
    ParamsCanvas(cx, cy, s);
    lastEsc = s;
    // esquina superior izquierda del marco en pantalla (el lienzo va de 0,0 a ancho,alto del UI)
    lastFx = cx - lastCanvasW * 0.5f * s;
    lastFy = cy - lastCanvasH * 0.5f * s;
}

void Editor2D::Render() {
    // VISTA DE JUEGO: (re)fijar el override del lienzo ANTES de leer CanvasSize/ParamsCanvas
    // (cada frame: sigue los resize del viewport y los cambios de sameAsRender en caliente)
    const ViewportBase* gameViewport = SimActive() ? SimGameViewport() : NULL;
    const bool publish = !gameViewport || gameViewport == this;
    if (publish) UpdateOverrideCanvas();
    UI2D_OverrideWindowScope window;
    if (!publish) UpdateOverrideCanvas();
    // VISTA DE JUEGO (numpad 0): preview limpio. 'chrome' apaga TODOS los adornos de edicion
    // (marco, guias, bordes de seleccion, origenes, puntos de agarre, cursor 2D).
    const bool chrome = !gameView && showOverlays;
    int usefulY, usefulH; UsefulRect(&usefulY, &usefulH);

    const int glY = BeginViewport2D(*this);
    gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray);
    // en VISTA DE JUEGO el contenido se recorta al rect UTIL: nada se mete debajo de la barra
    // de menu (el Clear de arriba ya pinto el viewport ENTERO con el fondo)
    if (gameView)
        gfx::Scissor(x, glY + (height - usefulY - usefulH), width, usefulH);

    UpdateCanvasMapping();
    const float CANVAS_W = lastCanvasW, CANVAS_H = lastCanvasH;
    const float fx = lastFx, fy = lastFy, s = lastEsc;
    // el cursor 2D arranca en el centro de la ventana (y sigue su tamano hasta que lo coloques)
    if (!cursorPlaced) { cursor2DX = CANVAS_W * 0.5f; cursor2DY = CANVAS_H * 0.5f; }

    // ---- la "pantalla": interior del color de las tarjetas, el resto queda del fondo ----
    const float fx1 = fx + CANVAS_W * s;
    const float fy1 = fy + CANVAS_H * s;
    // VISTA DE JUEGO: PASSEPARTOUT. Lo que sobra del rect util alrededor del lienzo se pinta
    // oscuro (las bandas del letterbox, como en el dispositivo) para que se vea DONDE termina
    // la pantalla del juego y que el modo esta activo.
    if (gameView) {
        float uy0 = (float)usefulY, uy1 = (float)(usefulY + usefulH);
        float Q[12] = { 0,uy0, (float)width,uy0, (float)width,uy1,
                        0,uy0, (float)width,uy1, 0,uy1 };
        gfx::Color4f(0.04f, 0.04f, 0.05f, 1.0f);
        gfx::VertexPointer2f(0, Q);
        gfx::DrawTrianglesArray(6);
    }
    { const float* g = ColorList[(int)ColorID::gray];
      float Q[12] = { fx,fy, fx1,fy, fx1,fy1,  fx,fy, fx1,fy1, fx,fy1 };
      // en vista de juego el fondo del lienzo es NEGRO: el mismo clear que hace el runtime
      if (gameView) gfx::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
      else            gfx::Color4f(g[0], g[1], g[2], 1.0f);
      gfx::VertexPointer2f(0, Q);
      gfx::DrawTrianglesArray(6);
    }
    if (chrome) {
        const float frame[] = {
            fx,  fy,   fx1, fy,      // arriba
            fx1, fy,   fx1, fy1,     // derecha
            fx1, fy1,  fx,  fy1,     // abajo
            fx,  fy1,  fx,  fy       // izquierda
        };
        gfx::LineWidth(2.0f);
        gfx::Color4f(0.85f, 0.85f, 0.88f, 1.0f);
        gfx::VertexPointer2f(0, frame);
        gfx::DrawLines(8);
        // linea de "mitad de pantalla" (referencia para centrar HUDs), bien tenue
        const float half[] = { fx, (fy + fy1) * 0.5f, fx1, (fy + fy1) * 0.5f,
                                (fx + fx1) * 0.5f, fy, (fx + fx1) * 0.5f, fy1 };
        gfx::LineWidth(1.0f);
        gfx::Color4f(0.38f, 0.38f, 0.42f, 1.0f);
        gfx::VertexPointer2f(0, half);
        gfx::DrawLines(4);
    }

    // ---- linea del PADDING: el area REAL donde se enganchan bordes/esquinas de los hijos
    //      (mas transparente; solo cuando el UI esta seleccionado) ----
    { UI* uped = chrome ? UI2D_EditorUI() : NULL;
      if (uped && (uped->padLeft > 0.0f || uped->padRight > 0.0f || uped->padArr > 0.0f ||
                   uped->padBottom > 0.0f) && (uped->select || ActiveObj == (Object*)uped)) {
          float lower = ((CANVAS_W < CANVAS_H) ? CANVAS_W : CANVAS_H) * s;
          float f = uped->padGapPx ? s : lower;
          float px0 = fx + uped->padLeft * f, py0 = fy + uped->padArr * f;
          float px1 = fx1 - uped->padRight * f, py1 = fy1 - uped->padBottom * f;
          if (px1 > px0 && py1 > py0) {
              float P[16] = { px0,py0, px1,py0,  px1,py0, px1,py1,
                              px1,py1, px0,py1,  px0,py1, px0,py0 };
              gfx::Enable(gfx::Blend); gfx::BlendAlpha();
              gfx::LineWidth(1.0f);
              gfx::Color4f(0.85f, 0.85f, 0.88f, 0.35f);
              gfx::VertexPointer2f(0, P);
              gfx::DrawLines(8);
          }
      } }

    // ---- la INTERFAZ (mismo dibujador que el viewport 3D), sobre el marco del lienzo ----
    positions.clear();
    // el overflow recorta con scissor absoluto. En VISTA DE JUEGO el recorte de arranque es el
    // rect UTIL (sin la barra), asi un elemento que se sale del lienzo no invade la barra.
    if (gameView) {
        float clip[4] = { 0.0f, (float)usefulY, (float)width, (float)(usefulY + usefulH) };
        UI2D_BaseClip(x, y, width, height, clip);
    } else {
        UI2D_BaseClip(x, y, width, height);
    }
    UI2D_DrawOverlay(fx, fy, CANVAS_W * s, CANVAS_H * s, s, &positions, false, true);
    if (!AnimIsGame)
        positions.erase(std::remove_if(positions.begin(), positions.end(), PositionOfMediaStrip), positions.end());
    W3dStripDrawComposite(fx, fy, CANVAS_W * s, CANVAS_H * s, gameView ? NULL : &positions);

    if (publish) PublishGameMapping();

    // estado de lineas de nuevo (el texto deja mezcla premultiplicada y textura prendida)
    gfx::Disable(gfx::Texture2D);
    gfx::DisableArray(gfx::TexCoordArray);
    gfx::EnableArray(gfx::VertexArray);
    gfx::Enable(gfx::Blend); gfx::BlendAlpha();

    // ---- VISTA DE JUEGO: borde DISCRETO del lienzo (donde termina la pantalla del juego).
    //      Va DESPUES del contenido (sino la UI lo tapa) y con el color accent tenue: es la
    //      unica marca del modo dentro del lienzo, junto con el boton [4] en verde. ----
    if (gameView) {
        const float* ac = ColorList[(int)ColorID::accent];
        const float borderVJ[] = { fx,fy, fx1,fy,   fx1,fy, fx1,fy1,
                                  fx1,fy1, fx,fy1, fx,fy1, fx,fy };
        gfx::LineWidth(1.0f);
        gfx::Color4f(ac[0], ac[1], ac[2], 0.5f);
        gfx::VertexPointer2f(0, borderVJ);
        gfx::DrawLines(8);
    }

    // ---- BORDE de seleccion (el rect del texto) + ORIGEN con el sprite origin.png ----
    // (en VISTA DE JUEGO no va NADA de esto: el modo muestra el juego, no la edicion)
    for (size_t i = 0; chrome && i < positions.size(); i++) {
        Object* o = positions[i].obj;
        if (!o->select) continue;
        const UI2DPos& P = positions[i];
        const float* col = ColorList[(int)((o == ActiveObj) ? ColorID::accent : ColorID::accentDark)];
        // borde alrededor del elemento; ROTA con el (las 4 esquinas giradas alrededor del origen)
        const float m = PositionOfMediaStrip(P) ? 0.0f : 4.0f;
        float rotB = *UI2D_Rot2dOf(o);
        float ex[4] = { P.bx0 - m, P.bx1 + m, P.bx1 + m, P.bx0 - m };
        float ey[4] = { P.by0 - m, P.by0 - m, P.by1 + m, P.by1 + m };
        for (int k = 0; k < 4; k++) RotatePoint(&ex[k], &ey[k], P.sx, P.sy, rotB);
        float B[16] = { ex[0],ey[0], ex[1],ey[1],  ex[1],ey[1], ex[2],ey[2],
                        ex[2],ey[2], ex[3],ey[3],  ex[3],ey[3], ex[0],ey[0] };
        gfx::LineWidth(1.0f);
        gfx::Color4f(col[0], col[1], col[2], 1.0f);
        gfx::VertexPointer2f(0, B);
        gfx::DrawLines(8);
    }
    // el ORIGEN: el mismo sprite (origin.png) que usa el viewport 3D, tenido con el color de seleccion
    if (chrome && Textures.size() > 1 && Textures[1]) {
        gfx::Enable(gfx::Texture2D);
        gfx::EnableArray(gfx::TexCoordArray);
        gfx::BindTexture(Textures[1]->iID);
        gfx::TexFilter(false);
        for (size_t i = 0; i < positions.size(); i++) {
            Object* o = positions[i].obj;
            if (!o->select) continue;
            const float* col = ColorList[(int)((o == ActiveObj) ? ColorID::accent : ColorID::accentDark)];
            float px = positions[i].sx, py = positions[i].sy;
            float r = 4.0f * (float)GlobalScale;
            float V[12] = { px-r,py-r, px+r,py-r, px+r,py+r,  px-r,py-r, px+r,py+r, px-r,py+r };
            float U[12] = { 0,0, 1,0, 1,1,  0,0, 1,1, 0,1 };
            gfx::Color4f(col[0], col[1], col[2], 1.0f);
            gfx::VertexPointer2f(0, V);
            gfx::TexCoordPointer2f(0, U);
            gfx::DrawTrianglesArray(6);
        }
        gfx::Disable(gfx::Texture2D);
        gfx::DisableArray(gfx::TexCoordArray);
    }

    // ---- PUNTOS DE AGARRE: el elemento activo con rect (imagen/rectangulo) se
    //      redimensiona por esquinas/bordes ----
    { float *ew, *eh;
      if (chrome && ActiveObj && ActiveObj->select && CanTransformElement2D(ActiveObj) && UI2D_ElemSize(ActiveObj, &ew, &eh)) {
        for (size_t i = 0; i < positions.size(); i++) {
            if (positions[i].obj != ActiveObj) continue;
            const UI2DPos& P = positions[i];
            DrawGrabPoints(P.bx0, P.by0, P.bx1, P.by1,
                                  ColorList[(int)ColorID::accent],
                                  *UI2D_Rot2dOf(ActiveObj), P.sx, P.sy);
            break;
        }
      } }
    // en modo RESPONSIVE el marco del lienzo tambien se agarra (probar otra pantalla al vuelo)
    { UI* ued = chrome ? UI2D_EditorUI() : NULL;
      if (ued && ued->select && !ued->sameAsRender)
          DrawGrabPoints(fx, fy, fx1, fy1, ColorList[(int)ColorID::white]); }

    // ---- GUIAS del SLICE9 activo: donde caen sus cortes (los bordes dibujados) ----
    if (chrome && ActiveObj && ActiveObj->select && ActiveObj->getType() == ObjectType::slice9) {
        for (size_t i = 0; i < positions.size(); i++) {
            if (positions[i].obj != ActiveObj) continue;
            const UI2DPos& P = positions[i];
            float dX, dY;
            UI2D_CutsSlice9((Slice9*)ActiveObj, P.bx0, P.by0, P.bx1, P.by1,
                              UI2D_ScaleGlobalOf(ActiveObj), &dX, &dY);
            DrawDashedLine(P.bx0 + dX, P.by0, P.bx0 + dX, P.by1);   // corte izquierdo
            DrawDashedLine(P.bx1 - dX, P.by0, P.bx1 - dX, P.by1);   // derecho
            DrawDashedLine(P.bx0, P.by0 + dY, P.bx1, P.by0 + dY);   // superior
            DrawDashedLine(P.bx0, P.by1 - dY, P.bx1, P.by1 - dY);   // inferior
            break;
        }
    }

    // ---- ROTAR/ESCALAR: linea punteada del pivote al mouse (como el 3D y el UV) ----
    if (chrome && xformAxis && (xform == 1 || xform == 3)) {
        float ax = xformAxis == 1 ? 1.0f : 0.0f, ay = xformAxis == 2 ? 1.0f : 0.0f;
        RotatePoint(&ax, &ay, 0, 0, TransformAxisAngle() * 57.2957795f);
        const float span = (float)(width + height);
        const float line[] = { xformPivX - ax * span, xformPivY - ay * span,
                               xformPivX + ax * span, xformPivY + ay * span };
        gfx::Color4fv(W3dColors[xformAxis == 1 ? W3dColor_ColorTransformX : W3dColor_ColorTransformY]);
        gfx::LineWidth((float)GlobalScale);
        gfx::VertexPointer2f(0, line);
        gfx::DrawLines(2);
        gfx::LineWidth(1);
    } else if (chrome && (xform == 2 || xform == 3))
        DrawDashedLine(xformPivX, xformPivY, (float)(lastMx - x), (float)(lastMy - y));

    // ---- PIVOTE (centro de rotacion): SOLO mientras rotas con R (sino ensucia la vista) ----
    if (chrome && xform == 2) {
        float pvx = xformPivX, pvy = xformPivY;
        float r = 7.0f;
        float C[8] = { pvx-r,pvy, pvx+r,pvy, pvx,pvy-r, pvx,pvy+r };
        gfx::LineWidth(2.0f);
        gfx::Color4f(1.0f, 0.75f, 0.15f, 1.0f);   // naranja: centro de rotacion
        gfx::VertexPointer2f(0, C);
        gfx::DrawLines(4);
    }

    // ---- CURSOR 2D ----
    if (chrome && showCursor)
        W3dDrawCursor2D(fx + cursor2DX * s, fy + cursor2DY * s);

    // el GIZMO 2D sobre los elementos elegidos (no en la vista de juego ni jugando: ver Gizmo2DPivot)
    if (chrome && SpatialAnimationMode(this)) SpatialAnimationRender(this);
    if (chrome) {
        if(TextEditBuffer(this)) TextEditDraw(this);
        else Gizmo2DRender(this);
    }

    // Shift+D: las copias recien ahora tienen posicion resuelta -> arrancar el mover
    if (moveAfterDuplicate) {
        moveAfterDuplicate = false;
        StartXform2D(1);
    }

    if(Button* b=BarRoleBtn(BarButtons,BR2D_Mode)){b->text=T(SpatialAnimationMode(this)?"Animation":"Object");b->icon=SpatialAnimationMode(this)?IconType::interp_bezier:IconType::object;}
    if(TextEditBuffer(this)) {
        Button* mode=BarRoleBtn(BarButtons,BR2D_Mode);
        if(mode){ mode->text=T("Editing");mode->icon=IconType::textLetter; }
    }
    SpatialAnimationBarSync(this, !gameView);
    for(size_t i=0;i<BarButtons.size();++i){Button* b=BarButtons[i];if(b->role==BR2D_Add||b->role==BR2D_Object||b->role==BR2D_Select||b->role==BR2D_Pivot||b->role==BR2D_Orientation)b->visible=!SpatialAnimationMode(this);}
    // el boton View (el del monitor) se pone VERDE mientras la VISTA DE JUEGO esta
    // activa: sin marco ni guias, sino es facil confundir el modo con "se rompio el zoom"
    { Button* bView = BarRoleBtn(BarButtons, BR2D_View);
      if (bView) bView->textColor = gameView ? ColorList[(int)ColorID::accent] : NULL; }
    if (Button* pivot = BarRoleBtn(BarButtons, BR2D_Pivot)) {
        const int icons[] = { IconType::pivotMedian, IconType::pivotActive, IconType::pivotCursor,
                              IconType::pivotIndividual, IconType::pivotActive };
        pivot->icon = icons[pivotMode];
    }
    if (Button* overlay = BarRoleBtn(BarButtons, BR2D_Overlays))
        overlay->icon = showOverlays ? IconType::visible : IconType::hidden;

    gfx::Disable(gfx::ScissorTest);
    // RenderBar/DrawBorders dibujan quads texturizados (iconos del atlas): dejarles el estado
    // prendido y RE-BINDEAR el atlas (mismo cuidado que el UV editor).
    gfx::Enable(gfx::Texture2D);
    gfx::Enable(gfx::Blend); gfx::BlendAlpha();
    gfx::EnableArray(gfx::VertexArray);
    gfx::EnableArray(gfx::TexCoordArray);
    gfx::DisableArray(gfx::ColorArray);
    gfx::DisableArray(gfx::NormalArray);
    if (!Textures.empty() && Textures[0]) gfx::BindTexture(Textures[0]->iID);
    // durante un G/R/S propio la barra de menu se vuelve barra de INFO (operacion + eje +
    // delta en px de lienzo), igual que el 3D. El dibujo es el compartido de TransformUI.
    if (SpatialAnimationMoving(this)) RenderBarInfo(SpatialAnimationText(this));
    else if (xform) RenderBarInfo(XformTextBar());
    else RenderBar();
    RenderToolbar();   // toolbar inferior compartida (Move/Rotate/Scale; tilde/cruz/X/Y en transform)
    DrawBorders(this); // borde del viewport (verde si es el activo)
}

// ---- TRANSFORM 2D (G mover / R rotar, con X/Y para restringir el eje) -----------------------

// la posicion RESUELTA en pantalla de un objeto (del ultimo Render); true si estaba
static bool PosResolved(const std::vector<UI2DPos>& v, Object* o, float* sx, float* sy) {
    for (size_t i = 0; i < v.size(); i++)
        if (v[i].obj == o) { *sx = v[i].sx; *sy = v[i].sy; return true; }
    return false;
}

void Editor2D::PivotInScreen(float* px, float* py) {
    if (pivotMode == Pivot2DCursor) {
        *px = lastFx + cursor2DX * lastEsc;
        *py = lastFy + cursor2DY * lastEsc;
        return;
    }
    if ((pivotMode == Pivot2DActive || pivotMode == Pivot2DIndividual) && ActiveObj && ActiveObj->select) {   // elemento activo
        if (PosResolved(positions, ActiveObj, px, py)) return;
    }
    // centro (mediana) de la seleccion
    float sx = 0, sy = 0; int n = 0;
    for (size_t i = 0; i < positions.size(); i++)
        if (positions[i].obj->select && LayoutOfParent(positions[i].obj) == 0) {
            sx += positions[i].sx; sy += positions[i].sy; n++;
        }
    if (n) { *px = sx / n; *py = sy / n; }
    else   { *px = lastFx; *py = lastFy; }
}

float Editor2D::Gizmo2DAngle(int mode) const {
    if (mode != GizmoModeScale && orientation != Orient2DLocal) return 0.0f;
    const float* angle = NULL;
    for (size_t i = 0; i < positions.size(); ++i) {
        Object* object = positions[i].obj;
        if (!object->select || LayoutOfParent(object) != 0) continue;
        if (!angle || object == ActiveObj) angle = UI2D_Rot2dOf(object);
    }
    return angle ? *angle * 0.0174532925f : 0.0f;
}

float Editor2D::TransformAxisAngle() const {
    if (xform == 3) return scaleAngle;
    return transformAngle;
}

void Editor2D::SetOrientation(int value) {
    orientation = value;
    transformAngle = Gizmo2DAngle(GizmoModeMove);
    if (xform) {
        float exact;
        if (NumInputActive() && NumInputValue(exact)) XformNumValue(exact);
        else ApplyXform2D(lastMx, lastMy);
    }
    g_redraw = true;
}

void Editor2D::StartXform2D(int mode) {
    if (xform || drag) return;
    CloseEditor2DRedo(this);
    xformSerials.clear();
    xformObjs.clear(); xformOrig.clear(); xformRotOrig.clear(); resolvedXform.clear();
    xformOrigSize.clear(); xformOrigSize2.clear();
    for (size_t i = 0; i < positions.size(); i++) {
        Object* o = positions[i].obj;
        if (!o->select || !CanTransformElement2D(o)) continue;
        xformObjs.push_back(o);
        xformSerials.push_back(o->serial);
        xformOrig.push_back(o->pos);
        xformRotOrig.push_back(*UI2D_Rot2dOf(o));
        float *ew, *eh;
        if (UI2D_ElemSize(o, &ew, &eh)) {
            xformOrigSize.push_back(*ew);
            xformOrigSize2.push_back(*eh);
        } else {
            xformOrigSize.push_back(((Text2D*)o)->size);
            xformOrigSize2.push_back(0.0f);
        }
        resolvedXform.push_back(positions[i]);
    }
    if (xformObjs.empty()) return;                 // nada 2D seleccionado
    UndoTransformStart();   // Ctrl+Z: snapshot previo (se pushea al confirmar)
    // historial MRU de la toolbar del 2D: teclado (G/R/S), menu Object y toolbar, mismo historial
    ToolbarMRU(Toolbar2DHist(), (mode == 1) ? TBMove : (mode == 2) ? TBRotate : TBScale);
    xform = mode; xformAxis = 0;
    barFocusIndex = toolFocus = -1;
    transformAngle = Gizmo2DAngle(GizmoModeMove);
    scaleAngle = Gizmo2DAngle(GizmoModeScale);
    transformPivot = pivotMode;
    touchTransform = false;
    xformMx = lastMx; xformMy = lastMy;
    accumX = accumY = accumAng = 0.0f; accumFactor = 1.0f;
    actionFirstMov = true;   // el 1er motion no suma (lastMx puede venir viejo de un menu)
    PivotInScreen(&xformPivX, &xformPivY);
    NumInputReset();          // sin restos de una entrada numerica anterior
    g_redraw = true;
}

// El delta de pantalla se convierte a la unidad de posicion del padre.
static void OffsetPosition(const UI2DPos& bounds, const Vector3& origin, float dx, float dy) {
    bounds.obj->pos.x = origin.x + dx / (bounds.refW > 0.0f ? bounds.refW : 1.0f);
    bounds.obj->pos.y = origin.y + dy / (bounds.refH > 0.0f ? bounds.refH : 1.0f);
}

static float SnapPixel(float value, float pixelsPerUnit) {
    return floorf(value / pixelsPerUnit + 0.5f) * pixelsPerUnit;
}

void Editor2D::MoveDelta(float& dx, float& dy) const {
    dx = accumX;
    dy = accumY;
    const float degrees = transformAngle * 57.2957795f;
    RotatePoint(&dx, &dy, 0, 0, -degrees);
    if (xformAxis == 1) dy = 0;
    if (xformAxis == 2) dx = 0;
    if (snap && !NumInputActive() && lastEsc > 0) {
        dx = SnapPixel(dx, lastEsc);
        dy = SnapPixel(dy, lastEsc);
    }
}

void Editor2D::ScaleFactors(float& fx, float& fy) const {
    fx = xformAxis == 2 ? 1.0f : (std::max)(0.01f, accumFactor);
    fy = xformAxis == 1 ? 1.0f : (std::max)(0.01f, accumFactor);
    if (!snap || NumInputActive() || resolvedXform.empty() || lastEsc <= 0) return;
    const UI2DPos& bounds = resolvedXform.front();
    const float w = bounds.bx1 - bounds.bx0, h = bounds.by1 - bounds.by0;
    if (xformAxis != 2 && w > 0) fx = (std::max)(0.01f, SnapPixel(fx * w, lastEsc) / w);
    if (xformAxis == 2 && h > 0) fy = (std::max)(0.01f, SnapPixel(fy * h, lastEsc) / h);
    if (!xformAxis) fy = fx;
}

void Editor2D::ApplyScale(float fx, float fy) {
    const float degrees = transformAngle * 57.2957795f;
    for (size_t i = 0; i < xformObjs.size(); ++i) {
        const UI2DPos& bounds = resolvedXform[i];
        float *width, *height;
        if (UI2D_ElemSize(bounds.obj, &width, &height)) {
            *width = xformOrigSize[i] * fx;
            *height = xformOrigSize2[i] * fy;
        } else {
            static_cast<Text2D*>(bounds.obj)->size = xformOrigSize[i] * (fx != 1.0f ? fx : fy);
        }
        float dx = 0.0f, dy = 0.0f;
        if (transformPivot != Pivot2DIndividual) {
            dx = bounds.sx - xformPivX;
            dy = bounds.sy - xformPivY;
            RotatePoint(&dx, &dy, 0, 0, -degrees);
            dx *= fx - 1.0f;
            dy *= fy - 1.0f;
            RotatePoint(&dx, &dy, 0, 0, degrees);
        }
        OffsetPosition(bounds, xformOrig[i], dx, dy);
    }
}

static void InvalidateStripTransform() {
    RTInvalidate();
    g_redraw = true;
}

void Editor2D::ApplyXform2D(int mx, int my) {
    (void)mx; (void)my;
    if (!xform) return;
    if (xform == 1) {
        float dx, dy;
        MoveDelta(dx, dy);
        RotatePoint(&dx, &dy, 0, 0, transformAngle * 57.2957795f);
        for (size_t i = 0; i < xformObjs.size(); ++i)
            OffsetPosition(resolvedXform[i], xformOrig[i], dx, dy);
    } else if (xform == 2) {
        const float angle = accumAng * 57.2957795f;
        for (size_t i = 0; i < xformObjs.size(); ++i) {
            const UI2DPos& bounds = resolvedXform[i];
            *UI2D_Rot2dOf(bounds.obj) = xformRotOrig[i] + angle;
            float px = bounds.sx, py = bounds.sy;
            if (transformPivot != Pivot2DIndividual)
                RotatePoint(&px, &py, xformPivX, xformPivY, angle);
            OffsetPosition(bounds, xformOrig[i], px - bounds.sx, py - bounds.sy);
        }
    } else {
        float fx, fy; ScaleFactors(fx, fy);
        ApplyScale(fx, fy);
    }
    InvalidateStripTransform();
}

void Editor2D::XformArrow(int dx, int dy, float step) {
    if (!xform || NumInputActive() || (!dx && !dy)) return;
    if (xform == 1) {
        accumX += dx * step;
        accumY += dy * step;
    } else {
        const float delta = (dx ? dx : -dy) * step;
        if (xform == 2) accumAng += delta * 0.0174532925f;
        else accumFactor = (std::max)(0.01f, (std::min)(1e6f, accumFactor * powf(1.01f, delta)));
    }
    ApplyXform2D(0, 0);
}

namespace {
class Editor2DRedoPanel : public CardPanel {
public:
    Editor2D* editor;
    int operation;
    float value[2];
    const void* before;
    const void* command;
    bool applying;
    Editor2DRedoPanel() : editor(NULL), operation(0), before(NULL), command(NULL), applying(false) {}
    void Open(Editor2D* owner, int mode, const void* previous, float a, float b);
    void Render() W3D_OVERRIDE;
    bool Click(int mx, int my) W3D_OVERRIDE;
    bool Key(int key) W3D_OVERRIDE;
    void Close() W3D_OVERRIDE;
    bool Valid() const;
    void Apply();
    void Cancel();
private:
    void Relocate();
};

Editor2DRedoPanel* redo2D = NULL;
void Redo2DValueChanged() { redo2D->Apply(); }
void Redo2DAccept() { redo2D->Close(); }
void Redo2DCancel() { redo2D->Cancel(); }
void Redo2DUndoHook() { if (redo2D && !redo2D->applying) redo2D->Close(); }

bool Editor2DRedoPanel::Valid() const {
    if (!editor || UndoLast() != (command ? command : before)) return false;
    for (size_t i = 0; i < editor->xformObjs.size(); ++i) {
        Object* object = editor->xformObjs[i];
        if (!W3dObjectLive(object) || object->serial != editor->xformSerials[i] || !object->select) return false;
    }
    return true;
}

void Editor2DRedoPanel::Open(Editor2D* owner, int mode, const void* previous, float a, float b) {
    if (PopUpActive && PopUpActive != this) PopUpActive->Close();
    editor = owner;
    operation = mode;
    value[0] = a; value[1] = b;
    before = previous;
    command = UndoLast();
    delete group;
    group = new GroupPropertie(T(mode == 1 ? "Move" : mode == 2 ? "Rotate" : "Scale"));
    group->arrow = true;
    group->open = false;
    group->valueWidth = 0.55f;
    dz.scroll = 0;
    for (int i = 0; i < (mode == 2 ? 1 : 2); ++i) {
        PropFloat* field = new PropFloat(mode == 2 ? T("Angle") : i == 0 ? "X" : "Y",
                                         mode == 1 ? "px" : mode == 2 ? "°" : "");
        field->value = &value[i];
        field->SetRange(mode == 3 ? 0.01f : -1e6f, 1e6f);
        field->fineStep = mode == 3 ? 0.01f : 1.0f;
        field->thickStep = mode == 3 ? 0.1f : 10.0f;
        field->dragStep = mode == 3 ? 0.005f : 0.4f;
        field->onChange = Redo2DValueChanged;
        group->properties.push_back(field);
    }
    PropButtonRow* buttons = new PropButtonRow();
    buttons->Add(T("Cancel"), Redo2DCancel);
    buttons->Add(T("Accept"), Redo2DAccept);
    buttons->active = 1;
    group->properties.push_back(buttons);
    group->selectIndex = 0;
    Relocate();
    g_undoChangeHook = Redo2DUndoHook;
    PopUpActive = this;
    g_redraw = true;
}
void Editor2DRedoPanel::Relocate() {
    const int width = (std::max)(1, (std::min)(192 * GlobalScale, editor->width - 4 * gapGS));
    group->Resize(width, 0);
    dz.Measure(group->height);
    popUpWindow->Resize(width, dz.visible);
    x = editor->x + 2 * gapGS;
    const int top = editor->y + editor->BarTopOffset();
    y = (std::max)(top, editor->y + editor->height - editor->ToolbarHeight() - dz.visible - 2 * gapGS);
}
void Editor2DRedoPanel::Render() {
    if (!Valid()) { Close(); return; }
    Relocate();
    initView();
    const int row = group->IndexOf(numberDrag.MovingField());
    if (row >= 0) gfx::g_alphaColor = kAlphaCardDrag;
    gfx::PushMatrix();
    gfx::Translatef(0, (float)-dz.scroll, 0);
    group->Render();
    gfx::g_alphaColor = 1.0f;
    if (row >= 0) group->RenderRow(row);
    gfx::PopMatrix();
    endView();
}
bool Editor2DRedoPanel::Click(int mx, int my) {
    if (!Contains(mx, my) || !Valid()) return false;
    if (my - y + dz.scroll < borderGS + RowHeightGS + gapGS) {
        group->open = !group->open;
        dz.scroll = 0;
        Relocate();
        g_redraw = true;
        return true;
    }
    if (group->open) {
        dz.Down(mx, my);
        if (!dz.Scrollable()) dz.pressed = false;
        ClickRow(mx, my, dz.Scrollable());
    }
    return true;
}
bool Editor2DRedoPanel::Key(int key) {
    if (key == LayoutKey::Cancel) { Close(); return true; }
    if (!group->open) {
        if (key != LayoutKey::Enter && key != LayoutKey::Right) return false;
        group->open = true;
    } else KeyRows(key);
    g_redraw = true;
    return true;
}
void Editor2DRedoPanel::Close() {
    editor = NULL;
    g_activeTextField = NULL;
    if (g_undoChangeHook == Redo2DUndoHook) g_undoChangeHook = NULL;
    PopUpBase::Close();
    g_redraw = true;
}
void Editor2DRedoPanel::Cancel() {
    const bool undo = command && Valid();
    Close();
    if (undo) UndoUndo();
}
void Editor2DRedoPanel::Apply() {
    if (!Valid()) { Close(); return; }
    applying = true;
    if (command) UndoUndo();
    UndoTransformStart();
    if (operation == 3) editor->ApplyScale(value[0], value[1]);
    else if (operation == 2) {
        editor->xform = operation;
        editor->accumAng = value[0] * 0.0174532925f;
        editor->ApplyXform2D(0, 0);
        editor->xform = 0;
    } else {
        float dx = value[0] * editor->lastEsc, dy = value[1] * editor->lastEsc;
        RotatePoint(&dx, &dy, 0, 0, editor->transformAngle * 57.2957795f);
        for (size_t i = 0; i < editor->xformObjs.size(); ++i)
            OffsetPosition(editor->resolvedXform[i], editor->xformOrig[i], dx, dy);
    }
    UndoTransformConfirm();
    command = UndoLast() == before ? NULL : UndoLast();
    applying = false;
    InvalidateStripTransform();
}

void OpenRedo2D(Editor2D* editor, int mode, const void* previous, float a, float b) {
    if (UndoLast() == previous) return;
    if (!redo2D) redo2D = new Editor2DRedoPanel();
    redo2D->Open(editor, mode, previous, a, b);
}
} // namespace

static void CloseEditor2DRedo(Editor2D* editor) {
    if (redo2D && redo2D->editor == editor) redo2D->Close();
}

void Editor2D::ConfirmXform2D() {
    const int mode = xform;
    float a = 0, b = 0;
    if (mode == 1) {
        MoveDelta(a, b);
        if (lastEsc > 0) { a /= lastEsc; b /= lastEsc; }
    } else if (mode == 2) a = accumAng * 57.2957795f;
    else ScaleFactors(a, b);
    const void* previous = UndoLast();
    UndoTransformConfirm();
    xform = xformAxis = 0;
    touchTransform = false;
    NumInputReset();
    extern bool g_transformRedoAuto;
    if (g_transformRedoAuto && mode) OpenRedo2D(this, mode, previous, a, b);
    InvalidateStripTransform();
}

void Editor2D::CancelXform2D() {
    UndoTransformCancel();    // cancelado: el snapshot pendiente se descarta
    for (size_t i = 0; i < xformObjs.size(); i++) {
        Object* o = xformObjs[i];
        o->pos = xformOrig[i];
        *UI2D_Rot2dOf(o) = xformRotOrig[i];
        float *ew, *eh;
        if (UI2D_ElemSize(o, &ew, &eh)) {
            *ew = xformOrigSize[i];
            *eh = xformOrigSize2[i];
        } else {
            ((Text2D*)o)->size = xformOrigSize[i];
        }
    }
    xform = xformAxis = 0;
    touchTransform = false;
    NumInputReset();
    InvalidateStripTransform();
}

// ===== hooks del TRANSFORM UI COMPARTIDO (ver TransformUI.h): mismos mecanismos que el 3D
// y el UV editor (barra de info, entrada numerica, warp, tilde/cruz/X/Y), sin duplicar. =====

// valor EXACTO tipeado (NumInput): mover = v en px de LIENZO (los acumuladores van en px de
// PANTALLA -> se convierte con la escala del encuadre); el lock X/Y filtra en ApplyXform2D.
// Sin lock aplica en los dos ejes (como el translate libre del 3D). Rotar = grados; escalar = factor.
void Editor2D::XformNumValue(float v) {
    if(SpatialAnimationMoving(this)){SpatialAnimationNumeric(this,v);return;}
    if (!xform) return;
    float cx, cy, s; ParamsCanvas(cx, cy, s); if (s <= 0.0f) s = 1.0f;
    if (xform == 1) {
        accumX = xformAxis == 2 ? 0.0f : v * s;
        accumY = xformAxis == 1 ? 0.0f : v * s;
        RotatePoint(&accumX, &accumY, 0, 0, transformAngle * 57.2957795f);
    }
    else if (xform == 2) { accumAng = v * (3.14159265358979f / 180.0f); }
    else                 { accumFactor = v; }
    ApplyXform2D(0, 0); // aplica desde los acumuladores (el lock filtra adentro)
}

// confirmar (Enter / click / tilde): una expresion tipeada INVALIDA no confirma (la barra
// ya muestra "= ?"). Funnel comun de TODOS los caminos de confirmar del Editor 2D.
void Editor2D::XformConfirm() {
    if(SpatialAnimationMoving(this)){float v;if(!NumInputActive()||NumInputValue(v))SpatialAnimationRelease(this,false);return;}
    if (!xform) return;
    if (!TransformUICanConfirm()) { g_redraw = true; return; }
    ConfirmXform2D();
}

void Editor2D::XformCancel() {
    if(SpatialAnimationRelease(this,true))return;
    if (xform) CancelXform2D();
}

// toggle del BLOQUEO de eje (1=X 2=Y): teclas X/Y y botones de la toolbar, UN solo camino.
void Editor2D::XformToggleAxis(int axis) {
    if(SpatialAnimationMoving(this)){SpatialAnimationAxis(this,axis-1);return;}
    if (xform != 1 && xform != 3) return;
    xformAxis = (axis == 1) ? ((xformAxis == 1) ? 0 : 1) : ((xformAxis == 2) ? 0 : 2);
    float v;
    if (NumInputActive() && NumInputValue(v)) XformNumValue(v); // el valor tipeado, al eje nuevo
    else ApplyXform2D(lastMx, lastMy);
    g_redraw = true;
}

// texto de la barra de INFO (formato compartido con el 3D y el UV; valores en px de lienzo)
std::string Editor2D::XformTextBar() {
    if(SpatialAnimationMoving(this))return SpatialAnimationText(this);
    float cx, cy, s; ParamsCanvas(cx, cy, s); if (s <= 0.0f) s = 1.0f;
    float dx, dy; MoveDelta(dx, dy);
    float fx = 1.0f, fy = 1.0f;
    if (xform == 3) ScaleFactors(fx, fy);
    return TransformUIText2D(xform, dx / s, dy / s, accumAng * 57.29578f, xformAxis == 2 ? fy : fx,
                              xformAxis, "X", "Y", " px");
}

static Object* HitObject2D(const Editor2D& editor, int mx, int my) {
    for (size_t i = editor.positions.size(); i-- > 0;) {
        const UI2DPos& bounds = editor.positions[i];
        if (HitsElement(bounds, (float)(mx - editor.x), (float)(my - editor.y))) return bounds.obj;
    }
    return NULL;
}

void Editor2D::SelectAt(int mx, int my, bool onlyWhenUnselected) {
    // El menú del gizmo actúa sobre la selección, aunque haya otro objeto detrás.
    if (onlyWhenUnselected && Gizmo2DOver(this, mx, my)) return;
    Object* object = HitObject2D(*this, mx, my);
    if (!object) return;
    if (!object->select) DeselectAll();
    if (!onlyWhenUnselected || !object->select) object->Select();
    g_redraw = true;
}

static void VisibleElements2D(const Editor2D& editor, std::vector<Object*>& elements) {
    for (size_t i = 0; i < editor.positions.size(); ++i) {
        const UI2DPos& p = editor.positions[i];
        Object* object = p.obj;
        if (!W3dObjectLive(object) || !UI2D_IsElement2D(object)) continue;
        const W3dStrip* strip = W3dStripOf(object);
        if (strip && (!strip->Contains((float)CurrentFrame) || !W3dStripVisibleBranch(object))) continue;
        const float angle = *UI2D_Rot2dOf(object) * 0.0174532925f;
        const float w = (p.bx1 - p.bx0) * 0.5f, h = (p.by1 - p.by0) * 0.5f;
        const float rx = fabsf(cosf(angle)) * w + fabsf(sinf(angle)) * h;
        const float ry = fabsf(sinf(angle)) * w + fabsf(cosf(angle)) * h;
        float cx = p.bx0 + w, cy = p.by0 + h;
        RotatePoint(&cx, &cy, p.sx, p.sy, *UI2D_Rot2dOf(object));
        if (cx + rx <= (std::max)(0.0f, p.cx0) || cx - rx >= (std::min)((float)editor.width, p.cx1) ||
            cy + ry <= (std::max)((float)editor.BarTopOffset(), p.cy0) ||
            cy - ry >= (std::min)((float)editor.height, p.cy1)) continue;
        if (std::find(elements.begin(), elements.end(), object) == elements.end()) elements.push_back(object);
    }
}

void Editor2D::CycleVisibleSelection(int direction) {
    if (xform || drag || gameView || state != editNavigation) return;
    std::vector<Object*> elements;
    VisibleElements2D(*this, elements);
    if (elements.empty()) return;
    const std::vector<Object*>::iterator active = std::find(elements.begin(), elements.end(), ActiveObj);
    const int count = (int)elements.size();
    const int current = active == elements.end() ? (direction > 0 ? -1 : 0) : (int)(active - elements.begin());
    if (InteractionMode != ObjectMode) LayoutModePick(ObjectMode);
    DeselectAll();
    elements[(current + (direction > 0 ? 1 : -1) + count) % count]->Select();
    g_redraw = true;
}

void Editor2D::SelectVisible(bool select) {
    if (xform || drag || gameView || state != editNavigation) return;
    if (InteractionMode != ObjectMode) LayoutModePick(ObjectMode);
    DeselectAll();
    ActiveObj = NULL;
    ++W3dSelectionSerial;
    if (select) {
        std::vector<Object*> elements;
        VisibleElements2D(*this, elements);
        for (size_t i = 0; i < elements.size(); ++i) elements[i]->Select();
    }
    g_redraw = true;
}

struct ResizeGrip2D {
    const UI2DPos* bounds;
    UI* canvas;
    int handle;
    float distanceSq;
    ResizeGrip2D() : bounds(NULL), canvas(NULL), handle(-1), distanceSq(0) {}

    void Hit(float x0, float y0, float x1, float y1, float mx, float my, bool touch,
             float rotation = 0, float cx = 0, float cy = 0) {
        float hx[8], hy[8];
        GrabPoints(x0, y0, x1, y1, hx, hy);
        const float radius = (touch ? 12.0f : 4.0f) * GlobalScale;
        for (int i = 0; i < 8; ++i) {
            RotatePoint(&hx[i], &hy[i], cx, cy, rotation);
            const float dx = mx - hx[i], dy = my - hy[i];
            const float d = dx * dx + dy * dy;
            const bool inside = touch ? d <= radius * radius : fabsf(dx) <= radius && fabsf(dy) <= radius;
            if (inside && (handle < 0 || d < distanceSq)) { handle = i; distanceSq = d; }
        }
    }
};

static ResizeGrip2D FindResizeGrip2D(Editor2D& editor, int mx, int my, bool touch) {
    ResizeGrip2D hit;
    if (!editor.showOverlays || editor.gameView || !editor.Gizmo2DInZone(mx - editor.x, my - editor.y)) return hit;
    const float lx = (float)(mx - editor.x), ly = (float)(my - editor.y);
    float* width; float* height;
    if (ActiveObj && ActiveObj->select && CanTransformElement2D(ActiveObj) && UI2D_ElemSize(ActiveObj, &width, &height)) {
        for (size_t i = 0; i < editor.positions.size(); ++i) {
            const UI2DPos& bounds = editor.positions[i];
            if (bounds.obj != ActiveObj) continue;
            hit.Hit(bounds.bx0, bounds.by0, bounds.bx1, bounds.by1, lx, ly, touch,
                    *UI2D_Rot2dOf(ActiveObj), bounds.sx, bounds.sy);
            if (hit.handle >= 0) hit.bounds = &bounds;
            break;
        }
    }
    if (hit.handle < 0) {
        UI* canvas = UI2D_EditorUI();
        if (canvas && canvas->select && !canvas->sameAsRender) {
            float w, h; CanvasSize(&w, &h);
            hit.Hit(editor.lastFx, editor.lastFy, editor.lastFx + w * editor.lastEsc,
                    editor.lastFy + h * editor.lastEsc, lx, ly, touch);
            if (hit.handle >= 0) hit.canvas = canvas;
        }
    }
    if (touch && hit.handle >= 0) {
        // Keep the visible gizmo handles reachable where the larger touch areas overlap.
        const float radius = 6.0f * GlobalScale;
        const int first = Gizmo2DMode() == GizmoModeRotate ? Gizmo2DCenter : Gizmo2DAxisX;
        for (int handle = first; handle <= Gizmo2DCenter; ++handle) {
            float gx, gy;
            if (!Gizmo2DHandleInScreen(&editor, handle, gx, gy)) continue;
            const float dx = lx - gx, dy = ly - gy;
            const float d = dx * dx + dy * dy;
            if (d <= radius * radius && d < hit.distanceSq) return ResizeGrip2D();
        }
    }
    return hit;
}

static void StartResize2D(Editor2D& editor, const ResizeGrip2D& hit) {
    editor.dragHandle = hit.handle;
    editor.dragMx = editor.lastMx;
    editor.dragMy = editor.lastMy;
    editor.accumX = editor.accumY = 0.0f;
    editor.actionFirstMov = false;
    if (hit.bounds) {
        Object* object = hit.bounds->obj;
        float *width, *height;
        if (!UI2D_ElemSize(object, &width, &height)) return;
        UndoTransformStart();
        editor.drag = 2;
        editor.dragObj = object;
        editor.dragOrigPos = object->pos;
        editor.dragBounds = *hit.bounds;
        editor.dragRotation = *UI2D_Rot2dOf(object);
        editor.transformPivot = editor.pivotMode;
        editor.dragOrigW = *width;
        editor.dragOrigH = *height;
    } else {
        UndoTransformStartObj(hit.canvas);
        editor.drag = 3;
        editor.dragObj = NULL;
        editor.dragOrigW = hit.canvas->width;
        editor.dragOrigH = hit.canvas->height;
    }
}

bool Editor2D::TouchDrag(int mx, int my, bool begin) {
    if(SpatialAnimationMode(this)){if(SpatialAnimationDrag(this,mx,my,begin))return true;return begin?Gizmo2DDown(this,mx,my):Gizmo2DOver(this,mx,my);}
    const ResizeGrip2D hit = FindResizeGrip2D(*this, mx, my, true);
    if (!begin) return hit.handle >= 0 || Gizmo2DOver(this, mx, my);

    lastMx = mx; lastMy = my;
    if (hit.handle >= 0) StartResize2D(*this, hit);
    else if (!Gizmo2DDown(this, mx, my)) return false;
    ViewPortClickDown = true;
    return true;
}

void Editor2D::TouchTap(int mx, int my) {
    if (SpatialAnimationMode(this)) {
        lastMx = mx; lastMy = my;
        if (SpatialAnimationTap(this, mx, my)) return;
        if (Gizmo2DDown(this, mx, my)) { Gizmo2DRelease(this); return; }
        if (!LShiftPressed) SpatialClearSelection();
        return;
    }
    lastMx = mx; lastMy = my;
    if (LShiftPressed) { button_left(); return; }
    if (FindResizeGrip2D(*this, mx, my, true).handle < 0 && Gizmo2DDown(this, mx, my)) {
        Gizmo2DRelease(this);
        return;
    }
    Object* object = HitObject2D(*this, mx, my);
    const bool select = object && !object->select;
    DeselectAll();
    if (select) object->Select();
    else if (ObjSelects.empty()) ActiveObj = NULL;
    g_redraw = true;
}

void Editor2D::PlaceCursorAtPointer() {
    if (lastEsc <= 0) return;
    cursor2DX = (lastMx - x - lastFx) / lastEsc;
    cursor2DY = (lastMy - y - lastFy) / lastEsc;
    cursorPlaced = true;
    g_redraw = true;
}

void Editor2D::CursorToSelection() {
    if (lastEsc <= 0) return;
    float sx = 0, sy = 0; int count = 0;
    for (size_t i = 0; i < positions.size(); ++i) {
        if (!positions[i].obj->select) continue;
        sx += positions[i].sx; sy += positions[i].sy; ++count;
    }
    if (!count) return;
    cursor2DX = (sx / count - lastFx) / lastEsc;
    cursor2DY = (sy / count - lastFy) / lastEsc;
    cursorPlaced = true;
    g_redraw = true;
}

void Editor2D::SelectionToCursor() {
    float sx = 0, sy = 0; int count = 0;
    for (size_t i = 0; i < positions.size(); ++i) {
        if (!positions[i].obj->select || LayoutOfParent(positions[i].obj) != 0) continue;
        sx += positions[i].sx; sy += positions[i].sy; ++count;
    }
    if (!count) return;
    UndoTransformStart();
    const float dx = lastFx + cursor2DX * lastEsc - sx / count;
    const float dy = lastFy + cursor2DY * lastEsc - sy / count;
    for (size_t i = 0; i < positions.size(); ++i) {
        const UI2DPos& bounds = positions[i];
        if (bounds.obj->select && LayoutOfParent(bounds.obj) == 0)
            OffsetPosition(bounds, bounds.obj->pos, dx, dy);
    }
    UndoTransformConfirm();
    InvalidateStripTransform();
}

void Editor2DHideSelection(bool show) {
    UndoGroupStart();
    if (show) {
        UI* root = UI2D_EditorUI();
        std::vector<Object*> pending;
        if (root) pending.push_back(root);
        while (!pending.empty()) {
            Object* node = pending.back();
            pending.pop_back();
            if (UI2D_IsElement2D(node) && !node->visible) {
                UndoCaptureVisibilityOf(node);
                node->visible = true;
            }
            pending.insert(pending.end(), node->Childrens.begin(), node->Childrens.end());
        }
    } else {
        for (size_t i = 0; i < ObjSelects.size(); ++i) {
            Object* node = ObjSelects[i];
            if (!UI2D_IsElement2D(node) || !node->visible) continue;
            UndoCaptureVisibilityOf(node);
            node->visible = false;
        }
    }
    UndoGroupEnd();
    InvalidateStripTransform();
}

void Editor2D::button_left() {
    if (SpatialAnimationMode(this)) {
        if (SpatialAnimationTap(this, lastMx, lastMy)) {
            SpatialAnimationDrag(this, lastMx, lastMy, true);
            return;
        }
        if (Gizmo2DDown(this, lastMx, lastMy)) return;
        if (!LShiftPressed) SpatialClearSelection();
        return;
    }
    if (xform) { XformConfirm(); return; }       // click = confirmar el transform (con gate numerico)
    float mx = (float)(lastMx - x), my = (float)(lastMy - y);   // coords locales
    if (my < (float)BarTopOffset()) return;                     // la barra no es lienzo

    if (LShiftPressed) {
        // Shift+click SOBRE un elemento: sumar/sacar de la seleccion (multi-seleccion).
        // Shift+click en el vacio: colocar el CURSOR 2D (como siempre).
        for (int i = (int)positions.size() - 1; i >= 0; i--) {
            const UI2DPos& P = positions[i];
            if (!HitsElement(P, mx, my)) continue;
            if (P.obj->select) Deselect2D(P.obj);
            else               P.obj->Select();
            g_redraw = true;
            return;
        }
        PlaceCursorAtPointer();
        return;
    }

    // 0) el GIZMO 2D: apretar una manija la agarra (soltar sin arrastrar = el modo siguiente)
    if (Gizmo2DDown(this, lastMx, lastMy)) { ViewPortClickDown = true; return; }
    const ResizeGrip2D grip = FindResizeGrip2D(*this, lastMx, lastMy, false);
    if (grip.handle >= 0) { StartResize2D(*this, grip); return; }

    // 3) click sobre un elemento: seleccionarlo y arrastrarlo (del mas arriba al mas abajo:
    //    los ultimos de posiciones se dibujaron al final, o sea ENCIMA). Si ya estaba
    //    seleccionado NO deselecciona al resto: el arrastre mueve TODA la seleccion.
    for (int i = (int)positions.size() - 1; i >= 0; i--) {
        const UI2DPos& P = positions[i];
        if (!HitsElement(P, mx, my)) continue;
        if (!P.obj->select) DeselectAll();
        P.obj->Select();
        drag = 1; dragObj = P.obj;
        dragResolved.clear(); dragOrigs.clear();
        for (size_t j = 0; j < positions.size(); j++) {
            Object* o = positions[j].obj;
            if (o->select && UI2D_IsElement2D(o) && LayoutOfParent(o) == 0) {
                dragResolved.push_back(positions[j]);
                dragOrigs.push_back(o->pos);
            }
        }
        dragMx = lastMx; dragMy = lastMy;
        dragStep = false;                       // umbral anti movimiento accidental
        accumX = accumY = 0.0f; actionFirstMov = false;
        UndoTransformStart();   // Ctrl+Z del mover (un click sin arrastre no pushea)
        g_redraw = true;
        return;
    }

    // 4) click en el vacio: deseleccionar (como en el viewport 3D)
    DeselectAll();
    g_redraw = true;
}

// aplica el arrastre en curso desde los ACUMULADORES (wrap-safe). La posicion se guarda
// RELATIVA al rect de referencia de cada elemento: el delta de pantalla se divide por el.
void Editor2D::ApplyDrag(int mx, int my) {
    (void)mx; (void)my;
    float dx = accumX / lastEsc;                  // en px de lienzo
    float dy = accumY / lastEsc;
    if (drag == 1) {                             // MOVER agarrado desde adentro
        // umbral anti-accidente: hasta ~10 px de pantalla el click NO mueve nada
        if (!dragStep) {
            float threshold = 10.0f;
            if (accumX * accumX + accumY * accumY < threshold * threshold) return;
            dragStep = true;
        }
        const float moveX = snap && lastEsc > 0 ? SnapPixel(accumX, lastEsc) : accumX;
        const float moveY = snap && lastEsc > 0 ? SnapPixel(accumY, lastEsc) : accumY;
        for (size_t i = 0; i < dragResolved.size(); ++i)
            OffsetPosition(dragResolved[i], dragOrigs[i], moveX, moveY);
    } else if (drag == 2 && dragObj) {           // RESIZE del elemento por su punto de agarre
        float *ew, *eh;
        if (!UI2D_ElemSize(dragObj, &ew, &eh)) { UndoTransformCancel(); drag = 0; return; } // descarta el snapshot pendiente
        bool left   = (dragHandle == 0 || dragHandle == 7 || dragHandle == 6);
        bool right  = (dragHandle == 2 || dragHandle == 3 || dragHandle == 4);
        bool arr    = (dragHandle == 0 || dragHandle == 1 || dragHandle == 2);
        bool bottom = (dragHandle == 4 || dragHandle == 5 || dragHandle == 6);
        const bool opposite = transformPivot == Pivot2DOpposite && !LShiftPressed;
        // Los tiradores se dibujan girados. Proyectar el delta al mismo sistema.
        float localX = accumX, localY = accumY;
        RotatePoint(&localX, &localY, 0, 0, -dragRotation);
        const float handleX = right ? 1.0f : left ? -1.0f : 0.0f;
        const float handleY = bottom ? 1.0f : arr ? -1.0f : 0.0f;
        float hx[8], hy[8];
        GrabPoints(dragBounds.bx0, dragBounds.by0, dragBounds.bx1, dragBounds.by1, hx, hy);
        const int far = (dragHandle + 4) % 8;
        const float pivotX = opposite ? hx[far] : dragBounds.sx;
        const float pivotY = opposite ? hy[far] : dragBounds.sy;
        float spanX = hx[dragHandle] - pivotX, spanY = hy[dragHandle] - pivotY;
        if (fabsf(spanX) < 0.01f) spanX = handleX * (dragBounds.bx1 - dragBounds.bx0);
        if (fabsf(spanY) < 0.01f) spanY = handleY * (dragBounds.by1 - dragBounds.by0);
        float fx = handleX && fabsf(spanX) > 0.01f ? 1.0f + localX / spanX : 1.0f;
        float fy = handleY && fabsf(spanY) > 0.01f ? 1.0f + localY / spanY : 1.0f;
        if (LCtrlPressed) {
            const float factor = fabsf(fx - 1) > fabsf(fy - 1) ? fx : fy;
            fx = fy = factor;
        }
        const float min = static_cast<Element2D*>(dragObj)->sizeMode == TAM2D_FRACTION ? 0.005f : 1.0f;
        const float screenW = dragBounds.bx1 - dragBounds.bx0, screenH = dragBounds.by1 - dragBounds.by0;
        if (snap && lastEsc > 0) {
            if (screenW > 0 && fx != 1.0f) fx = SnapPixel(fx * screenW, lastEsc) / screenW;
            if (screenH > 0 && fy != 1.0f) fy = SnapPixel(fy * screenH, lastEsc) / screenH;
        }
        *ew = (std::max)(min, dragOrigW * fx);
        *eh = (std::max)(min, dragOrigH * fy);
        float offsetX = dragOrigW > 0 ? (dragBounds.sx - pivotX) * (*ew / dragOrigW - 1) : 0.0f;
        float offsetY = dragOrigH > 0 ? (dragBounds.sy - pivotY) * (*eh / dragOrigH - 1) : 0.0f;
        RotatePoint(&offsetX, &offsetY, 0, 0, dragRotation);
        OffsetPosition(dragBounds, dragOrigPos, offsetX, offsetY);
    } else if (drag == 3) {                      // RESIZE del lienzo (responsive)
        UI* ued = UI2D_EditorUI();
        if (!ued || ued->sameAsRender) { UndoTransformCancel(); drag = 0; return; } // descarta el snapshot pendiente
        bool left   = (dragHandle == 0 || dragHandle == 7 || dragHandle == 6);
        bool right  = (dragHandle == 2 || dragHandle == 3 || dragHandle == 4);
        bool arr    = (dragHandle == 0 || dragHandle == 1 || dragHandle == 2);
        bool bottom = (dragHandle == 4 || dragHandle == 5 || dragHandle == 6);
        // el marco se dibuja CENTRADO: para que el borde siga al mouse el delta vale doble
        float nw = dragOrigW + (right ? 2*dx : 0.0f) - (left ? 2*dx : 0.0f);
        float nh = dragOrigH + (bottom ? 2*dy : 0.0f) - (arr ? 2*dy : 0.0f);
        if (nw < 16.0f) nw = 16.0f;
        if (nh < 16.0f) nh = 16.0f;
        ued->width = nw; ued->height = nh;   // los elementos se re-anclan EN VIVO
    }
    InvalidateStripTransform();
}

void Editor2D::button_right() {
    if(SpatialAnimationMode(this)){if(!SpatialAnimationRelease(this,true))SpatialAnimationContextMenu(this,lastMx,lastMy);return;}
    if (xform) { XformCancel(); return; }
    if (!drag && !gameView && Gizmo2DInZone(lastMx - x, lastMy - y)) {
        SelectAt(lastMx, lastMy, true);
        LayoutMenuContext2D(this, lastMx, lastMy);
        return;
    }
    if (drag) UndoTransformCancel();             // drag cancelado: sin paso de undo
    if (drag == 1) {                             // mover arrastrando: todo vuelve a su lugar
        for (size_t i = 0; i < dragResolved.size(); ++i) dragResolved[i].obj->pos = dragOrigs[i];
        drag = 0; dragObj = NULL; g_redraw = true;
        return;
    }
    if (drag == 2 && dragObj) {                    // resize: rect y posicion originales
        float *ew, *eh;
        if (UI2D_ElemSize(dragObj, &ew, &eh)) { *ew = dragOrigW; *eh = dragOrigH; }
        dragObj->pos = dragOrigPos;
        drag = 0; dragObj = NULL;
        InvalidateStripTransform();
        return;
    }
    if (drag == 3) {                               // resize del lienzo: tamano original
        UI* ued = UI2D_EditorUI();
        if (ued) { ued->width = dragOrigW; ued->height = dragOrigH; }
        drag = 0; g_redraw = true;
    }
}

// ---- PANEO / ZOOM (mismo manejo que el UV editor) -------------------------------------------

// NAVEGACION CONGELADA en VISTA DE JUEGO: el encuadre lo manda el rect del viewport, asi que
// panear/zoomear se IGNORA (no se pisan zoom/panX/panY: al salir vuelve el encuadre exacto que
// habia). Las acciones EXPLICITAS de vista (zoom 1:1, encuadrar) SI salen del modo,
// abandona la vista de camara al orbitar.
void Editor2D::Pan(float dx, float dy) {
    if (gameView) return;
    panX += dx; panY += dy;
    g_redraw = true;
}

// zoom CENTRADO en el viewport (teclado/pinch): el centro de pantalla no se mueve.
void Editor2D::ZoomCenter(int dir) {
    if (gameView) return;
    float f = (dir > 0) ? 1.05f : (1.0f / 1.05f);
    float nz = zoom * f;
    if (nz < 0.05f) nz = 0.05f;
    if (nz > 50.0f) nz = 50.0f;
    f = nz / zoom;
    zoom = nz; panX *= f; panY *= f;
    g_redraw = true;
}

void Editor2D::event_mouse_motion(int mx, int my) {
    if(!Gizmo2DDragging()&&SpatialAnimationMotion(this,mx,my))return;
    if (Gizmo2DDragging()) { Gizmo2DMotion(this, mx, my); lastMx = mx; lastMy = my; return; }   // el gizmo 2D agarrado
    if (drag || xform) {
        extern bool g_cursorIsFinger;
        if (xform && g_cursorIsFinger && !touchTransform) { lastMx = mx; lastMy = my; return; }
        // tipeando un valor exacto (NumInput): el mouse no interfiere (como el 3D)
        if (xform && !drag && NumInputActive()) { lastMx = mx; lastMy = my; return; }
        // acumular el delta, SALTEANDO los saltos del warp (el cursor se envuelve en el
        // borde, como en el 3D: la accion sigue fluida en vez de reiniciarse)
        int jx = mx - lastMx, jy = my - lastMy;
        bool jump = (jx > width / 2 || jx < -width / 2 || jy > height / 2 || jy < -height / 2);
        if (actionFirstMov) { actionFirstMov = false; jump = true; }   // arranque en cero
        if (!jump) {
            accumX += (float)jx; accumY += (float)jy;
            if (xform == 2) {              // angulo INCREMENTAL alrededor del pivote
                float a0 = atan2f((float)(lastMy - y) - xformPivY, (float)(lastMx - x) - xformPivX);
                float a1 = atan2f((float)(my - y) - xformPivY,     (float)(mx - x) - xformPivX);
                float da = a1 - a0;
                while (da >  3.14159265f) da -= 6.2831853f;
                while (da < -3.14159265f) da += 6.2831853f;
                accumAng += da;
            } else if (xform == 3) {       // factor INCREMENTAL (distancia al pivote)
                float dx0 = (float)(lastMx - x) - xformPivX, dy0 = (float)(lastMy - y) - xformPivY;
                float dx1 = (float)(mx - x) - xformPivX,     dy1 = (float)(my - y) - xformPivY;
                float d0, d1;
                if (xformAxis) {
                    RotatePoint(&dx0, &dy0, 0, 0, -scaleAngle * 57.2957795f);
                    RotatePoint(&dx1, &dy1, 0, 0, -scaleAngle * 57.2957795f);
                    d0 = fabsf(xformAxis == 1 ? dx0 : dy0);
                    d1 = fabsf(xformAxis == 1 ? dx1 : dy1);
                } else {
                    d0 = sqrtf(dx0 * dx0 + dy0 * dy0);
                    d1 = sqrtf(dx1 * dx1 + dy1 * dy1);
                }
                if (d0 > 1.0f) accumFactor *= d1 / d0;
            }
        }
        if (drag) ApplyDrag(mx, my);
        else      ApplyXform2D(mx, my);
    } else if (middleMouseDown && !gameView) {   // boton del medio: paneo (congelado en vista de juego)
        // SALTEAR el salto del warp (igual que drag/xform arriba): al llegar al borde el
        // cursor se envuelve al lado opuesto (CheckWarpMouseInViewport) y mx/my pegan un
        // salto del ancho/alto del viewport. Sin este filtro ese delta gigante entraba al
        // paneo y lo devolvia todo para atras; con el, el paneo sigue fluido en la misma
        // direccion despues del teleport.
        int jx = mx - lastMx, jy = my - lastMy;
        bool jump = (jx > width / 2 || jx < -width / 2 || jy > height / 2 || jy < -height / 2);
        if (!jump) {
            panX += (float)jx;
            panY += (float)jy;
        }
        g_redraw = true;
    }
    lastMx = mx; lastMy = my;
}

// TOUCH: 1 dedo sobre el contenido = panear la vista.
bool Editor2D::event_finger_scroll(int px, int py, int dx, int dy) {
    (void)px; (void)py;
    Pan((float)dx, (float)dy);
    return true;
}
// TOUCH: 2 dedos = zoom (pinch) + paneo del centroide.
void Editor2D::event_finger_gesture(float zoomDelta, float panDx, float panDy) {
    if (gameView) return;                  // navegacion congelada (ver Panear)
    // zoom CONTINUO, proporcional a cuanto se abren/cierran los dedos (igual que
    // el Viewport3D). El umbral discreto de antes (ZoomCenter +-1 recien al
    // superar 1.0) descartaba casi todo el gesto: el pinch se sentia trabado.
    if (zoomDelta != 0.0f) {
        float f = expf(zoomDelta * 0.06f);       // la MISMA sensibilidad que el 3D
        if (f < 0.5f) f = 0.5f;                  // un frame nunca pega un salto brutal
        if (f > 2.0f) f = 2.0f;
        float nz = zoom * f;
        if (nz < 0.05f) nz = 0.05f;
        if (nz > 50.0f) nz = 50.0f;
        f = nz / zoom;
        zoom = nz; panX *= f; panY *= f;         // centrado en el viewport (como ZoomCenter)
        g_redraw = true;
    }
    if (panDx != 0.0f || panDy != 0.0f) Pan(panDx, panDy);
}

// ================================================================== GIZMO 2D (Gizmo.h)
bool Editor2D::Gizmo2DPivot(float& lx, float& ly) {
    if(SpatialAnimationMode(this)){Vector3 p;if(SpatialAnimationHideGizmo(this)||!SpatialAnimationPivot(this,p))return false;lx=p.x*lastEsc+lastFx;ly=p.y*lastEsc+lastFy;return true;}
    if (gameView || drag) return false;
    if (xform) {
        if (!Gizmo2DDragging()) return false;
        float dx, dy; MoveDelta(dx, dy);
        RotatePoint(&dx, &dy, 0, 0, transformAngle * 57.2957795f);
        lx = xformPivX + dx;
        ly = xformPivY + dy;
        return true;
    }
    { extern bool SimActive(); extern bool PlayAnimation;
      if (SimActive() && PlayAnimation) return false; }   // jugando: el lienzo es del juego
    bool has = false;
    for (size_t i = 0; i < positions.size() && !has; i++) {
        Object* o = positions[i].obj;
        has = o->select && CanTransformElement2D(o);
    }
    if (!has) return false;
    PivotInScreen(&lx, &ly);
    return true;
}
bool Editor2D::Gizmo2DInZone(float lx, float ly) const {
    return ly >= (float)BarTopOffset() && !const_cast<Editor2D*>(this)->OnToolbar(x + (int)lx, y + (int)ly);
}
bool Editor2D::Gizmo2DStart(int mode, int axis) {
    if(SpatialAnimationMode(this)){SpatialAnimationStart(this,mode+1,lastMx,lastMy,axis-1);return SpatialAnimationMoving(this);}
    StartXform2D(mode + 1);
    if (!xform) return false;
    xformAxis = axis;
    return true;
}
void Editor2D::Gizmo2DApply(float dx, float dy, float ang, float f) {
    if(SpatialAnimationMode(this)){SpatialAnimationApply(this,Vector3(dx/lastEsc,dy/lastEsc,0),Vector3(0,0,1),ang*57.2957795f,f);return;}
    if (!xform) return;
    accumX = dx; accumY = dy; accumAng = ang; accumFactor = f;   // (los acumuladores van en px de pantalla / radianes)
    ApplyXform2D(0, 0);
}
void Editor2D::Gizmo2DConfirm() { if(SpatialAnimationRelease(this,false))return; if (xform) ConfirmXform2D(); }
void Editor2D::Gizmo2DCancel()  { if(SpatialAnimationRelease(this,true))return; if (xform) CancelXform2D(); }

// 2 DEDOS: paneo + zoom ANCLADO al punto medio de los dedos (lo que esta debajo se queda debajo), proporcional
bool Editor2D::event_finger_pinch(float cx, float cy, float panDx, float panDy, float sx0, float sy0, float sx1, float sy1){
    if (gameView) return true;             // navegacion congelada (ver Panear)
    if (panDx != 0.0f || panDy != 0.0f) Pan(panDx, panDy);
    const float d0 = sqrtf(sx0*sx0 + sy0*sy0), d1 = sqrtf(sx1*sx1 + sy1*sy1);
    const float minSep = 24.0f * (float)GlobalScale;
    if (d0 >= minSep && d1 >= minSep) {
        float f = d1 / d0;
        float nz = zoom * f;
        if (nz < 0.05f) nz = 0.05f;
        if (nz > 50.0f) nz = 50.0f;
        f = nz / zoom;
        float lcx, lcy, s;
        ParamsCanvas(lcx, lcy, s);
        const float curX = cx - (float)x, curY = cy - (float)y;
        panX += (curX - lcx) * (1.0f - f);
        panY += (curY - lcy) * (1.0f - f);
        zoom = nz;
    }
    g_redraw = true;
    return true;
}

// VISTA DE JUEGO on/off (numpad 0 y menu View > "Game View"). Es POR VIEWPORT. No toca
// zoom/panX/panY: el encuadre de edicion queda intacto y al salir vuelve tal cual estaba.
// Fuera del #ifndef: en Symbian no hay teclado de PC, pero la entrada del menu SI existe.
void Editor2DGameView(Editor2D* ed, bool on) {
    if (!ed || ed->gameView == on) return;
    ed->gameView = on;
    // el override del lienzo entra/sale JUNTO con el modo (no esperar al proximo Render:
    // el input y los binds tienen que ver el lienzo nuevo ya mismo)
    ed->UpdateOverrideCanvas();
    g_redraw = true;
}

// SimJuego alimenta input por este viewport: re-fijar SU override antes del mapeo (ver Editor2D.h)
void Editor2D::PublishGameUI() {
    UpdateOverrideCanvas();
    UpdateCanvasMapping();
    PublishGameMapping();
}

void Editor2D::PublishGameMapping() {
    if (lastCanvasW <= 0.0f || lastCanvasH <= 0.0f) return;
    // En el editor el area segura coincide con el lienzo.
    BindsGameRender(lastEsc, lastFx, lastFy, lastFx, lastFy,
                    lastCanvasW * lastEsc, lastCanvasH * lastEsc);
}

void Editor2DFeedOverride(ViewportBase* vp) {
    if (vp && vp->ViewportKind() == 6) ((Editor2D*)vp)->UpdateOverrideCanvas();
}

// G = mover, R = rotar; X/Y restringen el eje; ESC cancela, ENTER confirma; flechas = paneo
void Editor2D::event_key_down(int keyCode, bool repeat) {
    if(SpatialAnimationKey(this,keyCode,repeat))return;
    (void)repeat;
    if (PopUpActive) return;               // un popup modal abierto tiene prioridad
    if (xform) {                           // dentro de un transform (via los hooks compartidos)
        // (el BACKSPACE ya no cancela: durante un transform edita la entrada numerica, como
        // en el 3D - lo consume NumInputChar en controls.cpp. Cancelar = Esc / click derecho.)
        if (keyCode == W3dK_ESCAPE) { XformCancel(); return; }
        if (keyCode == W3dK_RETURN || keyCode == W3dK_KP_ENTER) { XformConfirm(); return; }
        if (keyCode == W3dK_X) { XformToggleAxis(1); return; }
        if (keyCode == W3dK_Y) { XformToggleAxis(2); return; }
        if (keyCode == W3dK_LEFT || keyCode == W3dK_RIGHT || keyCode == W3dK_UP || keyCode == W3dK_DOWN)
            XformArrow((keyCode == W3dK_RIGHT) - (keyCode == W3dK_LEFT),
                       (keyCode == W3dK_DOWN) - (keyCode == W3dK_UP), 1.0f);
        return;
    }
    // VISTA DE JUEGO: numpad 0, igual que la vista de camara del 3D. Va DESPUES
    // del bloque de xform para no romper un G/R/S en curso. Esc tambien sale (sin xform activo:
    // ese caso ya se atendio arriba), asi el modo nunca se siente "atrapado".
    if (keyCode == W3dK_KP_0) { Editor2DGameView(this, !gameView); return; }
    if (keyCode == W3dK_ESCAPE && gameView && !drag) { Editor2DGameView(this, false); return; }
    if (keyCode == W3dK_G) { StartXform2D(1); return; }   // mover (como en el 3D)
    if (keyCode == W3dK_R) { StartXform2D(2); return; }   // rotar alrededor del pivote
    if (keyCode == W3dK_S) { StartXform2D(3); return; }   // escalar desde el pivote
    if (keyCode == W3dK_D && LShiftPressed) { Editor2DDuplicateSelection(this); return; }  // Shift+D
    if (keyCode == W3dK_X || keyCode == W3dK_DELETE) { Editor2DDeleteSelection(); return; }  // X / Supr = borrar
    if (keyCode == W3dK_KP_PERIOD) { Editor2DFrameSelection(this); return; }  // encuadrar
    if (keyCode == W3dK_A && LAltPressed)  { Editor2DSelect(1); return; }  // Alt+A = nada
    if (keyCode == W3dK_A)                 { Editor2DSelect(0); return; }  // A = todo (2D)
    if (keyCode == W3dK_I && LCtrlPressed) { Editor2DSelect(2); return; }  // Ctrl+I = invertir
    const float pp = (float)GlobalScale * 16.0f;
    if (keyCode == W3dK_LEFT)  { Pan(+pp, 0); return; }
    if (keyCode == W3dK_RIGHT) { Pan(-pp, 0); return; }
    if (keyCode == W3dK_UP)    { Pan(0, +pp); return; }
    if (keyCode == W3dK_DOWN)  { Pan(0, -pp); return; }
}

void Editor2D::event_mouse_wheel(float dy, int mx, int my) {
    if(SpatialAnimationWheel(this,dy))return;
    if (PopUpActive || BarScrollHorizontal(mx, my, (int)(dy * 40))) return;
    if (OnToolbar(mx, my)) { ToolbarScrollBy((int)(dy * 40)); return; } // toolbar de abajo: scroll horizontal
    if (gameView) return;                // navegacion congelada (ver Panear)
    float f = (dy > 0) ? 1.1f : (1.0f / 1.1f);
    float nz = zoom * f;
    if (nz < 0.05f) nz = 0.05f;
    if (nz > 50.0f) nz = 50.0f;
    // IMAN a los enteros: pasando cerca de x1/x2/x3 el zoom se clava ahi y la fuente
    // pixel y los bordes quedan exactos (a escalas no enteras se ven masticados)
    { float ent = (float)(int)(nz + 0.5f);
      if (ent >= 1.0f && nz > ent * 0.94f && nz < ent * 1.06f) nz = ent; }
    f = nz / zoom;                         // factor real tras el clamp
    // zoom HACIA EL CURSOR: el punto del lienzo bajo el mouse queda fijo
    float cx, cy, s;
    ParamsCanvas(cx, cy, s);
    float curX = (float)(lastMx - x);      // cursor en coords LOCALES del viewport
    float curY = (float)(lastMy - y);
    panX += (curX - cx) * (1.0f - f);
    panY += (curY - cy) * (1.0f - f);
    zoom = nz;
    g_redraw = true;
}

// (el chequeo "hay un transform de teclado activo" es ahora el hook compartido XformInProgress
//  de ViewportBase: controls.cpp lo usa para envolver el cursor en el Editor 2D y el UV editor)
// (fin del input de teclado. Lo de abajo (zoom/encuadre/seleccion/borrar/duplicar)
       // es logica portable: la usa TAMBIEN el menu tactil (LayoutInput), asi que va sin guardar.

// junta TODOS los elementos 2D de la escena (recursivo, arboles de los UI)
static void Collect2D(Object* o, std::vector<Object*>& v) {
    if (!o) return;
    if (UI2D_IsElement2D(o)) v.push_back(o);
    for (size_t i = 0; i < o->Childrens.size(); i++) Collect2D(o->Childrens[i], v);
}
// ZOOM exacto xN: un px del lienzo = N px de pantalla (pixel-perfect) y la vista centrada
void Editor2DZoomExact(Editor2D* ed, int n) {
    if (!ed || n < 1) return;
    Editor2DGameView(ed, false);   // pedir un zoom explicito SALE de la vista de juego
    ed->zoom = (float)n;
    ed->panX = 0.0f;
    ed->panY = 0.0f;
    ed->zoomInitialized = true;
    g_redraw = true;
}
void Editor2DZoom1a1(Editor2D* ed) { Editor2DZoomExact(ed, 1); }

// ENCUADRAR la seleccion (numpad . / View > Frame Selected): zoom y paneo para que los
// elementos seleccionados llenen comodos la vista (con iman a los zooms enteros)
void Editor2DFrameSelection(Editor2D* ed) {
    if (!ed) return;
    if (SpatialAnimationFocus(ed)) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    bool has = false;
    for (size_t i = 0; i < ed->positions.size(); i++) {
        const UI2DPos& P = ed->positions[i];
        if (!P.obj->select) continue;
        if (P.bx0 < x0) x0 = P.bx0;
        if (P.by0 < y0) y0 = P.by0;
        if (P.bx1 > x1) x1 = P.bx1;
        if (P.by1 > y1) y1 = P.by1;
        has = true;
    }
    if (!has || ed->lastEsc <= 0.0001f) return;
    // pantalla -> lienzo (con el estado del ultimo render)
    float cx0 = (x0 - ed->lastFx) / ed->lastEsc, cy0 = (y0 - ed->lastFy) / ed->lastEsc;
    float cx1 = (x1 - ed->lastFx) / ed->lastEsc, cy1 = (y1 - ed->lastFy) / ed->lastEsc;
    Editor2DFrameBounds(ed, cx0, cy0, cx1, cy1);
}

void Editor2DFrameBounds(Editor2D* ed, float cx0, float cy0, float cx1, float cy1) {
    // Encuadrar es una accion explicita de vista y sale de la vista de juego.
    Editor2DGameView(ed, false);
    float selW = cx1 - cx0; if (selW < 1.0f) selW = 1.0f;
    float selH = cy1 - cy0; if (selH < 1.0f) selH = 1.0f;
    int top = ed->BarTopOffset();
    float ch = (float)(ed->height - top); if (ch < 1.0f) ch = 1.0f;
    float z = (ed->width * 0.8f) / selW;
    float zy = (ch * 0.8f) / selH;
    if (zy < z) z = zy;
    if (z < 0.05f) z = 0.05f;
    if (z > 50.0f) z = 50.0f;
    { float ent = (float)(int)(z + 0.5f);   // iman a los enteros: pixel-perfect si se puede
      if (ent >= 1.0f && z > ent * 0.80f && z < ent * 1.25f) z = ent; }
    float lw, lh; UI2D_CanvasSize(&lw, &lh);
    ed->zoom = z;
    ed->panX = z * (lw * 0.5f - (cx0 + cx1) * 0.5f);
    ed->panY = z * (lh * 0.5f - (cy0 + cy1) * 0.5f);
    ed->zoomInitialized = true;
    g_redraw = true;
}

// Seleccionar del Editor 2D (solo elementos 2D): 0 = todo, 1 = nada, 2 = invertir
void Editor2DSelect(int mode) {
    if (mode == 1) { DeselectAll(); g_redraw = true; return; }
    std::vector<Object*> v;
    if (SceneCollection)
        for (size_t i = 0; i < SceneCollection->Childrens.size(); i++) {
            Object* o = SceneCollection->Childrens[i];
            if (o && o->getType() == ObjectType::ui)
                for (size_t c = 0; c < o->Childrens.size(); c++) Collect2D(o->Childrens[c], v);
        }
    for (size_t i = 0; i < v.size(); i++) {
        if (mode == 0)            v[i]->Select();
        else if (v[i]->select)    v[i]->Deselect();
        else                      v[i]->Select();
    }
    g_redraw = true;
}

// duplica la seleccion 2D: copias reales corridas +20,+20 y seleccionadas (Shift+D / menu Objeto)
void Editor2DDuplicateSelection(Editor2D* ed) {
    (void)ed;
    std::vector<Object*> sel;
    for (size_t i = 0; i < ObjSelects.size(); i++)
        if (UI2D_IsElement2D(ObjSelects[i])) sel.push_back(ObjSelects[i]);
    if (sel.empty()) return;
    std::vector<Object*> copies;
    for (size_t i = 0; i < sel.size(); i++) {
        Object* d = W3dDuplicateOne(sel[i]);
        if (d) copies.push_back(d);
    }
    if (copies.empty()) return;
    DeselectAll();
    for (size_t i = 0; i < copies.size(); i++) copies[i]->Select();
    // la copia queda AGARRADA para moverla (click/Enter aceptan;
    // click derecho/Esc/Backspace cancelan y queda donde estaba el original).
    // El mover arranca en el PROXIMO render: recien ahi las copias tienen posicion resuelta.
    if (ed) ed->moveAfterDuplicate = true;
    g_redraw = true;
}

// borra la seleccion con el popup de confirmacion de siempre (si hay algo 2D elegido)
void Editor2DDeleteSelection() {
    if (HasSelection2D(true)) OpenConfirmDelete();
}

void Editor2D::mouse_button_up(int button) {
    if(Gizmo2DRelease(this)) {ViewPortClickDown=false;g_redraw=true;return;}
    if(SpatialAnimationReleaseDrag(this,false))return;
    (void)button;
    touchTransform = false;
    const void* previous = UndoLast();
    if (drag) UndoTransformConfirm();
    extern bool g_transformRedoAuto;
    if (drag == 1 && !dragResolved.empty() && lastEsc > 0 && UndoLast() != previous && g_transformRedoAuto) {
        xformObjs.clear(); xformSerials.clear();
        for (size_t i = 0; i < dragResolved.size(); ++i) {
            Object* object = dragResolved[i].obj;
            xformObjs.push_back(object);
            xformSerials.push_back(object->serial);
        }
        resolvedXform = dragResolved;
        xformOrig = dragOrigs;
        transformAngle = 0;
        const float dx = snap ? SnapPixel(accumX, lastEsc) : accumX;
        const float dy = snap ? SnapPixel(accumY, lastEsc) : accumY;
        OpenRedo2D(this, 1, previous, dx / lastEsc, dy / lastEsc);
    } else if (drag == 2 && dragObj && UndoLast() != previous && g_transformRedoAuto) {
        float *width, *height;
        if (UI2D_ElemSize(dragObj, &width, &height)) {
            xformObjs.assign(1, dragObj);
            xformSerials.assign(1, dragObj->serial);
            xformOrig.assign(1, dragOrigPos);
            xformOrigSize.assign(1, dragOrigW);
            xformOrigSize2.assign(1, dragOrigH);
            resolvedXform.assign(1, dragBounds);
            transformAngle = dragRotation * 0.0174532925f;
            const bool opposite = transformPivot == Pivot2DOpposite && !LShiftPressed;
            transformPivot = opposite ? Pivot2DOpposite : Pivot2DIndividual;
            if (opposite) {
                float hx[8], hy[8];
                GrabPoints(dragBounds.bx0, dragBounds.by0, dragBounds.bx1, dragBounds.by1, hx, hy);
                const int far = (dragHandle + 4) % 8;
                xformPivX = hx[far]; xformPivY = hy[far];
                RotatePoint(&xformPivX, &xformPivY, dragBounds.sx, dragBounds.sy, dragRotation);
            }
            OpenRedo2D(this, 3, previous, dragOrigW > 0 ? *width / dragOrigW : 1.0f,
                                        dragOrigH > 0 ? *height / dragOrigH : 1.0f);
        }
    }
    drag = 0; dragHandle = -1; dragObj = NULL;
    ViewPortClickDown = false;
    g_redraw = true;
}

bool Editor2D::XformInProgress() const{return xform!=0||SpatialAnimationMoving(this);}
bool Editor2D::NoWrapCursor() const{return SpatialAnimationMoving(this);}
