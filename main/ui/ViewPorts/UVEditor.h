#ifndef UVEDITOR_H
#define UVEDITOR_H

#ifdef _WIN32
#ifndef W3D_SYMBIAN
    #include <windows.h>
#endif
#endif

#include "ViewPorts/ViewPorts.h"
#include "ViewPorts/WithBorder.h" // borde (verde si activo) como Outliner/Properties
#include "ViewPorts/Gizmo.h"     // Gizmo2DClient: el gizmo 2D sobre los UVs elegidos

class Mesh; // pick UV (la seleccion vive en Mesh::uvSelVert)
class Texture;
void CommitUVEdit(Mesh* mesh, const std::vector<char>& changed);

// ROLES estables de los botones de la barra del UV editor. El dispatch (LayoutClickBarUV) y la
// visibilidad (SyncBar) los buscan por ROL (BarRoleBtn), NO por indice -> agregar/reordenar
// botones no rompe nada (mismo esquema que BarRole3D en el 3D).
enum BarRoleUV {
    BRUV_Mode = 1,  // selector de modo del UV: Objeto / Edicion / Pintura de pesos / Huesos / Pose
                    // (desplegable, como el Mode del 3D; ver el enum UVModo* mas abajo). El modo OBJETO
                    // es el de arriba de todo: elige QUE se edita (la geometria o uno de los rigs 2D).
    BRUV_View,      // checkboxes (Sync Selection / Repeat Texture / Chrome UV) + Frame Selected / Frame All
    BRUV_SelMode,   // VERTICE (solo icono). Con BRUV_SelEdge / BRUV_SelFace: los tres de un click, como el 3D
    BRUV_Pivot,     // Transform Pivot (solo icono, = el del 3D)
    BRUV_UV,        // menu "UV": transformaciones y cursor 2D
    BRUV_Texture,   // dropdown: que textura/parte ver
    BRUV_Mipmap,    // dropdown: inspector de la piramide de la textura mostrada (Auto / un nivel)
    BRUV_Animation, // menu Animation: keyframes de la VERTEX ANIM activa (icono keyframe, como BR_Animation)
    BRUV_Add,       // menu Add: crear el ARMATURE 2D del mesh / agregar huesos (icono +, como BR_Add)
    BRUV_Armature,  // menu Armature (solo en UVModeBones): Extrude/Duplicate/Delete/Set Parent/Clear Parent
    BRUV_Edit,      // "Edit": entra/sale de la PINTURA DE TEXTURA (UVModeTexture)
    BRUV_Save,      // icono diskette: Save Texture / Make External... / Make Internal (texturas en memoria: "*")
    BRUV_Select,    // menu Select (icono seleccion, CALCADO del BR_Select del 3D): All / None /
                    // Invert / Select Linked. Contextual: en edicion opera los UVs, en Huesos/Pose
                    // los huesos 2D. Oculto en pintura de pesos (ahi no hay seleccion que operar).
    BRUV_UVMap,     // dropdown: QUE mapa UV de la malla se ve y se edita (el activo, en verde) + "New UV Map"
    BRUV_SelEdge,   // ARISTA (un click; ver BRUV_SelMode)
    BRUV_SelFace,   // CARA (un click)
    BRUV_Snap       // imán y opciones de ajuste del editor UV
};

// MODO del editor UV. Es un estado PROPIO del viewport, NO el InteractionMode global del 3D:
//  - el WeightPaint global cambia toda la app (seleccion, gizmos, menus del 3D); aca se quiere
//    pintar pesos EN el UV mientras el 3D sigue en Edit Mode (el flujo de rigging 2D),
//  - y con varios UV editors abiertos cada uno puede estar en su modo.
// Por eso NO se sincronizan (decision documentada; si a futuro conviene espejarlos, es un solo
// punto: el setter del menu Modo en LayoutInput.cpp).
enum UVEditorMode {
    UVModeEdit    = 0,  // seleccionar/mover/rotar/escalar UVs (el "Edit Mode" de la GEOMETRIA)
    UVModeWeights = 1,  // pintura de pesos: relleno por peso + pincel (Fase 2, edit/WeightPaint.cpp)
    UVModeBones   = 2,  // ARMATURE 2D del mesh: EDITAR los huesos (mover puntas/extruir/borrar)
    UVModePose    = 3,  // ARMATURE 2D del mesh: POSAR (G/R/S 2D -> los UV pesados siguen al hueso)
    UVModeObject  = 4,  // DEFAULT: elegir QUE se edita. Se dibujan la geometria (los UVs) y TODOS
                        // los armatures 2D de la malla; el click selecciona la entidad bajo el
                        // cursor (armature 2D si le pegas a un hueso, si no la geometria) y Tab
                        // entra a editar la seleccionada. Ver uvObjArm mas abajo.
    UVModeTexture = 5   // PINTURA DE TEXTURA (boton "Edit" de la barra): el pincel pinta los pixeles de la
                        // textura base o de una entrada Mix (io/EditedTexture.h);
                        // abajo, la fila radio/valor + el color y la curva del pincel.
};

// ROLES de la TOOLBAR inferior del UV editor (mecanismo compartido de ViewportBase).
// Los TBR_Pincel*/TBR_Group son los CONTROLES DEL PINCEL (Fase 2) y estan COMPARTIDOS con la
// toolbar del 3D en modo Weight Paint (ViewPort3D_Toolbar.cpp los usa con estos mismos valores).
// Deshacer/Rehacer usan los roles TBR_Undo/TBR_Redo del 3D (ViewPort3D.h), mismos icons/labels.
enum ToolbarRoleUV {
    TBR_UVHist = 1,      // .. TBR_UVHist+2: historial MRU (Move/Rotate/Scale), en edicion/huesos/pose
    TBR_BrushSize = 20,  // tamano del pincel (px) - abre un menu deslizable (slider)
    TBR_BrushForce,      // fuerza (0..1, se muestra en %) - menu deslizable
    TBR_BrushMode,       // modo del pincel: sumar (+) / restar (-), toggle
    TBR_Group,           // vertex group activo (a que hueso se pinta) - dropdown
    TBR_OnlySel,         // "editar solo lo seleccionado": el pincel SOLO pinta verts de caras
                         // seleccionadas en edit mode. Toggle GLOBAL compartido 3D/UV
                         // (WeightPaintOnlySel), tinte accent cuando esta ON
    TBR_Marks,          // icono de MALLA: muestra un cuadradito en cada punto pintable y hace que
                         // el pincel trabaje SOBRE ESOS PUNTOS
    TBR_PerVertex,      // VERTEX PAINT (solo 3D): pintar por VERTICE (todos los corners de un vertice como
                         // uno; marcas por vertice) o por FACE CORNER. Toggle, accent cuando esta por vertice
    TBR_Falloff,         // como cae la intensidad del centro al borde: abre el editor de falloff
                         // (lista de presets + curva custom), el popup reutilizable
    TBR_ColorBrush,     // VERTEX PAINT: cuadradito con el color del pincel; abre el ColorPicker
                         // (sus pestanias dan color libre, y la de Paleta el color POR INDICE)
    TBR_ShowHidden,     // EL OJO de la pintura (solo 3D): cerrado = lo oculto con H en Edit Mode sigue oculto (no se
                         // ve ni se pinta); abierto = se ve (g_w3dPaintShowHidden)
    TBR_UVOnlySel = 41, // EDITOR UV, Edit Mode: el CUADRADO PUNTEADO. Prendido = solo se ven las caras seleccionadas en el
                         // 3D; apagado (el de fabrica) = todo el mapa (uvOnlySel)
    TBR_UVShowHidden,   // EDITOR UV, Edit Mode: EL OJO. Abierto (el de fabrica) = se ve tambien lo oculto con H; cerrado =
                         // no (uvShowHidden). Como el de la pintura, al reves de fabrica
    TBR_UVMixPreview,    // resultado de los modificadores o imagen original de la entrada seleccionada
    // acciones de HUESO 2D (solo visibles en UVModeBones), pensadas para pantallas tactiles
    TBR_BoneExtrude = 30, // E: hueso nuevo desde el tail del activo
    TBR_BoneDup,          // Shift+D: duplicar los seleccionados (sueltos)
    TBR_BoneDel,          // X/Supr: borrar los seleccionados (re-parenta los hijos)
    TBR_BoneDesc          // Alt+P: desconectar (los seleccionados quedan raiz)
};

// =====================================================================
//  UV Editor (2D) — por ahora un VISOR (no edita todavia).
// =====================================================================
//  - Si el objeto activo NO es una malla: no muestra nada (solo el fondo).
//  - Si hay una malla: muestra la TEXTURA de la mesh part activa/seleccionada,
//    centrada, con el WIREFRAME de las UV encima.
//  - Rueda del mouse = zoom; boton del MEDIO + arrastrar = paneo.
//  - Menu del viewport (boton de icono): checkbox "Show Whole Mesh UV" (todo el
//    mesh vs solo la parte activa) y "Repeat Texture" (tiling hasta el infinito).
class UVEditor : public ViewportBase, public WithBorder, public Gizmo2DClient {
    public:
        int ViewportKind() const { return 4; } // 1=3D 2=outliner 3=properties 4=UV

        float zoom;          // 1 = la textura llena ~80% del viewport
        float canvasRotation, pinchRotation;
        bool pinchRotating;
        void ResetPinchRotation() { pinchRotation = 0; pinchRotating = false; }
        void RotateCanvas(float degrees, float localX, float localY);
        float panX, panY;    // desplazamiento en pixeles (paneo)
        bool uvTextureNavigation, uvCloneDragging;
        bool uvMixPreview;
        int EditMixSlot(Mesh* m) const;
        void SelectEditTexture(Mesh* m, int slot);
        Texture* EditTexture(Mesh* m) const;
        unsigned PreviewTextureId(Mesh* m) const;
        std::string uvMixOwner, uvMixSource;
        int uvMixSlot;
        // ================= SYNC SELECTION =================
        // El toggle vive en el menu "View" de la barra del UV (checkbox "Sync Selection").
        //
        //  OFF (DEFAULT, el modelo que se usa para editar UVs):
        //    - el viewport 3D es un FILTRO/MASCARA: en el UV se ven (y se editan) SOLO las caras
        //      seleccionadas en 3D; el resto del mapa ni se dibuja.
        //    - la seleccion DENTRO del UV es PROPIA, INDEPENDIENTE y POR RENDER-VERT (por
        //      esquina/corner): clickear una copia UV de un vertice 3D selecciona EXACTAMENTE
        //      esa copia. En una COSTURA un mismo vertice 3D tiene VARIAS copias UV (render-verts
        //      distintos con la misma posicion 3D) y NO se contagian entre si. Idem bordes/caras.
        //    - nada de expandir por posicion (posRep) ni de escribir la seleccion del 3D.
        //    - al ENTRAR o cuando CAMBIA el filtro (las caras seleccionadas en 3D), la seleccion
        //      propia se INICIALIZA con las esquinas visibles: ver SyncFilter3D.
        //
        //  ON (modo espejo, opcional):
        //    - ves TODO el UV del modelo: las caras seleccionadas en 3D en verde, el resto gris.
        //    - la seleccion del UV es un ESPEJO de la del mesh y es BIDIRECCIONAL (pickear en el
        //      UV selecciona en el 3D). Ahi SI un click agarra TODAS las copias UV de ese vertice
        //      3D (Mesh::VertsSelByMode expande por posRep): en este modo es lo ESPERADO, no un
        //      bug -- es la razon por la que el default es OFF.
        bool  syncSelection;
        bool  repeatTexture; // true: textura repetida (tiling)
        bool  unfilteredTexture;
        enum SnapTarget { SnapVertex, SnapOrigin, SnapTexelCorners, SnapTexelCenters };
        bool uvSnapEnabled, uvSnapClosest;
        SnapTarget uvSnapTarget;
        bool  showChromeUV; // overlay LIVE de las UV del reflejo chrome equirect (demo/debug; off = 0 CPU extra)
        // LO QUE SE VE (menu View; viajan con el layout del .w3d): el wireframe de la malla (las UV), los armatures 2D,
        // el cursor 2D y el GIZMO 2D (toque = mover / rotar / escalar, para el dedo)
        bool  showUV, showArm2D, showCursor2D, showGizmo;
        // LO QUE SE VE EDITANDO (la barra de abajo): solo las caras seleccionadas en el 3D
        // (el cuadrado punteado; apagado = todo el mapa) y lo oculto con H (el ojo; abierto = se ve). Ver FacesShown
        bool  uvOnlySel, uvShowHidden;
        int   lastMx, lastMy;// para el delta del paneo

        // --- TRANSFORM 2D de la seleccion UV (G/R/S en PC; 1/2/3 en Symbian) ---
        enum { UVSlide = 4 };
        int   uvXform;              // 0=nada 1=mover 2=rotar 3=escalar 4=deslizar
        int   uvXAxis;              // BLOQUEO DE EJE (teclas X/Y durante el transform): 0=libre 1=X 2=Y.
                                    // Siempre en espacio de la VISTA (en el UV no hay local/global).
        float uvXPivotU, uvXPivotV; // pivot: MEDIANA de la seleccion (promedio de posiciones UV UNICAS)
                                    // o el cursor 2D si el pivote de la barra es "3D Cursor"
        float uvXStartU, uvXStartV; // posicion del mouse al iniciar, en UV
        // cursor VIRTUAL del transform (en UV): acumula los deltas del mouse FILTRANDO el salto
        // del warp (el cursor se envuelve en los bordes, como el 3D). Las cuentas usan esto,
        // nunca la posicion real (mismo esquema que los acum* del Editor 2D).
        float uvXCurU, uvXCurV;
        bool uvXformNavigation, uvXformTouchStyle;
        bool uvTouchTransform, uvTouchRayReady;
        float uvTouchRayX, uvTouchRayY, uvTouchBaseScale;
        // valores APLICADOS del transform (post-lock), para la barra de INFO: delta U/V del
        // mover, angulo (grados) del rotar, factor del escalar. Los setea ApplyXformValues.
        float uvXValU, uvXValV, uvXValAng, uvXValFac;
        std::vector<int>   uvXIdx;  // verts de render seleccionados (los que se mueven)
        std::vector<float> uvXOrig; // su uv ORIGINAL (2 por vert): base estable + para cancelar
        std::vector<std::pair<float, float> > uvSnapVertices;
        bool uvSnapVerticesReady, uvSnapHit;
        float uvSnapU, uvSnapV;
        std::vector<std::vector<std::pair<float, float> > > uvSlideDirs;
        std::vector<float> uvXPivots; // pivote POR VERT (2 por vert; solo con Pivot=Individual en modo
                                      // cara: cada cara rota/escala alrededor de SU centro). Vacio = global
        float uvCursorU, uvCursorV; // CURSOR 2D (en UV): pivot opcional (modo "3D Cursor") + snap
        // ---- BOX SELECT (tecla B) ----
        // B ARMA el gesto (uvBoxBuilt) y el siguiente arrastre con el boton izquierdo define el
        // rectangulo (uvBoxSel + las 4 coords, en px LOCALES del viewport). Al soltar se aplica
        // sobre lo que el modo actual selecciona: los render-verts/bordes/caras UV en edicion, o
        // los HUESOS 2D (por punta) en Edit Bones / Pose. Shift SUMA a la seleccion.
        bool  uvBoxBuilt;           // se apreto B: el proximo drag izquierdo es el rectangulo
        bool  uvBoxSel;             // rectangulo en curso (se dibuja)
        bool  uvBoxAdd;             // el gesto arranco con shift -> suma en vez de reemplazar
        int   uvBoxX0, uvBoxY0;     // esquina inicial (px LOCALES)
        int   uvBoxX1, uvBoxY1;     // esquina actual  (px LOCALES)
        int   uvSelMode;            // modo de seleccion PROPIO del UV (SelVertex/Edge/Face), independiente
                                    // del 3D. En sync (syncSelection) se usa el del 3D. El efectivo = UVMode().
        int   uvMode;               // UVEditorMode: objeto (default) / edicion / pintura / huesos / pose / textura.
        int   uvPrevModeTex;        // modo al que vuelve el boton "Edit" al salir de la pintura de textura
                                    // PROPIO del viewport (NO es el InteractionMode global: ver el enum arriba)
        int   uvPreviousMode;         // modo al que vuelve el TAB al salir de UVModeBones (ver TabToggleBones)
        // OBJETO ACTIVO del UV (lo elige el click en UVModeObject): false = la GEOMETRIA (los UVs),
        // true = el ARMATURE 2D activo de la malla (Mesh::armature2dActive). Es lo que decide a
        // donde entra el Tab (edicion de UVs vs Edit Bones) y que se resalta al dibujar.
        bool  uvObjArm;
        // --- estado del FILTRO 3D con el que se INICIALIZO la seleccion propia (sync OFF) ---
        // firma del conjunto de caras seleccionadas en el 3D + con que malla y con que valor de
        // syncSelection se calculo. Si algo de eso cambia, SyncFilter3D re-inicializa la
        // seleccion propia del UV. NO es un cache de render: es el "al entrar / al cambiar el
        // filtro" del modelo de seleccion (el resto del tiempo el UV manda solo).
        // La malla va por SERIAL (Object::serial), NO por puntero: borrar una malla y crear otra
        // recicla la direccion y "filtroMesh == m" daba TRUE para una malla distinta -> el UV se
        // quedaba con la seleccion inicializada para la malla vieja y no re-inicializaba nada.
        unsigned nextFilter, shownFilter;
        unsigned filterSerial;
        bool     filterSync;

        UVEditor();
        virtual ~UVEditor();

        // el UV editor esta OPERATIVO: el objeto activo es una malla y esta en Edit Mode (g_editMesh).
        // Es la condicion de visibilidad de los botones de barra propios (SelMode/Snap/Animation/Modo).
        bool InEditUV() const;
        // EL MODO OBJETO DEL UV, de verdad o porque la malla no esta en Edit Mode (ahi cualquier modo del UV, menos la
        // edicion de textura, es el Modo Objeto: la barra lo dice). Anda con la malla elegida en el Modo Objeto del 3D
        // : el click elige el objeto del UV (la geometria o un esqueleto 2D) y el "+"
        // crea esqueletos 2D
        bool ObjectModeNow() const;
        // estado de la BARRA superior (visibilidad/iconos/textos por rol). Separado del Render
        // (que es GL) para poder testearlo headless (comando uvbar). Render la llama por frame.
        void SyncBar();
        // toolbar inferior compartida (ToolbarBase): G/R/S (MRU) en modo edicion; en PINTURA los
        // controles del PINCEL (roles TBR_Pincel*/TBR_Group). Oculta si el UV no esta operativo.
        bool ToolbarVisible() const W3D_OVERRIDE;
        // fila de barras del pincel (radio | valor): solo en modo PESOS y con el UV operativo
        bool BrushBarVisible() const W3D_OVERRIDE;
        void ToolbarSync() W3D_OVERRIDE;
        void ToolbarActionRole(int role) W3D_OVERRIDE;

        void Render() W3D_OVERRIDE;
        void Resize(int newW, int newH) W3D_OVERRIDE;
        void event_mouse_motion(int mx, int my) W3D_OVERRIDE;
        bool event_finger_scroll(int px, int py, int dx, int dy) W3D_OVERRIDE;             // 1 dedo: panear la vista UV
        void event_finger_gesture(float zoomDelta, float panDx, float panDy) W3D_OVERRIDE; // 2 dedos: zoom + paneo
        bool event_finger_pinch(float cx, float cy, float panDx, float panDy,              // ...zoom anclado a los dedos
                                float sepX0, float sepY0, float sepX1, float sepY1) W3D_OVERRIDE;
        // ===== GIZMO 2D (Gizmo.h) sobre los UVs elegidos (modo edicion): arranca el MISMO G/R/S (StartXform),
        // alrededor del pivote del menu Pivot (la mediana, o el cursor 2D) =====
        bool Gizmo2DPivot(float& lx, float& ly) W3D_OVERRIDE;
        bool Gizmo2DInZone(float lx, float ly) const W3D_OVERRIDE;
        bool Gizmo2DVisible() const W3D_OVERRIDE { return showGizmo; }   // (su tilde del menu View, no el del 3D)
        bool Gizmo2DStart(int mode, int axis) W3D_OVERRIDE;
        void Gizmo2DApply(float dx, float dy, float ang, float f) W3D_OVERRIDE;
        void Gizmo2DConfirm() W3D_OVERRIDE;
        void Gizmo2DCancel() W3D_OVERRIDE;
        void button_left() W3D_OVERRIDE; // click izquierdo = seleccionar UV (o confirmar transform)
        void button_right() W3D_OVERRIDE; // click derecho = cancelar transform
        // pick en coords LOCALES del viewport (lx,ly); add=true -> toggle/sumar (shift), false -> reemplazar.
        // Escribe Mesh::uvSelVert. Compartido (PC lo llama desde button_left; Symbian desde OK).
        // FUERA de sync el pick es POR RENDER-VERT: toca EXACTAMENTE el vert/borde/cara UV que
        // clickeaste, sin expandir a las otras copias de la costura ni tocar la seleccion del 3D.
        void PickUV(Mesh* m, int lx, int ly, bool add, bool touch = false);
        // SYNC SELECTION: en sync, uvSelVert es un ESPEJO de la seleccion del 3D. Esto la re-deriva
        // (Mesh::VertsSelByMode) para que seleccionar una cara/vert/borde en el viewport 3D quede
        // resaltada/editable en el UV. No-op fuera de sync (ahi uvSelVert es independiente).
        void SyncSelFrom3D(Mesh* m);
        // UN solo punto de entrada por frame (lo llama el Render) para la relacion 3D <-> UV:
        //  - en SYNC: espeja la seleccion del 3D (SyncSelFrom3D), como siempre.
        //  - fuera de sync: NO toca la seleccion propia salvo cuando CAMBIA el filtro (las caras
        //    seleccionadas en 3D), la malla o el propio toggle. Ahi la INICIALIZA con todas las
        //    esquinas VISIBLES (lo que aparece, aparece seleccionado). Nunca corre
        //    con un transform en curso (no pisa lo que se esta moviendo).
        // outFilter (opcional) devuelve el FILTRO ya calculado (1 por cara de faces3d) para que
        // el Render no lo recalcule.
        void SyncFilter3D(Mesh* m, std::vector<char>* outFilter = NULL);
        // LAS CARAS QUE ESTE EDITOR MUESTRA (y deja seleccionar, mover, encuadrar...): un solo lugar. sel3d = las
        // seleccionadas en el 3D (UVFacesFilter3D)
        void FacesShown(Mesh* m, const std::vector<char>& sel3d, std::vector<char>& vis) const;
        // modo de seleccion EFECTIVO: si syncSelection -> EditSelectMode (3D); si no -> uvSelMode (propio).
        int UVMode() const;
        // parametros del mapeo UV->screen (centro cx,cy y escala s), iguales que el Render.
        void ParamsUV(float& cx, float& cy, float& s) const;
        // transform 2D (COMPARTIDO; Symbian llama Iniciar desde 1/2/3 y Confirmar/Cancelar desde sus teclas).
        void StartXform(Mesh* m, int mode);
        void ApplyXform(Mesh* m, float curU, float curV); // deriva delta/angulo/factor del cursor y aplica
        // nucleo del apply (el lock de eje se aplica ADENTRO): lo comparten el mouse (ApplyXform)
        // y la entrada numerica exacta (XformNumValue), sin duplicar los loops.
        void ApplyXformValues(Mesh* m, float dU, float dV, float ang, float f, bool snapMove = false, int touchAxis = 0);
        void SnapMove(Mesh* m, float& dU, float& dV, int touchAxis);
        void ApplySlide(Mesh* m, float dU, float dV, const float* fraction);
        void ConfirmXform();                          // fija el cambio
        void CancelXform(Mesh* m);                    // restaura los uv originales

        // ---- hooks del TRANSFORM UI COMPARTIDO (TransformUI.cpp): barra de info, entrada
        // numerica, warp del cursor y tilde/cruz/X/Y de la toolbar. Cubren el G/R/S de UVs
        // (uvXform) y el transform modal de huesos 2D de ESTE editor. ----
        bool XformInProgress() const W3D_OVERRIDE;
        bool XformTouchModal() const;
        void XformTouchBegin(int mx, int my);
        void XformTouchMove(int mx, int my);
        void XformTouchEnd();
        void XformNumValue(float v) W3D_OVERRIDE;           // valor exacto tipeado (1.0 = un tile UV)
        void XformConfirm() W3D_OVERRIDE;                   // gate: expresion invalida NO confirma
        void XformCancel() W3D_OVERRIDE;
        void XformToggleAxis(int axis) W3D_OVERRIDE;         // teclas X/Y y botones de la toolbar
        std::string XformTextBar() W3D_OVERRIDE;             // texto de la barra de info (unidades UV)
        // SNAP (menu del UV editor): cursor<->selection.
        void SnapCursorToSel();  // el cursor 2D va al centro de la seleccion
        void SnapSelToCursor();  // la seleccion se mueve para que su centro quede en el cursor
        void CursorToCenter();   // cursor 2D -> (0.5,0.5)

        // ===== ENCUADRAR (View > Frame Selected / Frame All, atajo Numpad . como el 3D, el
        // Editor 2D y el Timeline) =====
        // Calcula el bounding box UV de lo que corresponde al MODO y ajusta zoom+pan para que
        // llene el ~80% del viewport, igual que Editor2DFrameSelection.
        //   todo=false -> la SELECCION (UVs seleccionados; huesos seleccionados en Huesos/Pose).
        //                 Sin seleccion cae a "todo" (mismo criterio que el 3D: siempre encuadra algo).
        //   todo=true  -> TODO lo visible (las caras que pasan el filtro del 3D + los armatures 2D).
        // false = no habia NADA que encuadrar (malla vacia / sin UVs): no toca la vista.
        bool FrameUV(bool all);
        // bbox UV de lo encuadrable (lo usa FrameUV; publico para el harness headless)
        bool BBoxUV(Mesh* m, bool all, float& u0, float& v0, float& u1, float& v1) const;

        // ===== BOX SELECT (B + arrastre) =====
        void BoxSelectBuild();                  // tecla B: arma el gesto (el proximo drag dibuja)
        void BoxSelectCancel();                 // ESC / click sin arrastre
        // CIERRA el gesto y aplica: lo llaman el soltar del mouse y el "up perdido" del motion
        // (se solto fuera del viewport). Un rectangulo degenerado (click sin arrastrar) solo
        // cancela: no deselecciona todo por accidente.
        void BoxSelectRelease();
        // aplica el rectangulo (px LOCALES, ya normalizado adentro) a la seleccion del modo actual.
        // add = suma a lo que ya estaba (shift). Devuelve cuantos elementos toco.
        int  BoxSelectApply(Mesh* m, bool add);

        // ===== TAB DEL UV EDITOR (con el mouse sobre ESTE editor) =====
        // Con el MODO OBJETO el Tab: alterna OBJETO con la EDICION del objeto
        // ACTIVO del UV (la geometria o el armature 2D seleccionado).
        // CICLO FINAL:
        //    Objeto (geometria activa) --Tab--> Edicion de UVs --Tab--> Objeto
        //    Objeto (armature activo)  --Tab--> Edit Bones     --Tab--> Objeto
        //    Pose                      --Tab--> Edit Bones     --Tab--> Pose
        //    Weight Paint              --Tab--> Edit Bones     --Tab--> Weight Paint
        // (uvPreviousMode guarda de donde se entro a Edit Bones; desde Objeto/Edicion se vuelve a
        // Objeto). Al entrar a Edit Bones/Pose se opera SIEMPRE el armature ACTIVO de la malla.
        // CUANDO SE CONSUME LA TECLA: con el UV OPERATIVO (malla activa en Edit Mode) y ademas
        //   - la malla YA TIENE algun armature 2D  (el caso del rig 2D, como antes), o
        //   - el UV esta en MODO OBJETO            (sino no habria como salir del modo objeto).
        // Fuera de eso el Tab cae al comportamiento GLOBAL de siempre (Object <-> Edit Mode del 3D
        // / ciclar viewport): una malla SIN rig 2D que ya esta editando UVs sigue exactamente como
        // antes de que existiera el modo objeto.
        // NUNCA toca el InteractionMode global: el modo del UV es propio del viewport.
        // CONSECUENCIA (querida): con armature 2D, el Tab CON EL MOUSE SOBRE EL UV ya no saca la
        // malla de Edit Mode -- para eso se pasa el mouse al viewport 3D (o se usa el desplegable de
        // Modo). Es justo el pedido: el Tab del UV es del rig 2D y no mueve el modo del 3D.
        // false = no lo consumio (el llamador sigue con el Tab global).
        bool TabToggleBones();
        // MODO OBJETO: elige el objeto del UV bajo el cursor (px LOCALES). Si el click cae sobre un
        // hueso de CUALQUIER armature 2D, ese armature pasa a ser el ACTIVO (Mesh::armature2dActive)
        // y el objeto activo del UV; si no, el objeto activo pasa a ser la GEOMETRIA.
        // Devuelve el indice del armature elegido, o -1 si quedo la geometria.
        int  PickObjectUV(Mesh* m, float lx, float ly);
        // hueso mas cercano al punto (px locales) mirando TODOS los armatures 2D de la malla.
        // outArm = armature del hueso encontrado. -1 = ninguno cerca.
        int  Bone2DPickAll(Mesh* m, float lx, float ly, int* outArm) const;
        // Ctrl+click en PINTURA DE PESOS: el hueso bajo el cursor (px locales, de cualquier armature)
        // pasa a ser el activo, SU rig el ACTIVO de la malla y su UV group homonimo el que se pinta.
        // true = engancho un hueso (el click no pinta). Separada de button_left para poder testearla.
        bool Bone2DPickGroupByClick(Mesh* m, float lx, float ly);

        // ===== ARMATURES 2D DEL MESH (Mesh::armatures2d; ver W3dBone2D / Armature2D en el Core) =====
        // Los huesos se CREAN y EDITAN aca (menu Add de la barra + modos Huesos/Pose).
        // Publicos para el harness headless (comando uvarm2d).
        void Armature2DCreate(Mesh* m);    // crea el armature (1 hueso + su UV group) si no hay, y entra a UVModeBones
        int  Armature2DNew(Mesh* m);       // OTRO armature 2D independiente (1 hueso), activo + Edit Bones. idx
        int  Bone2DAdd(Mesh* m);           // hueso RAIZ nuevo (con vertex group del mismo nombre). idx o -1
        int  Bone2DExtrude(Mesh* m);       // E: hueso nuevo desde el tail del ACTIVO (hijo conectado). idx o -1
        int  Bone2DDuplicate(Mesh* m);     // Shift+D: duplica los seleccionados (sueltos). idx del activo nuevo o -1
        bool Bone2DDelete(Mesh* m);        // X/Supr: borra seleccionados; los hijos se re-parentan al abuelo
        bool Bone2DDisconnect(Mesh* m);    // Clear Parent: los seleccionados quedan raiz (= Bone2DClearParentSel)
        // A / Alt+A en Huesos/Pose: TODOS los huesos (con sus dos puntas) o ninguno
        void Bone2DSelectAll(Mesh* m, bool sel);
        // A / Alt+A en EDICION de UVs: todo / nada (en sync toca la seleccion del 3D y re-deriva)
        void SelectAllUV(Mesh* m, bool sel);
        // ===== menu Select de la barra (calcado del 3D) + sus teclas =====
        // Ctrl+I en EDICION de UVs: INVIERTE uvSelVert pero SOLO DENTRO DE LO VISIBLE (las esquinas
        // de las caras que pasan el filtro del 3D): lo que no se ve NUNCA queda seleccionado (sino
        // un G movia UVs invisibles). En sync invierte la seleccion del 3D y re-deriva el espejo.
        void InvertSelectionUV(Mesh* m);
        // L / menu Select > Select Linked en EDICION de UVs: selecciona la ISLA UV conectada.
        // semilla = render-vert de arranque (-1 = arranca de lo que YA esta seleccionado, que es
        // como entra desde el menu); extender = true suma a la seleccion (shift), false reemplaza.
        // La adyacencia es POR BORDE UV, no por posicion 3D (ver el comentario de la implementacion).
        // false = no habia semilla (nada seleccionado ni nada visible bajo el cursor).
        bool UVSelectLinked(Mesh* m, int seed, bool extend);
        // render-vert VISIBLE mas cercano al cursor (lastMx/lastMy): la SEMILLA del Select Linked
        // por TECLA (L agarra la isla que esta bajo el mouse, como el L del 3D). -1 = nada visible.
        int  VertUnderCursorUV(Mesh* m) const;
        // Ctrl+I en Huesos/Pose: invierte la seleccion de huesos 2D (hueso entero, con sus puntas)
        void Bone2DInvertSelection(Mesh* m);
        // L / Select Linked en Huesos/Pose: la CADENA conectada (la componente del ARBOL del
        // armature 2D: se recorre por padres e hijos) de los huesos seleccionados / del activo.
        // extender = suma a la seleccion. false = no habia semilla.
        bool Bone2DSelectLinked(Mesh* m, bool extend);
        // transform MODAL de huesos (G/R/S). En UVModeBones mueve/rota/escala el REST (las PUNTAS
        // seleccionadas: hueso entero = ambas; la compartida soldada arrastra a su par) de los
        // seleccionados; en UVModePose edita la POSE 2D (poseT/poseRot/poseS) y re-aplica el
        // skinning UV en vivo (Mesh::Armature2DApply). Delta ABSOLUTO desde el arranque (sin drift).
        void Bone2DXformStart(Mesh* m, int mode);          // 1=mover 2=rotar 3=escalar
        void Bone2DDragEnd(Mesh* m, int bone, int mask, bool byClick); // deja SOLO esa punta seleccionada y arranca su drag
        void Bone2DDragSelection(Mesh* m, bool byClick);  // drag de LO SELECCIONADO (puntas/huesos; con soldadura)
        void Bone2DXformDelta(Mesh* m, float curU, float curV); // mouse actual (UV) -> aplica en vivo
        void Bone2DXformConfirm(Mesh* m);
        void Bone2DXformCancel(Mesh* m);
        bool Bone2DXformActive() const;
        // pick de hueso bajo el mouse (px locales); pose=true usa la pose 2D y devuelve hueso entero.
        // En edicion las PUNTAS tienen prioridad (radio 12px) sobre el cuerpo (14px), como el 3D.
        // outMask: 1=head 2=tail 3=cuerpo/entero
        int  Bone2DPick(Mesh* m, float lx, float ly, bool pose, int* outMask);
        void Pan(float dx, float dy); // paneo de la vista UV (flechas; COMPARTIDO PC/Symbian -> FUERA del #ifndef SDL)
        void ZoomCenter(int dir);     // zoom centrado en el viewport (sin cursor): teclado 0+arriba/abajo (Symbian)
        void event_key_down(int keyCode, bool repeat) W3D_OVERRIDE; // G/R/S + ESC/ENTER (transform)
        void event_mouse_wheel(float dy, int mx, int my) W3D_OVERRIDE;
        // IMPRESCINDIBLE: resetear ViewPortClickDown al soltar (sino queda en true y
        // viewPortActive se CONGELA -> el borde verde no cambia + no se puede resize).
        void mouse_button_up(int button) W3D_OVERRIDE;
};

// dropdown "Texture" de la barra del UV editor: fija a mano que parte/textura del modelo se muestra (-1 = auto).
// Lo llama LayoutClickBarUV (LayoutInput.cpp) al elegir una opcion del menu.
void UVSetTexOverride(Mesh* m, int part);
// que parte/textura se esta MOSTRANDO (el override si sigue valiendo, sino la parte activa).
// La usa el nombre del boton de la barra y el test 'uipunteros' (el override va por SERIAL de
// la malla, no por puntero: la direccion se recicla y se quedaba pegado a OTRA malla).
int  UVShownPart(Mesh* m);
class Texture* UVShownTexture(Mesh* m);   // la textura que el editor esta MOSTRANDO (override de proyecto o la de la parte)
void UVToggleEditTexture(class UVEditor* uv); // boton "Edit": entra/sale de la pintura de textura
int  UVTexOverridePart();   // el override de parte crudo (-1 = auto); para el tilde del menu
// override de PROYECTO del mismo dropdown: ver CUALQUIER textura cargada en la escena con
// las UV de la malla activa encima ("" = ninguna, vuelve al auto/parte). Va por RUTA.
void UVSetTexProject(const std::string& path);
const std::string& UVTexProjectPath();
class Texture* UVTexActiveProject();   // NULL si no hay override o la textura se descargo
unsigned int UVTexProjectId();         // id GL del override (3D o cache 2D del juego); 0 = sin override
// inspector de MIPMAPS (menu "Mipmap" de la barra): -1 = Auto (por zoom), N = ver el nivel N.
int  UVMipLevel();
void UVSetMipLevel(int level);
unsigned int UVShownTextureId(Mesh* m);   // id GL de la textura que el editor esta mostrando (0 = ninguna)

// SELECCION EFECTIVA de UVs para los consumidores de AFUERA del editor (la tarjeta "Transform UV"
// del panel Properties). DECISION (modelo de seleccion nuevo): si hay un editor UV VIVO con
// seleccion PROPIA (syncSelection OFF) y esa seleccion no esta vacia, mandan ESOS render-verts
// -- es lo que el usuario ve marcado en blanco en el UV, y es POR COPIA (una costura no arrastra
// a sus hermanas). Si no hay editor UV con seleccion propia (o esta vacia), cae a la seleccion de
// EDIT MODE del 3D expandida por posRep (Mesh::VertsSelByMode), como siempre. Devuelve false si
// no hay NADA seleccionado por ninguno de los dos caminos. La usan el centro que MUESTRA la
// tarjeta y el mover que APLICA: los dos leen el mismo conjunto (sino el centro mentiria).
bool UVVertsSelEffective(Mesh* m, std::vector<char>& sv);

// NUCLEO COMPARTIDO del mover UVs por valores exactos: desplaza (dU,dV) los UV de los verts de
// UVVertsSelEffective (la seleccion propia del UV si la hay; si no la del 3D), con el MISMO
// tratamiento que el confirmar de un G de UVs: undo liviano (UndoUV*), invalidacion del rest del
// skinning 2D con pose identidad, y re-subida del VBO. Lo usa la tarjeta "Transform UV" del panel
// Properties. Devuelve true si movio algo.
bool UVMoveSelectionEdit(Mesh* m, float dU, float dV);

// UNA pasada del PINCEL DE PESOS del UV (UVModeWeights) en la posicion actual del mouse del editor
// (lastMx/lastMy). La llaman el click y el drag; se declara aca para que el harness pueda dar una
// pasada sin simular SDL. Escribe el UV GROUP activo y, si hay un rig 2D POSADO (cualquiera de los
// armatures de la malla, no solo el activo), re-aplica el skinning 2D.
class UVEditor;
void UVPaintWeights(UVEditor* uv, Mesh* m);
// donde cae en la pantalla (coords globales) un punto (u, v) de la imagen que muestra el editor: el MISMO mapeo
// (y aspecto) del Render. Para que el harness haga clicks y trazos reales sobre el editor (uvtexclick).
void UVScreenOfUV(UVEditor* uv, float u, float v, int& mx, int& my);
bool UVTexelOutline(UVEditor* uv, float out[8]);

// ===== API LIBRE del ARMATURE 2D (sin instancia del editor): la comparten la tarjeta
// "Armature 2D" del panel Properties, los atajos Ctrl+P / Alt+P (Parent.cpp) y el harness. =====
// algun editor UV VIVO esta en modo de huesos (Edit Bones / Pose)? El primero que este (o NULL).
// Lo usa la tarjeta del panel para mostrarse SOLO mientras se editan huesos 2D.
UVEditor* UVEditorInBoneMode();
// idem pero incluyendo el MODO OBJETO (el default): es el criterio de la TARJETA "Armature 2D"
// del panel (lista de rigs + Add/Rename/Delete), que en modo objeto tambien tiene que verse.
UVEditor* UVEditorWithRig2D();
// solo POSE / solo EDICION de UVs (el resto igual que arriba). Los usa InsertKeyframeContext
// para rutear la 'i' y el menu Animation al insert que corresponde.
UVEditor* UVEditorInPoseMode();
UVEditor* UVEditorInEditModeUV();
bool UVEditorPaintingTexture();   // algun editor UV en la pintura de textura (UVModeTexture)
// Tab pertenece al editor UV enfocado y conmuta su modo de edicion de textura.
bool UVEditorTakeTab(ViewportBase* vp);
// seleccion por puntas/huesos (misma semantica que BoneSel* del 3D; sincronizan la punta SOLDADA)
bool Bone2DIsConnected(Mesh* m, int b);                   // conectado = flag + head pegado al tail del padre
// INVARIANTE: 'conectado' solo puede estar en true si el hueso TIENE padre y su head cae en el tail de ese
// padre (misma tolerancia que Bone2DIsConnected). Las ops que re-parentan SIN mover el hueso (borrar el del
// medio, Clear Parent, duplicar, el desplegable Parent, Ctrl+P) dejarian el flag mintiendo: esto lo apaga
// donde ya no corresponde. NO mueve nada. Lo llaman esas ops; devuelve true si tuvo que corregir alguno.
bool Bone2DSanitizeConnected(Mesh* m);
void Bone2DSelClear(Mesh* m);
void Bone2DSelBone(Mesh* m, int b, bool sel);         // hueso ENTERO (select + ambas puntas)
void Bone2DSelTip(Mesh* m, int b, int tip, bool sel); // una punta (1=head 2=tail) + sus soldadas
// jerarquia (validando ciclos; re-parentar REORDENA topologico para conservar padre < hijo)
bool Bone2DIsDescendant(Mesh* m, int ancestor, int b);
bool Bone2DReparent(Mesh* m, int bone, int newParent); // dropdown Parent (keep offset; undo adentro)
// Ctrl+P (menu de 2 opciones): seleccionados -> hijos del ACTIVO, en UN paso de undo.
// conectar=false -> "Keep Offset" (no se mueve nada, linea punteada al padre);
// conectar=true  -> "Connected" (el hijo se MUEVE para pegar su head al tail del padre + soldado).
bool Bone2DParentSelectionToActive(Mesh* m, bool connect = false);
// UNICO camino de conectar/desconectar (checkbox "Connected" del panel, Ctrl+P > Connected y
// Alt+P > Disconnect Bone operan este MISMO flag). Conectar suelda (mueve el hueso); desconectar
// solo apaga el flag. Undo adentro; false = no cambio nada (sin padre o ya estaba asi).
bool Bone2DSetConnected(Mesh* m, int bone, bool with);
bool Bone2DDisconnectSel(Mesh* m);                        // Alt+P > Disconnect Bone (sigue emparentado, sin soldar)
bool Bone2DClearParentSel(Mesh* m);                       // Alt+P > Clear Parent (padre = -1)
// renombra el hueso (nombre unico) Y los UV GROUPS homonimos del mesh (el rig 2D bindea por nombre
// contra los UV groups -- pesos por corner --, NO contra los vertex groups del 3D; ver Mesh.h).
// Las dos puntas del binding viajan en UN SOLO paso de undo (UndoBone2DRenameCapture).
bool Bone2DRename(Mesh* m, int idx, const std::string& newValue);
// mueve (du,dv) las puntas SELECCIONADAS (con soldadura), en un paso de undo. La usa la fila
// Pos de la tarjeta "Armature 2D" del panel. false = no habia seleccion (ni activo).
bool Bone2DMoveSelection(Mesh* m, float du, float dv);

#endif
