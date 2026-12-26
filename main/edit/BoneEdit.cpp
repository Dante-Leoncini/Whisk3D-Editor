#include "ui/ViewPorts/TransformUI.h"
// ===================================================================================================
//  EDIT MODE de HUESOS (Fase 3). Ver BoneEdit.h. Comparte las operaciones entre el viewport 3D, el
//  UV editor (armature 2D = mismos huesos con Z=0) y el harness headless (bonetest).
//  Convenciones:
//   - head/tail viven en el espacio LOCAL del armature (para rigs autorados coincide con el espacio
//     del FK: PrepareAuthoredSkin deriva el rest de ahi).
//   - "conectado" es IMPLICITO: head del hijo == tail del padre (el dibujo pone la linea punteada
//     cuando hay gap). Extruir crea conectado; duplicar NO conecta; borrar re-parenta los hijos.
//   - SELECCION : hueso ENTERO (select) o PUNTAS sueltas (selHead/selTail). La punta
//     COMPARTIDA de un par conectado se selecciona y se mueve como UNA sola (soldada): tocarla
//     prende el tail del padre Y el head de cada hijo conectado a la vez.
//   - cada operacion discreta empuja su paso de undo (UndoBonesCapture, snapshot de bones+tracks).
//   - el TRANSFORM MODAL (G/R/S) del 3D usa el estado compartido del editor (estado/axisSelect/
//     transformOrientation + NumInput) igual que Pose Mode -> barra de estado, linea de eje X/Y/Z
//     y valor numerico exacto funcionan sin codigo extra en el viewport.
// ===================================================================================================
#include "animation/W3dSpring.h"
#include "animation/W3dVrm.h"   // mapa humanoide del VRM por nombre de hueso
#include "edit/BoneEdit.h"
#include "edit/BoneDisplay.h"
#include "objects/Empty.h"
#include "objects/MeshResource.h"
#include "math/Quaternion.h"
#include "W3dNames.h"                  // LA regla de nombres unicos (compartida por todo el editor)
#include "Undo.h"
#include "variables.h"                    // InteractionMode / EditMode / ActiveObj / lastMouse / TransformPivotPoint / cursor3D
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/Armature.h"
#include "objects/ObjectMode.h"
#include "edit/Modifier.h"                // ModifierType::Armature (mallas ligadas al rig, para el rename)
#include "animation/SkeletalAnimation.h"  // PrepareAuthoredSkin + BoneTrack (remap al borrar)
#include "animation/W3dAnimSet.h"         // clips COMPARTIDOS: el remap de pistas escribe en los clips (copy-on-write)
#include "ViewPorts/ViewPort3D.h"         // ProjectPoint / DragVelocityWorld (grab 3D)
#include "ViewPorts/Notifications.h"      // aviso al renombrar el vertex group junto al hueso
#include "ViewPorts/Timeline.h"           // DopeRemapIndexKey: borrar un hueso CORRE los indices que
                                          // guarda la seleccion del dope sheet ("arm:<rig>/b<IDX>")
#include "W3dNotice.h"                   // ...armado SIN desbordar (los nombres no tienen cota)
#include "render/RenderOptions.h"        // g_redraw + g_transformPivot (selector de pivote)
#include "math/Quaternion.h"
#include <math.h>
#include <stdio.h>

extern void InvalidateArmatureSkin(Armature* a); // ObjectMode.cpp
extern void NumInputReset();

bool BoneEditActive(){
    return InteractionMode == EditMode && ActiveObj && ActiveObj->getType() == ObjectType::armature;
}
Armature* BoneEditArm(){ return BoneEditActive() ? (Armature*)ActiveObj : NULL; }

// post-edicion comun: el rest de un rig autorado sale de head/tail -> re-preparar el skin con lo nuevo.
// Un armature MANUAL sin preparar se prepara aca mismo (la guarda interna no toca rigs importados).
void AppliedBoneEdit(Armature* a){
    if (!a) return;
    PrepareAuthoredSkin(a); // no-op en rigs importados (algun hueso con rest de FBX/glTF)
    W3dResyncImportedRest(a); // rigs glTF/VRM: el reposo del FK sigue a las puntas editadas (no-op en autorados/FBX)
    a->lastPoseFrame = -999999; a->poseSerial++;
    InvalidateArmatureSkin(a);
    g_redraw = true;
}

// nombre UNICO dentro del armature ("Bone", "Bone.001", ...). 'excepto' = indice que puede conservarlo (rename).
// Delega en LA regla comun (base/W3dNames.h): antes tenia su propio bucle con tope en
// 999 que devolvia "Bone.x" (un nombre que tambien podia estar ocupado).
struct BoneNameCtx { Armature* a; int except; };
static bool BoneNameExistsCb(const std::string& n, void* ctx){
    BoneNameCtx* c = (BoneNameCtx*)ctx;
    for (size_t i = 0; i < c->a->bones.size(); i++)
        if ((int)i != c->except && c->a->bones[i].name == n) return true;
    return false;
}
std::string BoneFreeName(Armature* a, const std::string& base, int except){
    if (!a) return base;
    BoneNameCtx c; c.a = a; c.except = except;
    return W3dUniqueName(base, "Bone", BoneNameExistsCb, &c);
}
static std::string BoneUniqueName(Armature* a, const std::string& base, int except){
    return BoneFreeName(a, base, except);
}

// ---------------------------------------------------------------------------------------------------
//  SELECCION por puntas/huesos
// ---------------------------------------------------------------------------------------------------
// conectado = head del hijo pegado al tail del padre Y el flag 'conectado' prendido ("Disconnect
// Bone" lo apaga sin mover nada: la punta deja de estar soldada aunque siga coincidiendo). Los
// rigs autorados extruyen EXACTO (misma posicion); el epsilon tolera redondeos de guardado/carga.
//
// SOLO la geometria (sin mirar el flag): aca vive LA tolerancia, y el chequeo del flag y el saneador
// del invariante la comparten para no poder discrepar entre si.
static bool BoneTipsWelded(Armature* a, int b){
    if (!a || b < 0 || b >= (int)a->bones.size()) return false;
    const int p = a->bones[b].parent;
    if (p < 0 || p >= (int)a->bones.size()) return false;
    return (a->bones[b].head - a->bones[p].tail).LengthSq() < 1e-8f;
}

bool BoneIsConnected(Armature* a, int b){
    if (!a || b < 0 || b >= (int)a->bones.size()) return false;
    if (!a->bones[b].connected) return false;
    return BoneTipsWelded(a, b);
}

// INVARIANTE del flag: 'conectado' puede estar en true SOLO si el hueso tiene padre y su head cae en el
// tail de ese padre. Toda op que RE-PARENTE sin mover el hueso (borrar el hueso del medio -> los hijos
// pasan al abuelo, Clear Parent, duplicar, el desplegable Parent, Ctrl+P) puede dejar el flag prendido con
// las puntas separadas: el hueso "dice" que esta soldado y no lo esta. Esto lo restaura de una pasada.
// NO MUEVE NADA: solo apaga el flag donde miente (el hueso que si coincide lo conserva).
// Se llama al final de esas ops para que el invariante no dependa de acordarse en cada una.
bool BoneEditSanitizeConnected(Armature* a){
    if (!a) return false;
    bool change = false;
    for (size_t i = 0; i < a->bones.size(); i++){
        if (!a->bones[i].connected) continue;
        if (BoneTipsWelded(a, (int)i)) continue;   // sigue soldado de verdad -> queda
        a->bones[i].connected = false;
        change = true;
    }
    return change;
}

Vector3 BoneElementPivot(const W3dBone& bone, bool posed) {
    const Vector3& head = posed ? bone.poseHead : bone.head;
    const Vector3& tail = posed ? bone.poseTail : bone.tail;
    if (bone.select || !bone.selTail) return head;
    return bone.selHead ? (head + tail) * 0.5f : tail;
}

static bool BoneSelectionCenterLocal(Armature* arm, bool activeOnly, bool transform, Vector3& center) {
    if (!arm) return false;
    const bool posed = InteractionMode == PoseMode;
    if (posed) EvaluatePoseSkeleton(arm, CurrentFrame);
    if (activeOnly) {
        if (arm->activeBone < 0 || arm->activeBone >= (int)arm->bones.size()) return false;
        const W3dBone& bone = arm->bones[arm->activeBone];
        const Vector3& head = posed ? bone.poseHead : bone.head;
        const Vector3& tail = posed ? bone.poseTail : bone.tail;
        if (transform) center = BoneElementPivot(bone, posed);
        else if (!bone.select && bone.selHead && (!bone.selTail || bone.activeTip == 1))
            center = head;
        else if (!bone.select && bone.selTail && (!bone.selHead || bone.activeTip == 2))
            center = tail;
        else
            center = (head + tail) * 0.5f;
        return true;
    }
    // A connected joint has a tail and one or more child heads. Count it once,
    // even when only siblings are selected and their parent is unselected.
    std::vector<char> countedTail(arm->bones.size(), 0);
    Vector3 sum(0, 0, 0);
    int count = 0;
    for (size_t i = 0; i < arm->bones.size(); ++i) {
        const W3dBone& bone = arm->bones[i];
        const Vector3& head = posed ? bone.poseHead : bone.head;
        if (bone.select || bone.selHead) {
            const int p = bone.parent;
            bool shared = BoneIsConnected(arm, (int)i);
            if (shared && posed)
                shared = (head - arm->bones[p].poseTail).LengthSq() < 1e-8f;
            if (!shared || !countedTail[p]) {
                sum += head;
                ++count;
                if (shared) countedTail[p] = 1;
            }
        }
        if ((!transform || !bone.select) && (bone.select || bone.selTail) && !countedTail[i]) {
            sum += posed ? bone.poseTail : bone.tail;
            ++count;
            countedTail[i] = 1;
        }
    }
    if (!count) return false;
    center = sum * (1.0f / count);
    return true;
}

bool BoneTransformPivotLocal(Armature* arm, bool activeOnly, Vector3& center) {
    if (BoneSelectionCenterLocal(arm, activeOnly, true, center)) return true;
    return BoneSelectionCenterLocal(arm, !activeOnly, true, center);
}

bool BoneSelectionCenterWorld(Armature* arm, bool activeOnly, Vector3& center) {
    if (!BoneSelectionCenterLocal(arm, activeOnly, false, center)) return false;
    Matrix4 world;
    arm->GetWorldMatrix(world);
    center = world * center;
    return true;
}

void BoneSelClear(Armature* a){
    if (!a) return;
    for (size_t i = 0; i < a->bones.size(); i++){
        a->bones[i].select  = false;
        a->bones[i].selHead = false;
        a->bones[i].activeTip = 0;
        a->bones[i].selTail = false;
    }
}

void BoneSelBone(Armature* a, int b, bool sel){
    if (!a || b < 0 || b >= (int)a->bones.size()) return;
    a->bones[b].select  = sel;
    a->bones[b].selHead = sel;
    a->bones[b].selTail = sel;
    a->bones[b].activeTip = 0;
}
// prende/apaga el flag crudo de la punta (sin sincronizar la soldada)
static void SelTipRaw(Armature* a, int b, int tip, bool sel){
    if (b < 0 || b >= (int)a->bones.size()) return;
    if (tip == 1) a->bones[b].selHead = sel; else a->bones[b].selTail = sel;
    // punta apagada a mano: el hueso ya no esta "entero" seleccionado
    if (!sel) a->bones[b].select = false;
}
// selecciona la punta Y todas sus soldadas: el tail del padre + el head de CADA hijo conectado a ese
// mismo punto (dos hermanos conectados comparten la punta a traves del tail del padre).
void BoneSelTip(Armature* a, int b, int tip, bool sel){
    if (!a || b < 0 || b >= (int)a->bones.size()) return;
    SelTipRaw(a, b, tip, sel);
    a->bones[b].activeTip = sel ? tip : 0;
    int dueTail = -1; // el hueso cuyo TAIL es esta punta compartida (si existe)
    if (tip == 2) dueTail = b;
    else if (BoneIsConnected(a, b)) dueTail = a->bones[b].parent;
    if (dueTail < 0) return;                  // head raiz sin conectar: punta propia, nada mas
    SelTipRaw(a, dueTail, 2, sel);
    for (size_t c = 0; c < a->bones.size(); c++)
        if (a->bones[c].parent == dueTail && BoneIsConnected(a, (int)c))
            SelTipRaw(a, (int)c, 1, sel);
}

// arma la lista bones/masks del transform desde la SELECCION (hueso entero = mask 3; puntas = 1/2).
// Sin seleccion cae al hueso activo entero. Luego SUELDA: todo tail que se mueve arrastra el head de
// sus hijos conectados (asi el par sigue pegado; la propagacion es unidireccional).
static bool BoneSelectionMasks(Armature* a, std::vector<int>& bones, std::vector<int>& masks){
    bones.clear(); masks.clear();
    if (!a) return false;
    int n = (int)a->bones.size();
    std::vector<int> mask(n, 0);
    for (int i = 0; i < n; i++){
        W3dBone& b = a->bones[i];
        if (b.select) mask[i] = 3;
        else mask[i] = (b.selHead ? 1 : 0) | (b.selTail ? 2 : 0);
    }
    bool has = false;
    for (int i = 0; i < n; i++) if (mask[i]) { has = true; break; }
    if (!has){
        if (a->activeBone >= 0 && a->activeBone < n) mask[a->activeBone] = 3;
        else return false;
    }
    // soldadura: tail en movimiento -> head del hijo conectado tambien (iterar hasta estabilizar:
    // un head arrastrado no arrastra nada mas, pero el or puede encadenar con huesos enteros)
    bool change = true;
    int guard = 0;
    while (change && guard++ <= n){
        change = false;
        for (int c = 0; c < n; c++){
            int p = a->bones[c].parent;
            if (p < 0 || p >= n) continue;
            if (!BoneIsConnected(a, c)) continue;
            // como Blender: la punta soldada es UN solo vertice. Si se mueve el tail del padre arrastra el head de
            // TODOS sus hijos conectados, y si se mueve el head de un hijo conectado (mover/rotar el cuerpo del hueso)
            // arrastra el tail del padre (y por ahi a los hermanos conectados).
            if ((mask[p] & 2) && !(mask[c] & 1)){ mask[c] |= 1; change = true; }
            if ((mask[c] & 1) && !(mask[p] & 2)){ mask[p] |= 2; change = true; }
        }
    }
    for (int i = 0; i < n; i++)
        if (mask[i]){ bones.push_back(i); masks.push_back(mask[i]); }
    return !bones.empty();
}

// ---------------------------------------------------------------------------------------------------
//  operaciones discretas
// ---------------------------------------------------------------------------------------------------

// una PUNTA de origen para extruir: hueso + extremo (1=head 2=tail)
struct BoneTip { int b; int tip; };
// junta las puntas seleccionadas SIN repetir la compartida: la punta canonica de un head conectado
// es el TAIL de su padre. Hueso entero seleccionado = su tail.
static void BoneTipsSelected(Armature* a, std::vector<BoneTip>& out){
    out.clear();
    int n = (int)a->bones.size();
    std::vector<char> usedTail(n, 0);   // puntas-tail ya anotadas (dedupe de la compartida)
    std::vector<BoneTip> heads;         // heads raiz (puntas propias), van despues de los tails
    for (int i = 0; i < n; i++){
        W3dBone& b = a->bones[i];
        bool tail = b.select || b.selTail;              // entero -> tail
        bool head = !b.select && b.selHead;             // head suelto seleccionado
        if (head){
            if (BoneIsConnected(a, i)){                 // punta compartida -> canonica: tail del padre
                int p = b.parent;
                if (p >= 0 && p < n && !usedTail[p]){ usedTail[p] = 1; BoneTip e; e.b = p; e.tip = 2; out.push_back(e); }
            } else { BoneTip e; e.b = i; e.tip = 1; heads.push_back(e); }
        }
        if (tail && !usedTail[i]){ usedTail[i] = 1; BoneTip e; e.b = i; e.tip = 2; out.push_back(e); }
    }
    for (size_t k = 0; k < heads.size(); k++) out.push_back(heads[k]);
}

// E: extruye un hueso nuevo desde CADA punta seleccionada. Desde un tail: hijo CONECTADO que continua
// la direccion del padre (mismo largo). Desde un head raiz: hijo del hueso pero SIN conectar (queda la
// linea punteada), en la direccion opuesta. Sin seleccion usa el tail del hueso ACTIVO. Los nuevos
// quedan con su tail seleccionado (listos para arrastrar) y el ultimo pasa a ser el activo.
int BoneEditExtrude(Armature* a, std::vector<int>* outNew){
    if (outNew) outNew->clear();
    if (!a) return -1;
    std::vector<BoneTip> src;
    BoneTipsSelected(a, src);
    if (src.empty()){
        int act = a->activeBone;
        if (act < 0 || act >= (int)a->bones.size()) return -1;
        BoneTip e; e.b = act; e.tip = 2; src.push_back(e);
    }
    UndoBonesCapture(a);
    std::vector<int> newValue;
    for (size_t k = 0; k < src.size(); k++){
        const W3dBone& p = a->bones[src[k].b];  // ojo: referencia valida (el push_back va despues de leerla)
        W3dBone nb;
        nb.name   = BoneUniqueName(a, p.name, -1);
        nb.parent = src[k].b;
        if (src[k].tip == 2){ nb.head = p.tail; nb.tail = p.tail + (p.tail - p.head); }
        else                  { nb.head = p.head; nb.tail = p.head + (p.head - p.tail); }
        a->bones.push_back(nb);
        newValue.push_back((int)a->bones.size() - 1);
    }
    BoneSelClear(a);
    for (size_t k = 0; k < newValue.size(); k++) a->bones[newValue[k]].selTail = true; // el tip nuevo
    a->activeBone = newValue.empty() ? -1 : newValue[newValue.size() - 1];
    if (outNew) *outNew = newValue;
    AppliedBoneEdit(a);
    return a->activeBone;
}

// Shift+D: duplica los huesos SELECCIONADOS (o el activo). Los duplicados NO se conectan al original:
// conservan el padre solo si el padre TAMBIEN se duplico (se remapea a la copia); si no quedan raiz.
int BoneEditDuplicate(Armature* a){
    if (!a) return -1;
    std::vector<int> sel;
    for (size_t i = 0; i < a->bones.size(); i++)
        if (a->bones[i].select || (int)i == a->activeBone) sel.push_back((int)i);
    if (sel.empty()) return -1;
    UndoBonesCapture(a);
    std::vector<int> newOf(a->bones.size(), -1); // idx original -> idx de su copia
    int oldAct = a->activeBone, newAct = -1;
    size_t base = a->bones.size();
    for (size_t k = 0; k < sel.size(); k++){
        W3dBone nb = a->bones[sel[k]];             // copia por valor (head/tail/rest/pose)
        nb.name = BoneUniqueName(a, nb.name, -1);
        nb.constraints.RenewSerials();             // sus constraints vienen con el: son OTROS (otra identidad)
        nb.select = true; nb.selHead = true; nb.selTail = true;
        newOf[sel[k]] = (int)a->bones.size();
        a->bones.push_back(nb);
    }
    // remapear padres ENTRE copias; el resto queda sin conectar (raiz)
    for (size_t i = base; i < a->bones.size(); i++){
        int pv = a->bones[i].parent;
        a->bones[i].parent = (pv >= 0 && pv < (int)newOf.size() && newOf[pv] >= 0) ? newOf[pv] : -1;
    }
    for (size_t k = 0; k < sel.size(); k++){ // originales: deseleccionados
        a->bones[sel[k]].select = false; a->bones[sel[k]].selHead = false; a->bones[sel[k]].selTail = false;
    }
    newAct = (oldAct >= 0 && oldAct < (int)newOf.size() && newOf[oldAct] >= 0)
             ? newOf[oldAct] : (int)a->bones.size() - 1;
    a->activeBone = newAct;
    BoneEditSanitizeConnected(a);   // la copia que quedo RAIZ arrastraba el flag del original
    AppliedBoneEdit(a);
    return newAct;
}

// X/Supr: borra los huesos seleccionados (o el activo). Los HIJOS sobrevivientes se re-parentan al
// primer ANCESTRO vivo (abuelo), o quedan raiz. Los tracks de los clips se remapean por indice
// (los del hueso borrado se van con el).
bool BoneEditDelete(Armature* a){
    if (!a || a->bones.empty()) return false;
    int n = (int)a->bones.size();
    std::vector<char> of(n, 0);
    bool has = false;
    for (int i = 0; i < n; i++)
        if (a->bones[i].select || i == a->activeBone){ of[i] = 1; has = true; }
    if (!has) return false;
    UndoBonesCapture(a);
    std::vector<int> ni(n, -1); // indice viejo -> nuevo
    int k = 0;
    for (int i = 0; i < n; i++) if (!of[i]) ni[i] = k++;
    std::vector<W3dBone> newValue;
    newValue.reserve(k);
    for (int i = 0; i < n; i++){
        if (of[i]) continue;
        W3dBone b = a->bones[i];
        int p = b.parent, guard = 0;
        while (p >= 0 && p < n && of[p] && guard++ < n) p = a->bones[p].parent; // sube al abuelo vivo
        b.parent = (p >= 0 && p < n) ? ni[p] : -1;
        newValue.push_back(b);
    }
    // tracks de animacion: referencian huesos por INDICE -> remap (o fuera si su hueso se borro).
    // Escribe en los clips: si son de un animset compartido, el armature pasa a clips propios.
    W3dOwnArmatureAnims(a);
    for (size_t an = 0; an < a->animations.size(); an++){
        SkeletalAnimation* clip = a->animations[an];
        if (!clip) continue;
        for (size_t t = 0; t < clip->tracks.size(); ){
            int bt = clip->tracks[t].bone;
            if (bt >= 0 && bt < n && of[bt]) clip->tracks.erase(clip->tracks.begin() + t);
            else { if (bt >= 0 && bt < n) clip->tracks[t].bone = ni[bt]; ++t; }
        }
    }
    a->activeBone = (a->activeBone >= 0 && a->activeBone < n && !of[a->activeBone]) ? ni[a->activeBone] : -1;
    a->bones.swap(newValue);
    // la SELECCION DEL DOPE SHEET guarda el indice del hueso DENTRO de su clave
    // ("arm:#<serial rig>/k<CLIP>/b<IDX>") y sobrevive a esto: sin avisar, la clave vieja pasa a matchear la
    // fila de OTRO hueso y la tarjeta Keyframe / la 'X' del dope editan la curva equivocada (ver
    // Timeline.h). Se avisa de ARRIBA HACIA ABAJO: asi cada borrado corre solo los indices que
    // todavia no se movieron, que es exactamente el mapeo de ni[].
    // Y se avisa POR CADA CLIP: un hueso es del ARMATURE, no de un clip, asi que borrarlo corre los
    // indices de las claves de TODOS sus clips (la clave lleva el clip adentro desde la ronda 7).
    for (size_t c = 0; c < a->animations.size(); c++){
        char kb[24]; sprintf(kb, "/k%d/b", (int)c);   // "arm:#<serial>/k<CLIP>/b": el dueno va PRIMERO
        // el dueno va por SERIAL, no por nombre: el nombre se recicla al renombrar/borrar y el
        // aviso terminaria corriendo (o no corriendo) los indices del rig equivocado (ver Timeline.h).
        const std::string pref = "arm:" + DopeIdOwner(a) + kb;
        for (int i = n - 1; i >= 0; i--)
            if (of[i]) DopeRemapIndexKey(pref, i, -1);
    }
    // el hijo que subio al ABUELO conserva su posicion: su head ya no coincide con el tail del padre nuevo,
    // asi que el flag 'conectado' heredado quedaria mintiendo. El saneador lo apaga (y lo deja prendido en
    // el caso raro en que las puntas SI coincidan). No mueve nada.
    BoneEditSanitizeConnected(a);
    AppliedBoneEdit(a);
    return true;
}

// Alt+P > Clear Parent: los seleccionados (o el activo) quedan SIN padre (raiz). El hueso no se mueve.
bool BoneEditDisconnect(Armature* a){
    if (!a) return false;
    bool has = false;
    for (size_t i = 0; i < a->bones.size(); i++)
        if ((a->bones[i].select || (int)i == a->activeBone) && a->bones[i].parent >= 0) has = true;
    if (!has) return false;
    UndoBonesCapture(a);
    for (size_t i = 0; i < a->bones.size(); i++)
        if (a->bones[i].select || (int)i == a->activeBone) a->bones[i].parent = -1;
    BoneEditSanitizeConnected(a);   // sin padre no hay tail al que estar soldado: el flag no puede quedar en true
    AppliedBoneEdit(a);
    return true;
}

// Alt+P > Disconnect Bone: los seleccionados (o el activo) SIGUEN emparentados pero pierden la
// soldadura (conectado = false): la punta compartida deja de ser una sola y al separarla queda
// la linea punteada con el padre. No mueve nada (posiciones intactas).
bool BoneEditDisconnectConnected(Armature* a){
    if (!a) return false;
    bool has = false;
    for (size_t i = 0; i < a->bones.size(); i++)
        if ((a->bones[i].select || (int)i == a->activeBone) &&
            a->bones[i].parent >= 0 && a->bones[i].connected) has = true;
    if (!has) return false;
    UndoBonesCapture(a);
    for (size_t i = 0; i < a->bones.size(); i++)
        if ((a->bones[i].select || (int)i == a->activeBone) && a->bones[i].parent >= 0)
            a->bones[i].connected = false;
    AppliedBoneEdit(a);
    return true;
}

// SOLDAR (sin undo): mueve el hueso ENTERO para que su head caiga EXACTO en el tail del padre y
// prende el flag. Los descendientes CONECTADOS se mudan con el mismo delta (sino se romperia la
// soldadura de la cadena); los sueltos conservan su offset (keep offset, como el resto).
static void BoneWeldRaw(Armature* a, int bone){
    W3dBone& b = a->bones[bone];
    int p = b.parent;
    if (p < 0 || p >= (int)a->bones.size()) return;
    Vector3 d = a->bones[p].tail - b.head;
    b.connected = true;
    if (d.LengthSq() <= 0.0f) return;
    const int n = (int)a->bones.size();
    std::vector<char> move(n, 0);
    move[bone]  = 1;
    bool change = true; int guard = 0;
    while (change && guard++ <= n){
        change = false;
        for (int c = 0; c < n; c++){
            if (move[c]) continue;
            int pp = a->bones[c].parent;
            if (pp >= 0 && pp < n && move[pp] && a->bones[c].connected){ move[c] = 1; change = true; }
        }
    }
    for (int i = 0; i < n; i++) if (move[i]){ a->bones[i].head = a->bones[i].head + d; a->bones[i].tail = a->bones[i].tail + d; }
}

// ===== UNICO camino de CONECTAR / DESCONECTAR un hueso de su padre (flag 'conectado'). Lo
// comparten el checkbox "Connected" de la tarjeta Bones, el Ctrl+P > Connected y el Alt+P >
// Disconnect Bone. Conectar SUELDA (mueve el hueso); desconectar solo apaga el flag. =====
bool BoneSetConnected(Armature* a, int bone, bool with){
    if (!a || bone < 0 || bone >= (int)a->bones.size()) return false;
    if (a->bones[bone].parent < 0) return false;              // sin padre el flag no tiene sentido
    if (BoneIsConnected(a, bone) == with) return false;       // ya esta en ese estado EFECTIVO
    UndoBonesCapture(a);
    if (with) BoneWeldRaw(a, bone);
    else     a->bones[bone].connected = false;
    AppliedBoneEdit(a);
    return true;
}

// A / Alt+A en Edit de armature: selecciona TODOS los huesos (con sus dos puntas) o ninguno.
// Con la seleccion completa las ops (G/R/S, E, X, Shift+D, Ctrl+P) operan sobre todo.
bool BoneEditSelectAll(Armature* a, bool sel){
    if (!a || a->bones.empty()) return false;
    for (size_t i = 0; i < a->bones.size(); i++) BoneSelBone(a, (int)i, sel);
    if (!sel) a->activeBone = -1;
    else if (a->activeBone < 0) a->activeBone = 0;           // que quede un activo para las ops
    g_redraw = true;
    return true;
}

// Ctrl+P: los huesos SELECCIONADOS se emparentan al hueso ACTIVO. Los que armarian un ciclo (el
// activo desciende de ellos) se saltean. UN paso de undo para toda la operacion.
// conectar=false -> "Keep Offset" (no se mueve nada y quedan DESCONECTADOS -> linea punteada);
// conectar=true  -> "Connected" (el hijo se MUEVE para pegar su head al tail del activo, soldado).
// false = no habia nada que emparentar.
bool BoneParentSelectionToActive(Armature* a, bool connect){
    if (!a) return false;
    int act = a->activeBone;
    if (act < 0 || act >= (int)a->bones.size()) return false;
    std::vector<int> aParent;
    for (size_t i = 0; i < a->bones.size(); i++){
        if ((int)i == act || !a->bones[i].select) continue;
        if (BoneIsDescendant(a, (int)i, act)) continue;    // el activo desciende de i -> ciclo
        if (!connect && a->bones[i].parent == act && !a->bones[i].connected) continue; // ya esta asi
        if (connect && a->bones[i].parent == act && BoneIsConnected(a, (int)i)) continue; // ya esta asi
        aParent.push_back((int)i);
    }
    if (aParent.empty()) return false;
    UndoBonesCapture(a);
    for (size_t k = 0; k < aParent.size(); k++){
        a->bones[aParent[k]].parent = act;
        a->bones[aParent[k]].connected = false;         // keep offset (sin soldar)
        if (connect) BoneWeldRaw(a, aParent[k]);        // Connected: pega el head al tail del padre
    }
    BoneEditSanitizeConnected(a);   // red de seguridad del invariante (los descendientes tambien se movieron)
    AppliedBoneEdit(a);
    return true;
}

// 'b' es el mismo 'ancestro' o desciende de el? (para excluir candidatos que armarian un ciclo)
bool BoneIsDescendant(Armature* a, int ancestor, int b){
    if (!a || b < 0 || b >= (int)a->bones.size()) return false;
    if (b == ancestor) return true;
    int p = a->bones[b].parent, guard = 0;
    while (p >= 0 && p < (int)a->bones.size() && guard++ < (int)a->bones.size()){
        if (p == ancestor) return true;
        p = a->bones[p].parent;
    }
    return false;
}

// re-parenta 'bone' a 'newParent' (-1 = raiz). Rechaza ciclos (el nuevo padre no puede ser el mismo
// hueso ni un descendiente). El hueso NO se mueve (como Desconectar). Lo usa el desplegable "Parent"
// de la tarjeta Bones y el harness de tests.
bool BoneReparent(Armature* a, int bone, int newParent){
    if (!a || bone < 0 || bone >= (int)a->bones.size()) return false;
    if (newParent >= (int)a->bones.size()) return false;
    if (newParent < 0) newParent = -1;
    if (newParent == a->bones[bone].parent) return false;
    if (newParent >= 0 && BoneIsDescendant(a, bone, newParent)) return false; // ciclo
    UndoBonesCapture(a);
    a->bones[bone].parent = newParent;
    if (newParent >= 0) a->bones[bone].connected = false; // keep offset: emparentado SIN soldar
    BoneEditSanitizeConnected(a);   // y si quedo raiz (-1) el flag tampoco puede sobrevivir
    AppliedBoneEdit(a);
    return true;
}

// mueve head/tail SIN undo (el caller envuelve con UndoBonesStart/Confirmar o Capturar)
void BoneEditMoveEnd(Armature* a, int bone, int mask, const Vector3& delta){
    if (!a || bone < 0 || bone >= (int)a->bones.size()) return;
    if (mask & 1) a->bones[bone].head = a->bones[bone].head + delta;
    if (mask & 2) a->bones[bone].tail = a->bones[bone].tail + delta;
    AppliedBoneEdit(a);
}

// los vertex groups homonimos de las mallas ligadas a 'a' (misma regla de "ligada" que
// BoneRenameGroups). Se juntan ANTES de escribir, para capturarlos en UN paso de undo.
void CollectSameNamedVGroups(Object* node, Armature* a, const std::string& name, std::vector<W3dRenameDest>& out){
    if (!node) return;
    if (node->getType() == ObjectType::mesh){
        Mesh* m = (Mesh*)node;
        bool ofRig = (m->skinArmature == a);
        if (!ofRig)
            for (size_t i = 0; i < m->modifiers.size() && !ofRig; i++)
                if (m->modifiers[i] && m->modifiers[i]->type == ModifierType::Armature &&
                    m->modifiers[i]->target == (Object*)a) ofRig = true;
        if (ofRig)
            for (size_t g = 0; g < m->vertexGroups.size(); g++)
                if (m->vertexGroups[g] && m->vertexGroups[g]->name == name)
                    out.push_back(W3dDestLayerMesh(m, W3dRenameDest::VGroup, (int)g));
    }
    for (size_t i = 0; i < node->Childrens.size(); i++)
        CollectSameNamedVGroups(node->Childrens[i], a, name, out);
}

// TODOS los nombres de vertex group de las mallas ligadas a 'a' (misma regla de "ligada"), SALVO
// los homonimos de 'salvo' (esos son los que el rename va a ARRASTRAR: no son un choque). Con esto
// el nombre nuevo del hueso se elige libre en LAS DOS PUNTAS del binding de una sola vez.
static void CollectVGroupsNames(Object* node, Armature* a, const std::string& except, std::vector<std::string>& out){
    if (!node) return;
    if (node->getType() == ObjectType::mesh){
        Mesh* m = (Mesh*)node;
        bool ofRig = (m->skinArmature == a);
        if (!ofRig)
            for (size_t i = 0; i < m->modifiers.size() && !ofRig; i++)
                if (m->modifiers[i] && m->modifiers[i]->type == ModifierType::Armature &&
                    m->modifiers[i]->target == (Object*)a) ofRig = true;
        if (ofRig)
            for (size_t g = 0; g < m->vertexGroups.size(); g++)
                if (m->vertexGroups[g] && m->vertexGroups[g]->name != except)
                    out.push_back(m->vertexGroups[g]->name);
    }
    for (size_t i = 0; i < node->Childrens.size(); i++)
        CollectVGroupsNames(node->Childrens[i], a, except, out);
}

// nombre libre para el hueso 'idx' contando LAS DOS PUNTAS: los otros huesos del armature y (solo
// si el rename va a arrastrar vertex groups homonimos) los vertex groups de las mallas ligadas.
// Sin arrastre no se miran los grupos: ponerle a un hueso el nombre de un grupo existente es la
// forma de LIGARLOS a mano.
static std::string BoneUniqueNameBind(Armature* a, const std::string& base, int idx, const std::string& old){
    if (!a) return base;
    std::vector<W3dRenameDest> homs; CollectSameNamedVGroups(SceneCollection, a, old, homs);
    std::vector<std::string> taken;
    for (size_t i = 0; i < a->bones.size(); i++)
        if ((int)i != idx) taken.push_back(a->bones[i].name);
    if (!homs.empty()) CollectVGroupsNames(SceneCollection, a, old, taken);
    return W3dUniqueNameInValues(base, "Bone", taken, -1);
}

// renombra el hueso (unico) Y el vertex group asociado (mismo nombre) en las mallas ligadas a este
// armature: el binding malla<->bone es POR NOMBRE (SkinMesh), renombrar uno sin el otro lo rompe.
static int BoneRenameGroups(Object* node, Armature* a, const std::string& old, const std::string& newValue){
    if (!node) return 0;
    int n = 0;
    if (node->getType() == ObjectType::mesh){
        Mesh* m = (Mesh*)node;
        bool ofRig = (m->skinArmature == a);
        if (!ofRig) // tambien las mallas con el modificador apuntando al armature (aunque este apagado)
            for (size_t i = 0; i < m->modifiers.size() && !ofRig; i++)
                if (m->modifiers[i] && m->modifiers[i]->type == ModifierType::Armature &&
                    m->modifiers[i]->target == (Object*)a) ofRig = true;
        if (ofRig)
            for (size_t g = 0; g < m->vertexGroups.size(); g++)
                if (m->vertexGroups[g]->name == old){
                    // el paso de undo lo captura el CALLER (BoneRename / RenamedBoneFromUI)
                    // para las DOS puntas juntas: en pasos separados el Ctrl+Z intermedio dejaba el
                    // binding roto (misma leccion que Bone2DRenameUndo del rig 2D)
                    m->vertexGroups[g]->name = newValue;
                    m->lastSkinFrame = -999999; // el CSR de skinning hashea los nombres -> se reconstruye solo
                    n++;
                }
    }
    for (size_t i = 0; i < node->Childrens.size(); i++)
        n += BoneRenameGroups(node->Childrens[i], a, old, newValue);
    return n;
}
// tras un rename hecho por la UI (la tarjeta Bones ya escribio el nombre nuevo en el hueso):
// sincroniza los vertex groups old->newValue + avisa + re-prepara. 'viejo' = el nombre previo.
void RenamedBoneFromUI(Armature* a, int idx, const std::string& old){
    if (!a || idx < 0 || idx >= (int)a->bones.size()) return;
    const std::string newValue = a->bones[idx].name;
    if (old == newValue || newValue.empty()) return;
    // los grupos, en UN paso de undo (el hueso ya lo escribio la UI con su propio snapshot)
    { std::vector<W3dRenameDest> v; CollectSameNamedVGroups(SceneCollection, a, old, v);
      UndoCaptureRenames(v); }
    int nvg = BoneRenameGroups(SceneCollection, a, old, newValue);
    if (nvg > 0) W3dNoticeDrag(nvg, T("vertex group(s)"), old, newValue);
    // los constraints que nombran este hueso como target/pole (de huesos o de objetos) siguen al nombre nuevo
    W3dConstraintsRenameBone(SceneCollection, a, old, newValue);
    W3dSpringRename(a, old, newValue);   // los spring bones van por nombre
    W3dVrmRenameBone(a, old, newValue);  // el mapa humanoide del VRM tambien va por nombre
    AppliedBoneEdit(a);
}

bool BoneRename(Armature* a, int idx, const std::string& newValue){
    if (!a || idx < 0 || idx >= (int)a->bones.size() || newValue.empty()) return false;
    std::string old = a->bones[idx].name;
    if (old == newValue) return false;
    // el nombre tiene que quedar libre en LAS DOS PUNTAS: uniquificar solo entre huesos dejaba DOS
    // vertex groups homonimos cuando el nombre pedido ya era de otro grupo de la malla ligada.
    std::string unique = BoneUniqueNameBind(a, newValue, idx, old);
    // UN SOLO paso de undo para las DOS puntas del binding (hueso + vertex groups
    // homonimos): en pasos separados, el primer Ctrl+Z devolvia el nombre del hueso y
    // dejaba los grupos con el nuevo -> el rig no deformaba hasta el segundo Ctrl+Z.
    UndoBonesCapture(a); // snapshot de bones (incluye el nombre viejo)
    { std::vector<W3dRenameDest> v; CollectSameNamedVGroups(SceneCollection, a, old, v);
      // OJO: fundir SOLO si hubo grupos que capturar; si no, UndoMergeLast se
      // comeria el paso anterior (que no tiene nada que ver con este rename).
      if (!v.empty()) { UndoCaptureRenames(v); UndoMergeLast(2); } }
    a->bones[idx].name = unique;
    int nvg = BoneRenameGroups(SceneCollection, a, old, unique);
    if (nvg > 0) W3dNoticeDrag(nvg, T("vertex group(s)"), old, unique);
    // los constraints que nombran este hueso como target/pole siguen al nombre nuevo (los de ESTE armature
    // vuelven con el Ctrl+Z: estan en el snapshot de huesos de arriba)
    W3dConstraintsRenameBone(SceneCollection, a, old, unique);
    W3dSpringRename(a, old, unique);
    W3dVrmRenameBone(a, old, unique);    // el mapa humanoide del VRM
    AppliedBoneEdit(a);
    return true;
}

// ---------------------------------------------------------------------------------------------------
//  GRAB / TRANSFORM MODAL: drag de puntas (o huesos enteros) con delta ABSOLUTO desde el snapshot.
//  Dos sabores:
//   - byClick / UV: solo TRASLADA en el plano de la vista (o en UV), sin ejes (g_grabAxes=false).
//   - modal 3D (BoneXformStart, G/R/S): usa estado/axisSelect/transformOrientation + el pivote del
//     viewport (g_transformPivot) -> mismos ejes, orientaciones, barra y NumInput que Object/Pose.
// ---------------------------------------------------------------------------------------------------
struct BoneGrabEntry { int b; int mask; Vector3 head0, tail0; Vector3 headPivot, tailPivot; };
static std::vector<BoneGrabEntry> g_grab;
static Armature* g_grabArm = NULL;
static bool g_grabActive = false;
static int g_grabOrientUser = GlobalOrient;   // la orientacion del menu antes del G/R/S de huesos
static bool g_grabClick  = false;  // true: termina al soltar el mouse; false: modal (click/Enter confirma)
static Vector3 g_grabAcc;          // delta acumulado en espacio LOCAL del armature (sabor sin ejes)
static int g_grabLastX = 0, g_grabLastY = 0;
static bool g_grabConsumedClick = false; // el click que CONFIRMO un grab no debe re-pickear
// --- estado del modal con ejes (G/R/S del 3D) ---
static int  g_grabMode = 1;        // 1=grab 2=rotate 3=scale
static bool g_grabAxes = false;    // true: el modal usa estado/axisSelect/transformOrientation
static Vector3 g_grabPivotLocal;   // pivote comun en espacio LOCAL del armature
static Vector3 g_grabLocalAxes[3];
static Vector3 g_grabMedianLocal, g_grabActiveLocal;
static Matrix4 g_grabW, g_grabInvW;// world del armature al arrancar (local<->world)
static float g_grabAccX = 0.0f, g_grabAccY = 0.0f; // delta de mouse acumulado (modal con ejes)
static float g_grabMoveWpp = 0.01f;
static bool  g_grabTrackCap = false; static float g_grabTrackAng0 = 0.0f; // trackball (rotate libre)
static bool  g_grabNum = false; static float g_grabNumV = 0.0f; // valor exacto tipeado (NumInput)

static Matrix4 BMatTrans(const Vector3& t){ Matrix4 m; m.Identity(); m.m[12]=t.x; m.m[13]=t.y; m.m[14]=t.z; return m; }
// direccion mundo -> LOCAL del armature (resta el origen; SIN normalizar: respeta la escala del objeto)
static Vector3 BDirWorldToLocal(const Vector3& d){
    return (g_grabInvW * d) - (g_grabInvW * Vector3(0, 0, 0));
}
static Vector3 BCam(int which){ // ejes de camara en mundo: 0=right 1=up 2=forward
    Quaternion vr = Viewport3DActive ? Viewport3DActive->RotView() : Quaternion(1,0,0,0);   // (mirando por la camara: la suya)
    return vr * ((which==0)?Vector3(1,0,0):(which==1)?Vector3(0,1,0):Vector3(0,0,-1));
}
// eje X/Y/Z (0/1/2, convencion usuario) en MUNDO segun transformOrientation. Global: X=(1,0,0),
// Y=(0,0,1) profundidad, Z=(0,1,0) arriba (misma convencion que AxisWorld/Pose). View: right/fwd/up.
// Local: la base del HUESO ACTIVO con Y A LO LARGO del hueso (los edit-bones no tienen rotacion
// propia: el eje util es su direccion).
static Vector3 BoneAxisWorldForOrientation(Armature* a, const Matrix4& world, int ax, int orientation){
    if (orientation == LocalOrient && a){
        int act = a->activeBone;
        if (act >= 0 && act < (int)a->bones.size()){
            Vector3 hw = world * a->bones[act].head, tw = world * a->bones[act].tail;
            Vector3 ey = tw - hw; float l = ey.Length();
            if (l > 1e-6f){
                ey = ey * (1.0f / l);
                Vector3 ex = Vector3::Cross(ey, Vector3(0, 1, 0));
                if (ex.LengthSq() < 1e-8f) ex = Vector3::Cross(ey, Vector3(1, 0, 0));
                ex = ex.Normalized();
                Vector3 ez = Vector3::Cross(ex, ey);
                return (ax == 0) ? ex : (ax == 1) ? ey : ez;
            }
        }
    }
    if (orientation == ViewOrient) return (ax==0)?BCam(0):(ax==1)?BCam(2):BCam(1);
    return (ax==0)?Vector3(1,0,0):(ax==1)?Vector3(0,0,1):Vector3(0,1,0); // GLOBAL (engine Y-up)
}
Vector3 BoneAxisWorld(Armature* a, const Matrix4& world, int axis) {
    return BoneAxisWorldForOrientation(a, world, axis, transformOrientation);
}
static Vector3 BoneAxisWorld(int axis) {
    return transformOrientation == LocalOrient ? g_grabLocalAxes[axis] : BoneAxisWorld(g_grabArm, g_grabW, axis);
}


static Vector3 BoneGrabPivotLocal(){
    if (g_transformPivot == PivotCursor3D) return g_grabInvW * cursor3D.pos;
    return g_transformPivot == PivotActive ? g_grabActiveLocal : g_grabMedianLocal;
}

// Las dos representaciones de una articulación soldada usan el mismo origen individual.
// Si se eligieron ambos cuerpos, el extremo del padre conduce la articulación compartida.
static void BoneGrabJointPivots(Armature* arm) {
    std::vector<int> owner(arm->bones.size(), -1);
    for (size_t i = 0; i < g_grab.size(); ++i) {
        const BoneGrabEntry& e = g_grab[i];
        const W3dBone& bone = arm->bones[e.b];
        if (!bone.select && !(bone.selHead && bone.selTail)) continue;
        owner[e.b] = (int)i;
        if (BoneIsConnected(arm, e.b) && owner[bone.parent] < 0) owner[bone.parent] = (int)i;
    }
    for (size_t i = 0; i < g_grab.size(); ++i) {
        BoneGrabEntry& e = g_grab[i];
        const int parent = arm->bones[e.b].parent;
        if (BoneIsConnected(arm, e.b) && owner[parent] >= 0)
            e.headPivot = BoneElementPivot(arm->bones[g_grab[owner[parent]].b], false);
        if (owner[e.b] >= 0)
            e.tailPivot = BoneElementPivot(arm->bones[g_grab[owner[e.b]].b], false);
    }
}

// arranque comun. modo/withAxes: ver arriba. byClick solo tiene sentido con modo=1.
static void BoneGrabStartEx(Armature* a, const std::vector<int>& bones, const std::vector<int>& masks,
                            bool byClick, int mode, bool withAxes){
    if (!a || bones.empty() || g_grabActive) return;
    g_grab.clear();
    for (size_t k = 0; k < bones.size(); k++){
        int b = bones[k];
        if (b < 0 || b >= (int)a->bones.size()) continue;
        BoneGrabEntry e;
        e.b = b;
        e.mask = (k < masks.size()) ? masks[k] : 3;
        e.head0 = a->bones[b].head; e.tail0 = a->bones[b].tail;
        e.headPivot = e.tailPivot = BoneElementPivot(a->bones[b], false);
        g_grab.push_back(e);
    }
    if (g_grab.empty()) return;
    UndoBonesStart(a); // pendiente: se pushea al confirmar (si cambio)
    if (!g_grabActive) g_grabOrientUser = transformOrientation;   // (la del menu vuelve al terminar: BoneGrabFinished)
    g_grabArm = a; g_grabActive = true; g_grabClick = byClick;
    g_grabMode = mode; g_grabAxes = withAxes;
    g_grabAcc = Vector3(0, 0, 0);
    g_grabAccX = g_grabAccY = 0.0f;
    g_grabTrackCap = false; g_grabNum = false; g_grabNumV = 0.0f;
    g_grabLastX = lastMouseX; g_grabLastY = lastMouseY;
    // EFECTIVA a proposito (no GetWorldMatrixBase): g_grabW/g_grabInvW no hornean nada, MIDEN
    // EN PANTALLA. Con la inversa se pasa a local una DIRECCION que ya viene de la camara (el
    // arrastre del mouse, BDirWorldToLocal / BoneAxisWorld) y con la directa se dibuja el pivote,
    // asi que tiene que ser la MISMA matriz con la que se dibujan los huesos o el hueso no sigue
    // al mouse. Lo que se escribe en head/tail sale del arrastre, no de la transform del objeto.
    // Justamente PORQUE es efectiva hay que decir de que vista: la matriz efectiva sale de la
    // ultima bindeada y con dos viewports abiertos esa puede ser la del OTRO (el grab arranca por
    // teclado, sin dibujar nada en el medio). Se bindea el viewport donde el usuario esta.
    if (Viewport3DActive) Viewport3DActive->BindView();
    a->GetWorldMatrix(g_grabW);
    g_grabInvW = g_grabW.Inverse();
    for (int k = 0; k < 3; ++k)
        g_grabLocalAxes[k] = BoneAxisWorldForOrientation(a, g_grabW, k, LocalOrient);
    if (withAxes) {
        BoneTransformPivotLocal(a, false, g_grabMedianLocal);
        BoneTransformPivotLocal(a, true, g_grabActiveLocal);
        if (mode != 1) BoneGrabJointPivots(a);
        g_grabPivotLocal = BoneGrabPivotLocal();
        // pivote en MUNDO: ahi se dibujan la linea de eje, la punteada y se mide el trackball
        TransformPivotPoint = g_grabW * g_grabPivotLocal;
        g_grabMoveWpp = Viewport3DActive ? Viewport3DActive->DragVelocityWorld() : 0.01f;
        // estado COMPARTIDO con Object/Pose -> barra de estado + numerico + tilde/cruz de la toolbar
        state = (mode == 1) ? translation : (mode == 2) ? rotation : EditScale;
        axisSelect = (mode == 3) ? XYZ : ViewAxis;
        transformOrientation = (mode == 3) ? LocalOrient : GlobalOrient;
        gAngleTransform = 0.0f;
        NumInputReset();
    }
}

void BoneGrabStart(Armature* a, const std::vector<int>& bones, const std::vector<int>& masks, bool byClick){
    BoneGrabStartEx(a, bones, masks, byClick, 1, false);
}
void BoneGrabStartSelection(Armature* a, bool byClick){
    std::vector<int> bones, masks;
    if (!BoneSelectionMasks(a, bones, masks)) return;
    BoneGrabStartEx(a, bones, masks, byClick, 1, false);
}
void BoneGrabConfirm();
bool BoneGrabActive(){ return g_grabActive; }
bool BoneGrabByClick(){ return g_grabActive && g_grabClick; }
// El click que selecciona una punta/hueso arranca un arrastre "por click" que termina al SOLTAR. Si el
// soltar no se proceso aun (o se perdio), el grab seguia vivo hasta el proximo movimiento del mouse y
// G/R/S/E se ignoraban ("g" no andaba hasta mover el cursor). Con el boton ya suelto, se confirma aca:
// el delta es 0 (no hubo motion), asi que no cambia nada y no ensucia el undo.
void BoneGrabSettleClick(){
    if (g_grabActive && g_grabClick && !leftMouseDown) BoneGrabConfirm();
}
int  BoneXformMode(){ return (g_grabActive && g_grabAxes) ? g_grabMode : 0; }

// G/R/S del viewport 3D: transform modal de la seleccion con ejes y pivote
void BoneXformStart(Armature* a, int mode){
    if (!a || g_grabActive) return;
    if (state != editNavigation) return; // ya hay un transform en curso
    std::vector<int> bones, masks;
    if (!BoneSelectionMasks(a, bones, masks)) return;
    BoneGrabStartEx(a, bones, masks, false, mode, true);
}

// aplica el sabor SIN ejes (drag por click / UV): traslacion pura del delta acumulado
static void BoneGrabApply(){
    if (!g_grabActive || !g_grabArm) return;
    for (size_t k = 0; k < g_grab.size(); k++){
        BoneGrabEntry& e = g_grab[k];
        if (e.b < 0 || e.b >= (int)g_grabArm->bones.size()) continue;
        if (e.mask & 1) g_grabArm->bones[e.b].head = e.head0 + g_grabAcc;
        if (e.mask & 2) g_grabArm->bones[e.b].tail = e.tail0 + g_grabAcc;
    }
    AppliedBoneEdit(g_grabArm);
}

void BoneSnapSelection(Armature* arm, const Vector3& worldDelta) {
    BoneGrabSettleClick();
    if (g_grabActive) return;
    BoneGrabStartSelection(arm, false);
    if (!g_grabActive) return;
    g_grabAcc = BDirWorldToLocal(worldDelta);
    BoneGrabApply();
    BoneGrabConfirm();
}

// re-aplica el transform MODAL desde el snapshot (absoluto -> sin drift). Traduce el delta de mouse
// (o el valor numerico) al espacio LOCAL del armature segun modo/eje/orientacion y pivote.
static void BoneXformApply(){
    if (!g_grabActive || !g_grabArm || !g_grabAxes) return;
    Armature* a = g_grabArm;
    bool axFree  = (axisSelect == ViewAxis || axisSelect == XYZ);
    bool isPlane = (axisSelect == PlaneX || axisSelect == PlaneY || axisSelect == PlaneZ);
    int  ax = (axisSelect==X||axisSelect==PlaneX)?0 : (axisSelect==Y||axisSelect==PlaneY)?1 : (axisSelect==Z||axisSelect==PlaneZ)?2 : 0;
    const float wpp = g_grabMoveWpp;

    Vector3 tLocal(0, 0, 0);       // modo 1
    Matrix4 M; M.Identity();       // modos 2/3: la parte rotacion/escala (el pivote se compone aparte)
    if (g_grabMode == 1){          // ---- TRANSLATE ----
        if (axFree){
            if (g_grabNum) tLocal = BDirWorldToLocal(BCam(0)) * g_grabNumV;
            else tLocal = BDirWorldToLocal(BCam(0)) * (g_grabAccX * wpp)
                        + BDirWorldToLocal(BCam(1)) * (-g_grabAccY * wpp);
        } else if (isPlane){       // los OTROS dos ejes
            int a1 = (ax + 1) % 3, a2 = (ax + 2) % 3;
            float m1 = g_grabNum ? g_grabNumV : (g_grabAccX * wpp);
            float m2 = g_grabNum ? 0.0f       : (-g_grabAccY * wpp);
            tLocal = BDirWorldToLocal(BoneAxisWorld(a1)) * m1 + BDirWorldToLocal(BoneAxisWorld(a2)) * m2;
        } else {                   // eje unico
            float mag = g_grabNum ? g_grabNumV : ((g_grabAccX - g_grabAccY) * wpp);
            tLocal = BDirWorldToLocal(BoneAxisWorld(ax)) * mag;
        }
    } else if (g_grabMode == 2){   // ---- ROTATE alrededor del pivote ----
        // TRACKBALL (libre): el angulo lo da la posicion del mouse respecto del PIVOTE proyectado
        // (360 reales), igual que Object/Pose. Con eje constrenido: arrastre horizontal.
        float ang;
        if (g_grabNum) ang = g_grabNumV;
        else if (axFree && Viewport3DActive){
            float px, py;
            if (Viewport3DActive->ProjectPoint(TransformPivotPoint, px, py)){
                float lmx = (float)g_grabLastX - (float)Viewport3DActive->x;
                float lmy = (float)g_grabLastY - (float)Viewport3DActive->y;
                float aM = 180.0f - atan2f(lmy - py, lmx - px) * 180.0f / 3.14159265f;
                ang = gAngleTransform - TransformAngleStep(aM, g_grabTrackAng0, g_grabTrackCap);
            } else ang = g_grabAccX * 0.5f;
        } else ang = g_grabAccX * 0.5f;
        gAngleTransform = ang; // barra de estado
        const Vector3 axisW = axFree ? BCam(2) : BoneAxisWorld(ax);
        Matrix4 worldRotation = Quaternion::FromAxisAngle(axisW, ang).ToMatrix();
        if (axisSelect == OrbitalAxis && !g_grabNum) {
            const Quaternion yaw = Quaternion::FromAxisAngle(BCam(1), g_grabAccX * 0.1f);
            const Quaternion pitch = Quaternion::FromAxisAngle(BCam(0), g_grabAccY * 0.1f);
            worldRotation = (yaw * pitch).ToMatrix();
        }
        M = g_grabInvW * worldRotation * g_grabW;
        M.m[12] = M.m[13] = M.m[14] = 0; // offsets from the pivot are directions
    } else {                       // ---- SCALE alrededor del pivote ----
        float f = g_grabNum ? g_grabNumV : TransformScaleFromPixels(g_grabAccX - g_grabAccY);

        if (axFree){ M.m[0] = f; M.m[5] = f; M.m[10] = f; }
        else {       // escala f a lo largo del eje n:  I + (f-1)*n n^T   (m[col*4+fila], column-major)
            Vector3 n = BDirWorldToLocal(BoneAxisWorld(ax));
            float l = n.Length(); if (l > 1e-8f) n = n * (1.0f / l);
            const float base = isPlane ? f : 1.0f;
            const float g = isPlane ? 1.0f - f : f - 1.0f;
            M.m[0]=base+g*n.x*n.x; M.m[1]=g*n.x*n.y;   M.m[2]=g*n.x*n.z;
            M.m[4]=g*n.y*n.x;   M.m[5]=base+g*n.y*n.y; M.m[6]=g*n.y*n.z;
            M.m[8]=g*n.z*n.x;   M.m[9]=g*n.z*n.y;   M.m[10]=base+g*n.z*n.z;
        }
    }
    // aplicar sobre el snapshot. Individual: cada hueso alrededor de SU pivote (rotar/escalar)
    bool indiv = (g_transformPivot == PivotIndividual && g_grabMode != 1);
    Matrix4 Delta;
    if (g_grabMode != 1 && !indiv)
        Delta = BMatTrans(g_grabPivotLocal) * M * BMatTrans(g_grabPivotLocal * -1.0f);
    for (size_t k = 0; k < g_grab.size(); k++){
        BoneGrabEntry& e = g_grab[k];
        if (e.b < 0 || e.b >= (int)a->bones.size()) continue;
        if (g_grabMode == 1){
            if (e.mask & 1) a->bones[e.b].head = e.head0 + tLocal;
            if (e.mask & 2) a->bones[e.b].tail = e.tail0 + tLocal;
        } else {
            if (e.mask & 1) a->bones[e.b].head = indiv ? e.headPivot + M * (e.head0 - e.headPivot) : Delta * e.head0;
            if (e.mask & 2) a->bones[e.b].tail = indiv ? e.tailPivot + M * (e.tail0 - e.tailPivot) : Delta * e.tail0;
        }
    }
    AppliedBoneEdit(a);
}

// 3D sin ejes (drag por click): el delta de mouse va al plano de la vista (world por pixel a la
// profundidad del pivot) y de ahi al espacio LOCAL del armature. Con ejes: acumula y re-aplica.
void BoneXformStep(int dx, int dy) {
    BoneGrabMotion3D(Viewport3DActive, g_grabLastX + dx, g_grabLastY + dy);
}
void BoneRebasePointer(int x, int y) {
    g_grabLastX = x; g_grabLastY = y;
    float px, py;
    g_grabTrackCap = state == rotation && axisSelect == ViewAxis && Viewport3DActive &&
        Viewport3DActive->ProjectPoint(TransformPivotPoint, px, py);
    if (g_grabTrackCap)
        g_grabTrackAng0 = 180.0f - atan2f(y - Viewport3DActive->y - py, x - Viewport3DActive->x - px) * 57.2957795f;
}
void BoneGrabMotion3D(Viewport3D* vp, int mx, int my){
    if (!g_grabActive || !g_grabArm || !vp) return;
    extern bool NumInputActive();
    if (g_grabAxes && NumInputActive()){ // tipeando un valor exacto: el mouse no interfiere
        g_grabLastX = mx; g_grabLastY = my;
        vp->UpdateLineTransform(mx, my);
        return;
    }
    float dx = (float)(mx - g_grabLastX), dy = (float)(my - g_grabLastY);
    g_grabLastX = mx; g_grabLastY = my;
    if (dx == 0.0f && dy == 0.0f) return;
    if (g_grabAxes){
        g_grabNum = false;
        g_grabAccX += dx * TransformSensitivity(); g_grabAccY += dy * TransformSensitivity();
        vp->UpdateLineTransform(mx, my); // linea punteada pivot->mouse (rotar/escalar)
        BoneXformApply();
        return;
    }
    float wpp = vp->DragVelocityWorld() * TransformSensitivity();
    const Quaternion vr = vp->RotView();   // (mirando por la camara: la suya)
    Vector3 wd = (vr * Vector3(1, 0, 0)) * (dx * wpp)
               + (vr * Vector3(0, 1, 0)) * (-dy * wpp);
    // EFECTIVA por el mismo motivo que en BoneGrabStartEx (ver el comentario de g_grabW): 'wd'
    // ya viene de la camara de ESTE viewport y se baja a local como DIRECCION, o sea que es una
    // medicion en pantalla, no un horneado. Y como es efectiva hay que decir de QUE vista: la
    // matriz efectiva sale de la ultima bindeada, y con dos viewports abiertos el otro pudo
    // dibujar entre dos motions. Sin este bind el MISMO arrastre reparte su delta entre dos
    // espacios locales distintos... y lo que termina escrito (y guardado) son head/tail.
    vp->BindView();
    Matrix4 W; g_grabArm->GetWorldMatrix(W);
    Matrix4 invW = W.Inverse();
    Vector3 dLocal = (invW * wd) - (invW * Vector3(0, 0, 0)); // como DIRECCION
    g_grabAcc = g_grabAcc + dLocal;
    BoneGrabApply();
}
// UV (armature 2D): delta ABSOLUTO en UV desde el arranque; los huesos viven en ese espacio (Z fijo).
void BoneGrabMotionUV(float du, float dv){
    if (!g_grabActive || g_grabAxes) return;
    g_grabAcc = Vector3(du, dv, 0.0f);
    BoneGrabApply();
}
// valor numerico exacto (lo llama NumInputApply con un modal de huesos activo)
void BoneXformNumValue(float v){
    if (!g_grabActive || !g_grabAxes) return;
    g_grabNum = true; g_grabNumV = v;
    BoneXformApply();
}
// re-aplica con el eje/orientacion nuevos SIN resetear el arrastre (toolbar de ejes / menu Orient)
void BoneXformChangePivot() {
    if (!BoneXformMode()) return;
    g_grabPivotLocal = BoneGrabPivotLocal();
    TransformPivotPoint = g_grabW * g_grabPivotLocal;
    if (g_grabMode != 1) BoneXformReapply();
}

void BoneXformReapply(){
    if (!g_grabActive || !g_grabAxes) return;
    g_grabTrackCap = false;
    BoneXformApply();
}
// para la barra de estado: el valor del transform en curso (grab: magnitud; scale: factor)
float BoneXformHeaderValue(){
    if (!g_grabActive || !g_grabAxes) return 0.0f;
    if (g_grabNum) return g_grabNumV;
    const float wpp = g_grabMoveWpp;
    if (g_grabMode == 1){
        bool axFree = (axisSelect == ViewAxis || axisSelect == XYZ);
        return axFree ? (Vector3(g_grabAccX, g_grabAccY, 0.0f).Length() * wpp)
                      : ((g_grabAccX - g_grabAccY) * wpp);
    }
    if (g_grabMode == 3) return TransformScaleFromPixels(g_grabAccX - g_grabAccY);
    return gAngleTransform; // rotate (la barra igual lo toma de gAngleTransform)
}

// X/Y/Z durante el modal: constrinie el eje (1er toque) y cicla Global->Local->View al re-apretar,
// luego RE-APLICA desde el snapshot. Misma logica que PoseCycleAxis.
void BoneCycleAxis(int axis){
    if (!BoneXformMode()) return;
    if (g_grabMode == 3){ transformOrientation = LocalOrient; axisSelect = (axisSelect==axis)?XYZ:axis; } // scale: local, eje<->3ejes
    else if (axisSelect != axis){ axisSelect = axis; }                                                    // 1er toque: eje (orientacion actual)
    else if (transformOrientation == GlobalOrient){ transformOrientation = LocalOrient; }                 // mismo eje: cicla orientacion
    else if (transformOrientation == LocalOrient){ transformOrientation = ViewOrient; }
    else { axisSelect = ViewAxis; transformOrientation = GlobalOrient; }                                // vuelve a libre
    g_grabAccX = g_grabAccY = 0.0f; g_grabLastX = lastMouseX; g_grabLastY = lastMouseY;
    g_grabNum = false; g_grabTrackCap = false; NumInputReset();
    BoneXformApply();
}
void BoneCyclePlane(int axis){ // Shift+X/Y/Z: constrinie al PLANO (los otros dos ejes). Rotate no tiene plano.
    if (!BoneXformMode() || g_grabMode == 2) return;
    int pl = (axis==0)?PlaneX:(axis==1)?PlaneY:PlaneZ;
    axisSelect = (axisSelect==pl)?ViewAxis:pl; transformOrientation = GlobalOrient;
    g_grabAccX = g_grabAccY = 0.0f; g_grabLastX = lastMouseX; g_grabLastY = lastMouseY;
    g_grabNum = false; g_grabTrackCap = false; NumInputReset();
    BoneXformApply();
}
void BoneCycleOrient(bool orbitalOnly){ // "R de nuevo": cicla la orientacion del eje actual (Global->Local->View)
    if (!BoneXformMode()) return;
    if (orbitalOnly || axisSelect == ViewAxis || axisSelect == XYZ || axisSelect == OrbitalAxis)
        axisSelect = axisSelect == OrbitalAxis ? ViewAxis : OrbitalAxis;
    else
        transformOrientation = (transformOrientation==GlobalOrient)?LocalOrient:(transformOrientation==LocalOrient)?ViewOrient:GlobalOrient;
    g_grabNum = false;
    NumInputReset();
    g_grabAccX = g_grabAccY = 0.0f;
    g_grabTrackCap = false;
    BoneXformApply();
}
// EJES del modal en MUNDO, para que la GUIA (DrawLineAxisWorld) dibuje EXACTAMENTE el mismo eje
// con el que se transforma (en Local son los del HUESO activo, no los del objeto armature).
bool BoneAxesWorld(Vector3& ex, Vector3& ey, Vector3& ez){
    if (!BoneXformMode()) return false;
    ex = BoneAxisWorld(0); ey = BoneAxisWorld(1); ez = BoneAxisWorld(2);
    return true;
}

static void BoneGrabFinished(){
    g_grabActive = false; g_grabArm = NULL; g_grab.clear();
    if (g_grabAxes){ state = editNavigation; NumInputReset(); transformOrientation = g_grabOrientUser; }
    g_grabAxes = false; g_grabMode = 1;
}
void BoneGrabConfirm(){
    if (!g_grabActive) return;
    Armature* a = g_grabArm;
    BoneGrabFinished();
    UndoBonesConfirm(); // pushea el paso (o lo descarta si no cambio nada)
    if (a) AppliedBoneEdit(a);
}
void BoneGrabCancel(){
    if (!g_grabActive) return;
    Armature* a = g_grabArm;
    for (size_t k = 0; k < g_grab.size(); k++){
        BoneGrabEntry& e = g_grab[k];
        if (!a || e.b < 0 || e.b >= (int)a->bones.size()) continue;
        a->bones[e.b].head = e.head0; a->bones[e.b].tail = e.tail0;
    }
    BoneGrabFinished();
    UndoBonesCancel();
    if (a) AppliedBoneEdit(a);
}

// ---------------------------------------------------------------------------------------------------
//  pick + click del 3D (Edit-de-armature)
// ---------------------------------------------------------------------------------------------------
// pick sobre head/tail CRUDOS (rest autorada), no la pose: en Edit se edita el rest. Las PUNTAS
// tienen prioridad (radio propio en px); si ninguna cae cerca, gana el CUERPO mas cercano.
static void DisplayEdge(BoneDisplayGeometry& g, const Vector3& a, const Vector3& b) {
    g.lines.push_back(a); g.lines.push_back(b);
}

static void DisplayFace(BoneDisplayGeometry& g, Vector3 a, Vector3 b, Vector3 c, const Vector3& center) {
    if (Vector3::Cross(b-a,c-a).Dot(a-center) < 0) std::swap(b,c);
    g.triangles.push_back(a); g.triangles.push_back(b); g.triangles.push_back(c);
}

void BoneBuildDisplay(Armature* arm, int index, bool posed, BoneDisplayGeometry& g) {
    g.lines.clear(); g.triangles.clear();
    const W3dBone& b = arm->bones[index];
    const Vector3 h = posed ? b.poseHead : b.head, t = posed ? b.poseTail : b.tail;
    if (b.displayShape) {
        Matrix4 frame;
        if (posed) W3dBoneFrameMatrix(arm, index, frame, NULL, NULL);
        else {
            const Vector3 dir = (t-h).Normalized();
            Quaternion rotation = W3dQuatFromTo(Vector3(0,1,0), dir);
            rotation = rotation * Quaternion::FromAxisAngle(0,1,0,b.roll);
            rotation.ToMatrix(frame.m);
        }
        frame.m[12]=h.x; frame.m[13]=h.y; frame.m[14]=h.z;
        if (b.displayShape->getType() == ObjectType::mesh) {
            Mesh* mesh = static_cast<Mesh*>(b.displayShape);
            const std::vector<int>* edges=W3dMeshEdgesView(mesh);
            if (!edges || edges->empty()) edges=&mesh->looseEdges;
            for (size_t i=0; mesh->vertex && i+1<edges->size(); i+=2) {
                const int a=(*edges)[i], z=(*edges)[i+1];
                if (a<0 || z<0 || a>=mesh->vertexSize || z>=mesh->vertexSize) continue;
                const GLfloat* p=mesh->vertex+3*a; const GLfloat* q=mesh->vertex+3*z;
                DisplayEdge(g,frame*(Vector3(p[0],p[1],p[2])*b.displayScale),
                              frame*(Vector3(q[0],q[1],q[2])*b.displayScale));
            }
        } else if (b.displayShape->getType() == ObjectType::empty) {
            std::vector<GLfloat> lines;
            static_cast<Empty*>(b.displayShape)->WireGeometry(lines);
            for (size_t i=0;i+2<lines.size();i+=3)
                g.lines.push_back(frame*(Vector3(lines[i],lines[i+1],lines[i+2])*b.displayScale));
        }
        if (!g.lines.empty()) return;
    }
    if (arm->display == Armature::Wire) { DisplayEdge(g,h,t); return; }
    const Vector3 axis = t-h;
    const float length=axis.Length();
    if (length < 1e-7f) { DisplayEdge(g,h,t); return; }
    const Vector3 y=axis*(1.f/length);
    Matrix4 basis;
    if (posed) W3dBoneFrameMatrix(arm,index,basis,NULL,NULL);
    else {
        Quaternion rot=W3dQuatFromTo(Vector3(0,1,0), y);
        if (b.roll!=0.f) rot=rot*Quaternion::FromAxisAngle(0,1,0,b.roll);
        rot.ToMatrix(basis.m);
    }
    // Preserve the cross-section under a nonuniform parent scale while following the bone's twist.
    Vector3 side(basis.m[0],basis.m[1],basis.m[2]);
    side=side-y*side.Dot(y);
    if (side.LengthSq()<1e-12f)
        side=Vector3::Cross(y,fabsf(y.x)<.8f ? Vector3(1,0,0) : Vector3(0,0,1));
    const float width=length*(arm->display==Armature::BBone ? .085f : .115f)*b.displayScale;
    const Vector3 x=side.Normalized()*width, z=Vector3::Cross(x,y);
    const Vector3 corner[4]={x+z,x-z,-x-z,-x+z};
    const Vector3 center=(h+t)*.5f;
    for (int i=0;i<4;++i) {
        const int j=(i+1)%4;
        if (arm->display==Armature::Octahedral) {
            const Vector3 ring=h+axis*.18f;
            DisplayFace(g,h,ring+corner[i],ring+corner[j],center);
            DisplayFace(g,t,ring+corner[i],ring+corner[j],center);
        } else {
            DisplayFace(g,h+corner[i],t+corner[i],t+corner[j],center);
            DisplayFace(g,h+corner[i],t+corner[j],h+corner[j],center);
            DisplayFace(g,h,h+corner[i],h+corner[j],center);
            DisplayFace(g,t,t+corner[i],t+corner[j],center);
        }
    }
}

static float BoneLineDistance(float x,float y,float ax,float ay,float bx,float by) {
    const float dx=bx-ax,dy=by-ay;
    const float len=dx*dx+dy*dy;
    const float u=len>0 ? std::max(0.f,std::min(1.f,((x-ax)*dx+(y-ay)*dy)/len)) : 0.f;
    const float rx=x-ax-u*dx, ry=y-ay-u*dy;
    return sqrtf(rx*rx+ry*ry);
}

int BonePickDisplay(Viewport3D* vp, Armature* a, float x, float y, bool posed, bool tips, int* mask) {
    if (mask) *mask=3;
    if (!vp || !a) return -1;
    vp->BindView();
    if (posed) EvaluatePoseSkeleton(a,CurrentFrame);
    Matrix4 w; a->GetWorldMatrix(w);
    BoneDisplayGeometry g;
    int endpoint=-1, part=0, body=-1, wire=-1, solid=-1;
    const float scale = (float)(std::max)(1, GlobalScale);
    float tipDistance=12.f, bodyDistance=(std::max)(14.f, 7.f*scale), wireDistance=4.f*scale;
    for (size_t i=0;i<a->bones.size();++i) {
        const W3dBone& b=a->bones[i];
        if (tips && (!posed || !b.displayShape)) {
            const Vector3 p[2]={posed?b.poseHead:b.head,posed?b.poseTail:b.tail};
            for (int k=0;k<2;++k) {
                float sx,sy;
                if (!vp->ProjectPoint(w*p[k],sx,sy)) continue;
                const float d=sqrtf((x-sx)*(x-sx)+(y-sy)*(y-sy));
                if (d<tipDistance) { tipDistance=d; endpoint=(int)i; part=k+1; }
            }
        }
        BoneBuildDisplay(a,(int)i,posed,g);
        for (size_t j=0;j+1<g.lines.size();j+=2) {
            float ax,ay,bx,by;
            if (!vp->ProjectPoint(w*g.lines[j],ax,ay) || !vp->ProjectPoint(w*g.lines[j+1],bx,by)) continue;
            const float d=BoneLineDistance(x,y,ax,ay,bx,by);
            if (d<bodyDistance) {bodyDistance=d; body=(int)i;}
            if (b.displayShape && d<wireDistance) {wireDistance=d; wire=(int)i;}
        }
        for (size_t j=0;j+2<g.triangles.size();j+=3) {
            float px[3],py[3]; bool ok=true;
            for (int k=0;k<3;++k) if (!vp->ProjectPoint(w*g.triangles[j+k],px[k],py[k])) ok=false;
            if (!ok) continue;
            bool pos=false,neg=false; float d=bodyDistance;
            for (int k=0;k<3;++k) {
                const int n=(k+1)%3;
                const float side=(px[n]-px[k])*(y-py[k])-(py[n]-py[k])*(x-px[k]);
                pos|=side>0.f; neg|=side<0.f;
                d=std::min(d,BoneLineDistance(x,y,px[k],py[k],px[n],py[n]));
            }
            if (pos!=neg) { solid=(int)i; d=0.f; }
            if (d<bodyDistance) {bodyDistance=d;body=(int)i;}
        }
    }
    // El alambre dibujado gana donde pasa su trazo. Su margen de tolerancia
    // sólo se usa fuera del cuerpo visible de otro hueso.
    if (posed && wire>=0 && wireDistance<=scale) return wire;
    if (endpoint>=0 && (solid<0 || endpoint==solid || tipDistance<=4.f*scale)) {
        if (mask) *mask=part;
        return endpoint;
    }
    if (solid>=0) return solid;
    if (posed && wire>=0) return wire;
    return body;
}

int BonePick3D(Viewport3D* vp, Armature* a, float x, float y, int* mask){
    return BonePickDisplay(vp,a,x,y,InteractionMode==PoseMode,true,mask);
}

bool BoneEditClick3D(Viewport3D* vp, int mx, int my, int vx, int vy, bool shift){
    Armature* a = BoneEditArm();
    if (!a || !vp) return false;
    if (g_grabConsumedClick){ g_grabConsumedClick = false; return true; } // el click ya confirmo un grab modal
    int mask = 3;
    int b = BonePick3D(vp, a, (float)(mx - vx), (float)(my - vy), &mask);
    if (!shift) BoneSelClear(a);
    if (b >= 0){
        // shift sobre algo ya seleccionado -> lo saca; si no, seleccion nueva (o agregada)
        bool already = (mask == 3) ? a->bones[b].select
                : (mask == 1) ? a->bones[b].selHead : a->bones[b].selTail;
        bool newValue = !(shift && already);
        if (mask == 3) BoneSelBone(a, b, newValue);
        else           BoneSelTip(a, b, mask, newValue);
        a->activeBone = newValue ? b : -1;
        if (newValue){
            extern void PropsRevealRigSelection(Object*); PropsRevealRigSelection(a);
            // arrancar el drag de LO SELECCIONADO (termina al soltar). El pivote de profundidad del
            // arrastre (DragVelocityWorld) va al punto agarrado.
            Matrix4 W; a->GetWorldMatrix(W);
            TransformPivotPoint = W * BoneElementPivot(a->bones[b], false);
            BoneGrabStartSelection(a, true);
            g_grabLastX = mx; g_grabLastY = my;
        }
    } else if (!shift) a->activeBone = -1;
    g_redraw = true;
    return true;
}

// el click que confirma un grab modal (no-byClick) marca esto para que el ScenePick3D del MISMO
// evento no re-pickee (Viewport3D::button_left confirma antes de que llegue el pick).
void BoneGrabMarkConsumedClick(){ g_grabConsumedClick = true; }

// E de teclado / boton Extrude / menu: extruye desde cada punta seleccionada y deja los TAILS nuevos
// agarrados al mouse (grab MODAL: click o Enter confirman, Esc cancela el movimiento -los huesos
// extruidos quedan-). ejes3d: en el 3D el grab acepta X/Y/Z y muestra la barra de estado.
void BoneEditExtrudeInteractive(Armature* a, bool axes3d){
    std::vector<int> newValue;
    if (BoneEditExtrude(a, &newValue) < 0 || newValue.empty()) return;
    std::vector<int> masks(newValue.size(), 2);
    BoneGrabStartEx(a, newValue, masks, false, 1, axes3d);
}
// Shift+D interactivo: duplica y deja las copias agarradas (grab modal de huesos enteros)
void BoneEditDuplicateInteractive(Armature* a, bool axes3d){
    int nb = BoneEditDuplicate(a);
    if (nb < 0) return;
    std::vector<int> bones, masks;
    if (!BoneSelectionMasks(a, bones, masks)) return;
    BoneGrabStartEx(a, bones, masks, false, 1, axes3d);
}
