#ifndef LAYOUTINPUT_H
#define LAYOUTINPUT_H

#include "ViewPorts/Parent.h"  // emparentar (LayoutMenuParent, LayoutSubmenu*Parent...)
void LayoutActionObject(int aId); // dispatcher del menu Object (lo usa Parent.cpp)

#include "ViewPorts/NumInput.h"  // entrada numerica / formulas (NumInputChar, W3dEvalExpr...)

#include "ViewPorts/Notifications.h"  // toasts (Notificar, NotificationsRender...)

/*
 * Ruteo de entrada COMPARTIDO (4 OS) sobre el arbol de viewports
 * (rootViewport): menus desplegables, barras de botones, clicks en los
 * paneles, teclado por hover y el pick 3D por color. Cada plataforma
 * solo traduce sus eventos nativos a estas llamadas.
 */

#include "ViewPorts.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include <string>

class Quaternion; // para la firma del trackball (EditXformRotAbs)
class Mesh;       // para la firma de MergeVertsEdit (Mesh* + Vector3&)

// ============================================================================
//  SNAP (imantado): al mover/rotar/escalar, la seleccion se "pega" a la geometria bajo el cursor. Objeto y edicion.
// ============================================================================
enum { SNAP_VERTEX=0, SNAP_EDGE, SNAP_FACE, SNAP_EDGECENTER, SNAP_FACECENTER, SNAP_ORIGIN, SNAP_KEYFRAME };   // Snap Target
enum { SNAP_CLOSEST=0, SNAP_CENTER, SNAP_MEDIAN, SNAP_ACTIVE };                   // Snap Base
struct SnapCfg {
    bool enabled;                          // ON/OFF (Shift+Tab). Boton verde si ON.
    int  base;                             // que punto de la seleccion se pega (SNAP_CLOSEST por defecto)
    int  target;                           // a que se pega (SNAP_VERTEX por defecto)
    bool afMove, afRot, afScale;           // "Affect": el snap solo actua en esas operaciones
    bool tsActive, tsEdited, tsNonEdited;  // "Target Selection": que geometria es candidata a snap
    // SOLO en target FACE: proyeccion POR VERTICE (retopologia). Cada vert movido, individualmente, se pega a la
    // superficie de OTRA geometria. faceProject = a lo largo del rayo de la vista; faceNearest = al punto mas cercano.
    bool faceProject, faceNearest;
};
extern SnapCfg g_snap;
bool SnapEnabled();  // estado efectivo del imán durante el transform 3D
void SnapToggle();   // Shift+Tab
void W3dRefresh3DTransformSnap();
// EL IMAN CON LAS FLECHAS (sin puntero): moviendo con el iman prendido, cada flecha salta al siguiente nivel de la
// geometria (ver LayoutInput.cpp). fx/fy = la flecha en la pantalla (-1, 0, 1; y para abajo). true = se movio
bool SnapByArrows();
bool SnapStepArrow(int fx, int fy);
// busca el punto de snap bajo el cursor (target actual, entre la geometria candidata). true + outWorld si engancho.
// outSx/outSy = su posicion en pantalla (para el recuadro verde). vp = el viewport 3D.
// outEdgeA/outEdgeB (opcionales): si el target es un BORDE, devuelve sus 2 extremos en MUNDO (para que el snap
// con eje bloqueado lleve el vertice a TOCAR el borde a lo largo del eje, no solo a igualar la coordenada).
bool SnapFindTarget(int mx, int my, class Viewport3D* vp, Vector3& outWorld, float& outSx, float& outSy,
                      Vector3* outEdgeA = 0, Vector3* outEdgeB = 0);
void LayoutMenuSnapTool(int mx, int my); // abre el menu Snap (boton de la barra)
extern int g_snapCurX, g_snapCurY;       // cursor durante un transform (para el snap)
extern bool g_snapHit; extern float g_snapSx, g_snapSy; // ultimo snap (para el recuadro verde)


// teclas abstractas (cada plataforma traduce las suyas)
//  Enter  = OK/activar el elemento enfocado (abre carpeta, etc.)
//  Cancel = volver/cerrar (en Symbian: tecla soft IZQUIERDA del File browser)
//  Accept = confirmar la accion principal (en Symbian: soft DERECHA = Import)
struct LayoutKey {
    enum Enum { Up, Down, Left, Right, Enter, Cancel, Accept, Backspace };
};

// cambia el modo de interaccion del objeto ACTIVO por el mismo camino que el menu Mode
// (InteractionMode + las consecuencias: g_editMesh, skin autorado al salir de Edit de huesos).
void LayoutModePick(int mode);

// true = la UI (menu/barra/panel) consumio el click; false = es de la
// escena 3D (cada plataforma decide: pick, transform, etc.)
// menu CONTEXTUAL del viewport 3D (click derecho): abre en (mx,my) el menu del modo actual
// (Object / contexto de malla en Edit / Pose). Es el MISMO menu que el boton de la barra.
void LayoutMenuContext3D(int mx, int my);
void LayoutMenuContextPointer3D(int mx, int my);
// el menu contextual del elemento con el FOCO DE TECLADO del viewport activo (el OK mantenido del N95). Posible = el OK
// que se apreto puede terminar en un menu (si no, hace lo suyo en el acto)
bool LayoutMenuContextKeyboardPossible();
bool LayoutMenuContextKeyboard();
// el menu contextual del viewport que esta en (mx, my), como el click derecho (el OK mantenido con el mouse virtual)
bool LayoutMenuContextIn(int mx, int my);

bool LayoutClickUI(int mx, int my);
// DOBLE CLICK / DOBLE TAP (renombrar en linea en el outliner) y PULSACION LARGA (tactil: agarrar una fila del
// outliner para arrastrarla, o su menu contextual al soltar sin mover). true = lo uso alguien.
bool LayoutDoubleClickUI(int mx, int my);
class UVEditor;
bool LayoutMenuContextUV(UVEditor* uv, int mx, int my);
bool LayoutLongPressUI(int mx, int my);

// click en la barra del UV editor, por ROL (BarRoleUV). Publica para que el comando de test
// 'uvbar' (W3dScript) ejercite el MISMO camino que el click real.
class UVEditor;
bool LayoutClickBarUV(UVEditor* uv, int mx, int my);

// click en la barra del IDE (selector de script / Save / Refresh), por ROL (BarRoleIDE).
// Publica para que el comando de test 'idetest' ejercite el MISMO camino que el click real.
class IDE;
bool LayoutClickBarIDE(IDE* ide, int mx, int my);

// hover de menus/barras + viewport 3D activo; true = lo consumio un menu
bool LayoutMotionUI(int mx, int my);

// teclado: menu abierto > edicion de propiedad > panel bajo el mouse
bool LayoutKeyUI(int key, int mx, int my);
bool LayoutKeyUI(int key, int mx, int my, bool repeat);
bool LayoutPropertyArrowRepeat(int dir);
void LayoutPropertyArrowRelease(int dir = 0);
bool LayoutPropertyKeyframeFocus();
bool LayoutPopupRepeat(int key); // flecha MANTENIDA al popup activo (solo ajusta valores, no navega)

// rutea una flecha/OK al viewport ACTIVO (sin mouse): propiedades/outliner.
// El 3D devuelve false (lo maneja orbit/transform). Keyboard-solo (Symbian).
bool LayoutKeyPanelActive(int key);
bool LayoutUVNavFrame(int dx, int dy, bool zoomMode); // editor UV: paneo constante (o zoom si 0) por flecha mantenida
bool LayoutTimelineNavFrame(int dx, int dy, bool zoomMode, bool panMode); // Timeline: scrub / zoom(0) / pan(*) por flecha mantenida
// ---- click / tecla al viewport que corresponde (el ruteo de PC, ahora tambien para el telefono) ----
bool LayoutClickViewport(int mx, int my);         // down: el viewport bajo el cursor pasa a activo y recibe el click
bool LayoutReleaseViewport(int mx, int my);       // up: lo suelta (cierra arrastres/undos)
bool LayoutKeyViewport(int key, bool repeat, bool translate = true); // tecla -> viewport ACTIVO (W3dInput.h)
bool LayoutKeyViewportUp(int key);

// Timeline: navegacion de la barra de transporte por teclado (soft-izq entra/sale; flechas mueven el foco; OK activa)
void LayoutTimelineBarToggle();
void LayoutTimelineBarMove(int dir);
void LayoutTimelineBarActivate();

bool LayoutMenuOpen();
bool LayoutDismissMenuOutside(int mx, int my);

// cambia el viewport activo (borde verde) a la siguiente hoja (dir=+1) o la
// anterior (-1), dando la vuelta. Sin mouse es la unica forma de elegirlo.
void LayoutCycleActiveViewport(int dir);

// abre/cierra la barra de menu del viewport activo (soft-izquierda en Symbian)
void LayoutToggleBarActiveViewport();

// redimensiona el viewport activo en un eje (dx izq/der, dy arr/ab) ajustando
// el divisor del ancestro correcto. verde+flechas en Symbian.
void LayoutResizeActiveViewport(int dx, int dy, float step);
// arrastre de la ESQUINA (boton de menu) de un viewport: mueve su borde izq (dx) y sup (dy). El
// superior-izquierdo no se mueve; uno pegado al borde izq solo sube/baja. Ver .cpp.
void LayoutResizeCorner(ViewportBase* aVp, int dx, int dy);

// arrastre de la barra de scroll: true si hay una agarrada; Soltar la
// suelta (PC lo llama al soltar el boton izquierdo)
bool LayoutInDrag();
bool LayoutPopupDragging(); // el picker arrastrando (cursor violeta)
void LayoutRelease(int mx, int my);

// menu de snap: shift+S (mueve seleccion / cursor 3D, )
bool LayoutCurveEditing();
void LayoutMenuSnap(int mx, int my);

// menu ADD en el cursor: shift+A (object mode). Mismo MenuAdd de la barra.
void LayoutMenuAdd(int mx, int my);

// menu DELETE de Edit Mode (X / Backspace): sale cerca de (mx,my). Devuelve true
// si lo abrio (estamos en Edit Mode); false en Object Mode (el caller borra objetos).
bool LayoutDeleteEdit(int mx, int my);
void LayoutApplyMenu(int mx, int my); // Ctrl+A (Object Mode): abre el menu Apply (Location/Rotation/Scale/All) en el cursor
// INSERT KEYFRAME (i): dispatch UNICO por contexto (pose 3D / pose 2D / vertices / UV / objeto).
// 'canales' = mascara KfChannelLoc/Rot/Scl (Animation.h); los contextos de VERTICES y UV la IGNORAN
// (una pose de vertices no tiene canales) e insertan directo.
// 'fromUV' = lo pide el UV EDITOR (su I / su menu Animation): manda el modo del UV (pose 2D o
// capa uv) en vez del InteractionMode del 3D. Sin eso, con el 3D en Edit Mode la I del UV
// keyframeaba VERTICES en vez del mapeo.
void InsertKeyframeContext(int channels, bool fromUV = false);
// abre el desplegable de canales en el cursor. En vertices/UV NO abre nada: inserta de una.
void LayoutMenuInsertKeyframe(int mx, int my, bool fromUV = false);
// pone/saca el submenu de canales al item 'idxItem' de un menu segun el contexto (ver arriba)
class PopupMenu;
PopupMenu* LayoutInsertKeyMenu(bool fromUV = false);
void LayoutSyncInsertKeySubmenu(PopupMenu* menu, int idxItem, bool fromUV = false);
void LayoutMaximize();    // maximiza/restaura el viewport activo a pantalla completa (toggle, no destructivo)
bool LayoutIsMaximized(); // hay un viewport en fullscreen?
void LayoutResetMaximized(); // limpiar el flag de maximizado (al abrir proyecto: el arbol es nuevo)
void LayoutPureGameToggle(); // MODO JUEGO PURO (N95 VERDE+0): 3D fullscreen con vista de camara y CERO editor

// menu TRANSFORM PIVOT POINT (objeto + edit): sale cerca de (mx,my). Setea el
// pivote (g_transformPivot) que usan rotar/escalar.
int TransformPivotIcon();
void LayoutMenuPivot(int mx, int my, bool above = false);
// variante 2D del mismo menu (editor UV): sin "Active Element" (el UV no tiene elemento
// activo). Mismo g_transformPivot y misma accion.
void LayoutMenuPivotUV(int mx, int my);
// menu de ORIENTACION (Global/Local/Normal/View) desde la barra de HERRAMIENTAS: crece hacia arriba
void LayoutMenuOrientToolbar(int sx, int syTop);

// ===== TRANSFORM de sub-elementos en EDIT MODE (G/R/S sobre verts/aristas/caras) =====
// Mueve/rota/escala los VERTICES seleccionados de la malla en edicion (no el
// objeto). Reusa el estado del transform de objetos (estado/axisSelect/orientacion/
// pivot/cam). El dispatch del viewport ramifica aca cuando InteractionMode==EditMode.
bool EditXformStart(int est, int axis); // arranca un transform de malla (G/R/S): setea estado/eje + captura undo
bool EditXformActive();              // hay un transform de malla en curso
void EditXformSnapshot();            // snapshot de la seleccion (lo llaman los starters G/R/S)
void ClipMirrorReset();              // (def. en MeshEdit.cpp) olvida los verts "pegados" al plano del mirror clipping
// (def. en MeshEdit.cpp) MERGE de la seleccion: 0 At Center, 1 At Cursor (cursorLocal), 2 Collapse, 3 By Distance(<dist)
void MergeVertsEdit(Mesh* m, int mode, float dist, const Vector3& cursorLocal, bool captureUndo = true);
void EditXformRestart();          // restaura al snapshot (cambio de eje X/Y/Z)
void EditXformConfirm();          // fija: recalcula bordes + normales de lo movido (salvo Mesh > Normals > Lock Normals)
void EditXformCancel();           // descarta: restaura el snapshot
void EditXformStartExtrude(const Vector3& normalLocal); // move de la tapa del extrude
void EditXformNumValue(float v, bool fromPointer = false);
void ProportionalEditXformUpdate(); // proportional editing: cambio el radio en medio del transform -> pesos + reescritura
void LayoutProportionalMenu(int mx, int my); // menu del proportional editing (icono de la curva de la barra)
class ViewportBase;
void LayoutChangeViewportType(ViewportBase* v, int aId); // (harness) cambia el tipo de un viewport: 0=3D 1=outliner 2=props 3=UV 4=timeline...
void LayoutExtrudeFaces();  // E: extruye la seleccion (vert/arista/cara) + arranca el move
bool ExtrudeInProgress();   // el transform en curso es un extrude (para el boton "Repeat" del toolbar)
void LayoutShrinkFatten();  // Alt+S: mueve cada vertice sel por SU normal (Shrink/Fatten)
bool EditShrinkActive();    // el transform en curso es un Shrink/Fatten (reusa EditScale)
void LayoutDuplicateEdit(); // Shift+D en edit: duplica la seleccion + move libre
void LayoutRipEdit();       // V en edit: separa la malla a lo largo de la seleccion
void LayoutConnectVerticesEdit(); // J en edit: Connect Vertex Path (corta las caras entre 2 vertices)
// VERTEX SLIDE: desliza cada vertice seleccionado por una de sus aristas, de 0% (donde esta) a 100%
// (encima del vecino). Shift+V lo arranca; la segunda G lo prende/apaga sobre un move en curso.
// las opciones del DESLIZAR VERTICES (G G / Shift+V) y su panel "Vertex Slide" (despues de confirmar):
// el factor (0 = donde estaba, 1 = encima del vecino), Even (la misma distancia para todos), Flipped (con Even, medido
// desde la otra punta), Clamp (no pasar de las puntas) y Correct UVs (el UV acompania: lo pintado no se deforma)
struct VertexSlideOptions { float factor; bool even, flipped, clamp, correctUV; };
VertexSlideOptions& VertexSlideCurrentOptions();
void  VertexSlideRedoApply();   // rehace el ultimo deslizar con las opciones de ahora
void  LayoutSlideVerticesEdit();
void  EditSlideToggle();
void  EditSlideMouse(int dx, int dy);
bool  EditSlideKey(int which);   // 0=izq 1=der (0%..100%), 2=arriba 3=abajo (cambia de direccion)
bool  EditSlideActive();
float EditSlideFactor();
void LayoutSeparateEdit();  // P en edit: mueve las caras seleccionadas a un mesh NUEVO (Separate)
void LayoutNewFaceEdit();   // F: crea arista/cara desde los verts seleccionados
void LayoutShade(bool smooth); // Face > Shade Smooth/Flat (redondea/aplana)
void LayoutAddNormalClipboard(PopupMenu* menu);
void LayoutRecalcNormals();    // Recalculate Normals (re-orienta hacia afuera + panel Inside)
void LayoutFlipNormals();      // Flip: invierte las normales de la seleccion (o todas)
void LayoutTriangulate();      // Face > Triangulate Faces (Ctrl T): parte las caras sel de >3 lados en tris
void LayoutTrianglesToQuads();
struct TrianglesToQuadsOptions;
TrianglesToQuadsOptions& LayoutTrianglesToQuadsOptions();
void LayoutTrianglesToQuadsAdjust();
void LayoutMarkSharp(bool sharp);     // Edge > Mark/Clear Sharp (borde afilado en malla smooth)
void LayoutMenuSharp(int mx, int my); // tecla W: menu Mark/Clear Sharp en el cursor
void LayoutMenuUV(int mx, int my);    // tecla U: menu UV (Mark Seam + proyecciones) en el cursor
void LayoutSelectLinked(int mx, int my, bool deselect); // L / Shift+L sobre una isla
// navegacion de seleccion por teclado en Edit Mode (lapiz + flechas de Symbian)
bool EditSelAdvance(int step, bool extend); // lapiz/flecha: avanza el activo (+1/-1); extender=mantiene
bool EditSelAllToggle();                    // lapiz+arriba: todo <-> nada
bool EditSelToggleCurrent();                // lapiz+abajo: togglea el indice activo

// ===== LOOP CUT AND SLIDE (Ctrl+R) — modal compartido 4 OS =====
bool  LoopCutActive();                    // hay un loop cut en curso (preview o slide)
void  LoopCutStart(int mx, int my);       // Ctrl+R: entra al modal (fase preview)
void  LoopCutMotion(int mx, int my);      // motion: sigue la arista (preview) / ajusta factor (slide)
void  LoopCutWheel(int dir);              // rueda: +/- cortes (solo en preview)
void  LoopCutClickLeft(int mx, int my);   // click izq: aplica+slide / confirma
void  LoopCutClickRight();                // click der: factor 0 + confirma
void  LoopCutCancel();                    // Esc: descarta
void  LoopCutRedoApply(int cuts, float factor); // panel redo: re-corta desde el snapshot (misma arista y correct UV)
// idem con TODAS las opciones del panel: correctUV (interpolar uv/color en el corte) y edgeSel = cual de las
// aristas candidatas del primer quad (0..LoopCutGetCandN()-1) es la de entrada del corte (= la direccion)
void  LoopCutRedoApply(int cuts, float factor, bool correctUV, int edgeSel);
int   LoopCutGetCuts();
float LoopCutGetFactor();
bool  LoopCutGetCorrectUV();
int   LoopCutGetCandN();
int   LoopCutGetCandSel();
int   LoopCutGetEdge();          // arista (edit mesh) de entrada del corte actual
int   LoopCutGetCand(int i);     // arista candidata i
void  LoopCutKey(int dir);              // flechas en el modal (0=izq 1=der 2=arriba 3=abajo)
void  LoopCutOrientConfirmKeyboard();   // Enter en orientacion (teclado): confirma la direccion -> preview clasico
bool  LoopCutOrienting();               // true en la fase de elegir orientacion del quad
void  LayoutLoopCutFromActive();        // menu Edge/Face: loop cut sobre el borde/quad ACTIVO
void  LoopCutRenderPreview();           // dibuja el preview (lo llama el viewport 3D)

// Loop Select (menu Select). tipo: 0=Edge Loop, 1=Edge Ring (modo borde), 2=Face Loop (modo cara).
// Edge: opera sobre el borde ACTIVO (direccion obvia). Face: arranca un modal de direccion
// (las flechas eligen 1 de las 2; OK/click acepta) porque una cara tiene 2 sentidos posibles.
void  LayoutLoopSelectActive(int type);
bool  LoopSelOrienting();              // true en el modal de elegir direccion (desde una cara)
void  LoopSelKey(int dir);             // flechas en el modal (0/2 = sentido A, 1/3 = sentido B)
void  LoopSelConfirm();                // OK / click / enter: acepta la seleccion actual
// loop select en una posicion (mouse virtual de Symbian: lapiz+OK). false si no pickeo.
bool  LayoutLoopSelectInPos(int mx, int my, int vx, int vy, int vw, int vh, int screenH);

// Pick Shortest Path guiado (menu Select): 2 clicks con cartel-tutorial. fill = rellena la region.
// El click se intercepta en ScenePick3D -> anda igual en PC (mouse) y Symbian (mouse virtual+OK).
void  LayoutPickPathStart(bool fill);
void  LayoutPickPathCancel();          // ESC / click der: sale del modo guiado
bool  PickPathGuided();                // true mientras espera los 2 clicks
// modo guiado de 1 click: Select Linked (desde el menu) y Loop Select sin elemento activo
void  LayoutSelectLinkedGuided(bool deselect); // pide click sobre la isla
void  LayoutGuidedCancel();              // ESC / click der: sale del modo guiado de 1 click
bool  GuidedUnClickActive();             // true mientras espera el click
// menu de contexto de Edit Mode (W / boton de barra): abre el menu Vertex/Edge/Face
// segun el sub-modo, en (mx,my). Los menus son separados (no submenus de "Mesh").
void LayoutMenuEditContext(int mx, int my);
class PopupMenu;
PopupMenu* LayoutSubmenuEditVertex();   // los menus Vertex / Edge / Face (W y submenus de "Mesh")
PopupMenu* LayoutSubmenuEditEdge();
PopupMenu* LayoutSubmenuEditFace();
PopupMenu* LayoutSubmenuEditTransform(bool includeSlide);
// menu de contexto del EDIT MODE de ARMATURE (Fase 3): Extrude/Duplicate/Delete/Disconnect en (mx,my)
void LayoutMenuArmEdit(int mx, int my);
// submenus reutilizables para embeber en los menus de barra construidos en ViewPort3D.cpp
// (el menu "Mesh" de Edit Mode: Transform arriba, Snap y Delete; y el menu Object: Set/Clear Parent):
PopupMenu* LayoutSubmenuBoneSnap();
PopupMenu* LayoutAddIKMenu();
PopupMenu* LayoutSubmenuSnap();        // Snap (cursor/seleccion) -> menu Mesh
PopupMenu* LayoutSubmenuDelete();      // Delete (vertices/aristas/caras/loops) -> menu Mesh
PopupMenu* LayoutSubmenuMerge();       // Merge (At Center/Cursor/Collapse/By Distance) -> menu Mesh
PopupMenu* LayoutSubmenuNormals();     // Normals (Recalculate + Flip) -> menu Mesh
void LayoutMenuMerge(int mx, int my);  // tecla M en Edit Mode: abre el menu Merge en el cursor

// ===== ENTRADA NUMERICA / FORMULAS durante un transform (COMPARTIDA 4 OS) =====

// caja de texto editable (reutilizable): el struct + el ruteo viven en libs/WhiskUI/widgets/TextField.h
#include "WhiskUI/widgets/TextField.h"
// aplican un paso del transform (dx,dy de pantalla), igual que las de objetos
void EditXformTranslation(int dx, int dy, float speed);
void EditXformTranslationWorld(const Vector3& T);   // absoluta (mundo): la usa el gizmo
void EditXformRotAxis(int dx, int dy);
void EditXformRotOrbital(int dx, int dy);
void EditXformRotAbs(const Quaternion& qAbs); // trackball (delta absoluto desde el inicio)
void EditXformScale(int dx, int dy, float factor);
void EditXformScaleSet(float f);   // el factor absoluto respecto de la seleccion al iniciar
Vector3 EditXformPivotWorld();     // el pivote del transform de malla en curso (mundo)
// valores acumulados para la barra de estado (Translate/Scale; la rotacion usa gAngleTransform)
Vector3 EditXformTransDelta();
float   EditXformScaleFactor();
float   EditXformShrinkAmt(); // distancia por la normal (Shrink/Fatten)

// dibuja el desplegable abierto encima de todo (ortho de pantalla)
void LayoutRenderMenu(int screenW, int screenH);

// FPS: llamar 1x por frame con el reloj de pared en ms (cada plataforma el suyo)
void LayoutTickFPS(unsigned long wallMs);
void LayoutFPSIdle();

// Tab: alterna Object<->Edit Mode si el activo es una malla (true si alterno)
bool LayoutToggleEditMode();
class Curve;
bool LayoutConvertCurveToMesh();
void LayoutCurveCapturePointEdit(Curve* curve);
// La accion del menu Add del viewport3d (los mismos ids que arma ViewPort3D::MenuAdd). Publica: es POR DONDE se
// crea todo objeto nuevo, asi que el que quiera crear uno (menu, atajo, test) entra por el mismo lado.
// El menu Add es declarativo (ver la tabla ADD[] en LayoutInput.cpp). Estas son las acciones de sus items, por si
// hace falta invocarlas directo (atajos, tests). LayoutBuildMenuAdd arma el menu desde la tabla.
void LayoutBuildMenuAdd();
// EL layout por defecto del editor (ver el dibujo en LayoutInput.cpp): [3D grande / timeline
// chico] a la izquierda, [outliner 40 % arriba / propiedades abajo] a la derecha. Lo usan el
// arranque sin archivo y el fallback de un .w3d sin bloque Layout. 'vp3dOut' (opcional)
// devuelve el Viewport3D creado, para dejarlo como viewport activo.
class Viewport3D;
ViewportBase* LayoutDefault(int w, int h, Viewport3D** vp3dOut);
void AddCube(); void AddPlane(); void AddVertex(); void AddReference();
// el selector de textura le dio su imagen ('path', ya cargada en 't') a 'mat': si es la de una Reference recien creada,
// el plano toma la proporcion de la imagen (ver LayoutInput.cpp). Lo llama cada plataforma al cargar la textura base
class Material; class Texture;
void LayoutReferenceTexture(Material* mat, const std::string& path, const Texture* t);
// Lock Orbit: arrastrar PANEA en vez de orbitar. Togglea y avisa con un cartel. false = no hay viewport3d.
bool LayoutLockOrbitToggle();

// deriva g_editMesh del modo + objeto activo. Llamar al cambiar de modo/objeto.
// COMPARTIDA PC+Symbian (antes solo la corria el render de PC -> Symbian quedaba sin edicion).
void UpdateActiveEditMesh();

// seleccion 3D por color picking (compartida); (mx,my) en pantalla,
// (vx,vy,vw,vh) el rect del viewport 3D, arbol arriba-izquierda
bool ScenePick3D(int mx, int my, int vx, int vy, int vw, int vh, int screenH);

// mover el cursor REAL del mouse (PC: SDL_WarpMouse; Symbian: el
// cursor virtual); lo usan los drags que no deben salirse de un rect
extern void (*LayoutWarpMouse)(int x, int y);

// importar OBJ: el dialogo de archivos es de cada plataforma
extern void (*LayoutImportObj)();
extern void (*LayoutImportFbx)();
extern void (*LayoutImportGltf)(); // Add > Imports > glTF
extern void (*LayoutImportGlb)();  // Add > Imports > GLB
extern void (*LayoutImportStl)();  // Add > Imports > STL
// el arbol cambio (cambio de tipo / expand / split): la plataforma
// refresca sus punteros cacheados si los tiene
extern void (*LayoutChangedTree)();

#endif
