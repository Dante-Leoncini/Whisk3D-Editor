#ifndef EDITOR2D_H
#define EDITOR2D_H

#include "ViewPorts/ViewPorts.h"
#include "ViewPorts/WithBorder.h" // borde (verde si activo), igual que UV/Outliner
#include "WhiskUI/render/UIOverlay.h"     // dibujo compartido de la UI 2D (mismo que el viewport 3D)
#include "ViewPorts/Gizmo.h"       // Gizmo2DClient: el gizmo 2D sobre los elementos elegidos
#include <vector>

// ROLES estables de los botones de la barra del Editor 2D (dispatch por rol via BarRoleBtn,
// NO por indice: agregar/reordenar botones no rompe nada; mismo esquema que el 3D y el UV).
enum BarRole2D {
    BR2D_Select = 1, // todo / nada / invertir
    BR2D_Add,        // crear elementos 2D
    BR2D_Object,     // transformar / duplicar / emparentar / borrar
    BR2D_View,       // zoom / vista de juego
    BR2D_Pivot, BR2D_Orientation, BR2D_Overlays, BR2D_Mode
};

// ROLES de la TOOLBAR inferior del Editor 2D (mecanismo compartido de ViewportBase).
enum ToolbarRole2D {
    TBR_2DHist = 1,   // .. TBR_2DHist+2: historial MRU (Move/Rotate/Scale de elementos)
    TBR_2DUndo = 10, TBR_2DRedo, TBR_2DDelete, TBR_2DSnap, TBR_2DOrientation, TBR_2DDuplicate
};

enum Editor2DPivotMode { Pivot2DMedian, Pivot2DActive, Pivot2DCursor, Pivot2DIndividual, Pivot2DOpposite };
enum Editor2DOrientation { Orient2DGlobal, Orient2DLocal, Orient2DView };

// =====================================================================
//  Editor 2D — lienzo para INTERFACES de juegos/programas (HUD, menus),
//  juegos 2D y animacion 2D. Mismo manejo que el UV Editor:
//    rueda del mouse       = zoom (hacia el cursor)
//    boton del MEDIO + mover = paneo
//    flechas               = paneo con teclado
//
//  V1: el lienzo con grilla + el marco de "pantalla" de referencia
//  (1080x1920, un celular en vertical: el caso de los slots). Sobre esto
//  se monta la edicion del objeto UI (widgets, imagenes, export).
// =====================================================================
class Editor2D : public ViewportBase, public WithBorder, public Gizmo2DClient {
    public:
        int ViewportKind() const { return 6; } // 1=3D 2=outliner 3=props 4=UV 5=timeline 6=2D

        float zoom;           // px de pantalla por px de lienzo (arranca ajustado al viewport)
        bool  zoomInitialized; // el primer Render calcula el zoom "que entre comodo" UNA vez
        float panX, panY;     // desplazamiento de la vista, en pixeles de viewport
        int   lastMx, lastMy; // para el delta del paneo con boton del medio

        // VISTA DE JUEGO (numpad 0 / menu View > "Game View"): el analogo de la vista de
        // camara de Blender. El lienzo se ENCAJA en el rect UTIL del viewport (el viewport
        // MENOS su barra de menu) con la misma cuenta que hace el runtime en W3dGameRender,
        // y se apagan TODOS los adornos de edicion: se ve lo mismo que en el dispositivo.
        // Mientras dura, el zoom y el paneo se CONGELAN (no se pisan: al salir vuelve el
        // encuadre exacto que habia). Es POR VIEWPORT (como ViewFromCameraActive del 3D),
        // no global: se puede tener un viewport 2D editando y otro mostrando el juego.
        bool  gameView;

        // CURSOR 2D (en px de lienzo): pivote opcional + referencia. Shift+click lo coloca.
        float cursor2DX, cursor2DY;
        bool  cursorPlaced;   // false = sigue el centro de la ventana
        // PIVOTE de transformacion: desde donde se gira. 0=centro de la seleccion (mediana),
        // 1=elemento activo, 2=cursor 2D. Se elige en el boton de la barra.
        int   pivotMode;
        int orientation;
        bool showOverlays, showGizmo, showCursor, snap;
        bool touchTransform;
        float transformAngle, scaleAngle;    // la orientacion activa en radianes
        int transformPivot;      // pivote capturado al iniciar la operacion
        UI2DPos dragBounds;
        float dragRotation;
        std::vector<unsigned> xformSerials;
        void SetOrientation(int value);
        float TransformAxisAngle() const;
        void MoveDelta(float& dx, float& dy) const;
        void ScaleFactors(float& fx, float& fy) const;
        void ApplyScale(float fx, float fy);
        void PlaceCursorAtPointer();
        void CursorToSelection();
        void SelectionToCursor();
        void SelectAt(int sx, int sy, bool onlyWhenUnselected);
        void CycleVisibleSelection(int direction);
        void SelectVisible(bool select);
        bool TouchDrag(int sx, int sy, bool begin);
        void TouchTap(int sx, int sy);

        // TRANSFORM 2D en curso (G = mover, R = rotar, S = escalar; X/Y restringen el eje)
        int   xform;           // 0=nada 1=mover 2=rotar 3=escalar
        int   xformAxis;       // 0=libre 1=solo X 2=solo Y
        int   xformMx, xformMy;                 // mouse al iniciar (pantalla)
        std::vector<Object*> xformObjs;         // los elementos que se estan transformando
        std::vector<Vector3> xformOrig;         // su pos original (para aplicar/cancelar)
        std::vector<float>   xformRotOrig;      // su rot2d original
        std::vector<float>   xformOrigSize;     // escalar: tam (texto) / ancho (imagen) original
        std::vector<float>   xformOrigSize2;    // escalar: alto original (imagen)
        std::vector<UI2DPos> resolvedXform;     // su posicion en PANTALLA al iniciar
        float xformPivX, xformPivY;             // pivote en px de PANTALLA (al iniciar)

        // ARRASTRE directo con el mouse: mover un elemento agarrandolo, redimensionar una
        // imagen por sus puntos de agarre (esquinas/bordes) o el marco del lienzo (responsive)
        int   drag;            // 0=nada 1=mover elemento 2=resize imagen 3=resize lienzo
        int   dragHandle;      // 0=arr-izq 1=arriba 2=arr-der 3=der 4=aba-der 5=abajo 6=aba-izq 7=izq
        Object* dragObj;       // el elemento agarrado (drag 1 y 2)
        Vector3 dragOrigPos;   // su pos al iniciar
        float dragOrigW, dragOrigH;   // ancho/alto originales (imagen o lienzo)
        int   dragMx, dragMy;         // mouse al iniciar (pantalla)
        bool  dragStep;               // el mover ya supero el umbral anti-accidente
        std::vector<UI2DPos> dragResolved;
        std::vector<Vector3> dragOrigs;

        // ACUMULADORES wrap-safe: el cursor se envuelve en los bordes (como el 3D) y ese
        // salto no debe sumar. Las acciones usan esto, nunca (mouse - inicio).
        float accumX, accumY;   // delta acumulado, en px de pantalla
        float accumAng;         // angulo acumulado alrededor del pivote (radianes)
        float accumFactor;      // factor de escala acumulado (multiplicativo)
        bool  actionFirstMov; // el 1er motion tras iniciar no suma (lastMx puede estar viejo)
        bool  moveAfterDuplicate; // Shift+D: el proximo Render arranca el mover de las copias

        // estado del ultimo Render (para pasar de pantalla a lienzo fuera del dibujo)
        float lastFx, lastFy, lastEsc;
        float lastCanvasW, lastCanvasH;
        std::vector<UI2DPos> positions;        // posicion resuelta de cada elemento (pantalla)

        Editor2D();
        virtual ~Editor2D();

        void Render() W3D_OVERRIDE;
        void Resize(int newW, int newH) W3D_OVERRIDE;
        void event_mouse_motion(int mx, int my) W3D_OVERRIDE;
        bool event_finger_scroll(int px, int py, int dx, int dy) W3D_OVERRIDE;             // touch: 1 dedo panea
        void event_finger_gesture(float zoomDelta, float panDx, float panDy) W3D_OVERRIDE; // touch: 2 dedos zoom+paneo
        bool event_finger_pinch(float cx, float cy, float panDx, float panDy,              // ...zoom anclado a los dedos
                                float sepX0, float sepY0, float sepX1, float sepY1) W3D_OVERRIDE;
        // ===== GIZMO 2D (Gizmo.h) sobre los elementos elegidos: arranca el MISMO G/R/S (StartXform2D), alrededor
        // del pivote del menu Pivot (mediana / elemento activo / cursor 2D) =====
        bool Gizmo2DPivot(float& lx, float& ly) W3D_OVERRIDE;
        float Gizmo2DAngle(int mode) const W3D_OVERRIDE;
        bool Gizmo2DVisible() const W3D_OVERRIDE { return showOverlays && showGizmo; }
        bool Gizmo2DInZone(float lx, float ly) const W3D_OVERRIDE;
        bool Gizmo2DStart(int mode, int axis) W3D_OVERRIDE;
        void Gizmo2DApply(float dx, float dy, float ang, float f) W3D_OVERRIDE;
        void Gizmo2DConfirm() W3D_OVERRIDE;
        void Gizmo2DCancel() W3D_OVERRIDE;

        void Pan(float dx, float dy); // compartido PC/Symbian (flechas / touch)
        void ZoomCenter(int dir);     // zoom centrado (teclado / pinch)
        void button_left() W3D_OVERRIDE;     // confirmar transform / Shift+click = colocar el cursor 2D
        void button_right() W3D_OVERRIDE;    // cancelar transform
        // transform 2D
        void StartXform2D(int mode);   // 1=mover 2=rotar (captura seleccion + pivote)
        void ApplyXform2D(int mx, int my);
        void XformArrow(int dx, int dy, float step);
        void ConfirmXform2D();
        void CancelXform2D();
        // ---- hooks del TRANSFORM UI COMPARTIDO (TransformUI.cpp): barra de info, entrada
        // numerica exacta (en px de LIENZO), warp del cursor y tilde/cruz/X/Y de la toolbar.
        // Mismo mecanismo que el 3D y el UV editor, sin duplicar codigo. ----
        bool XformInProgress() const W3D_OVERRIDE;
        bool NoWrapCursor() const W3D_OVERRIDE;
        void XformNumValue(float v) W3D_OVERRIDE;   // v en px de lienzo (mover) / grados / factor
        void XformConfirm() W3D_OVERRIDE;           // gate: expresion invalida NO confirma
        void XformCancel() W3D_OVERRIDE;
        void XformToggleAxis(int axis) W3D_OVERRIDE; // teclas X/Y y botones de la toolbar
        std::string XformTextBar() W3D_OVERRIDE;     // texto de la barra de info (px)
        void event_key_down(int keyCode, bool repeat) W3D_OVERRIDE; // flechas = paneo
        void event_mouse_wheel(float dy, int mx, int my) W3D_OVERRIDE;
        // IMPRESCINDIBLE: resetear ViewPortClickDown al soltar (sino viewPortActive se congela
        // y el borde verde/resize dejan de andar; mismo gotcha documentado en UVEditor).
        void mouse_button_up(int button) W3D_OVERRIDE;
        // toolbar inferior compartida (ToolbarBase): Mover/Rotar/Escalar de elementos (MRU).
        // Oculta en vista de juego y durante el Play (el juego se mira limpio, como el 3D).
        bool ToolbarVisible() const W3D_OVERRIDE;
        void ToolbarSync() W3D_OVERRIDE;
        void ToolbarActionRole(int role) W3D_OVERRIDE;
        // mapeo canvas->screen (centro cx,cy del marco y escala s), igual que usa Render.
        void ParamsCanvas(float& cx, float& cy, float& s) const;
        // rect UTIL del viewport (todo MENOS la barra de menu), en coords LOCALES del viewport
        void UsefulRect(int* uy, int* uh) const;
        // VISTA DE JUEGO: fija (o limpia) el override del tamano de ventana (UI2D_OverrideWindow)
        // para que el LIENZO sea el rect util de ESTE viewport. Lo llaman Render (cada frame:
        // sigue los resize) y SimJuego antes de mapear el input (Editor2DFeedOverride).
        void UpdateOverrideCanvas();
        void PublishGameUI();
    private:
        void UpdateCanvasMapping();
        void PublishGameMapping();
        void PivotInScreen(float* px, float* py);   // el pivote actual, en px de pantalla
        void ApplyDrag(int mx, int my);             // mueve/redimensiona segun el drag activo
};

// (el viejo Editor2DXformActivo se reemplazo por el hook COMPARTIDO ViewportBase::XformInProgress:
//  controls.cpp envuelve el cursor con el mismo chequeo para el Editor 2D y el UV editor)
// acciones compartidas con los menus de la barra (LayoutInput) y los atajos
void Editor2DDuplicateSelection(Editor2D* ed);  // duplica la seleccion 2D (copias +20,+20)
void Editor2DSelect(int mode);                  // 0 = todo, 1 = nada, 2 = invertir (solo 2D)
bool LayoutDismissEditor2DHeader();
void Editor2DZoom1a1(Editor2D* ed);             // zoom 1:1 (pixel-perfect) + vista centrada
void Editor2DZoomExact(Editor2D* ed, int n);    // zoom exacto xN, centrado
void Editor2DFrameSelection(Editor2D* ed);      // encuadrar lo seleccionado (numpad .)
void Editor2DFrameBounds(Editor2D* ed, float cx0, float cy0, float cx1, float cy1);
// VISTA DE JUEGO (numpad 0 / menu View): prende o apaga el modo en ESE viewport 2D
void Editor2DGameView(Editor2D* ed, bool on);
// SimJuego (input del Play): si 'vp' es un Editor2D, re-fija su override de lienzo ANTES de
// mapear screen->canvas, asi el input usa el MISMO lienzo que el ultimo dibujo aunque haya
// varios viewports 2D (el que alimenta gana). No hace nada si vp no es un viewport 2D.
void Editor2DFeedOverride(ViewportBase* vp);
void LayoutMenuContext2D(Editor2D* editor, int x, int y);
void LayoutMenuOrientation2D(Editor2D* editor, int x, int y, bool toolbar = false);
void Editor2DHideSelection(bool show);
void Editor2DDeleteSelection();                 // borra la seleccion (popup de confirmacion)

#endif // EDITOR2D_H
