#include "ui/ViewPorts/TransformUI.h"
#include "ViewPorts/PoseTransform.h"
#include "edit/BoneEdit.h"
#include "objects/Armature.h"
/*
 * ==============================================================================
 *  w3dnewscene.cpp — Fase 3c-2: el viewport 3D de PC en el N95
 *
 *  Este es el UNICO TU de Symbian que ve los headers del core (el Object
 *  viejo choca de nombre). Renderiza SOLO el modelo nuevo, con la convencion
 *  de PC: 1 unidad = 1 metro, camara perspectiva 60 grados (initGL de
 *  main.cpp), luz real GLES1 y modos Solid / MaterialPreview.
 * ==============================================================================
 */

#include "objects/Routine.h"   // el CONSTRUCTOR y el "Limpiar pantalla" de todo proyecto
#include "ar/W3dArView.h"
#include "WhiskUI/theme/colors.h"   // el fondo del tema: el "Clear color" de un proyecto nuevo
#include "W3dLang.h"
#include "w3dnewscene.h"
#include "ViewPorts/Timeline.h"  // DopeXformActive/Aceptar/Cancelar (transform de keyframes)
#include "w3dlayout.h"
#include "w3dGraphics.h"   // w3dEngine::GLES2Resync (la textura blanca se crea con GL directo)

#ifndef GL_POINT_SPRITE_OES
#define GL_POINT_SPRITE_OES 0x8861
#endif
#ifndef GL_COORD_REPLACE_OES
#define GL_COORD_REPLACE_OES 0x8862
#endif


#include "objects/Scene.h"
#include "objects/Mesh.h"
#include "objects/Light.h"
#include "objects/Camera.h"
#include "objects/ObjectMode.h" // estado/G-R-S REALES de PC
#include "importers/import_obj.h"
#include "importers/import_fbx.h" // ImportFBX (binario): mismo file browser que el OBJ
#include "importers/import_gltf.h" // ImportGLTF (.gltf/.glb): detecta GLB por el magic, mismo browser
#include "ViewPorts/ViewPort3D.h" // el viewport REAL de PC
#include "ViewPorts/UVEditor.h"  // TBR_BrushMode
#include "ViewPorts/PaintBar.h"
#include "edit/BrushEngine.h"
#include "objects/Empty.h"
#include <string.h> // strncpy
#include "ui/W3dColors.h"
#include "w3dlog.h"
#include "ViewPorts/LayoutInput.h" // ScenePick3D compartido
#include "objects/Collection.h"
#include "io/ProjectChanges.h"   // W3dChangesSnapshot: la escena de arranque es lo "guardado" (el '*' y el cartel)
#include <GLES/gl.h>
#include <math.h>

// ---- camara orbital propia, en unidades de PC (metros) ----
static float nRotX = 30.0f;   // yaw
static float nRotY = 25.0f;   // pitch
static float nDist = 7.0f;    // metros al pivot
static float nPivX = 0.0f, nPivY = 0.0f, nPivZ = 0.0f;

// modo de vista: 0 = Solid (sin luz), 1 = MaterialPreview (luz + materiales)
static int nViewMode = 1;

// piso/grilla estilo PC: lineas de -10..10m cada 1m (arrays construidos una
// sola vez: estables entre frames, driver-safe)
// (el render puente se borro: el Viewport3D REAL de PC dibuja todo)

// textura blanca 1x1: el baseline del frame la deja bindeada para que los
// draws sin textura modulen por blanco (la usan Mesh y los paneles)
static GLuint gWhiteTex = 0;

// reconstruye el quaternion desde los euler (mismo orden YXZ que Object)
static void RotFromEuler(Object* aObj) {
    Quaternion qX = Quaternion::FromAxisAngle(Vector3(1,0,0), aObj->rotEuler.x);
    Quaternion qY = Quaternion::FromAxisAngle(Vector3(0,1,0), aObj->rotEuler.y);
    Quaternion qZ = Quaternion::FromAxisAngle(Vector3(0,0,1), aObj->rotEuler.z);
    // 'rot' ahora es privado en Object: se escribe por accesor. Snapshot = setea rot Y
    // deja el rotEuler tal cual (identico al viejo 'aObj->rot = ...' que no tocaba el euler).
    aObj->SetRotSnapshot(qY * qX * qZ, aObj->rotEuler);
}

unsigned int W3dNewWhiteTex() {
    if (gWhiteTex == 0) {
        static const unsigned char px[4] = { 255, 255, 255, 255 };
        glGenTextures(1, &gWhiteTex);
        glBindTexture(GL_TEXTURE_2D, gWhiteTex);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, px);
#ifdef W3D_GLES2
        w3dEngine::GLES2Resync();   // (el glBindTexture de arriba no paso por el motor)
#endif
    }
    return gWhiteTex;
}

// (gizmos/grilla/billboards del puente: borrados, los dibuja render.cpp real)

// LA ESCENA POR DEFECTO del telefono (la version Symbian de la de main/app/constructor.cpp, que no entra en este
// build): la usan el arranque (abajo) y Nuevo proyecto (import_w3d.cpp NewProjectNow)
void W3dCreateDefaultScene() {
    // arriba de todo el CONSTRUCTOR y, afuera de el, el "Limpiar pantalla" de cada cuadro (igual que el de PC)
    W3dDefaultRoutines(SceneCollection, T("Constructor"), T("Clear screen"),
                         ColorList[static_cast<int>(ColorID::background)]);
    // todo cuelga de una "Collection" (igual que el constructor de PC)
    CollectionActive = new Collection(SceneCollection);
    // EL CUBO APOYADO EN EL PISO (como la PC): todo 1 m mas arriba y un plano de 8 x 8 m en el suelo
    // luz de escena default: arriba-derecha-atras
    Light* l = Light::Create(CollectionActive, 0, 0, 0);
    if (l) { l->pos = Vector3(3.0f, 5.0f, 2.0f); }
    // camara default, misma pose que el constructor de PC
    // (la misma camara que el editor de la PC: main/app/constructor.cpp, mirando al cubo)
    { const Vector3 posCam(-3.8f, 4.2f, 2.3f);
      new Camera(CollectionActive, posCam, CameraRotLooking(posCam, Vector3(0.0f, 1.0f, 0.0f))); }
    // el PISO (la medida en la malla: la escala del objeto queda en 1)
    { Mesh* floor = (Mesh*)NewMesh(MeshType::plane, CollectionActive, false);
      if (floor) { Matrix4 S; S.Identity(); S.m[0] = 4.0f; S.m[10] = 4.0f; floor->ApplyMatrix(S); floor->meshType = -1; } }
    // el cubo se crea ULTIMO y arranca seleccionado
    Object* cube = NewMesh(MeshType::cube, CollectionActive, false);
    if (cube) {
        cube->pos = Vector3(0.0f, 1.0f, 0.0f);
        DeselectAll();
        cube->Select();
    }
    // la escena de fabrica ES una escena, y sigue siendolo aunque le pongan scripts (igual que la de PC)
    { extern void W3dRootsSetTypesDeduced(); W3dRootsSetTypesDeduced(); }
}

// la vista de la escena por defecto mira al centro del cubo (1 m arriba del piso): Nuevo proyecto (import_w3d.cpp)
void W3dDefaultSceneView(Viewport3D* vp) {
    if (!vp) return;
    vp->pivot = Vector3(0.0f, 1.0f, 0.0f);
    vp->RecalcOrbitPosition();
}

// raiz (SceneCollection) + escena default, como ConstructUniversal de PC
void W3dNewSceneInit() {
    W3dModelInit();

    if (SceneCollection && SceneCollection->Childrens.empty()) W3dCreateDefaultScene();
    // (los grupos de propiedades los construye cada panel en su ctor)
    // el importador de PC cuelga lo que importa de CollectionActive
    if (!CollectionActive) {
        CollectionActive = SceneCollection;
    }
    // LO NO GUARDADO (io/ProjectChanges.h): la escena de arranque esta "guardada" (no hay nada que perder
    // todavia), como en PC (main.cpp). Sin esta foto, hasta el primer guardar o abrir nada tenia '*' y
    // Opciones > Salir cerraba sin el cartel. (Si despues se abre un .w3d, la apertura toma la suya.)
    W3dChangesSnapshot();
    w3dLogf("nuevoModelo: escena default (hijos: %d)",
        SceneCollection ? (TInt)SceneCollection->Childrens.size() : -1);
}

// ----------------------------------------------------------------------------
// transformaciones G/R/S sobre el estado REAL de PC (ObjectMode.cpp)
// ----------------------------------------------------------------------------
static TInt gTMode = 0; // 0 nada, 1 mover, 2 rotar, 3 escalar

TBool W3dNewTransformStart(TInt aMode) {
    if (InteractionMode == PoseMode) {
        PoseXformStart(aMode);
        return PoseHeaderMode() == aMode;
    }
    if (InteractionMode == EditMode && ActiveObj && ActiveObj->getType() == ObjectType::armature) {
        BoneXformStart(static_cast<Armature*>(ActiveObj), aMode);
        return BoneXformMode() == aMode;
    }
    // EDIT MODE: el transform actua sobre los vertices/aristas/caras SELECCIONADOS, igual
    // que en PC (usa el EditXform COMPARTIDO de LayoutInput). Antes Symbian solo hacia
    // Object Mode -> en edicion no se podian mover los verts ("no podia hacer nada").
    if (InteractionMode == EditMode && g_editMesh) {
        // el transform de EDICION se rastrea por el estado COMPARTIDO (EditXformActive()
        // + estado), NO por gTMode (que es de Object Mode). Asi extrude/duplicar -que
        // arrancan el move sin pasar por aca- tambien quedan "activos" para Symbian.
        if (aMode == 1)      { state = translation; axisSelect = ViewAxis; }
        else if (aMode == 2) { state = rotation;    axisSelect = ViewAxis; }
        else                 { ResetScaleDrag(); state = EditScale; axisSelect = XYZ; }
        EditXformSnapshot(); // snapshot de la seleccion de malla
        if (!EditXformActive()) { state = editNavigation; return EFalse; }
        w3dLogf("transform EDIT: inicio modo %d", aMode);
        return ETrue;
    }
    // OBJECT MODE: el transform del objeto entero
    if (!ActiveObj || !ActiveObj->select) return EFalse;
    if (aMode == 3) ResetScaleDrag();
    gTMode = aMode;
    if (aMode == 1) {
        BeginTranslate(); // estado = translacion + saveState + ViewAxis
    } else {
        if (!saveState()) { gTMode = 0; return EFalse; }
        state = (aMode == 2) ? rotation : EditScale;
        axisSelect = ViewAxis;
    }
    w3dLogf("transform: inicio modo %d (state=%d)", aMode, state);
    return ETrue;
}

// un mover/rotar/escalar de OBJETOS que arranco OTRO (duplicar -Shift+D o el menu-, la barra de herramientas, un menu):
// el codigo compartido pone 'estado' sin pasar por W3dNewTransformStart. gTMode sigue a 'estado': sin esto, despues de
// duplicar las flechas orbitaban la vista en vez de mover la copia
static void ContinueObjectState() {
    if (InteractionMode != ObjectMode) return;
    if (state == translation)    gTMode = 1;
    else if (state == rotation)  gTMode = 2;
    else if (state == EditScale) gTMode = 3;
    else                          gTMode = 0;
}

TBool W3dNewTransformActive() {
    if (PoseHeaderMode() || BoneXformMode()) return ETrue;
    ContinueObjectState();
    // un transform de EDICION de malla (lo arranca G/R/S del keypad, extrude o duplicar)
    // tambien cuenta como activo -> la maquinaria de Symbian (flechas/BT move, accept/
    // cancel, todo gateado por esta funcion) lo maneja igual que el de objetos.
    if (InteractionMode == EditMode && EditXformActive()) return ETrue;
    // idem el transform de KEYFRAMES del timeline (g/s/r del dope sheet / editor de curvas): asi el backspace
    // lo CANCELA y el OK lo ACEPTA por el mismo camino, sin duplicar el ruteo de teclas.
    if (DopeXformActive()) return ETrue;
    // idem una TIRA DE SONIDO agarrada con el 1 (la 'g' del timeline): OK acepta, C cancela, las flechas la corren
    { extern bool TimelineStripActive(); if (TimelineStripActive()) return ETrue; }
    return gTMode != 0;
}

// 0 nada, 1 mover, 2 rotar, 3 escalar (para el paso de las flechas)
TInt W3dNewTransformMode() {
    if (PoseHeaderMode()) return PoseHeaderMode();
    if (BoneXformMode()) return BoneXformMode();
    ContinueObjectState();
    if (InteractionMode == EditMode && EditXformActive()) {
        if (state == rotation)  return 2;
        if (state == EditScale) return 3;
        return 1; // translacion (move / extrude / duplicar)
    }
    return gTMode;
}

void W3dNewTransformMove(TInt aDx, TInt aDy) {
    if (PoseHeaderMode()) { PoseXformStep(aDx, aDy); return; }
    if (BoneXformMode()) { BoneXformStep(aDx, aDy); return; }
    // velocidad de arrastre = mundo-por-pixel a la PROFUNDIDAD del pivot de transform (igual que el
    // mouse/flechas de PC). Asi el paso de las flechas del N95 se siente CONSTANTE en pantalla a
    // cualquier zoom (antes era 0.01 fijo: de cerca iba rapido, de lejos lento).
    float velMov = Viewport3DActive ? Viewport3DActive->DragVelocityWorld() : 0.01f;
    // EDIT MODE: aplica el delta a la seleccion de MALLA segun el estado COMPARTIDO
    // (vale para cualquier starter: keypad G/R/S, extrude, duplicar). VA ANTES del
    // gate de gTMode porque extrude/duplicar no setean gTMode.
    if (InteractionMode == EditMode && EditXformActive()) {
        if (state == rotation)       EditXformRotAxis(aDx, aDy);
        else if (state == EditScale) {
            if (EditShrinkActive()) EditXformScale(aDx, aDy, velMov);
            else EditXformScaleSet(DragScaleFactor(aDx, aDy));
        }
        else                          EditXformTranslation(aDx, aDy, velMov);
        return;
    }
    ContinueObjectState();
    if (!gTMode) return;
    // OBJECT MODE: transform COMPARTIDO con PC (respeta axisSelect/orientacion: 1/2/3=X/Y/Z,
    // direccion relativa a la vista, etc.). Lo usan el mouse BT y las flechas.
    if (gTMode == 1)      SetTranslationObjects(aDx, aDy, velMov);
    else if (gTMode == 2) {
        if (axisSelect == OrbitalAxis) RotateOrbital(aDx, aDy); // orbital: camUp/camRight
        else                           SetRotation(aDx, aDy);
    }
    else if (gTMode == 3) SetScaleFactor(DragScaleFactor(aDx, aDy));
}

// 1/2/3 durante un transform = X/Y/Z (como apretar X/Y/Z en PC): constriñe al
// eje y re-apretar cicla global->local->view->free.
void W3dNewTransformAxis(TInt aAxis) {
    if (PoseHeaderMode()) PoseCycleAxis(aAxis);
    else if (BoneXformMode()) BoneCycleAxis(aAxis);
    else CycleAxisTransform(aAxis);
}

// 0 durante una rotacion: alterna trackball (desde la vista) <-> orbital/gimbal
void W3dNewToggleOrbital() {
    if (PoseHeaderMode()) PoseCycleOrient(true);
    else if (BoneXformMode()) BoneCycleOrient(true);
    else ToggleRotationOrbital();
}

// actualiza la linea punteada pivot->mouse (verde) durante rotar/escalar
void W3dNewTransformLine(TInt aMx, TInt aMy) {
    if (Viewport3DActive) Viewport3DActive->UpdateLineTransform(aMx, aMy);
}

// estamos rotando LIBRE (desde la vista)? -> el mouse usa el trackball
TBool W3dNewIsRotateFromView() {
    return (state == rotation && axisSelect == ViewAxis) ? ETrue : EFalse;
}
void W3dNewRotateFromView(TInt aMx, TInt aMy) {
    if (PoseHeaderMode()) PoseXformMotion(aMx, aMy);
    else if (BoneXformMode()) BoneGrabMotion3D(Viewport3DActive, aMx, aMy);
    else if (Viewport3DActive) Viewport3DActive->RotateFromView(aMx, aMy);
}

void W3dNewOrbit(TInt aDx, TInt aDy) {
    if (Viewport3DActive) Viewport3DActive->OrbitArrow(aDx, aDy);
}
// modificadores del keypad (N95): 0+flechas=zoom, *+flechas=paneo, #+flechas=primera persona.
void W3dNewZoom(TInt aDelta) { if (Viewport3DActive) Viewport3DActive->Zoom((float)aDelta); }
void W3dNewPan(TInt aDx, TInt aDy)  { if (Viewport3DActive) Viewport3DActive->PanArrow(-aDx, -aDy); } // Invierte los deltas para ajustarlos a la convencion de PanArrow
bool W3dNewArView() { return W3dArActive(Viewport3DActive); }

bool W3dNewBrushActive() {
    return (InteractionMode == TexturePaint || InteractionMode == SculptMode) &&
           viewPortActive && viewPortActive->isLeaf() &&
           viewPortActive->ViewportKind() == 1;
}

bool W3dNewBrushCursor(int dx, int dy, bool press) {
    if (!W3dNewBrushActive()) return false;
    Viewport3D* vp = static_cast<Viewport3D*>(viewPortActive);
    extern GLshort mouseX, mouseY;
    const int left = vp->x, right = left + vp->width - 1;
    const int top = vp->y + vp->BarTopOffset();
    const int toolbar = vp->ToolbarVisible() ? vp->ToolbarHeight() : 0;
    const int menu = vp->barDown && vp->barCard ? vp->BarHeight() : 0;
    const int bottom = vp->y + vp->height - (std::max)(menu, toolbar + vp->BrushBarHeight()) - 1;
    if (right < left || bottom < top) return false;
    if (mouseX < left || mouseX > right || mouseY < top || mouseY > bottom) {
        mouseX = (GLshort)((left + right) / 2);
        mouseY = (GLshort)((top + bottom) / 2);
    }
    const int px = (std::max)(left, (std::min)(right, mouseX + dx));
    const int py = (std::max)(top, (std::min)(bottom, mouseY + dy));
    const bool moved = px != mouseX || py != mouseY;
    mouseX = (GLshort)px;
    mouseY = (GLshort)py;
    if (press) {
        vp->event_mouse_motion(px, py);
        return LayoutClickViewport(px, py);
    }
    extern bool LayoutVirtualPaintActive();
    extern bool LayoutMoveVirtualPaint(int, int);
    if (LayoutVirtualPaintActive()) {
        if (moved) LayoutMoveVirtualPaint(px, py);
    } else {
        vp->event_mouse_motion(px, py);
        if (moved && InteractionMode == TexturePaint && BrushCloneSourceMode()) {
            extern bool Viewport3DCloneSource(Viewport3D*, int, int);
            Viewport3DCloneSource(vp, px, py);
        }
    }
    return true;
}

bool W3dNewBrushShortcut(int key) {
    if (!W3dNewBrushActive()) return false;
    if (InteractionMode == SculptMode) {
        const int role = key == '7' ? TBR_SculptBrush : key == '8' ? TBR_BrushMode :
                         key == '9' ? TBR_SculptSettings : -1;
        if (role < 0) return false;
        extern void SculptToolbarMenu(Viewport3D*, int, int, int);
        SculptToolbarMenu(static_cast<Viewport3D*>(viewPortActive), role, -1, -1);
        return true;
    }
    if (key == '4') {
        extern bool Viewport3DCloneSource(Viewport3D*, int, int);
        extern GLshort mouseX, mouseY;
        if (W3dNewBrushCursor(0, 0, false))
            Viewport3DCloneSource(static_cast<Viewport3D*>(viewPortActive), mouseX, mouseY);
        return true;
    }
    return PaintBarKeypadShortcut(viewPortActive, key);
}

void W3dNewTransformEnd(TBool aCancel) {
    if (PoseHeaderMode()) {
        if (aCancel) PoseXformCancel(); else PoseXformConfirm();
        return;
    }
    if (BoneXformMode()) {
        if (aCancel) BoneGrabCancel(); else BoneGrabConfirm();
        return;
    }
    // TIMELINE: el transform de keyframes (o de una tira de sonido) se acepta/cancela solo (no toca gTMode ni estado)
    extern bool TimelineStripActive();
    if (DopeXformActive() || TimelineStripActive()) {
        if (aCancel) DopeXformCancel(); else DopeXformAccept();
        w3dLogf("transform KEYFRAMES: fin (cancel=%d)", (TInt)aCancel);
        return;
    }
    // EDIT MODE: confirmar (fija + recalcula bordes/normales) o cancelar (restaura snapshot)
    // el transform de MALLA (compartido con PC).
    if (InteractionMode == EditMode && EditXformActive()) {
        if (aCancel) EditXformCancel(); else EditXformConfirm();
        state  = editNavigation;
        gTMode = 0;
        w3dLogf("transform EDIT: fin (cancel=%d)", (TInt)aCancel);
        return;
    }
    // OBJECT MODE
    if (aCancel) {
        Cancel(); // el REAL de PC: restaura desde objectState
    } else {
        // AUTO KEY: va ANTES del clear, que es lo que borra el snapshot contra el que se mide QUE canal cambio.
        // En PC esto lo hace Viewport3D::Accept(), pero ESA funcion arranca con "#ifdef W3D_SYMBIAN return;" ->
        // en el N95 nunca corria y el auto key no guardaba nada, en silencio.
        AutoKeyObjects();
        // ACEPTAR: limpiar lo guardado SIN restaurar (RestoreState
        // restaura posiciones: es el mecanismo interno del cancel)
        objectState.clear();
        state = editNavigation;
    }
    w3dLogf("transform: fin (cancel=%d)", (TInt)aCancel);
    gTMode = 0;
}

// agregar objetos al modelo NUEVO (menu de Symbian). Tipos:
// 0=cubo 1=plano 2=circulo 3=vertice 4=luz 5=camara 6=empty
void W3dNewAdd(TInt aType) {
    Object* newValue = NULL;
    switch (aType) {
        case 0: newValue = NewMesh(MeshType::cube, NULL, false); break;
        case 1: newValue = NewMesh(MeshType::plane, NULL, false); break;
        case 2: newValue = NewMesh(MeshType::circle, NULL, false); break;
        case 3: newValue = NewMesh(MeshType::vertex, NULL, false); break;
        case 4: {
            Light* l = Light::Create(NULL, 0, 0, 0);
            if (l) { l->pos = cursor3D.pos; }
            newValue = l;
            break;
        }
        case 5: newValue = new Camera(NULL, cursor3D.pos, Vector3(-35.0f, -45.0f, 0.0f)); break;
        case 6: newValue = new Empty(NULL, cursor3D.pos); break;
    }
    if (newValue) {
        DeselectAll();
        newValue->Select();
        w3dLogf("add: tipo %d agregado", aType);
    }
}

// ctrl+p / alt+p: emparentar / desemparentar (compartido)
void W3dNewSetParent() { SetParentSelection(); }
void W3dNewClearParent() { ClearParentSelection(); }

// 'a': seleccionar/deseleccionar todo (el compartido de Objects.cpp)
void W3dNewSelectAll() {
    SelectAll(true);
}

// alt+d: duplicado LINKEADO (instancias de PC)
void W3dNewInstance() {
    NewInstance();
}

// puente para los TUs viejos (no ven Objects.h por el clash de Object)
void W3dNewDeselectAll() {
    DeselectAll();
}

// enfocar el objeto activo (el del Viewport3D REAL de PC)
void W3dNewFocus() {
    // "0" enfoca lo del viewport ACTIVO, no siempre el 3D. En el timeline enfocar el modelo no tiene ningun
    // sentido: ahi el equivalente es encuadrar los keyframes elegidos (el numpad '.' de PC).
    if (viewPortActive && viewPortActive->isLeaf() && viewPortActive->ViewportKind() == 5) {
        ((Timeline*)viewPortActive)->DopeFrameSelected();
        return;
    }
    if (Viewport3DActive) {
        Viewport3DActive->FocusObject();
    }
}

// tecla 6 / 0: modos de vista del viewport REAL
void W3dNewSceneToggleRenderMode() {
    if (Viewport3DActive) {
        Viewport3DActive->ChangeViewType();
    }
}

void W3dNewSceneCycleViewMode() {
    W3dNewSceneToggleRenderMode();
}

// ---- input (lo llaman los handlers HID de Whisk3D.cpp) ----

void W3dNewSceneOrbit(TInt aDx, TInt aDy) {
    // el viewport REAL de PC: quaternion + orbita sandwich (RotateOrbit)
    if (!Viewport3DActive) return;
    dx = aDx;
    dy = aDy;
    Viewport3DActive->RotateOrbit();
}

void W3dNewSceneZoom(TInt aDelta) {
    if (Viewport3DActive) {
        Viewport3DActive->Zoom((float)aDelta);
    }
}

// ---- seleccion por color picking: COMPARTIDA (LayoutInput.cpp) ----

TBool W3dNewScenePick(TInt aX, TInt aY, TInt aVx, TInt aVy, TInt aVw, TInt aVh, TInt aScreenH) {
    if (ScenePick3D(aX, aY, aVx, aVy, aVw, aVh, aScreenH)) {
        return ETrue;
    }
    return EFalse;
}

// ---- panel de propiedades sobre el modelo NUEVO (Fase 3c-2) ----

TBool W3dNewSelInfo(char* aName, TInt aNameMax,
                    float aPos[3], float aRot[3], float aScale[3]) {
    if (!ActiveObj || !ActiveObj->select) return EFalse;
    strncpy(aName, ActiveObj->name.c_str(), aNameMax - 1);
    aName[aNameMax - 1] = 0;
    aPos[0] = ActiveObj->pos.x;   aPos[1] = ActiveObj->pos.y;   aPos[2] = ActiveObj->pos.z;
    aRot[0] = ActiveObj->rotEuler.x; aRot[1] = ActiveObj->rotEuler.y; aRot[2] = ActiveObj->rotEuler.z;
    aScale[0] = ActiveObj->scale.x; aScale[1] = ActiveObj->scale.y; aScale[2] = ActiveObj->scale.z;
    return ETrue;
}

void W3dNewAdjust(TInt aRow, TInt aDelta) {
    if (!ActiveObj) return;
    float d = (float)aDelta;
    switch (aRow) {
        case 0: ActiveObj->pos.x += d * 0.1f; break;
        case 1: ActiveObj->pos.y += d * 0.1f; break;
        case 2: ActiveObj->pos.z += d * 0.1f; break;
        case 3: ActiveObj->rotEuler.x += d; break;
        case 4: ActiveObj->rotEuler.y += d; break;
        case 5: ActiveObj->rotEuler.z += d; break;
        case 6: ActiveObj->scale.x += d * 0.1f; break;
        case 7: ActiveObj->scale.y += d * 0.1f; break;
        case 8: ActiveObj->scale.z += d * 0.1f; break;
    }
    if (aRow >= 3 && aRow <= 5) {
        RotFromEuler(ActiveObj);
    }
}

// ---- arbol de la escena para el outliner (DFS, indice 0 = Collection) ----

static TInt TreeCountRec(Object* aObj) {
    TInt n = 1;
    for (size_t c = 0; c < aObj->Childrens.size(); c++) {
        n += TreeCountRec(aObj->Childrens[c]);
    }
    return n;
}

static Object* TreeNth(Object* aObj, TInt& aCounter, TInt aWant, TInt aDepth, TInt* aOutDepth) {
    if (aCounter == aWant) {
        if (aOutDepth) { *aOutDepth = aDepth; }
        return aObj;
    }
    aCounter++;
    for (size_t c = 0; c < aObj->Childrens.size(); c++) {
        Object* r = TreeNth(aObj->Childrens[c], aCounter, aWant, aDepth + 1, aOutDepth);
        if (r) return r;
    }
    return NULL;
}

TInt W3dNewTreeCount() {
    if (!SceneCollection) return 0;
    return TreeCountRec(SceneCollection);
}

TBool W3dNewTreeItem(TInt aIdx, char* aName, TInt aNameMax,
                     TInt& aDepth, TBool& aSel, TInt& aType) {
    if (!SceneCollection || !aName || aNameMax < 2) return EFalse;
    TInt counter = 0;
    TInt depth = 0;
    Object* o = TreeNth(SceneCollection, counter, aIdx, 0, &depth);
    if (!o) return EFalse;
    strncpy(aName, o->name.c_str(), aNameMax - 1);
    aName[aNameMax - 1] = 0;
    aDepth = depth;
    aSel = o->select ? (TBool)ETrue : (TBool)EFalse;
    if (o == SceneCollection) aType = 0;
    else if (o->getType() == ObjectType::mesh) aType = 1;
    else if (o->getType() == ObjectType::light) aType = 2;
    else if (o->getType() == ObjectType::camera) aType = 4;
    else aType = 3;
    return ETrue;
}

// importar un .obj con el importador COMPARTIDO de PC (fase 4)
TBool W3dNewImportObj(const char* aPath) {
    if (!aPath || !aPath[0]) return EFalse;
    w3dLogf("W3dNewImportObj: aPath='%s'", aPath); // diagnostico: confirma que se dispara el import + el path crudo
    bool ok = ImportOBJ(std::string(aPath), false);
    w3dLogf("importObj: ok=%d children=%d", (TInt)ok,
        SceneCollection ? (TInt)SceneCollection->Childrens.size() : -1);
    return ok ? ETrue : EFalse;
}

// importar un .fbx BINARIO con el importador COMPARTIDO de PC. En el N95 trae geometria + esqueleto +
// materiales + los datos de animacion (el skinning/pose no deforman: van como stubs, ver w3dskelstubs.cpp).
TBool W3dNewImportFbx(const char* aPath) {
    if (!aPath || !aPath[0]) return EFalse;
    w3dLogf("W3dNewImportFbx: aPath='%s'", aPath);
    bool ok = ImportFBX(std::string(aPath));
    w3dLogf("importFbx: ok=%d children=%d", (TInt)ok,
        SceneCollection ? (TInt)SceneCollection->Childrens.size() : -1);
    return ok ? ETrue : EFalse;
}

// importar un .gltf / .glb con el importador COMPARTIDO de PC. ImportGLTF detecta el GLB por el magic
// (glTF binario) -> el mismo callback sirve para ambos, solo cambia el filtro del browser (ver w3dlayout.cpp).
TBool W3dNewImportGltf(const char* aPath) {
    if (!aPath || !aPath[0]) return EFalse;
    w3dLogf("W3dNewImportGltf: aPath='%s'", aPath);
    bool ok = ImportGLTF(std::string(aPath));
    w3dLogf("importGltf: ok=%d children=%d", (TInt)ok,
        SceneCollection ? (TInt)SceneCollection->Childrens.size() : -1);
    return ok ? ETrue : EFalse;
}

// tecla lapiz del telefono: cicla la seleccion activa por el arbol (DFS)
// OK del telefono con una malla seleccionada = Tab de PC (entra/sale de Edit Mode)
void W3dNewToggleEdit() { LayoutToggleEditMode(); }

void W3dNewCycleSelect() {
    // El lapiz (tap) cicla el activo: deselec el activo + selec el siguiente, el RESTO queda.
    // Mode-aware (LayoutInput.cpp): en Edit Mode sobre el sub-elemento; en Object Mode sobre el
    // objeto, con el MISMO comportamiento exacto (ya no reemplaza todo con DeselectAll).
    EditSelAdvance(1, false);
}

// tecla borrar del telefono: borra el objeto ACTIVO del modelo nuevo
static void DeleteRec(Object* aObj) {
    for (size_t c = 0; c < aObj->Childrens.size(); c++) {
        DeleteRec(aObj->Childrens[c]);
    }
    aObj->Childrens.clear();
    for (size_t i = 0; i < Lights.size(); i++) {
        if ((Object*)Lights[i] == aObj) {
            Lights.erase(Lights.begin() + i);
            break;
        }
    }
    delete aObj;
}

TBool W3dNewDeleteActive() {
    // borra TODOS los seleccionados con el Eliminar compartido de PC
    if (!SceneCollection) return EFalse;
    if (!HasObjectsSelected(false)) return EFalse;
    // OJO con las luces: Light::~Light no se saca de Lights -> limpiar
    // las seleccionadas del vector ANTES de que Eliminar las destruya
    for (TInt i = (TInt)Lights.size() - 1; i >= 0; i--) {
        if (Lights[i]->select) {
            glDisable(Lights[i]->LightID);
            Lights.erase(Lights.begin() + i);
        }
    }
    Remove(true);
    ActiveObj = NULL;
    return ETrue;
}

void W3dNewTreeSelect(TInt aIdx) {
    if (!SceneCollection) return;
    TInt counter = 0;
    Object* o = TreeNth(SceneCollection, counter, aIdx, 0, NULL);
    if (!o || o == SceneCollection) return;
    DeselectAll();
    o->Select();
    w3dLogf("outliner: seleccionado idx=%d", aIdx);
}
