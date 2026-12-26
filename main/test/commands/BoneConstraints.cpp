#include "Helpers.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/BoneEdit.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropList.h"
#include "ViewPorts/Properties.h"
#include "objects/Curve.h"
#include "WhiskUI/Propieties/PropertieBase.h"
#include "objects/Empty.h"
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "ConstraintPanel.h"
#include "ConstraintChecks.h"

static bool BoneRowAction(Properties* panel, int row, const char* action) {
    const int top = W3dConstraintPanel::ListTop(panel);
    const int x = panel->x + panel->PosX + 2 * borderGS + IconSizeGS;
    const int y = top + borderGS + row * (RowHeightGS + gapGS) + RowHeightGS / 2;
    return top >= 0 && panel->MenuContext(x, y) && W3dConstraintPanel::PickFromMenu(action);
}

// Usa los controles visibles: el + con la lista vacía y el menú contextual sobre cada fila.
static bool TestBoneConstraintList(Properties* panel, Armature* a, int src, int dst, int other, int empty) {
    InteractionMode = PoseMode;
    a->activeBone = dst;
    const int top = W3dConstraintPanel::ListTop(panel);
    PropListMeshParts* list = panel->propListConstraints;
    if (top < 0 || list->sideButtonsLeft || list->RowsHeight() < 4 ||
        !list->SideEnabled(3) || panel->propRowConstraint->VisibleCount()) return false;
    panel->propConstraints->selectIndex = -1;
    if (panel->propConstraints->NextSelect() ||
        panel->propConstraints->properties[panel->propConstraints->selectIndex] != list) return false;
    list->heightFixed = true;
    list->heightPx = RowHeightGS;
    const bool keepsFourRows = list->RowsHeight() == 4;
    list->heightFixed = false;
    if (!keepsFourRows) return false;
    const int bh = list->sideBtn[3]->height;
    const int bw = list->sideBtn[3]->width;
    const int x = panel->x + panel->PosX + 2 * borderGS + list->SideButtonX(bw) + bw / 2;
    panel->ClickIn(x, top - GlobalScale + 3 * (bh + gapGS) + bh / 2);
    if (!W3dConstraintPanel::PickFromMenu("Limit Rotation")) return false;
    W3dBoneConstraints& dest = a->bones[dst].constraints;
    if (dest.size() != 1) return false;
    const unsigned oldDest = dest.list[0]->serial.v;

    a->activeBone = src;
    W3dBoneConstraints& source = a->bones[src].constraints;
    W3dConstraint* ik = source.list[0];
    ik->influence = 37; ik->poleAngle = 45;
    ik->sourceObj = ik->poleObj = a;
    ik->sourceName = ik->poleName = a->name;
    ik->bone = a->bones[other].name; ik->poleBone = a->bones[empty].name;
    const unsigned original = ik->serial.v;
    UndoBoneConstraintAdd(a, src, W3dConstraintType::CopyScale);
    if (!BoneRowAction(panel, 0, "Copy") || !BoneRowAction(panel, 0, "Duplicate")) return false;
    if (source.size() != 3 || source.active != 1 || source.list[1]->type != W3dConstraintType::IK ||
        source.list[1]->serial.v == original || source.list[1]->name == ik->name) return false;
    source.list[1]->poleAngle = 90;
    if (ik->poleAngle != 45) return false;
    UndoUndo();
    if (source.size() != 2 || source.list[0]->serial.v != original) return false;

    a->activeBone = empty;
    if (!BoneRowAction(panel, 0, "Paste")) return false;
    W3dBoneConstraints& pasted = a->bones[empty].constraints;
    if (pasted.size() != 1 || pasted.list[0]->sourceObj != a || pasted.list[0]->poleObj != a ||
        pasted.list[0]->poleBone != a->bones[empty].name || pasted.list[0]->influence != 37 ||
        pasted.list[0]->poleAngle != 45 || pasted.list[0]->serial.v == original) return false;
    UndoUndo();
    if (!pasted.empty()) return false;

    a->activeBone = src;
    for (size_t i = 0; i < a->bones.size(); ++i)
        a->bones[i].select = (int)i == dst || (int)i == other || (int)i == src;
    const char* clone = "Clone Constraints to Selected Bones";
    if (!BoneRowAction(panel, 1, clone)) return false;
    const W3dBoneConstraints& second = a->bones[other].constraints;
    if (dest.size() != 2 || second.size() != 2 || !pasted.empty() || source.active != 1 ||
        dest.active != 1 || dest.list[0]->name != source.list[0]->name ||
        dest.list[1]->type != W3dConstraintType::CopyScale || dest.list[0]->poleObj != a ||
        dest.list[0]->influence != 37 || dest.list[0]->serial.v == original ||
        dest.list[0]->serial.v == second.list[0]->serial.v) return false;
    UndoUndo();
    if (dest.size() != 1 || dest.list[0]->serial.v != oldDest || !second.empty()) return false;
    UndoRedo();
    if (dest.size() != 2 || second.size() != 2) return false;
    // Una pila vacía también debe poder clonarse desde Opciones.
    a->activeBone = empty;
    a->bones[src].select = false;
    const int emptyTop = W3dConstraintPanel::ListTop(panel);
    panel->ClickIn(x, emptyTop - GlobalScale + 2 * (bh + gapGS) + bh / 2);
    if (!W3dConstraintPanel::PickFromMenu(clone) || !dest.empty() || !second.empty()) return false;
    UndoUndo();
    return dest.size() == 2 && second.size() == 2 && source.list[0]->serial.v == original;
}

bool ScriptBoneConstraintsCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ============================================================================
    //  CONSTRAINTS FASE 2: LOS TIPOS NUEVOS DE OBJETO Y LOS CONSTRAINTS DE HUESO (IK, Copy*, Track...)
    //
    //  consik        : el IK (llega, respeta el largo de la cadena, el pole manda el plano, influencia 0 =
    //                  FK bit a bit, 50% a mitad de camino, FABRIK de 3, inalcanzable recto, stretch, sin
    //                  la punta, target OBJETO que se mueve sin cambiar el frame, armature girado)
    //  consbones     : los demas de hueso (Copy Location/Rotation/Transforms en World y Local, Track To,
    //                  Damped, Locked, Stretch To, Limit Rotation/Location/Distance, Child Of con Set Inverse)
    //  consobjnew    : los tipos nuevos de OBJETO (Copy Scale/Transforms, Track/Damped/Locked, Limit*, Maintain
    //                  Volume, Floor, Transformation, Pivot, Stretch To, Follow Path, Clamp To) + influencia 0
    //  consbonesave  : guardar/reabrir (todos los campos, IK que sigue llegando) y re-guardar BYTE A BYTE igual
    //  consboneundo  : Add/Remove/Move con Ctrl+Z/Ctrl+Y, borrar el target y el pole y deshacerlo
    //  consbonebake  : hornear a keyframes da la MISMA pose sin los constraints; renombrar el hueso target
    //
    //  Todos arman rigs AUTORADOS (head/tail + PrepareAuthoredSkin): es lo que produce el editor y el conversor.
    // ============================================================================
    struct W3dBCT {
        static Armature* Arm(const char* name) {
            Armature* a = new Armature(NULL, Vector3(0, 0, 0));
            a->SetNameObj(name);
            return a;
        }
        static int Bone(Armature* a, const char* n, int parent, const Vector3& h, const Vector3& t) {
            W3dBone b; b.name = n; b.parent = parent; b.head = h; b.tail = t;
            a->bones.push_back(b);
            return (int)a->bones.size() - 1;
        }
        // re-evaluar SIN refrescar los canales desde la curva (poseDirty, como posando a mano): los tests
        // mueven huesos por poseT/poseR. (lastPoseFrame = -999999 haria que el FK vuelva a leer el clip/rest)
        static void Eval(Armature* a) { a->poseDirty = true; EvaluatePoseSkeleton(a, CurrentFrame); }
        static W3dConstraint* Add(Armature* a, int bone, int type) {
            W3dConstraint* c = new W3dConstraint(type);
            W3dConstraintBoneDefaults(c);
            a->bones[bone].constraints.list.push_back(c);
            a->bones[bone].constraints.active = a->bones[bone].constraints.size() - 1;
            return c;
        }
        static void Tgt(W3dConstraint* c, Object* o, const char* bone) {
            c->sourceObj = o; c->sourceName = o ? o->name : std::string(); c->bone = bone ? bone : ""; c->boneCache = -1;
        }
        static void Pole(W3dConstraint* c, Object* o, const char* bone) {
            c->poleObj = o; c->poleName = o ? o->name : std::string(); c->poleBone = bone ? bone : ""; c->poleBoneCache = -1;
        }
        static float D(const Vector3& a, const Vector3& b) { return (a - b).Length(); }
        static std::string V(const Vector3& v) { char s[96]; snprintf(s, sizeof s, "(%.3f,%.3f,%.3f)", v.x, v.y, v.z); return s; }
        static Vector3 Dir(const W3dBone& b) { return (b.poseTail - b.poseHead).Normalized(); }
        static bool Check(bool& ok, bool cond, const char* tag, const std::string& msg) {
            printf("      [%s] %s %s\n", tag, msg.c_str(), cond ? "OK" : "<-- MAL");
            if (!cond) ok = false;
            return cond;
        }
        static Empty* Emp(const char* name, const Vector3& p) { Empty* e = new Empty(NULL, p); e->SetNameObj(name); return e; }
        static Armature* FindArm(const char* name) {
            std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
            while (!st.empty()) { Object* o = st.back(); st.pop_back();
                if (o->getType() == ObjectType::armature && o->name == name) return (Armature*)o;
                for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
            return NULL;
        }
        static Object* FindObj(const char* name) {
            std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
            while (!st.empty()) { Object* o = st.back(); st.pop_back();
                if (o != SceneCollection && o->name == name) return o;
                for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
            return NULL;
        }
        // la pierna de siempre: cadera (0,2,0)->(0,1,0), canilla ->(0,0,0), un hueso target y uno pole sueltos
        static Armature* Leg(int& hip, int& shin, int& tgt, int& pole, const Vector3& target) {
            Armature* a = Arm("Rig");
            hip  = Bone(a, "hip",  -1,  Vector3(0, 2, 0), Vector3(0, 1, 0));
            shin = Bone(a, "shin", hip, Vector3(0, 1, 0), Vector3(0, 0, 0));
            tgt  = Bone(a, "ik",   -1,  target, target + Vector3(0, 0, 0.3f));
            pole = Bone(a, "pole", -1,  Vector3(0, 1, 2), Vector3(0, 1, 2.3f));
            PrepareAuthoredSkin(a);
            return a;
        }
    };

    if (cmd == "consik") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        int hip, shin, tgt, pole;
        const Vector3 T0(0.4f, 0.4f, 0.3f);
        Armature* a = W3dBCT::Leg(hip, shin, tgt, pole, T0);
        W3dBCT::Eval(a);
        std::vector<Matrix4> fk(a->bones.size());
        for (size_t i = 0; i < a->bones.size(); i++) fk[i] = a->bones[i].poseWorld;
        const Vector3 tailFK = a->bones[shin].poseTail;

        // --- A: llega, conserva los largos, la raiz queda quieta ---
        W3dConstraint* ik = W3dBCT::Add(a, shin, W3dConstraintType::IK);
        W3dBCT::Tgt(ik, a, "ik"); ik->chainLength = 2;
        W3dBCT::Eval(a);
        {
            const W3dBone& h = a->bones[hip]; const W3dBone& s = a->bones[shin];
            const Vector3 goal = a->bones[tgt].poseHead;
            W3dBCT::Check(ok, W3dBCT::D(s.poseTail, goal) < 1e-3f, "consik", "A la punta llega al target: " + W3dBCT::V(s.poseTail) + " vs " + W3dBCT::V(goal));
            W3dBCT::Check(ok, fabsf(W3dBCT::D(h.poseHead, s.poseHead) - 1.0f) < 1e-3f && fabsf(W3dBCT::D(s.poseHead, s.poseTail) - 1.0f) < 1e-3f,
                          "consik", "A los huesos no cambian de largo");
            W3dBCT::Check(ok, W3dBCT::D(h.poseHead, Vector3(0, 2, 0)) < 1e-5f, "consik", "A la raiz de la cadena no se mueve");
            W3dBCT::Check(ok, a->bones[shin].poseT.x == a->bones[shin].restT.x && a->bones[shin].poseR.x == 0.0f &&
                              a->bones[shin].poseR.y == 0.0f && a->bones[shin].poseR.z == 0.0f,
                          "consik", "A el IK NO escribio poseT/poseR (los canales del FK)");
        }
        // --- B: el POLE manda el plano de la dobladura (y su lado) ---
        W3dBCT::Pole(ik, a, "pole");
        W3dBCT::Eval(a);
        {
            const Vector3 hh = a->bones[hip].poseHead, knee = a->bones[shin].poseHead;
            const Vector3 goal = a->bones[tgt].poseHead, pp = a->bones[pole].poseHead;
            const Vector3 n = Vector3::Cross(goal - hh, pp - hh).Normalized();
            W3dBCT::Check(ok, fabsf((knee - hh).Dot(n)) < 1e-3f && knee.z > 0.05f, "consik",
                          "B la rodilla en el plano (cadera, target, pole) y del lado del pole: " + W3dBCT::V(knee));
            W3dBCT::Check(ok, W3dBCT::D(a->bones[shin].poseTail, goal) < 1e-3f, "consik", "B con pole sigue llegando");
            a->bones[pole].poseT = a->bones[pole].restT + Vector3(0, 0, -4.0f);   // el pole pasa ATRAS
            W3dBCT::Eval(a);
            const Vector3 knee2 = a->bones[shin].poseHead;
            W3dBCT::Check(ok, knee2.z < -0.05f, "consik", "B el pole atras dobla la rodilla para atras: " + W3dBCT::V(knee2));
            ik->poleAngle = 90.0f;
            W3dBCT::Eval(a);
            const Vector3 knee3 = a->bones[shin].poseHead;
            W3dBCT::Check(ok, W3dBCT::D(knee3, knee2) > 0.05f && W3dBCT::D(a->bones[shin].poseTail, goal) < 1e-3f, "consik",
                          "B poleAngle 90 gira la cadena alrededor del eje y sigue llegando: " + W3dBCT::V(knee3));
            ik->poleAngle = 0.0f;
            a->bones[pole].poseT = a->bones[pole].restT;
        }
        // --- C: influencia 0 = el FK BIT A BIT; 50% = a mitad de camino ---
        ik->influence = 0.0f;
        W3dBCT::Eval(a);
        { bool same = true;
          for (size_t i = 0; i < a->bones.size(); i++) if (!W3dConstraintTest::EqualMatExact(fk[i], a->bones[i].poseWorld)) same = false;
          W3dBCT::Check(ok, same, "consik", "C influencia 0 -> la pose del FK bit a bit"); }
        ik->influence = 50.0f;
        W3dBCT::Eval(a);
        { const Vector3 goal = a->bones[tgt].poseHead; const float d50 = W3dBCT::D(a->bones[shin].poseTail, goal), dFK = W3dBCT::D(tailFK, goal);
          W3dBCT::Check(ok, d50 > 1e-3f && d50 < dFK, "consik", "C influencia 50 queda entre el FK y el target"); }
        ik->influence = 100.0f;
        // --- D: el largo de la cadena se respeta (3 huesos, chain 2 no toca la columna) y FABRIK (chain 0) llega ---
        {
            Armature* b = W3dBCT::Arm("Rig3");
            const int sp = W3dBCT::Bone(b, "spine", -1, Vector3(0, 3, 0), Vector3(0, 2, 0));
            const int h3 = W3dBCT::Bone(b, "hip",   sp, Vector3(0, 2, 0), Vector3(0, 1.0f, 0.1f));
            const int s3 = W3dBCT::Bone(b, "shin",  h3, Vector3(0, 1.0f, 0.1f), Vector3(0, 0, 0));
            const int t3 = W3dBCT::Bone(b, "goal",  -1, Vector3(1.2f, 1.2f, 0.4f), Vector3(1.2f, 1.2f, 0.7f));
            PrepareAuthoredSkin(b);
            W3dBCT::Eval(b);
            const Matrix4 spFK = b->bones[sp].poseWorld;
            W3dConstraint* k3 = W3dBCT::Add(b, s3, W3dConstraintType::IK);
            W3dBCT::Tgt(k3, b, "goal"); k3->chainLength = 2;
            W3dBCT::Eval(b);
            W3dBCT::Check(ok, W3dConstraintTest::EqualMatExact(spFK, b->bones[sp].poseWorld) &&
                              W3dBCT::D(b->bones[s3].poseTail, b->bones[t3].poseHead) < 1e-3f,
                          "consik", "D chain 2 en una pata de 3: la columna NO se mueve y la punta llega");
            k3->chainLength = 0; k3->iterations = 50;
            W3dBCT::Eval(b);
            W3dBCT::Check(ok, !W3dConstraintTest::EqualMatExact(spFK, b->bones[sp].poseWorld) &&
                              W3dBCT::D(b->bones[s3].poseTail, b->bones[t3].poseHead) < 2e-3f &&
                              W3dBCT::D(b->bones[sp].poseHead, Vector3(0, 3, 0)) < 1e-5f,
                          "consik", "D chain 0 (hasta la raiz, FABRIK de 3): la columna gira y llega: " + W3dBCT::V(b->bones[s3].poseTail) +
                          " columna " + W3dBCT::V(b->bones[sp].poseTail) + " cabeza " + W3dBCT::V(b->bones[sp].poseHead) +
                          (W3dConstraintTest::EqualMatExact(spFK, b->bones[sp].poseWorld) ? " (columna QUIETA)" : "") +
                          " err " + W3dBCT::V(b->bones[s3].poseTail - b->bones[t3].poseHead));
            // inalcanzable: la cadena queda RECTA apuntando al target; con stretch, llega estirandose
            b->bones[t3].poseT = b->bones[t3].restT + Vector3(4.0f, -6.0f, 0);
            W3dBCT::Eval(b);
            const Vector3 g = b->bones[t3].poseHead, r = b->bones[sp].poseHead;
            const Vector3 tip = b->bones[s3].poseTail;
            const float straight = (tip - r).Normalized().Dot((g - r).Normalized());
            W3dBCT::Check(ok, straight > 0.9999f && W3dBCT::D(tip, g) > 1.0f, "consik", "E inalcanzable: recta hacia el target");
            k3->useStretch = true;
            W3dBCT::Eval(b);
            W3dBCT::Check(ok, W3dBCT::D(b->bones[s3].poseTail, g) < 2e-3f, "consik",
                          "E con stretch se estira hasta el target: " + W3dBCT::V(b->bones[s3].poseTail) + " vs " + W3dBCT::V(g));
        }
        // --- F: sin la punta (useTail off): el efector es la CABEZA del dueno y el dueno no gira ---
        {
            ik->useTail = false; W3dBCT::Pole(ik, NULL, NULL);
            const Vector3 goal(0.6f, 1.2f, 0.0f);   // a 1 m de la cadera: la cadera sola llega
            a->bones[tgt].poseT = goal;              // (el hueso target es raiz: poseT = su cabeza)
            W3dBCT::Eval(a);
            W3dBCT::Check(ok, W3dBCT::D(a->bones[shin].poseHead, goal) < 1e-3f, "consik",
                          "F useTail off: la cabeza de la canilla llega al target: " + W3dBCT::V(a->bones[shin].poseHead));
            ik->useTail = true; a->bones[tgt].poseT = a->bones[tgt].restT;
        }
        // --- G: target OBJETO que se mueve SIN cambiar el frame (la firma de los targets externos) ---
        {
            Empty* e = W3dBCT::Emp("Mano", Vector3(0.3f, 0.6f, 0.2f));
            W3dBCT::Tgt(ik, e, NULL);
            W3dBCT::Eval(a);
            const bool r1 = W3dBCT::D(a->bones[shin].poseTail, e->pos) < 1e-3f;
            e->pos = Vector3(-0.5f, 0.5f, 0.4f);
            EvaluatePoseSkeleton(a, CurrentFrame);   // SIN poseDirty: lo tiene que detectar la firma
            const bool r2 = W3dBCT::D(a->bones[shin].poseTail, e->pos) < 1e-3f;
            W3dBCT::Check(ok, r1 && r2, "consik", "G target objeto: llega, y al moverlo (mismo frame) la pose se recalcula sola");
            // el armature girado y corrido: la punta llega al target en MUNDO
            a->pos = Vector3(3.0f, 0.0f, -2.0f); a->SetRotEuler(Vector3(0, 40.0f, 0));
            e->pos = Vector3(3.2f, 0.7f, -1.5f);
            EvaluatePoseSkeleton(a, CurrentFrame);
            Matrix4 W; a->GetWorldMatrix(W);
            const Vector3 tipW = W * a->bones[shin].poseTail;
            W3dBCT::Check(ok, W3dBCT::D(tipW, e->pos) < 2e-3f, "consik", "G armature girado: la punta llega al target en mundo: " + W3dBCT::V(tipW));
        }
        RestartScene();
        if (!ok) { err = "consik: el IK no cumple"; return false; }
        printf("      [consik] OK\n");
        return true;
    }

    if (cmd == "consbones") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        Armature* a = W3dBCT::Arm("Rig");
        const int def = W3dBCT::Bone(a, "DEF", -1, Vector3(0, 0, 0), Vector3(0, 1, 0));
        const int tg  = W3dBCT::Bone(a, "TGT", -1, Vector3(2, 0, 0), Vector3(2, 1, 0));
        const int ctl = W3dBCT::Bone(a, "CTL", -1, Vector3(-2, 3, 1), Vector3(-2, 3.5f, 1));
        PrepareAuthoredSkin(a);
        W3dBCT::Eval(a);   // (la 1ra evaluacion lee los canales del reposo: recien despues se posa a mano)
        a->bones[tg].poseT = a->bones[tg].restT + Vector3(0.5f, 0.2f, -0.3f);
        a->bones[tg].poseR = Vector3(10.0f, 20.0f, 30.0f);
        W3dConstraint* c = W3dBCT::Add(a, def, W3dConstraintType::CopyTransforms);
        W3dBCT::Tgt(c, a, "TGT");
        W3dBCT::Eval(a);
        W3dBCT::Check(ok, W3dBCT::D(a->bones[def].poseHead, a->bones[tg].poseHead) < 1e-4f && W3dBCT::D(a->bones[def].poseTail, a->bones[tg].poseTail) < 1e-4f,
                      "consbones", "Copy Transforms (DEF <- TGT): misma cabeza y misma punta");
        c->type = W3dConstraintType::CopyLocation;
        W3dBCT::Eval(a);
        W3dBCT::Check(ok, W3dBCT::D(a->bones[def].poseHead, a->bones[tg].poseHead) < 1e-4f &&
                          W3dBCT::Dir(a->bones[def]).Dot(Vector3(0, 1, 0)) > 0.9999f, "consbones", "Copy Location: la cabeza y nada mas");
        c->type = W3dConstraintType::CopyRotation;
        W3dBCT::Eval(a);
        W3dBCT::Check(ok, W3dBCT::D(a->bones[def].poseHead, Vector3(0, 0, 0)) < 1e-5f &&
                          W3dBCT::Dir(a->bones[def]).Dot(W3dBCT::Dir(a->bones[tg])) > 0.9999f, "consbones", "Copy Rotation (world): la orientacion y nada mas");
        // LOCAL -> LOCAL: copia la rotacion de POSE (relativa al reposo), aunque los reposos apunten distinto
        a->bones[def].tail = Vector3(1, 0, 0); PrepareAuthoredSkin(a); W3dBCT::Eval(a);
        c->ownerSpace = c->targetSpace = W3dConstraintSpace::Local;
        a->bones[tg].poseR = Vector3(0, 0, 0); a->bones[tg].poseT = a->bones[tg].restT;
        W3dBCT::Eval(a);
        W3dBCT::Check(ok, W3dBCT::Dir(a->bones[def]).Dot(Vector3(1, 0, 0)) > 0.9999f, "consbones", "Copy Rotation local: target en reposo -> el dueno en reposo");
        a->bones[tg].poseR = Vector3(0, 0, 90.0f);   // el target gira 90 sobre Z: el dueno gira 90 sobre SU Z (marco del hueso)
        W3dBCT::Eval(a);
        W3dBCT::Check(ok, fabsf(W3dBCT::Dir(a->bones[def]).Dot(Vector3(1, 0, 0))) < 1e-3f && W3dBCT::D(a->bones[def].poseHead, Vector3(0, 0, 0)) < 1e-5f,
                      "consbones", "Copy Rotation local: 90 de pose del target -> 90 de pose del dueno: " + W3dBCT::V(W3dBCT::Dir(a->bones[def])));
        a->bones[def].tail = Vector3(0, 1, 0); PrepareAuthoredSkin(a); W3dBCT::Eval(a);
        a->bones[tg].poseR = Vector3(0, 0, 0);
        // TRACK TO / DAMPED / LOCKED: el eje del hueso (+Y del marco) apunta al hueso CTL
        const int tracks[3] = { W3dConstraintType::TrackTo, W3dConstraintType::DampedTrack, W3dConstraintType::LockedTrack };
        const char* const tn[3] = { "Track To", "Damped Track", "Locked Track" };
        for (int k = 0; k < 3; k++) {
            W3dConstraint* t = new W3dConstraint(tracks[k]); W3dConstraintBoneDefaults(t);
            *c = *t; delete t;                      // (c conserva su identidad: el operator= del serial no la pisa)
            W3dBCT::Tgt(c, a, "CTL");
            if (k == 2) c->lockAxis = W3dConstraintAxis::Z;
            W3dBCT::Eval(a);
            Vector3 want = (a->bones[ctl].poseHead - a->bones[def].poseHead);
            if (k == 2) want.z = 0.0f;              // locked en Z: solo puede apuntar a la proyeccion
            const float d = W3dBCT::Dir(a->bones[def]).Dot(want.Normalized());
            char m[160]; snprintf(m, sizeof m, "%s: el hueso apunta al controlador (cos=%.5f)", tn[k], d);
            W3dBCT::Check(ok, d > 0.9999f, "consbones", m);
        }
        // STRETCH TO: la punta llega al target (largo de reposo = el del hueso)
        { W3dConstraint* t = new W3dConstraint(W3dConstraintType::StretchTo); *c = *t; delete t; W3dBCT::Tgt(c, a, "CTL");
          W3dBCT::Eval(a);
          W3dBCT::Check(ok, W3dBCT::D(a->bones[def].poseTail, a->bones[ctl].poseHead) < 1e-3f, "consbones",
                        "Stretch To: la punta llega al target " + W3dBCT::V(a->bones[def].poseTail)); }
        // LIMIT ROTATION local (Z max 10): una pose de 45 queda en 10
        { W3dConstraint* t = new W3dConstraint(W3dConstraintType::LimitRotation); *c = *t; delete t;
          c->ownerSpace = W3dConstraintSpace::Local; c->useMax[2] = true; c->vmax.z = 10.0f;
          a->bones[def].poseR = Vector3(0, 0, 45.0f);
          W3dBCT::Eval(a);
          const Vector3 d = W3dBCT::Dir(a->bones[def]);
          const float ang = atan2f(-d.x, d.y) * 57.2957795f;
          char m[120]; snprintf(m, sizeof m, "Limit Rotation: 45 -> %.3f (max 10)", ang);
          W3dBCT::Check(ok, fabsf(ang - 10.0f) < 0.01f, "consbones", m);
          a->bones[def].poseR = Vector3(0, 0, 0); }
        // LIMIT LOCATION pose (max Y 0.5): una pose que la sube 2 queda en 0.5
        { W3dConstraint* t = new W3dConstraint(W3dConstraintType::LimitLocation); *c = *t; delete t;
          c->ownerSpace = W3dConstraintSpace::Pose; c->useMax[1] = true; c->vmax.y = 0.5f;
          a->bones[def].poseT = a->bones[def].restT + Vector3(0, 2, 0);
          W3dBCT::Eval(a);
          W3dBCT::Check(ok, fabsf(a->bones[def].poseHead.y - 0.5f) < 1e-4f, "consbones", "Limit Location: y 2 -> 0.5");
          a->bones[def].poseT = a->bones[def].restT; }
        // LIMIT DISTANCE inside 1 del CTL
        { W3dConstraint* t = new W3dConstraint(W3dConstraintType::LimitDistance); *c = *t; delete t; W3dBCT::Tgt(c, a, "CTL");
          c->distance = 1.0f;
          W3dBCT::Eval(a);
          W3dBCT::Check(ok, fabsf(W3dBCT::D(a->bones[def].poseHead, a->bones[ctl].poseHead) - 1.0f) < 1e-4f, "consbones", "Limit Distance: queda a 1 del target"); }
        // CHILD OF hueso -> hueso con Set Inverse: queda donde estaba y despues sigue al padre
        { W3dConstraint* t = new W3dConstraint(W3dConstraintType::ChildOf); *c = *t; delete t; W3dBCT::Tgt(c, a, "CTL");
          W3dBCT::Eval(a);
          Matrix4 T, iT;
          if (W3dBoneConstraintTarget(a, c, T)) { W3dChildOfMaskMatrix(c, T); Matrix4::InvertAffine(T, iT); c->inverse = iT; }
          W3dBCT::Eval(a);
          const Vector3 h0 = a->bones[def].poseHead;
          W3dBCT::Check(ok, W3dBCT::D(h0, Vector3(0, 0, 0)) < 1e-4f, "consbones", "Child Of + Set Inverse: el hueso no salta " + W3dBCT::V(h0));
          a->bones[ctl].poseT = a->bones[ctl].restT + Vector3(0, 0, 2.0f);
          W3dBCT::Eval(a);
          W3dBCT::Check(ok, W3dBCT::D(a->bones[def].poseHead, Vector3(0, 0, 2.0f)) < 1e-4f, "consbones", "Child Of: el padre se mueve 2 en Z y el hueso lo sigue");
          a->bones[ctl].poseT = a->bones[ctl].restT; }
        RestartScene();
        if (!ok) { err = "consbones: algun constraint de hueso no cumple"; return false; }
        printf("      [consbones] OK\n");
        return true;
    }

    if (cmd == "consobjnew") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        Empty* own = W3dBCT::Emp("Dueno", Vector3(0, 0, 0));
        Empty* tgt = W3dBCT::Emp("Target", Vector3(5, 0, 0));
        W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyScale);
        own->constraints.push_back(c);
        Matrix4 base; own->GetMatrixBase(base);
        W3dBCT::Tgt(c, tgt, NULL);
        tgt->scale = Vector3(2, 3, 4);
        Matrix4 M; own->GetWorldMatrix(M);
        W3dBCT::Check(ok, W3dConstraintTest::Near(Vector3(M.m[0], M.m[1], M.m[2]).Length(), 2, 1e-4f) &&
                          W3dConstraintTest::Near(Vector3(M.m[4], M.m[5], M.m[6]).Length(), 3, 1e-4f) &&
                          W3dConstraintTest::Near(Vector3(M.m[8], M.m[9], M.m[10]).Length(), 4, 1e-4f), "consobjnew", "Copy Scale");
        c->influence = 0.0f; own->GetMatrix(M);
        W3dBCT::Check(ok, W3dConstraintTest::EqualMatExact(M, base), "consobjnew", "influencia 0 = la base bit a bit");
        c->influence = 100.0f; tgt->scale = Vector3(1, 1, 1);
        // Copy Transforms
        { W3dConstraint t(W3dConstraintType::CopyTransforms); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          tgt->SetRotEuler(Vector3(10, 20, 30));
          Matrix4 Wt; tgt->GetWorldMatrix(Wt); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::MatNear(M, Wt, 1e-4f), "consobjnew", "Copy Transforms: el mundo del target");
          tgt->SetRotEuler(Vector3(0, 0, 0)); }
        // Track To (default: -Z al target, +Y arriba)
        { W3dConstraint t(W3dConstraintType::TrackTo); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          own->GetWorldMatrix(M);
          const Vector3 fwd = -Vector3(M.m[8], M.m[9], M.m[10]).Normalized(), up = Vector3(M.m[4], M.m[5], M.m[6]).Normalized();
          W3dBCT::Check(ok, fwd.Dot(Vector3(1, 0, 0)) > 0.9999f && up.Dot(Vector3(0, 1, 0)) > 0.9999f, "consobjnew", "Track To: -Z al target, +Y arriba " + W3dBCT::V(fwd)); }
        { W3dConstraint t(W3dConstraintType::DampedTrack); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          tgt->pos = Vector3(3, 4, 0);
          own->GetWorldMatrix(M);
          W3dBCT::Check(ok, Vector3(M.m[4], M.m[5], M.m[6]).Normalized().Dot(Vector3(0.6f, 0.8f, 0)) > 0.9999f, "consobjnew", "Damped Track: el +Y al target"); }
        { W3dConstraint t(W3dConstraintType::LockedTrack); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          c->trackAxis = W3dConstraintAxis::X; c->lockAxis = W3dConstraintAxis::Y;
          tgt->pos = Vector3(0, 7, 5);
          own->GetWorldMatrix(M);
          const Vector3 x = Vector3(M.m[0], M.m[1], M.m[2]).Normalized(), y = Vector3(M.m[4], M.m[5], M.m[6]).Normalized();
          W3dBCT::Check(ok, x.Dot(Vector3(0, 0, 1)) > 0.9999f && y.Dot(Vector3(0, 1, 0)) > 0.9999f, "consobjnew", "Locked Track: gira solo en Y, el X a la proyeccion"); }
        tgt->pos = Vector3(5, 0, 0);
        // Limit Location / Rotation / Scale
        { W3dConstraint t(W3dConstraintType::LimitLocation); *c = t; c->useMax[0] = true; c->vmax.x = 2.0f;
          own->pos = Vector3(5, 1, 0); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::Near(M.m[12], 2, 1e-5f) && W3dConstraintTest::Near(M.m[13], 1, 1e-5f), "consobjnew", "Limit Location");
          own->pos = Vector3(0, 0, 0); }
        { W3dConstraint t(W3dConstraintType::LimitRotation); *c = t; c->useMax[1] = true; c->vmax.y = 30.0f;
          own->SetRotEuler(Vector3(0, 80, 0)); own->GetWorldMatrix(M);
          const float yaw = atan2f(M.m[8], M.m[10]) * 57.2957795f;
          char m[96]; snprintf(m, sizeof m, "Limit Rotation: 80 -> %.3f (max 30)", yaw);
          W3dBCT::Check(ok, W3dConstraintTest::Near(yaw, 30, 0.01f), "consobjnew", m);
          own->SetRotEuler(Vector3(0, 0, 0)); }
        { W3dConstraint t(W3dConstraintType::LimitScale); *c = t; c->useMin[0] = true; c->vmin.x = 0.5f;
          own->scale = Vector3(0.1f, 1, 1); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::Near(Vector3(M.m[0], M.m[1], M.m[2]).Length(), 0.5f, 1e-5f), "consobjnew", "Limit Scale");
          own->scale = Vector3(1, 1, 1); }
        { W3dConstraint t(W3dConstraintType::LimitDistance); *c = t; W3dBCT::Tgt(c, tgt, NULL); c->distance = 3.0f;
          own->pos = Vector3(-10, 0, 0); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::Near(M.m[12], 2, 1e-4f), "consobjnew", "Limit Distance inside 3");
          own->pos = Vector3(0, 0, 0); }
        { W3dConstraint t(W3dConstraintType::MaintainVolume); *c = t;
          own->scale = Vector3(1, 4, 1); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::Near(Vector3(M.m[0], M.m[1], M.m[2]).Length(), 0.5f, 1e-4f) &&
                            W3dConstraintTest::Near(Vector3(M.m[8], M.m[9], M.m[10]).Length(), 0.5f, 1e-4f), "consobjnew", "Maintain Volume (Y libre: X y Z = 1/sqrt(4))");
          own->scale = Vector3(1, 1, 1); }
        { W3dConstraint t(W3dConstraintType::Floor); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          tgt->pos = Vector3(5, 1, 0); own->pos = Vector3(0, -2, 0); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::Near(M.m[13], 1, 1e-5f), "consobjnew", "Floor: no baja del piso del target");
          own->pos = Vector3(0, 0, 0); tgt->pos = Vector3(5, 0, 0); }
        { W3dConstraint t(W3dConstraintType::Transformation); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          c->mapTo = 1; c->fromMin = Vector3(0, 0, 0); c->fromMax = Vector3(10, 1, 1); c->toMin = Vector3(0, 0, 0); c->toMax = Vector3(0, 90, 0);
          c->mapAxis[1] = 0;   // la rotacion Y del dueno la maneja la X del target
          own->GetWorldMatrix(M);
          const float yaw = atan2f(M.m[8], M.m[10]) * 57.2957795f;
          char m[96]; snprintf(m, sizeof m, "Transformation: target x 5 de 10 -> rot Y %.3f (45)", yaw);
          W3dBCT::Check(ok, W3dConstraintTest::Near(yaw, 45, 0.01f), "consobjnew", m); }
        { W3dConstraint t(W3dConstraintType::Pivot); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          own->SetRotEuler(Vector3(0, 90, 0)); own->GetWorldMatrix(M);
          // gira 90 en Y alrededor de (5,0,0): el origen va a (5,0,5)
          W3dBCT::Check(ok, W3dBCT::D(W3dConstraintTest::Translation(M), Vector3(5, 0, 5)) < 1e-4f, "consobjnew", "Pivot: rota alrededor del target " + W3dBCT::V(W3dConstraintTest::Translation(M)));
          own->SetRotEuler(Vector3(0, 0, 0)); }
        { W3dConstraint t(W3dConstraintType::StretchTo); *c = t; W3dBCT::Tgt(c, tgt, NULL);
          tgt->pos = Vector3(0, 2, 0); own->GetWorldMatrix(M);    // 1er frame: anota el largo de reposo
          tgt->pos = Vector3(0, 4, 0); own->GetWorldMatrix(M);
          W3dBCT::Check(ok, W3dConstraintTest::Near(Vector3(M.m[4], M.m[5], M.m[6]).Length(), 2, 1e-4f), "consobjnew", "Stretch To: el doble de lejos -> escala Y 2");
          tgt->pos = Vector3(5, 0, 0); }
        // Follow Path / Clamp To sobre una Curve (0,0,0)-(10,0,0)-(10,0,10)
        {
            Curve* cv = new Curve(NULL, Vector3(0, 0, 0)); cv->SetNameObj("Camino");
            delete[] cv->vertex; cv->vertexSize = 3; cv->vertex = new GLfloat[9];
            const float pts[9] = { 0,0,0, 10,0,0, 10,0,10 };
            for (int i = 0; i < 9; i++) cv->vertex[i] = pts[i];
            W3dConstraint t(W3dConstraintType::FollowPath); *c = t; W3dBCT::Tgt(c, cv, NULL);
            c->fixedPosition = true; c->offsetFactor = 0.75f;
            own->GetWorldMatrix(M);
            W3dBCT::Check(ok, W3dBCT::D(W3dConstraintTest::Translation(M), Vector3(10, 0, 5)) < 1e-4f, "consobjnew", "Follow Path al 75%: " + W3dBCT::V(W3dConstraintTest::Translation(M)));
            c->followCurve = true; own->GetWorldMatrix(M);
            const Vector3 fwd = -Vector3(M.m[8], M.m[9], M.m[10]).Normalized();
            W3dBCT::Check(ok, fwd.Dot(Vector3(0, 0, 1)) > 0.9999f, "consobjnew", "Follow Path + Follow Curve: mira por la tangente " + W3dBCT::V(fwd));
            c->followCurve = false; c->fixedPosition = false; c->pathDuration = 40.0f;
            const int frameSaved = CurrentFrame; CurrentFrame = 11;
            own->GetWorldMatrix(M);
            W3dBCT::Check(ok, W3dBCT::D(W3dConstraintTest::Translation(M), Vector3(5, 0, 0)) < 1e-4f, "consobjnew", "Follow Path animado: frame 11 de 40 = 25%");
            CurrentFrame = frameSaved;
            W3dConstraint t2(W3dConstraintType::ClampTo); *c = t2; W3dBCT::Tgt(c, cv, NULL);
            own->pos = Vector3(2.5f, 3, 0);     // eje X (el mas largo... empata con Z: gana X), 25% del camino
            own->GetWorldMatrix(M);
            W3dBCT::Check(ok, W3dBCT::D(W3dConstraintTest::Translation(M), Vector3(5, 0, 0)) < 1e-4f, "consobjnew", "Clamp To: " + W3dBCT::V(W3dConstraintTest::Translation(M)));
            own->pos = Vector3(0, 0, 0);
        }
        // el objeto NO cambio sus campos
        W3dBCT::Check(ok, own->pos.x == 0.0f && own->pos.y == 0.0f && own->pos.z == 0.0f && own->scale.y == 1.0f, "consobjnew", "los campos del dueno quedaron intactos");
        RestartScene();
        if (!ok) { err = "consobjnew: algun tipo nuevo de objeto no cumple"; return false; }
        printf("      [consobjnew] OK\n");
        return true;
    }

    if (cmd == "consbonesave") {
        bool ok = true;
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("consbonesave");
        const std::string f1 = pref + "_1.w3d", f2 = pref + "_2.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        int hip, shin, tgt, pole;
        Armature* a = W3dBCT::Leg(hip, shin, tgt, pole, Vector3(0.4f, 0.4f, 0.3f));
        a->bones[shin].roll = 12.5f;
        W3dConstraint* ik = W3dBCT::Add(a, shin, W3dConstraintType::IK);
        W3dBCT::Tgt(ik, a, "ik"); W3dBCT::Pole(ik, a, "pole");
        ik->chainLength = 2; ik->poleAngle = -90.0f; ik->iterations = 33; ik->useStretch = true; ik->name = "IK Pierna";
        W3dConstraint* tt = W3dBCT::Add(a, hip, W3dConstraintType::TrackTo);
        Empty* e = W3dBCT::Emp("Mira", Vector3(1, 2, 3));
        W3dBCT::Tgt(tt, e, NULL); tt->upAxis = W3dConstraintAxis::X; tt->trackAxis = W3dConstraintAxis::NegY; tt->influence = 40.0f; tt->active = false;
        W3dConstraint* cr = W3dBCT::Add(a, hip, W3dConstraintType::CopyRotation);
        W3dBCT::Tgt(cr, a, "pole"); cr->ownerSpace = W3dConstraintSpace::Local; cr->targetSpace = W3dConstraintSpace::Pose;
        cr->mixMode = 3; cr->axisY = false; cr->invZ = true; cr->headTail = 0.25f;
        W3dConstraint* lr = W3dBCT::Add(a, tgt, W3dConstraintType::LimitRotation);
        lr->useMin[0] = true; lr->vmin.x = -15.0f; lr->useMax[2] = true; lr->vmax.z = 45.5f;
        // tipos nuevos de OBJETO
        Empty* o2 = W3dBCT::Emp("Seguidor", Vector3(0, 0, 0));
        W3dConstraint* fp = new W3dConstraint(W3dConstraintType::FollowPath); o2->constraints.push_back(fp);
        W3dBCT::Tgt(fp, e, NULL); fp->followCurve = true; fp->pathDuration = 72.0f; fp->pathOffset = 3.0f; fp->trackAxis = W3dConstraintAxis::X;
        W3dConstraint* tr = new W3dConstraint(W3dConstraintType::Transformation); o2->constraints.push_back(tr);
        W3dBCT::Tgt(tr, e, NULL); tr->mapFrom = 2; tr->mapTo = 1; tr->mapAxis[0] = 2; tr->toMax = Vector3(1, 2, 3); tr->extrapolate = true; tr->mixMode = 1;
        W3dConstraint* pv = new W3dConstraint(W3dConstraintType::Pivot); o2->constraints.push_back(pv);
        pv->pivotOffset = Vector3(1, -2, 0.5f); pv->pivotAbs = true; pv->pivotRotAxis = 4;
        W3dBCT::Eval(a);
        const Vector3 tipBefore = a->bones[shin].poseTail;
        if (!SaveW3D(f1)) { err = "consbonesave: no se pudo guardar"; return false; }
        OpenProjectNow(f1);
        Armature* r = W3dBCT::FindArm("Rig");
        if (!r || r->bones.size() != 4) { err = "consbonesave: el armature no volvio"; return false; }
        const W3dBoneConstraints& bs = r->bones[shin].constraints;
        const W3dBoneConstraints& bh = r->bones[hip].constraints;
        bool f = bs.size() == 1 && bh.size() == 2 && r->bones[tgt].constraints.size() == 1 && r->bones[pole].constraints.size() == 0;
        W3dBCT::Check(ok, f, "consbonesave", "los stacks de cada hueso volvieron con su cantidad");
        if (f) {
            const W3dConstraint* k = bs.list[0];
            W3dBCT::Check(ok, k->type == W3dConstraintType::IK && k->name == "IK Pierna" && k->sourceObj == r && k->bone == "ik" &&
                              k->poleObj == r && k->poleBone == "pole" && k->chainLength == 2 && k->poleAngle == -90.0f &&
                              k->iterations == 33 && k->useStretch && k->useTail, "consbonesave", "IK: target, pole, cadena, angulo, iteraciones, stretch");
            const W3dConstraint* t2 = bh.list[0];
            Object* mira = W3dBCT::FindObj("Mira");
            W3dBCT::Check(ok, t2->type == W3dConstraintType::TrackTo && t2->sourceObj == mira && mira && t2->upAxis == W3dConstraintAxis::X &&
                              t2->trackAxis == W3dConstraintAxis::NegY && t2->influence == 40.0f && !t2->active, "consbonesave", "Track To: target objeto, ejes, influencia, apagado");
            const W3dConstraint* c2 = bh.list[1];
            W3dBCT::Check(ok, c2->type == W3dConstraintType::CopyRotation && c2->ownerSpace == W3dConstraintSpace::Local &&
                              c2->targetSpace == W3dConstraintSpace::Pose && c2->mixMode == 3 && !c2->axisY && c2->axisX && c2->invZ &&
                              !c2->invX && c2->headTail == 0.25f && c2->bone == "pole", "consbonesave", "Copy Rotation: espacios, mezcla, ejes, invertir, head/tail");
            const W3dConstraint* l2 = r->bones[tgt].constraints.list[0];
            W3dBCT::Check(ok, l2->useMin[0] && !l2->useMin[1] && l2->useMax[2] && l2->vmin.x == -15.0f && l2->vmax.z == 45.5f, "consbonesave", "Limit Rotation: limites");
            W3dBCT::Check(ok, r->bones[shin].roll == 12.5f && r->bones[hip].roll == 0.0f, "consbonesave", "el roll del hueso");
        }
        Object* s2 = W3dBCT::FindObj("Seguidor");
        if (s2 && s2->constraints.size() == 3) {
            const W3dConstraint* a2 = s2->constraints[0]; const W3dConstraint* b2 = s2->constraints[1]; const W3dConstraint* c3 = s2->constraints[2];
            W3dBCT::Check(ok, a2->type == W3dConstraintType::FollowPath && a2->followCurve && a2->pathDuration == 72.0f && a2->pathOffset == 3.0f &&
                              a2->trackAxis == W3dConstraintAxis::X && a2->upAxis == W3dConstraintAxis::Y, "consbonesave", "Follow Path (objeto)");
            W3dBCT::Check(ok, b2->type == W3dConstraintType::Transformation && b2->mapFrom == 2 && b2->mapTo == 1 && b2->mapAxis[0] == 2 &&
                              b2->mapAxis[1] == 1 && b2->toMax.z == 3.0f && b2->extrapolate && b2->mixMode == 1, "consbonesave", "Transformation (objeto)");
            W3dBCT::Check(ok, c3->type == W3dConstraintType::Pivot && c3->pivotOffset.y == -2.0f && c3->pivotAbs && c3->pivotRotAxis == 4, "consbonesave", "Pivot (objeto)");
        } else W3dBCT::Check(ok, false, "consbonesave", "los constraints del objeto volvieron");
        W3dBCT::Eval(r);
        W3dBCT::Check(ok, W3dBCT::D(r->bones[shin].poseTail, tipBefore) < 1e-4f, "consbonesave", "despues de reabrir el IK deja la pierna IGUAL");
        if (!SaveW3D(f2)) { err = "consbonesave: no se pudo re-guardar"; return false; }
        { std::vector<unsigned char> b1, b2;
          const bool same = W3dConstraintTest::Bytes(f1, b1) && W3dConstraintTest::Bytes(f2, b2) && b1 == b2;
          W3dBCT::Check(ok, same, "consbonesave", "re-guardar da el MISMO archivo byte a byte"); }
        RestartScene();
        if (!ok) { err = "consbonesave: el round-trip pierde o cambia algo"; return false; }
        printf("      [consbonesave] OK\n");
        return true;
    }

    if (cmd == "consboneundo") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        int hip, shin, tgt, pole;
        Armature* a = W3dBCT::Leg(hip, shin, tgt, pole, Vector3(0.4f, 0.4f, 0.3f));
        W3dBoneConstraints& bc = a->bones[shin].constraints;
        UndoBoneConstraintAdd(a, shin, W3dConstraintType::IK);
        W3dBCT::Check(ok, bc.size() == 1 && bc.list[0]->sourceObj == a && bc.list[0]->name == "IK", "consboneundo", "Add IK (target por defecto = el propio armature)");
        const unsigned s1 = bc.size() ? bc.list[0]->serial.v : 0;
        UndoUndo();
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 0, "consboneundo", "Ctrl+Z del Add");
        UndoRedo();
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 1 && a->bones[shin].constraints.list[0]->serial.v == s1, "consboneundo", "Ctrl+Y: vuelve EL MISMO (mismo serial)");
        UndoBoneConstraintAdd(a, shin, W3dConstraintType::CopyRotation);
        UndoBoneConstraintAdd(a, shin, W3dConstraintType::IK);
        W3dBoneConstraints& b2 = a->bones[shin].constraints;
        W3dBCT::Check(ok, b2.size() == 3 && b2.list[2]->name == "IK.001" && b2.active == 2, "consboneundo", "dos IK en el mismo hueso: IK e IK.001");
        UndoBoneConstraintMove(a, shin, -1);
        W3dBCT::Check(ok, a->bones[shin].constraints.list[1]->name == "IK.001" && a->bones[shin].constraints.active == 1, "consboneundo", "Move Up");
        UndoBoneConstraintRemove(a, shin);
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 2, "consboneundo", "Remove");
        UndoUndo(); UndoUndo();
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 3 && a->bones[shin].constraints.list[2]->name == "IK.001", "consboneundo", "Ctrl+Z x2: el orden de antes");
        UndoUndo(); UndoUndo();
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 1, "consboneundo", "Ctrl+Z hasta el primero");
        // BORRAR el target y el pole (objetos) y deshacerlo: por serial, con el puntero Y el nombre
        W3dConstraint* ik = a->bones[shin].constraints.list[0];
        Empty* et = W3dBCT::Emp("IKTarget", Vector3(0.3f, 0.5f, 0.2f));
        Empty* ep = W3dBCT::Emp("IKPole", Vector3(0, 1, 3));
        W3dBCT::Tgt(ik, et, NULL); W3dBCT::Pole(ik, ep, NULL);
        DtDelete(ep);
        DtDelete(et);
        ik = a->bones[shin].constraints.list[0];
        W3dBCT::Check(ok, ik->sourceObj == NULL && ik->sourceName.empty() && ik->poleObj == NULL && ik->poleName.empty(), "consboneundo", "borrar target y pole los suelta (puntero y nombre)");
        // en el medio, otro paso de constraints de hueso (el stack se COPIA y vuelve: el serial tiene que sobrevivir)
        UndoBoneConstraintAdd(a, hip, W3dConstraintType::DampedTrack);
        UndoUndo();
        UndoUndo();   // vuelve 'IKTarget'
        ik = a->bones[shin].constraints.list[0];
        Object* et2 = W3dBCT::FindObj("IKTarget");
        W3dBCT::Check(ok, et2 && ik->sourceObj == et2 && ik->sourceName == "IKTarget", "consboneundo", "Ctrl+Z del borrado del target: vuelve al constraint correcto");
        UndoUndo();   // vuelve 'IKPole'
        Object* ep2 = W3dBCT::FindObj("IKPole");
        ik = a->bones[shin].constraints.list[0];
        W3dBCT::Check(ok, ep2 && ik->poleObj == ep2 && ik->poleName == "IKPole", "consboneundo", "Ctrl+Z del borrado del pole: vuelve el POLE (no el target)");
        W3dBCT::Eval(a);
        W3dBCT::Check(ok, W3dBCT::D(a->bones[shin].poseTail, et2 ? et2->pos : Vector3(0, 0, 0)) < 1e-3f, "consboneundo", "y el IK vuelve a llegar");
        UndoClear();
        RestartScene();
        if (!ok) { err = "consboneundo: el undo de los constraints de hueso no cumple"; return false; }
        printf("      [consboneundo] OK\n");
        return true;
    }

    if (cmd == "consbonebake") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        int hip, shin, tgt, pole;
        Armature* a = W3dBCT::Leg(hip, shin, tgt, pole, Vector3(0.4f, 0.4f, 0.3f));
        CreateAnimation(a);
        SkeletalAnimation* clip = a->animations[a->activeAnim];
        clip->startFrame = 1; clip->endFrame = 10;
        // el target ANIMADO (curva en el clip): el IK sigue un recorrido
        { BoneTrack& tr = clip->TrackOf(tgt);
          SetKeyCurve(tr.PropertyOf(AnimPosition, AnimX), 1, 0.4f);  SetKeyCurve(tr.PropertyOf(AnimPosition, AnimX), 10, -0.5f);
          SetKeyCurve(tr.PropertyOf(AnimPosition, AnimY), 1, 0.4f);  SetKeyCurve(tr.PropertyOf(AnimPosition, AnimY), 10, 0.8f);
          SetKeyCurve(tr.PropertyOf(AnimPosition, AnimZ), 1, 0.3f);  SetKeyCurve(tr.PropertyOf(AnimPosition, AnimZ), 10, 0.6f); }
        W3dConstraint* ik = W3dBCT::Add(a, shin, W3dConstraintType::IK);
        W3dBCT::Tgt(ik, a, "ik"); W3dBCT::Pole(ik, a, "pole"); ik->chainLength = 2;
        const unsigned ikSerial = ik->serial.v;
        W3dConstraint* scale = W3dBCT::Add(a, shin, W3dConstraintType::LimitScale);
        scale->useMax[0] = true;
        scale->vmax.x = 2.0f;
        const unsigned scaleSerial = scale->serial.v;
        W3dConstraint* limit = W3dBCT::Add(a, tgt, W3dConstraintType::LimitLocation);
        limit->useMax[1] = true;
        limit->vmax.y = 0.7f;
        const unsigned limitSerial = limit->serial.v;
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm;
        ActiveAnimKind = 1; ActiveAnimArm = a;
        const int fr[3] = { 1, 5, 10 };
        Vector3 tipC[3], kneeC[3];
        for (int k = 0; k < 3; k++) { CurrentFrame = fr[k]; W3dBCT::Eval(a); tipC[k] = a->bones[shin].poseTail; kneeC[k] = a->bones[shin].poseHead; }
        LayoutModePick(PoseMode);
        Properties* pr = W3dConstraintPanel::Open();
        W3dConstraintPanel::Stop(pr, a, 7);
        a->activeBone = shin;
        a->bones[shin].select = true;
        a->SetActiveBoneConstraint(0);
        pr->UpdateTabs();
        PropButton* bake = NULL;
        for (size_t i = 0; i < pr->GroupProperties.size(); ++i) {
            GroupPropertie* g = pr->GroupProperties[i];
            if (g->visible && g->name == T("Keyframes") && g->properties.size() == 1 &&
                g->properties[0]->GetType() == PropertyType::Button) bake = (PropButton*)g->properties[0];
        }
        if (bake) bake->action();
        W3dBCT::Check(ok, bake && a->bones[shin].constraints.size() == 1 &&
            a->bones[shin].constraints.list[0]->serial.v == scaleSerial &&
            a->bones[tgt].constraints.list[0]->serial.v == limitSerial,
            "consbonebake", "Keyframes hornea solo el IK y conserva los otros constraints");
        UndoUndo();
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 2 &&
            a->bones[shin].constraints.list[0]->serial.v == ikSerial && clip->tracks.size() == 1,
            "consbonebake", "Undo restaura el IK y sus curvas en un paso");
        UndoRedo();
        W3dBCT::Check(ok, a->bones[shin].constraints.size() == 1 && clip->tracks.size() > 1,
            "consbonebake", "Redo vuelve a quitar el IK y restaura las curvas nuevas");
        W3dConstraintPanel::Close(pr);
        float worst = 0.0f;
        for (int k = 0; k < 3; k++) {
            CurrentFrame = fr[k]; W3dBCT::Eval(a);
            const float d = W3dBCT::D(a->bones[shin].poseTail, tipC[k]) + W3dBCT::D(a->bones[shin].poseHead, kneeC[k]);
            if (d > worst) worst = d;
        }
        char m[120]; snprintf(m, sizeof m, "con las otras restricciones activas, preserva la pose (peor %.6f)", worst);
        W3dBCT::Check(ok, worst < 1e-3f, "consbonebake", m);
        // renombrar el hueso target: el subtarget del constraint lo sigue (el de otro hueso y el de un OBJETO)
        W3dConstraint* ct = W3dBCT::Add(a, hip, W3dConstraintType::CopyLocation); W3dBCT::Tgt(ct, a, "pole");
        Empty* e = W3dBCT::Emp("Colgado", Vector3(0, 0, 0));
        W3dConstraint* co = new W3dConstraint(W3dConstraintType::ChildOf); e->constraints.push_back(co); W3dBCT::Tgt(co, a, "pole");
        BoneRename(a, pole, "rodilla");
        W3dBCT::Check(ok, ct->bone == "rodilla" && co->bone == "rodilla", "consbonebake", "renombrar el hueso arrastra el subtarget de los constraints");

        Armature* stacked = W3dBCT::Arm("Stacked");
        const int root = W3dBCT::Bone(stacked, "root", -1, Vector3(0, 0, 0), Vector3(0, 1, 0));
        PrepareAuthoredSkin(stacked);
        CreateAnimation(stacked);
        W3dConstraint* first = W3dBCT::Add(stacked, root, W3dConstraintType::CopyLocation);
        W3dConstraint* last = W3dBCT::Add(stacked, root, W3dConstraintType::CopyLocation);
        W3dBCT::Tgt(first, W3dBCT::Emp("FirstTarget", Vector3(1, 0, 0)), NULL);
        W3dBCT::Tgt(last, W3dBCT::Emp("LastTarget", Vector3(2, 0, 0)), NULL);
        last->influence = 50.0f;
        ActiveAnimArm = stacked;
        CurrentFrame = 1;
        const int rejected = W3dBakeBoneConstraint(stacked, root, 1);
        W3dBCT::Check(ok, rejected == -2 && stacked->bones[root].constraints.size() == 2 &&
            stacked->animations[0]->tracks.empty(), "consbonebake", "un override incompatible conserva restricciones y curvas");
        first->influence = 50.0f;
        W3dBCT::Eval(stacked);
        const Vector3 expected = stacked->bones[root].poseHead;
        const int baked = W3dBakeBoneConstraint(stacked, root, 1);
        W3dBCT::Eval(stacked);
        W3dBCT::Check(ok, baked == 1 && stacked->bones[root].constraints.size() == 1 &&
            stacked->bones[root].constraints.list[0] == first &&
            W3dBCT::D(expected, stacked->bones[root].poseHead) < 1e-3f,
            "consbonebake", "dos influencias en el mismo eje permiten hornear la segunda y mantener la primera");
        UndoClear();
        RestartScene();
        if (!ok) { err = "consbonebake: el horneado o el rename no cumplen"; return false; }
        printf("      [consbonebake] OK\n");
        return true;
    }

    // ---- consbonetab: la PESTANIA 7 en POSE MODE muestra el stack del HUESO activo (lista modo 19), con
    //      "Target" en vez de "Source", sin "Show in Edit Mode", con el desplegable del hueso del target; y al
    //      volver a Object Mode vuelve a ser el stack del OBJETO ----
    if (cmd == "consbonetab") {
        bool ok = true;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        UndoClear();
        int hip, shin, tgt, pole;
        Armature* a = W3dBCT::Leg(hip, shin, tgt, pole, Vector3(0.4f, 0.4f, 0.3f));
        UndoConstraintAdd(a, W3dConstraintType::CopyLocation);   // uno del OBJETO, para distinguir las listas
        Properties* pr = new Properties();
        PropsActive = pr;
        pr->Resize(300, 700);
        DeselectAll(); ObjSelects.clear(); a->Select(); ObjSelects.push_back(a); ActiveObj = a;
        InteractionMode = PoseMode; a->activeBone = shin;
        pr->activeTab = 7; pr->UpdateTabs();
        W3dBCT::Check(ok, pr->propListConstraints->mode == 19 && pr->propListConstraints->ListCount() == 0 &&
                          pr->propConstraints->visible && pr->propConstraints->name == T("Bone Constraints") &&
                          !pr->propConstraintProps->visible,
                      "consbonetab", "Pose Mode: la lista es la del hueso (vacia) y la 2da tarjeta no esta");
        UndoBoneConstraintAdd(a, shin, W3dConstraintType::IK);
        pr->UpdateTabs();
        W3dBCT::Check(ok, pr->propListConstraints->ListCount() == 1 && pr->propListConstraints->ListName(0) == "IK" &&
                          pr->propConstraintProps->visible && pr->propConstraintProps->name == "IK" &&
                          pr->propConstraintSource->name == T("Target") && !pr->propConstraintSource->hidden &&
                          !pr->propConstraintBone->hidden && pr->propConstraintShowEdit->value == NULL &&
                          pr->propConstraintInfluence->value == &a->bones[shin].constraints.list[0]->influence,
                      "consbonetab", "Add IK: la lista lo muestra, la tarjeta lo bindea (Target + Bone, sin Show in Edit Mode)");
        a->activeBone = hip; pr->UpdateTabs();
        W3dBCT::Check(ok, pr->propListConstraints->ListCount() == 0 && !pr->propConstraintProps->visible,
                      "consbonetab", "otro hueso activo: su stack (vacio)");
        InteractionMode = ObjectMode; pr->UpdateTabs();
        W3dBCT::Check(ok, pr->propListConstraints->mode == 11 && pr->propListConstraints->ListCount() == 1 &&
                          pr->propListConstraints->ListName(0) == "Copy Location" && pr->propConstraints->name == T("Constraints"),
                      "consbonetab", "Object Mode: vuelve el stack del OBJETO");
        W3dBCT::Check(ok, TestBoneConstraintList(pr, a, shin, hip, tgt, pole), "consbonetab",
                      "botones laterales, portapapeles, clonado a varios huesos y deshacer");
        delete pr;
        DeselectAll(); ObjSelects.clear(); ActiveObj = NULL;
        UndoClear();
        RestartScene();
        if (!ok) { err = "consbonetab: la pestania de constraints en Pose Mode no cumple"; return false; }
        printf("      [consbonetab] OK\n");
        return true;
    }

    // ---- consboneui <tipo> : arma la pierna con un constraint de hueso del tipo pedido (ik | trackTo |
    //      copyTransforms | limitRotation | stretchTo ...), la deja en POSE MODE con la canilla activa y el
    //      panel de propiedades en la pestania 7. Es para MIRAR la tarjeta con un 'uishot' despues ----
    if (cmd == "consboneui") {
        std::string ty; ss >> ty;
        extern void RestartScene();
        RestartScene();
        InteractionMode = ObjectMode; state = editNavigation; PlayAnimation = false;
        int hip, shin, tgt, pole;
        Armature* a = W3dBCT::Leg(hip, shin, tgt, pole, Vector3(0.4f, 0.4f, 0.3f));
        int type = W3dConstraintType::IK;
        for (int t = 0; t < W3dConstraintType::Count; t++)
            if (ty == W3dConstraintTypeName(t) || (ty == "ik" && t == W3dConstraintType::IK)) type = t;
        { static const char* const js[] = { "copyLocation", "copyRotation", "billboard", "childOf", "copyScale", "copyTransforms",
              "trackTo", "dampedTrack", "lockedTrack", "stretchTo", "limitLocation", "limitRotation", "limitScale",
              "limitDistance", "maintainVolume", "floor", "transformation", "pivot", "followPath", "clampTo", "ik" };
          for (int t = 0; t < W3dConstraintType::Count; t++) if (ty == js[t]) type = t; }
        UndoBoneConstraintAdd(a, shin, type);
        W3dConstraint* c = a->bones[shin].constraints.list.empty() ? NULL : a->bones[shin].constraints.list[0];
        if (c) { c->bone = "ik"; if (type == W3dConstraintType::IK) { W3dBCT::Pole(c, a, "pole"); c->chainLength = 2; } }
        DeselectAll(); ObjSelects.clear(); a->Select(); ObjSelects.push_back(a); ActiveObj = a;
        InteractionMode = PoseMode; a->activeBone = shin; a->bones[shin].select = true;
        if (ScriptProps()) { PropsActive->activeTab = 7; PropsActive->UpdateTabs(); }
        return true;
    }

    handled = false;
    return false;
}
