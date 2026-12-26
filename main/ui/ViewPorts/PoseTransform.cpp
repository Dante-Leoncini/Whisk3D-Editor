#include "ui/ViewPorts/TransformUI.h"
// ===================================================================================================
//  POSE MODE: transform interactivo de huesos (G/R/S). Extraido de LayoutInput.cpp (Fase 2 del reorg).
//  Todo el estado (g_pose*) es file-local; las entradas publicas estan en PoseTransform.h.
// ===================================================================================================
#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "W3dLang.h"   // T(): los textos salen en el idioma del sistema
#include "W3dNotice.h"
#include "Undo.h" // Ctrl+Z: capturar modo / seleccion
#include "ViewPorts/PopUp/ConfirmPopup.h" // OpenConfirmDelete (popup de confirmar borrado)
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/Outliner.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/Timeline.h"
#include "WhiskUI/draw/glesdraw.h"
#include "WhiskUI/draw/rectangle.h" // el velo del modo foco
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/Materials.h" // Material (mat->texture) para el dropdown "Texture" del UV editor
#include "objects/Textures.h"  // Texture (path) para las etiquetas del dropdown
#include "objects/EditMesh.h"
#include "objects/Light.h"
#include "objects/Camera.h"
#include "objects/Empty.h"
#include "objects/Armature.h"
#include "edit/BoneEdit.h"       // BoneSelClear/BoneSelBone/BoneSelTip: seleccion por puntas (la misma de Edit Mode)
#include "animation/SkeletalAnimation.h" // InsertKeyframeSkeleton (Pose Mode: Insert Keyframe)
#include "animation/W3dAnimSet.h"         // W3dOwnArmatureAnims (borrar keyframes de la pose: clip propio)
#include "objects/Instance.h"
#include "objects/Collection.h"
#include "objects/ObjectMode.h"
#include "edit/Modifier.h" // ModifierType::Mirror + target (regen de mirrors al mover objetos)
#include "objects/Primitives.h"
#include "variables.h"
#include "render/RenderOptions.h" // g_currentFps
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/PopUp/RedoMeshPanel.h"
#include "WhiskUI/widgets/card.h"        // tarjeta de las notificaciones
#include "WhiskUI/text/bitmapText.h"  // texto de las notificaciones
#include "WhiskUI/draw/icons.h"       // iconos notifOk / notifError
#include "WhiskUI/theme/colors.h"     // ColorID
#include "w3dlog.h"         // las notificaciones tambien van al log
#include "ViewPorts/PoseTransform.h"
#include "edit/BoneEdit.h"

// ===== POSE MODE: transform interactivo de huesos (G/R/S) UNIFICADO con el estado de Object Mode =====
// Los huesos se transforman 1:1 con los objetos: usa el MISMO `estado` (translacion/rotacion/EditScale) +
// axisSelect/transformOrientation (ejes X/Y/Z global/local/view) + gAngleTransform + la entrada NUMERICA (NumInput*)
// + la barra de estado (header). Cada hueso se edita por su WORLD en espacio NODO: world' = Delta*worldSnap y el local
// se recalcula contra el padre -> multi-hueso rota/escala alrededor de un PIVOTE COMPARTIDO (por eso tambien se MUEVEN),
// igual que Object Mode. Confirm = click/Enter/tick; Cancel = Esc/click-der/cruz. La pose se guarda con Insert Keyframe.
int g_poseMode = 0; // 0=none 1=grab 2=rotate 3=scale (espejo de `estado`)
static int g_poseOrientUser = GlobalOrient;   // la orientacion del menu antes del transform (vuelve al terminar)
static int g_pose2dMode = 0; // POSE 2D del UV editor (comparte g_poseSnap con el 3D; ver al final del archivo)
// world = world NODO al arrancar; prof = profundidad. headN/tailN = las PUNTAS de la pose al arrancar (espacio nodo) y
// tailOnly = solo se agarro su punta tail (no el hueso entero); locked = traslacion bloqueada (conectado y soldado).
// Con G, un hueso tailOnly o locked NO se traslada: GIRA sobre su cabeza para que su punta siga al mouse -> los
// huesos conectados se quedan soldados (ver PoseAimWorld).
struct PoseSnap { int b, parent, prof; Vector3 T, R, S; Matrix4 world; Vector3 pivotN, headN, tailN, localTail; bool tailOnly, locked, bothTips, supportsJoint; };
static std::vector<PoseSnap> g_poseSnap;
static Matrix4  g_poseW2N;         // world(engine) -> nodo del armature (al arrancar)
static Vector3  g_poseMedianNode, g_poseActiveNode;
static Vector3  g_posePivotNode;   // pivote en espacio nodo (rotate/scale)
static int      g_activePose = -1; // hueso activo al arrancar (pivote Active / eje Local)
static float    g_poseAccX = 0.0f, g_poseAccY = 0.0f; // delta de mouse acumulado desde el inicio
static int      g_poseLastX = 0, g_poseLastY = 0;
static float g_poseMoveWpp = 0.01f;
static bool     g_poseTrackCap = false; static float g_poseTrackAng0 = 0.0f; // trackball: angulo del mouse al arrancar
static bool     g_poseNum = false; static float g_poseNumV = 0.0f; // valor numerico exacto activo (tipeado)
extern void NumInputReset();
extern void UndoPoseStart(Armature*); extern void UndoPoseConfirm();
static Armature* ActivePoseArm(){
    return (InteractionMode == PoseMode && ActiveObj && ActiveObj->getType() == ObjectType::armature) ? (Armature*)ActiveObj : NULL;
}
static Matrix4 PMatTrans(const Vector3& t){ Matrix4 m; m.Identity(); m.m[12]=t.x; m.m[13]=t.y; m.m[14]=t.z; return m; }
static Matrix4 PMatScale(const Vector3& s){ Matrix4 m; m.Identity(); m.m[0]=s.x; m.m[5]=s.y; m.m[10]=s.z; return m; }
// world(engine Y-up, con el transform del objeto armature) -> espacio NODO. glTF: el nodo YA es Y-up (sin NodeToYup);
// FBX: el nodo es Z-up. (Aplicar NodeToYup a un rig glTF era una de las causas de "rotar desde vista anda mal".)
// EFECTIVA a proposito (no GetWorldMatrixBase): esta inversa solo baja a espacio NODO
// DIRECCIONES que vienen de la camara (PoseDirW2N con los ejes de la vista) y sube el pivote
// para dibujarlo. Es medir en pantalla, no hornear: tiene que ser la misma matriz con la que
// se dibujan los huesos o la pose no sigue al mouse. Ver la regla en Objects.h.
static Matrix4 PoseW2N(Armature* a){
    // ...y justamente PORQUE es efectiva hay que decir de QUE vista sale: la matriz efectiva es
    // la de la ultima vista bindeada, y el transform de pose arranca por TECLADO (G/R/S), sin
    // dibujar nada en el medio, asi que con dos viewports abiertos esa puede ser la del OTRO.
    // Se bindea el viewport donde esta el usuario, igual que BoneGrabStartEx. Esto se calcula
    // UNA vez, al arrancar (g_poseW2N), y de ahi sale todo el arrastre.
    if (Viewport3DActive) Viewport3DActive->BindView();
    Matrix4 AW; a->GetWorldMatrix(AW); Matrix4 invAW = AW.Inverse();
    return a->skinGltf ? invAW : (SkelNodeToYupMat().Inverse() * invAW);
}
static Vector3 PoseDirW2N(const Matrix4& W2N, const Vector3& d){ // direccion world -> nodo (resta el origen)
    Vector3 o = W2N * Vector3(0,0,0); Vector3 r = (W2N * d) - o; float l = r.Length(); return (l>1e-8f)? r*(1.0f/l): r; }
static Vector3 PoseCam(int which){ // ejes de camara: 0=right 1=up 2=forward
    Quaternion vr = Viewport3DActive ? Viewport3DActive->RotView() : Quaternion(1,0,0,0);   // (mirando por la camara: la suya)
    return vr * ((which==0)?Vector3(1,0,0):(which==1)?Vector3(0,1,0):Vector3(0,0,-1));
}
// eje constrenido (X/Y/Z) en espacio NODO segun axisSelect/transformOrientation (misma convencion que AxisWorld: Y=profundidad, Z=arriba)
static Vector3 PoseAxisNode(Armature* a, int ax){
    if (transformOrientation == LocalOrient && g_activePose >= 0){
        // LOCAL = el eje del HUESO ACTIVO, con la MISMA convencion que AxisOriented(obj) de Object Mode:
        // "eje local" = rotacion_del_hueso * AxisWorld(ax). AxisWorld mapea user X->(1,0,0), Y->(0,0,1) (profundidad),
        // Z->(0,1,0) (arriba) -> en el world del hueso EN ESPACIO ENGINE eso es col0 / col2 / col1.
        // (Antes se tomaban las columnas del world en espacio NODO y en el orden 0/1/2: Y y Z quedaban CAMBIADOS
        //  respecto de Global, y en rigs FBX -nodo Z-up- ademas no era el espacio correcto.)
        Matrix4 N2W = g_poseW2N.Inverse();
        Matrix4 Wb  = N2W * SkelBoneWorldNode(a, g_activePose); // world del hueso en espacio ENGINE
        int c = (ax==0) ? 0 : (ax==1) ? 2 : 1;
        Vector3 w(Wb.m[c*4], Wb.m[c*4+1], Wb.m[c*4+2]);
        float l = w.Length(); if (l>1e-8f) w = w*(1.0f/l);
        return PoseDirW2N(g_poseW2N, w);                       // ...y de vuelta a NODO para armar el Delta
    }
    Vector3 world;
    if (transformOrientation == ViewOrient) world = (ax==0)?PoseCam(0):(ax==1)?PoseCam(2):PoseCam(1); // X=right Y=fwd Z=up
    else world = (ax==0)?Vector3(1,0,0):(ax==1)?Vector3(0,0,1):Vector3(0,1,0);                        // GLOBAL (engine Y-up)
    return PoseDirW2N(g_poseW2N, world);
}
static Vector3 PosePivotNode() {
    return g_transformPivot == PivotActive ? g_poseActiveNode : g_poseMedianNode;
}
// descompone un local de hueso (T*PreRot*R(order)*S) de vuelta a poseT/R/S
static void PoseDecomp(W3dBone& b, const Matrix4& L){
    b.poseT = Vector3(L.m[12], L.m[13], L.m[14]);
    Matrix4 noT = L; noT.m[12]=noT.m[13]=noT.m[14]=0.0f;
    Matrix4 RS = SkelMatRotEuler(b.preRot, 0).Inverse() * noT; // = R(order)*S
    Vector3 cx(RS.m[0],RS.m[1],RS.m[2]), cy(RS.m[4],RS.m[5],RS.m[6]), cz(RS.m[8],RS.m[9],RS.m[10]);
    float sx=cx.Length(), sy=cy.Length(), sz=cz.Length();
    Matrix4 Rm; Rm.Identity();
    if(sx>1e-8f){Rm.m[0]=cx.x/sx;Rm.m[1]=cx.y/sx;Rm.m[2]=cx.z/sx;}
    if(sy>1e-8f){Rm.m[4]=cy.x/sy;Rm.m[5]=cy.y/sy;Rm.m[6]=cy.z/sy;}
    if(sz>1e-8f){Rm.m[8]=cz.x/sz;Rm.m[9]=cz.y/sz;Rm.m[10]=cz.z/sz;}
    b.poseR = SkelMatrixToEulerFBX(Rm, b.rotOrder);
    b.poseS = Vector3(sx, sy, sz);
}
static void PoseApply(Armature* a); // fwd (definida abajo)
static void PoseApplyDeltaNode(Armature* a, const Matrix4& Delta, bool translate = false); // fwd (compartida 3D/2D)
extern bool NumInputActive();
// snapshot de los huesos SELECCIONADOS (g_poseSnap + g_activePose + pivote). Compartido entre el
// transform 3D (PoseXformStart) y el 2D del UV editor (Pose2DStart). false si no hay seleccion.
static bool PoseSnapshotSelection(Armature* a){
    g_poseW2N = PoseW2N(a);
    Matrix4 nodeFromArmature;
    if (a->skinGltf) nodeFromArmature.Identity();
    else nodeFromArmature = SkelNodeToYupMat().Inverse();
    Vector3 median, active;
    if (!BoneTransformPivotLocal(a, false, median)) return false;
    BoneTransformPivotLocal(a, true, active);
    g_poseMedianNode = nodeFromArmature * median;
    g_poseActiveNode = nodeFromArmature * active;
    const size_t NB = a->bones.size();
    std::vector<char> whole(NB, 0), tailOnly(NB, 0), isSel(NB, 0);
    // 1) huesos ENTEROS (seleccionados, o el activo si no hay una punta suelta elegida)
    for (size_t i = 0; i < NB; i++){ W3dBone& b = a->bones[i];
        if (!b.visible) continue;
        const bool tipSel = b.selHead || b.selTail;
        if (b.select || ((int)i == a->activeBone && !tipSel)){ whole[i] = 1; isSel[i] = 1; } }
    // 2) PUNTAS sueltas (Pose con vertices, como Edit Mode): la punta tail agarra a SU hueso; la punta head, si esta
    //    soldada al padre, es el tail del PADRE (misma punta compartida); si no, es el hueso entero.
    for (size_t i = 0; i < NB; i++){ W3dBone& b = a->bones[i];
        if (whole[i] || !b.visible) continue;
        if (b.selTail){ isSel[i] = 1; tailOnly[i] = 1; }
        if (b.selHead){
            const int p = b.parent;
            if (W3dBoneTranslationLocked(a, (int)i) && p >= 0 && p < (int)NB){ if (!whole[(size_t)p]){ isSel[(size_t)p] = 1; tailOnly[(size_t)p] = 1; } }
            else { isSel[i] = 1; tailOnly[i] = 0; }   // punta suelta: se mueve el hueso entero
        }
    }
    // Al girar dos puntas, la raíz soldada también es el extremo del padre.
    // Ese padre acompaña la articulación desde su propia raíz.
    std::vector<int> supportFor(NB, -1);
    for (size_t i = 0; i < NB; ++i) {
        const W3dBone& b = a->bones[i];
        if (b.select || !b.selHead || !b.selTail || !W3dBoneTranslationLocked(a, (int)i)) continue;
        const W3dBone& parent = a->bones[b.parent];
        if (!parent.select && !parent.selHead) supportFor[b.parent] = (int)i;
    }
    std::vector<int> sel;
    for (size_t i = 0; i < NB; i++) if (isSel[i]) sel.push_back((int)i);
    if (sel.empty()) return false;
    g_poseSnap.clear();
    for (size_t k=0;k<sel.size();k++){ int i=sel[k]; W3dBone& b=a->bones[i];
        PoseSnap s; s.b=i; s.parent=b.parent; s.T=b.poseT; s.R=b.poseR; s.S=b.poseS;
        s.world = SkelBoneWorldNode(a, i);
        s.pivotN = nodeFromArmature * BoneElementPivot(b, true);
        s.headN = nodeFromArmature * b.poseHead;
        s.tailN = nodeFromArmature * b.poseTail;
        s.localTail = s.world.Inverse() * s.tailN;
        s.tailOnly = tailOnly[i] != 0;
        s.locked = W3dBoneTranslationLocked(a, i);
        s.bothTips = !b.select && b.selHead && b.selTail;
        s.supportsJoint = supportFor[i] >= 0;
        if (s.supportsJoint)
            s.pivotN = nodeFromArmature * BoneElementPivot(a->bones[supportFor[i]], true);
        int d=0, p=b.parent, guard=0; while(p>=0 && p<(int)a->bones.size() && guard++<(int)a->bones.size()){ d++; p=a->bones[p].parent; } s.prof=d; // profundidad (para orden topologico)
        g_poseSnap.push_back(s); }
    g_activePose = (a->activeBone>=0 && a->activeBone<(int)a->bones.size() && isSel[a->activeBone]) ? a->activeBone : sel[0];
    g_posePivotNode = PosePivotNode();
    return true;
}
void PoseSnapSelection(const Vector3& worldDelta) {
    Armature* arm = ActivePoseArm();
    if (!arm || g_poseMode || state != editNavigation) return;
    PoseXformStart(1);
    if (!g_poseMode) return;
    const Vector3 delta = (g_poseW2N * worldDelta) - (g_poseW2N * Vector3(0,0,0));
    PoseApplyDeltaNode(arm, PMatTrans(delta), true);
    PoseXformConfirm();
}

void PoseXformChangePivot() {
    if (!g_poseMode) return;
    g_posePivotNode = g_transformPivot == PivotCursor3D ? g_poseW2N * cursor3D.pos : PosePivotNode();
    TransformPivotPoint = g_poseW2N.Inverse() * g_posePivotNode;
    g_poseTrackCap = false;
    if (g_poseMode != 1) PoseApply(ActivePoseArm());
}

void PoseXformStart(int mode){
    Armature* a = ActivePoseArm(); if (!a) return;
    if (state != editNavigation) return; // ya hay un transform en curso
    if (g_pose2dMode) return;            // hay un transform de pose 2D (UV editor) en curso
    if (!PoseSnapshotSelection(a)) return;
    if (g_transformPivot == PivotCursor3D) g_posePivotNode = g_poseW2N * cursor3D.pos;
    // El GIZMO, los EJES X/Y/Z y la LINEA PUNTEADA se dibujan en TransformPivotPoint (via GizmoPivot()).
    // Hay que ponerlo en el pivote de la POSE, en MUNDO: antes quedaba donde lo habia dejado Object Mode
    // (el origen del armature) y los ejes salian en el lugar equivocado.
    { Matrix4 N2W = g_poseW2N.Inverse(); TransformPivotPoint = N2W * g_posePivotNode; }
    g_poseMoveWpp = Viewport3DActive ? Viewport3DActive->DragVelocityWorld() : 0.01f;
    g_poseTrackCap = false; // trackball: se recaptura el angulo inicial del mouse
    UndoPoseStart(a); // Ctrl+Z: snapshot de la pose de TODOS los huesos antes del transform
    // estado COMPARTIDO con Object Mode -> header + numerico + touch keyboard + confirm/cancel se activan solos
    // (la orientacion del MENU vuelve al terminar: la escala la pone en Local mientras dura y antes quedaba asi)
    if (!g_poseMode) g_poseOrientUser = transformOrientation;
    g_poseMode = mode;
    state = (mode==1)?translation:(mode==2)?rotation:EditScale;
    axisSelect = (mode==3)?XYZ:ViewAxis;                     // scale libre = 3 ejes; move/rotate libre = vista
    transformOrientation = (mode==3)?LocalOrient:GlobalOrient;
    gAngleTransform = 0.0f;
    g_poseAccX = g_poseAccY = 0.0f; g_poseLastX = lastMouseX; g_poseLastY = lastMouseY;
    g_poseNum = false; g_poseNumV = 0.0f; NumInputReset();
}
// llamada desde event_mouse_motion: acumula el delta de mouse y re-aplica desde el snapshot (absoluto -> sin drift)
void PoseXformStep(int dx, int dy) {
    PoseXformMotion(g_poseLastX + dx, g_poseLastY + dy);
}
void PoseRebasePointer(int x, int y) {
    g_poseLastX = x; g_poseLastY = y;
    float px, py;
    g_poseTrackCap = state == rotation && axisSelect == ViewAxis && Viewport3DActive &&
        Viewport3DActive->ProjectPoint(TransformPivotPoint, px, py);
    if (g_poseTrackCap)
        g_poseTrackAng0 = 180.0f - atan2f(y - Viewport3DActive->y - py, x - Viewport3DActive->x - px) * 57.2957795f;
}
void PoseXformMotion(int mx, int my){
    Armature* a = ActivePoseArm(); if (!a || !g_poseMode) return;
    if (NumInputActive()){ g_poseLastX = mx; g_poseLastY = my; return; } // tipeando un valor exacto: el mouse no interfiere
    g_poseNum = false;
    g_poseAccX += (mx - g_poseLastX) * TransformSensitivity();
    g_poseAccY += (my - g_poseLastY) * TransformSensitivity();
    g_poseLastX = mx; g_poseLastY = my;
    // LINEA PUNTEADA pivot->mouse (la dibuja RenderBarTransform): misma que Object Mode. Necesita
    // TransformPivotPoint ya en el pivote de la pose (lo setea PoseXformStart).
    if (Viewport3DActive) Viewport3DActive->UpdateLineTransform(mx, my);
    PoseApply(a);
}
// valor NUMERICO exacto (tipeado): lo llama NumInputApply cuando InteractionMode==PoseMode
void PoseXformNumValue(float v){ Armature* a = ActivePoseArm(); if (!a || !g_poseMode) return; g_poseNum = true; g_poseNumV = v; PoseApply(a); }
static void PoseInvalidate(Armature* a){
    if (!a) return; a->poseDirty = true;
    struct L { static void rec(Object* o, Armature* arm){ if (!o) return;
        if (o->getType()==ObjectType::mesh){ Mesh* m=(Mesh*)o; if (m->skinArmature==arm) m->lastSkinFrame=-999999; }
        for (size_t i=0;i<o->Childrens.size();i++) rec(o->Childrens[i], arm); } };
    L::rec(SceneCollection, a);
    g_redraw = true;
}
static void PoseApply(Armature* a){
    if (!a || !g_poseMode || g_poseSnap.empty()) return;
    bool axFree  = (axisSelect==ViewAxis || axisSelect==XYZ);      // libre (sin eje unico)
    bool isPlane = (axisSelect==PlaneX || axisSelect==PlaneY || axisSelect==PlaneZ);
    int  ax = (axisSelect==X||axisSelect==PlaneX)?0 : (axisSelect==Y||axisSelect==PlaneY)?1 : (axisSelect==Z||axisSelect==PlaneZ)?2 : 0;
    Matrix4 Delta; Delta.Identity();
    if (g_poseMode == 1){        // ---- TRANSLATE ----
        const float wpp = g_poseMoveWpp;
        Vector3 tNode(0,0,0);
        if (axFree){             // plano de la vista (o valor numerico a lo largo de camRight)
            if (g_poseNum) tNode = PoseDirW2N(g_poseW2N, PoseCam(0)) * g_poseNumV;
            else tNode = PoseDirW2N(g_poseW2N, PoseCam(0)) * (g_poseAccX*wpp) + PoseDirW2N(g_poseW2N, PoseCam(1)) * (-g_poseAccY*wpp);
        } else if (isPlane){     // los OTROS dos ejes
            int a1=(ax+1)%3, a2=(ax+2)%3;
            float m1 = g_poseNum ? g_poseNumV : (g_poseAccX*wpp);
            float m2 = g_poseNum ? 0.0f       : (-g_poseAccY*wpp);
            tNode = PoseAxisNode(a, a1)*m1 + PoseAxisNode(a, a2)*m2;
        } else {                 // eje unico
            float mag = g_poseNum ? g_poseNumV : ((g_poseAccX - g_poseAccY)*wpp);
            tNode = PoseAxisNode(a, ax) * mag;
        }
        Delta = PMatTrans(tNode);
    } else if (g_poseMode == 2){  // ---- ROTATE alrededor del pivote compartido ----
        // TRACKBALL (libre / desde la vista): IGUAL que Object Mode -> el angulo lo da la posicion del MOUSE
        // respecto del PIVOTE proyectado a pantalla (360 grados reales), NO el desplazamiento horizontal.
        // Con un eje constrenido (X/Y/Z) se usa el arrastre horizontal, como Object Mode.
        float ang;
        if (g_poseNum) ang = g_poseNumV;
        else if (axFree && Viewport3DActive){
            float px, py;
            if (Viewport3DActive->ProjectPoint(TransformPivotPoint, px, py)){
                // OJO: se usa g_poseLastX/Y (la pos VIVA del mouse que guarda PoseXformMotion), NO lastMouseX/Y:
                // esas globales las actualiza CheckWarpMouseInViewport, que en Pose esta DESACTIVADO a proposito
                // (para que el cursor no se envuelva y pegue un tiron) -> quedaban congeladas y el angulo daba 0.
                float lmx = (float)g_poseLastX - (float)Viewport3DActive->x;
                float lmy = (float)g_poseLastY - (float)Viewport3DActive->y;
                float a = 180.0f - atan2f(lmy - py, lmx - px) * 180.0f / 3.14159265f;
                ang = gAngleTransform - TransformAngleStep(a, g_poseTrackAng0, g_poseTrackCap);
            } else ang = g_poseAccX * 0.5f; // el pivote no se pudo proyectar (detras de camara): fallback
        } else ang = g_poseAccX * 0.5f;
        gAngleTransform  = ang;
        Vector3 axisNode = axFree ? PoseDirW2N(g_poseW2N, PoseCam(2)) : PoseAxisNode(a, ax); // libre = forward de camara (trackball)
        Matrix4 R = Quaternion::FromAxisAngle(axisNode, ang).ToMatrix();
        if (axisSelect == OrbitalAxis && !g_poseNum) {
            const Quaternion yaw = Quaternion::FromAxisAngle(PoseDirW2N(g_poseW2N, PoseCam(1)), g_poseAccX * 0.1f);
            const Quaternion pitch = Quaternion::FromAxisAngle(PoseDirW2N(g_poseW2N, PoseCam(0)), g_poseAccY * 0.1f);
            R = (yaw * pitch).ToMatrix();
        }
        Delta = PMatTrans(g_posePivotNode) * R * PMatTrans(g_posePivotNode * -1.0f);
    } else {                      // ---- SCALE alrededor del pivote compartido ----
        float f = g_poseNum ? g_poseNumV : TransformScaleFromPixels(g_poseAccX - g_poseAccY);

        Matrix4 Sc; Sc.Identity();
        if (axFree){ Sc = PMatScale(Vector3(f,f,f)); }
        else {       // escala f a lo largo del eje n:  I + (f-1)*n n^T   (m[col*4+row], column-major)
            Vector3 n = PoseAxisNode(a, ax); const float base = isPlane ? f : 1.0f;
            const float g = isPlane ? 1.0f - f : f - 1.0f;
            Sc.m[0]=base+g*n.x*n.x; Sc.m[1]=g*n.x*n.y; Sc.m[2]=g*n.x*n.z;
            Sc.m[4]=g*n.y*n.x;   Sc.m[5]=base+g*n.y*n.y; Sc.m[6]=g*n.y*n.z;
            Sc.m[8]=g*n.z*n.x;   Sc.m[9]=g*n.z*n.y;   Sc.m[10]=base+g*n.z*n.z;
        }
        Delta = PMatTrans(g_posePivotNode) * Sc * PMatTrans(g_posePivotNode * -1.0f);
    }
    PoseApplyDeltaNode(a, Delta, g_poseMode == 1);
}
// AGARRAR LA PUNTA (G en Pose): el hueso no puede trasladarse (conectado/soldado a su padre) o se agarro solo su
// tail. Entonces GIRA sobre su cabeza (que queda soldada al tail del padre) para que su punta vaya a Delta*tail. Los
// hijos conectados cuelgan de esa punta por FK -> siguen pegados, que es lo que pasa en Edit Mode. Devuelve el
// world NODO objetivo del hueso. 'Hlive' = su cabeza viva (el padre ya se actualizo: orden topologico).
static Matrix4 PoseAlignDirections(const Vector3& from, const Vector3& to) {
    Matrix4 turn;
    turn.Identity();
    if (from.LengthSq() < 1e-16f || to.LengthSq() < 1e-16f) return turn;
    const Vector3 n0 = from.Normalized(), n1 = to.Normalized();
    const float dot = (std::max)(-1.0f, (std::min)(1.0f, n0.Dot(n1)));
    Vector3 axis = Vector3::Cross(n0, n1);
    if (axis.LengthSq() < 1e-12f) {
        if (dot >= 0.0f) return turn;
        axis = Vector3::Cross(n0, fabsf(n0.x) < 0.9f ? Vector3(1,0,0) : Vector3(0,1,0));
    }
    return Quaternion::FromAxisAngle(axis.Normalized(), acosf(dot) * 57.2957795f).ToMatrix();
}

static Matrix4 PoseAimWorld(Armature* a, const PoseSnap& s, const Matrix4& Delta){
    const Vector3 head = SkelBoneWorldNode(a, s.b) * Vector3(0,0,0);
    Matrix4 world = PoseAlignDirections(s.tailN - s.headN, Delta * s.tailN - head) * s.world;
    world.m[12] = head.x; world.m[13] = head.y; world.m[14] = head.z;
    return world;
}

// Encaja el segmento en el espacio de su padre. Al desplazar una articulación
// compartida cambia la longitud del tramo vecino, conservando su raíz y los
// ejes de escala que no aportan longitud al hueso.
static void PosePlaceTail(W3dBone& b, const Vector3& localTip, const Vector3& target) {
    const Matrix4 pre = SkelMatRotEuler(b.preRot, 0);
    const Matrix4 rotation = pre * SkelMatRotEuler(b.poseR, b.rotOrder);
    const Vector3 offset = rotation * Vector3(localTip.x * b.poseS.x, localTip.y * b.poseS.y, localTip.z * b.poseS.z);
    const Vector3 desired = target - b.poseT;
    const float length = offset.Length();
    if (length < 1e-8f || (offset - desired).LengthSq() < 1e-14f) return;
    const float factor = desired.Length() / length;
    const float epsilon = localTip.Length() * 1e-6f;
    if (fabsf(localTip.x) > epsilon) b.poseS.x *= factor;
    if (fabsf(localTip.y) > epsilon) b.poseS.y *= factor;
    if (fabsf(localTip.z) > epsilon) b.poseS.z *= factor;
    const Matrix4 aligned = PoseAlignDirections(offset, desired) * rotation;
    b.poseR = SkelMatrixToEulerFBX(pre.Inverse() * aligned, b.rotOrder);
}
// aplicar un Delta (espacio NODO) sobre el snapshot resolviendo la JERARQUIA: se procesa en ORDEN TOPOLOGICO
// (padres antes que hijos) y el world del padre se recalcula EN VIVO (ya con los ancestros actualizados). Cada
// hueso queda en world'=Delta*worldSnap; asi un hijo seleccionado cuyo ANCESTRO (no el padre directo) tambien
// se selecciono NO se transforma dos veces. COMPARTIDO por el transform 3D (PoseApply) y el 2D (Pose2DDelta).
// translate=true (G 3D): los huesos tailOnly/locked de un rig glTF/VRM/autorado agarran la punta (PoseAimWorld).
static void PoseApplyDeltaNode(Armature* a, const Matrix4& Delta, bool translate){
    if (!a || g_poseSnap.empty()) return;
    static std::vector<int> order; order.clear();
    for (size_t k=0;k<g_poseSnap.size();k++) order.push_back((int)k);
    for (size_t i=1;i<order.size();i++){ int ki=order[i]; int pk=g_poseSnap[ki].prof; int j=(int)i-1;   // insertion sort por profundidad
        while(j>=0 && g_poseSnap[order[j]].prof>pk){ order[j+1]=order[j]; j--; } order[j+1]=ki; }
    for (size_t oi=0; oi<order.size(); oi++){
        PoseSnap& s = g_poseSnap[order[oi]]; if (s.b < 0 || s.b >= (int)a->bones.size()) continue;
        W3dBone& bone = a->bones[s.b];
        const bool rotateOrScale = g_poseMode == 2 || g_poseMode == 3;
        Matrix4 transform = Delta;
        if (rotateOrScale && g_transformPivot == PivotIndividual) {
            const Vector3 offset = s.pivotN - Delta * s.pivotN;
            transform.m[12] += offset.x; transform.m[13] += offset.y; transform.m[14] += offset.z;
        }
        Matrix4 parentInverse;
        if (s.parent >= 0 && s.parent < (int)a->bones.size())
            parentInverse = SkelBoneWorldNode(a, s.parent).Inverse();
        else parentInverse.Identity();
        if (rotateOrScale && s.supportsJoint) {
            bone.poseT = s.T; bone.poseR = s.R; bone.poseS = s.S;
        } else {
            const bool aim = translate && a->skinGltf && (s.tailOnly || s.locked);
            const Matrix4 targetWorld = aim ? PoseAimWorld(a, s, transform) : transform * s.world;
            PoseDecomp(bone, parentInverse * targetWorld);
        }
        if (s.locked) bone.poseT = bone.restT;
        if (rotateOrScale && (s.supportsJoint || s.bothTips))
            PosePlaceTail(bone, s.localTail, parentInverse * (transform * s.tailN));
    }
    PoseInvalidate(a);
}
void PoseXformConfirm(){
    if (!g_poseMode) return;
    bool akGroup = false;
    // AUTO KEY: va ANTES de limpiar g_poseSnap, que es contra lo que se mide QUE canal cambio. Solo los huesos
    // que se movieron de verdad dejan keyframe, y solo en sus canales.
    if (AutoKeyOn && ActiveAnimKind != 2){   // ("Juego": sin keyframes; los clips se editan eligiendolos)
        Armature* a = ActivePoseArm();
        if (a && AutoKeySkeletonPrep(a)){
            UndoGroupStart(); UndoKeyframesStartArm(a);   // (se cierra con el UndoPoseConfirm: un solo Ctrl+Z)
            akGroup = true;
            int n = 0;
            for (size_t k=0;k<g_poseSnap.size();k++){
                PoseSnap& sn = g_poseSnap[k];
                n += AutoKeyBone(a, sn.b, sn.T, sn.R, sn.S);
            }
            if (n) {
                AutoKeySkeletonEnd(a);
                AnimSelPoseClip(a, false);
            }
        }
    }
    if (akGroup) UndoKeyframesConfirm();
    g_poseMode = 0; g_poseSnap.clear(); state = editNavigation; NumInputReset(); UndoPoseConfirm();
    transformOrientation = g_poseOrientUser;
    if (akGroup) UndoGroupEnd();
} // deja la pose (Insert Keyframe la guarda a mano; con Auto Key se guarda sola)
void PoseXformCancel(){
    Armature* a = ActivePoseArm();
    if (a) for (size_t k=0;k<g_poseSnap.size();k++){ PoseSnap& s=g_poseSnap[k]; if (s.b>=0 && s.b<(int)a->bones.size()){
        a->bones[s.b].poseT=s.T; a->bones[s.b].poseR=s.R; a->bones[s.b].poseS=s.S; } }
    if (a) PoseInvalidate(a);
    g_poseMode = 0; g_poseSnap.clear(); state = editNavigation; NumInputReset();
    transformOrientation = g_poseOrientUser;
}
// X/Y/Z durante un transform de pose: constriñe el eje (1er toque) y cicla Global->Local->View (mismo eje re-apretado),
// luego RE-APLICA desde el snapshot (absoluto). No usa CycleAxisTransform de Object Mode (esa llama RestoreState,
// que restaura los OBJETOS, no la pose).
void PoseCycleAxis(int axis){
    if (!g_poseMode) return;
    if (g_poseMode == 3){ transformOrientation = LocalOrient; axisSelect = (axisSelect==axis)?XYZ:axis; } // scale: local, eje<->3ejes
    else if (axisSelect != axis){ axisSelect = axis; }                                                    // 1er toque: eje (orientacion actual)
    else if (transformOrientation == GlobalOrient){ transformOrientation = LocalOrient; }                 // mismo eje: cicla orientacion
    else if (transformOrientation == LocalOrient){ transformOrientation = ViewOrient; }
    else { axisSelect = ViewAxis; transformOrientation = GlobalOrient; }                                 // vuelve a libre
    g_poseAccX = 0.0f; g_poseAccY = 0.0f; g_poseLastX = lastMouseX; g_poseLastY = lastMouseY; g_poseNum = false; NumInputReset(); g_poseTrackCap = false;
    Armature* a = ActivePoseArm(); if (a) PoseApply(a);
}
void PoseCyclePlane(int axis){ // Shift+X/Y/Z: constriñe al PLANO (los otros dos ejes). Rotate no tiene plano.
    if (!g_poseMode || g_poseMode==2) return;
    int pl = (axis==X)?PlaneX:(axis==Y)?PlaneY:PlaneZ;
    axisSelect = (axisSelect==pl)?ViewAxis:pl; transformOrientation = GlobalOrient;
    g_poseAccX = 0.0f; g_poseAccY = 0.0f; g_poseLastX = lastMouseX; g_poseLastY = lastMouseY; g_poseNum = false; NumInputReset(); g_poseTrackCap = false;
    Armature* a = ActivePoseArm(); if (a) PoseApply(a);
}
void PoseCycleOrient(bool orbitalOnly){ // "R de nuevo": cicla la orientacion del eje actual (Global->Local->View)
    if (!g_poseMode) return;
    if (orbitalOnly || axisSelect == ViewAxis || axisSelect == XYZ || axisSelect == OrbitalAxis)
        axisSelect = axisSelect == OrbitalAxis ? ViewAxis : OrbitalAxis;
    else
        transformOrientation = (transformOrientation==GlobalOrient)?LocalOrient:(transformOrientation==LocalOrient)?ViewOrient:GlobalOrient;
    g_poseNum = false;
    NumInputReset();
    g_poseAccX = g_poseAccY = 0.0f;
    g_poseTrackCap = false;
    Armature* a = ActivePoseArm(); if (a) PoseApply(a);
}
// EJES de la pose en MUNDO, para que la GUIA (DrawLineAxisWorld) dibuje EXACTAMENTE el mismo eje con el que se
// rota. Sin esto la guia usaba AxisOriented(*ActiveObj,...) = los ejes del OBJETO ARMATURE, que en "Local" NO son
// los del HUESO -> la linea no coincidia con la rotacion real.
// Devuelve false si no hay transform de pose (el caller usa los ejes del objeto, como siempre).
bool PoseAxesWorld(Vector3& ex, Vector3& ey, Vector3& ez){
    Armature* a = ActivePoseArm(); if (!a || !g_poseMode) return false;
    Matrix4 N2W = g_poseW2N.Inverse();
    Vector3 o = N2W * Vector3(0,0,0);
    Vector3 e[3];
    for (int i=0;i<3;i++){
        Vector3 n = PoseAxisNode(a, i);                 // el MISMO eje (en nodo) que usa PoseApply
        Vector3 w = (N2W * n) - o;                      // nodo -> mundo (como DIRECCION)
        float l = w.Length(); e[i] = (l>1e-8f) ? w*(1.0f/l) : w;
    }
    ex = e[0]; ey = e[1]; ez = e[2];
    return true;
}

// para el header de Pose (ViewPort3D::W3dTextTransform): modo activo (1=grab 2=rotate 3=scale) y el valor a mostrar.
int PoseHeaderMode(){ return g_poseMode; }
float PoseHeaderValue(){
    if (g_poseMode==1){ if (g_poseNum) return g_poseNumV; const float wpp = g_poseMoveWpp;
        bool axFree=(axisSelect==ViewAxis||axisSelect==XYZ);
        return axFree ? (Vector3(g_poseAccX, g_poseAccY, 0.0f).Length()*wpp) : ((g_poseAccX-g_poseAccY)*wpp); }
    if (g_poseMode==3){ return g_poseNum ? g_poseNumV : TransformScaleFromPixels(g_poseAccX - g_poseAccY); }
    return g_poseNum ? g_poseNumV : (g_poseAccX*0.5f); // rotate: grados (el header lo toma de gAngleTransform igual)
}
// 'canales' = mascara KfChannelLoc/Rot/Scl del menu desplegable de Insert Keyframe (0 = los tres)
void PoseSelectBone(Armature* arm, int bone, bool extend) {
    // (las puntas se limpian junto al hueso: BoneSelClear/BoneSelBone son LA seleccion de Edit Mode)
    if (!extend) BoneSelClear(arm);
    if (bone >= 0 && bone < (int)arm->bones.size()) {
        const bool selected = !(extend && arm->bones[bone].select);
        BoneSelBone(arm, bone, selected);
        arm->activeBone = selected ? bone : -1;
        if (selected) AnimSelPoseClip(arm);
    } else if (!extend) arm->activeBone = -1;
    g_redraw = true;
}

// Click en Pose Mode con VERTICES: igual que Edit Mode (BonePickEdit), pero sobre las puntas de la POSE (poseHead/
// poseTail, lo que se ve). Las puntas ganan (radio 12 px); si ninguna cae cerca, el cuerpo (PickBone). Una punta
// compartida (head del hijo == tail del padre) se selecciona UNA sola: BoneSelTip sincroniza la soldada.
void PoseClickSelect(Viewport3D* vp, Armature* a, float lmx, float lmy, bool shift){
    if (!vp || !a) return;
    int mask = 3;
    int b = BonePick3D(vp, a, lmx, lmy, &mask);
    if (!shift) BoneSelClear(a);
    if (b >= 0 && b < (int)a->bones.size()){
        const bool already = (mask == 3) ? a->bones[b].select : (mask == 1) ? a->bones[b].selHead : a->bones[b].selTail;
        const bool nv = !(shift && already);
        if (mask == 3) BoneSelBone(a, b, nv); else BoneSelTip(a, b, mask, nv);
        a->activeBone = nv ? b : -1;
        if (nv) { AnimSelPoseClip(a); PropsRevealRigSelection(a); }
    } else if (!shift) a->activeBone = -1;
    g_redraw = true;
}

void AddIKToSelectedBone(Armature* arm){
    if (!arm) return;
    const int count = (int)arm->bones.size();
    const int owner = arm->activeBone;
    int target = -1;
    int selected = 0;
    for (int i = 0; i < count; ++i){
        const W3dBone& bone = arm->bones[i];
        // activeTip is explicitly picked. Welded neighbours can also have selHead/selTail set.
        if (!bone.select && !bone.activeTip) continue;
        ++selected;
        if (i != owner) target = i;
    }
    if (selected != 2 || target < 0 || owner < 0 || owner >= count ||
        !(arm->bones[owner].select || arm->bones[owner].activeTip)){
        Notify(T("Select the target bone first, then the bone to constrain"), true);
        return;
    }

    // Stop before the shared parent so solving the chain cannot move its own target.
    std::vector<bool> targetBranch(count, false);
    for (int i = target; i >= 0 && i < count && !targetBranch[i]; i = arm->bones[i].parent)
        targetBranch[i] = true;
    if (targetBranch[owner]){
        Notify(T("The IK target is a descendant of the active bone"), true);
        return;
    }
    int length = 0, parent = owner;
    while (parent >= 0 && parent < count && !targetBranch[parent] && length < count){
        ++length;
        parent = arm->bones[parent].parent;
    }
    UndoBoneConstraintAdd(arm, owner, W3dConstraintType::IK);
    W3dBoneConstraints& stack = arm->bones[owner].constraints;
    W3dConstraint* ik = stack.list[stack.active];
    ik->bone = arm->bones[target].name;
    if (parent >= 0 && parent < count) ik->chainLength = length;
    PropsLayoutDirty();
    g_redraw = true;
}

void PoseInsertKeyframe(int channels){
    Armature* a = ActivePoseArm(); if (!a) return;
    InsertKeyframeSkeleton(a, channels);
    AnimSelPoseClip(a, false);
    PoseInvalidate(a);
}
// Delete / Clear Keyframe del Modo Pose: los keyframes de los huesos ELEGIDOS y del ACTIVO (los mismos que keyea
// InsertKeyframeSkeleton) en el clip activo. 'onlyFrame' = solo los del frame actual; si no, todos.
static void PoseRemoveKeyframes(bool onlyFrame){
    Armature* a = ActivePoseArm(); if (!a) return;
    if (a->activeAnim < 0 || a->activeAnim >= (int)a->animations.size()) return;
    extern void UndoKeyframesStartArm(Armature*); extern void UndoKeyframesConfirm();
    UndoKeyframesStartArm(a);                  // Ctrl+Z: un paso
    W3dOwnArmatureAnims(a);                    // borrar escribe en el clip: nunca en uno compartido
    SkeletalAnimation* clip = a->animations[a->activeAnim];
    for (size_t t = 0; t < clip->tracks.size(); t++){
        BoneTrack& tr = clip->tracks[t];
        if (tr.bone < 0 || tr.bone >= (int)a->bones.size()) continue;
        if (!a->bones[tr.bone].select && tr.bone != a->activeBone) continue;
        for (size_t p = 0; p < tr.Properties.size(); p++){
            W3dKeys& kf = tr.Properties[p].keyframes;
            if (!onlyFrame){ kf.clear(); continue; }
            for (size_t k = 0; k < kf.size(); k++) if (kf.Frame(k) == CurrentFrame){ kf.erase(kf.begin() + k); break; }
        }
    }
    UndoKeyframesConfirm();
    a->lastPoseFrame = -999999; a->lastPoseAnim = -999; a->poseDirty = true;   // la pose se vuelve a leer del clip
    PoseInvalidate(a);
}
void PoseDeleteKeyframe(){ PoseRemoveKeyframes(true); }
void PoseClearKeyframes(){ PoseRemoveKeyframes(false); }
// Pose Mode > Clear Transform: resetea la pose de los huesos SELECCIONADOS a su rest (si no hay seleccion, TODOS).
// what: 0=All (T+R+S), 1=Translation (Alt+G), 2=Rotation (Alt+R), 3=Scale (Alt+S). No inserta keyframe.
void PoseClearTransform(int what){
    Armature* a = ActivePoseArm(); if (!a) return;
    if (g_poseMode || g_pose2dMode) return;      // (en medio de un transform de pose: no se pisa su snapshot)
    UndoPoseStart(a);                            // Ctrl+Z: un paso (nada si ya estaban en reposo)
    bool hasSel = false; for (size_t b = 0; b < a->bones.size(); b++) if (a->bones[b].select){ hasSel = true; break; }
    for (size_t b = 0; b < a->bones.size(); b++){ W3dBone& bo = a->bones[b];
        if (hasSel && !bo.select) continue; // solo los seleccionados; si no hay ninguno seleccionado -> todos
        if (what == 0 || what == 1) bo.poseT = bo.restT;
        if (what == 0 || what == 2) bo.poseR = bo.restR;
        if (what == 0 || what == 3) bo.poseS = bo.restS;
    }
    PoseInvalidate(a);
    UndoPoseConfirm();
}
void PoseClearTransformAll(){ PoseClearTransform(0); } // compat

// ===================================================================================================
//  POSE 2D (armature en el UV EDITOR, Fase 3): mismos snapshots + jerarquia + undo que el 3D, pero el
//  delta llega EN EL PLANO X-Y del armature (Z fijo). Para rigs AUTORADOS (PrepareAuthoredSkin) el
//  espacio NODO coincide con el espacio LOCAL del armature = el espacio UV donde viven los huesos 2D,
//  asi que (du,dv) de UV se aplican directo; rotate gira alrededor del eje Z y scale escala X-Y.
//  El UV editor llama Delta con valores ABSOLUTOS desde el arranque (sin drift acumulado).
// ===================================================================================================
bool Pose2DActive(){ return g_pose2dMode != 0; }
int  Pose2DMode(){ return g_pose2dMode; }
void Pose2DStart(int mode){
    Armature* a = ActivePoseArm(); if (!a) return;
    if (g_poseMode || g_pose2dMode) return;      // ya hay un transform de pose en curso (3D o 2D)
    if (!PoseSnapshotSelection(a)) return;
    UndoPoseStart(a);                          // Ctrl+Z: un paso por drag (nada si no cambio)
    g_pose2dMode = mode;
}
void Pose2DDelta(float du, float dv, float angDeg, float factor){
    Armature* a = ActivePoseArm(); if (!a || !g_pose2dMode) return;
    Matrix4 Delta; Delta.Identity();
    if (g_pose2dMode == 1){                      // GRAB en X-Y (Z fijo)
        Delta = PMatTrans(Vector3(du, dv, 0.0f));
    } else if (g_pose2dMode == 2){               // ROTATE alrededor de Z, pivote compartido
        Matrix4 R = Quaternion::FromAxisAngle(Vector3(0, 0, 1), angDeg).ToMatrix();
        Delta = PMatTrans(g_posePivotNode) * R * PMatTrans(g_posePivotNode * -1.0f);
    } else {                                     // SCALE en X-Y (Z queda 1), pivote compartido
        float f = factor; if (f < 0.01f) f = 0.01f;
        Matrix4 Sc = PMatScale(Vector3(f, f, 1.0f));
        Delta = PMatTrans(g_posePivotNode) * Sc * PMatTrans(g_posePivotNode * -1.0f);
    }
    PoseApplyDeltaNode(a, Delta);
}
void Pose2DConfirm(){
    if (!g_pose2dMode) return;
    bool akGroup = false;
    // AUTO KEY: igual que el 3D (ANTES de soltar el snapshot; solo los canales que cambiaron)
    if (AutoKeyOn && ActiveAnimKind != 2){   // ("Juego": sin keyframes; los clips se editan eligiendolos)
        Armature* a = ActivePoseArm();
        if (a && AutoKeySkeletonPrep(a)){
            UndoGroupStart(); UndoKeyframesStartArm(a);   // (se cierra con el UndoPoseConfirm: un solo Ctrl+Z)
            akGroup = true;
            int n = 0;
            for (size_t k=0;k<g_poseSnap.size();k++){
                PoseSnap& sn = g_poseSnap[k];
                n += AutoKeyBone(a, sn.b, sn.T, sn.R, sn.S);
            }
            if (n) {
                AutoKeySkeletonEnd(a);
                AnimSelPoseClip(a, false);
            }
        }
    }
    if (akGroup) UndoKeyframesConfirm();
    g_pose2dMode = 0; g_poseSnap.clear(); UndoPoseConfirm();
    if (akGroup) UndoGroupEnd();
}
void Pose2DCancel(){
    Armature* a = ActivePoseArm();
    if (a) for (size_t k=0;k<g_poseSnap.size();k++){ PoseSnap& s=g_poseSnap[k]; if (s.b>=0 && s.b<(int)a->bones.size()){
        a->bones[s.b].poseT=s.T; a->bones[s.b].poseR=s.R; a->bones[s.b].poseS=s.S; } }
    if (a) PoseInvalidate(a);
    g_pose2dMode = 0; g_poseSnap.clear();
}
bool Pose2DPivotXY(float& px, float& py){
    if (!g_pose2dMode) return false;
    px = g_posePivotNode.x; py = g_posePivotNode.y;
    return true;
}
