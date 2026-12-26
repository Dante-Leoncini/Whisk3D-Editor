// ============================================================================
//  PropsShapeKeys.cpp — tarjeta "Edit Shape Keys": agregar, duplicar, renombrar
//  y borrar formas. Al renombrar/borrar se actualizan los binds VRM y las curvas
//  AnimShape, que apuntan a la forma por nombre o por indice.
// ============================================================================
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/Notifications.h"
#include "objects/Mesh.h"
#include "objects/Armature.h"
#include "animation/Animation.h"
#include "animation/W3dVrm.h"
#include "io/W3dMesh.h"
#include "io/W3dMeshBin.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include "variables.h"
#include <cmath>
#include <map>
#include <cstdio>

// definida en io/W3dMesh.cpp (la cabecera no la declara)
void W3dMeshJoinByPosition(Mesh* m);
extern bool LayoutToggleEditMode();   // LayoutInput.cpp

namespace {

// las filas van aca y no en Properties.h: agregar la tarjeta no recompila medio editor
struct Rows {
    GroupPropertie* card;
    GroupPropertie* rig;    // "Groups from bones"
    PropButton* pick;
    PropText* name;
    PropButtonRow* make;
    PropButtonRow* more;
    PropButtonRow* edit;    // "Edit shape"
    PropButtonRow* done;    // "Apply" / "Cancel"
    const Mesh* mesh;    // malla mostrada
    int sel, shown;      // forma elegida / la que esta en el campo nombre
    int layout;
    std::string last;    // ultimo texto visto en el campo
};
std::map<Properties*, Rows> gRows;
PopupMenu* gMenu = NULL;

Mesh* ActiveMesh() {
    return (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
}
Rows* Current() {
    std::map<Properties*, Rows>::iterator it = gRows.find(PropsActive);
    return it == gRows.end() ? NULL : &it->second;
}

// deja la malla lista para tener formas: datos de edicion leidos e identidad de puntos
// (las mallas nativas no traen vertCtrlPoint y sin el las formas no se aplican)
bool Prepare(Mesh* m) {
    if (!m || m->vertexSize <= 0) return false;
    if (!m->pendingEdit.empty() && !W3dMeshBinMaterializeEdit(m)) return false;
    const size_t n = (size_t)m->vertexSize;
    if (m->vertCtrlPoint.size() != n) {
        if (m->posRep.size() != n) {
            m->posRep.resize(n);
            for (size_t i = 0; i < n; i++) m->posRep[i] = (int)i;
            W3dMeshJoinByPosition(m);   // une costuras (solo actua sin grupos ni formas)
        }
        m->vertCtrlPoint = m->posRep;
    }
    return true;
}

// el guardado solo publica mallas que "cambiaron" y de las formas mira nada mas que la
// cantidad: se despega la capa de posiciones para que compare el contenido entero
void Changed(Mesh* m) {
    m->UninstantiateData(W3DMD_POS);
    m->shapeWeights.resize(m->shapeKeys.size(), 0.0f);
    m->shapeSerial++;
    m->skinIncOk = false;
    g_redraw = true;
    PropsLayoutDirty();
}

std::string FreeName(const Mesh* m, const std::string& base) {
    std::string s = base;
    for (int n = 2;; n++) {
        bool used = false;
        for (size_t k = 0; k < m->shapeKeys.size(); k++) if (m->shapeKeys[k].name == s) used = true;
        if (!used) return s;
        char b[16];
        snprintf(b, sizeof(b), "_%d", n);
        s = base + b;
    }
}

// newName = NULL: se borro la forma k
void FixBinds(Object* o, const std::string& mesh, int k, const std::string& oldName, const std::string* newName) {
    if (!o) return;
    for (size_t c = 0; c < o->Childrens.size(); c++) FixBinds(o->Childrens[c], mesh, k, oldName, newName);
    if (o->getType() != ObjectType::armature || !W3dVrmOf((Armature*)o)) return;
    W3dVrmData d;
    W3dVrmTake((Armature*)o, d);
    bool changed = false;
    for (size_t e = 0; e < d.exprs.size(); e++) {
        std::vector<W3dVrmBind>& binds = d.exprs[e].binds;
        for (size_t i = binds.size(); i-- > 0; ) {
            W3dVrmBind& b = binds[i];
            if (b.mesh != mesh) continue;
            const bool hit = b.shape.empty() ? b.shapeIndex == k : b.shape == oldName;
            if (hit && newName) { b.shape = *newName; b.shapeIndex = k; changed = true; }
            else if (hit) { binds.erase(binds.begin() + i); changed = true; }
            else if (!newName && b.shapeIndex > k) { b.shapeIndex--; changed = true; }
        }
    }
    if (changed) W3dVrmPut((Armature*)o, d);
}

// borra la curva de la forma k y corre los indices de las siguientes
void FixCurves(std::vector<AnimationObject>& list, const Mesh* m, int k) {
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].obj != (const Object*)m) continue;
        std::vector<AnimProperty>& p = list[i].Properties;
        for (size_t c = p.size(); c-- > 0; ) {
            if (p[c].Property != AnimShape) continue;
            if (p[c].component == k) p.erase(p.begin() + c);
            else if (p[c].component > k) p[c].component--;
        }
    }
}

void Append(Mesh* m, const W3dShapeKey& sk) {
    m->shapeKeys.push_back(sk);
    Changed(m);
    Rows* r = Current();
    if (r) { r->sel = (int)m->shapeKeys.size() - 1; r->shown = -1; }
}

void ActionAdd() {
    Mesh* m = ActiveMesh();
    if (!Prepare(m)) return;
    W3dShapeKey sk;
    sk.name = FreeName(m, "Key");
    // un punto sin desplazamiento: una forma vacia tambien se tiene que guardar
    sk.idx.push_back(m->vertCtrlPoint[0]);
    sk.d.resize(3, 0.0f);
    Append(m, sk);
}

void ActionFromMix() {
    Mesh* m = ActiveMesh();
    if (!Prepare(m)) return;
    std::map<int, Vector3> sum;
    for (size_t k = 0; k < m->shapeKeys.size() && k < m->shapeWeights.size(); k++) {
        const W3dShapeKey& s = m->shapeKeys[k];
        const float w = m->shapeWeights[k];
        if (w == 0.0f) continue;
        for (size_t j = 0; j < s.idx.size() && j * 3 + 2 < s.d.size(); j++) {
            std::map<int, Vector3>::iterator it = sum.find(s.idx[j]);
            if (it == sum.end()) it = sum.insert(std::make_pair(s.idx[j], Vector3(0, 0, 0))).first;
            it->second.x += w * s.d[j * 3];
            it->second.y += w * s.d[j * 3 + 1];
            it->second.z += w * s.d[j * 3 + 2];
        }
    }
    if (sum.empty()) { Notify(std::string(T("Move a shape slider first")), true); return; }
    W3dShapeKey sk;
    sk.name = FreeName(m, "Mix");
    for (std::map<int, Vector3>::const_iterator it = sum.begin(); it != sum.end(); ++it) {
        sk.idx.push_back(it->first);
        sk.d.push_back(it->second.x); sk.d.push_back(it->second.y); sk.d.push_back(it->second.z);
    }
    Append(m, sk);
}

// formas vacias para VTuber y sus expresiones VRM. Repetirlo solo completa lo que falta
void ActionVTuberSet() {
    Mesh* m = ActiveMesh();
    if (!Prepare(m)) return;
    static const char* const kSet[][2] = {   // {VRM 1.0 (y nombre de la forma), preset 0.x}
        { "aa", "a" }, { "ih", "i" }, { "ou", "u" }, { "ee", "e" }, { "oh", "o" },
        { "blink", "blink" }, { "blinkLeft", "blink_l" }, { "blinkRight", "blink_r" },
        { "happy", "joy" }, { "angry", "angry" }, { "sad", "sorrow" }, { "relaxed", "fun" },
        { "surprised", "unknown" } };   // 0.x no tiene preset de sorpresa
    Armature* a = m->skinArmature ? (Armature*)m->skinArmature : NULL;
    W3dVrmData d;
    if (a) {
        W3dVrmTake(a, d);
        if (d.spec == 0) d.spec = 2;
    }
    const bool v0 = (d.spec == 1);
    for (size_t i = 0; i < sizeof(kSet) / sizeof(kSet[0]); i++) {
        const std::string name = kSet[i][0];
        size_t k = 0;
        while (k < m->shapeKeys.size() && m->shapeKeys[k].name != name) k++;
        if (k == m->shapeKeys.size()) {
            W3dShapeKey sk;
            sk.name = name;
            sk.idx.push_back(m->vertCtrlPoint[0]);   // ver ActionAdd
            sk.d.resize(3, 0.0f);
            m->shapeKeys.push_back(sk);
        }
        if (!a) continue;
        const std::string preset = kSet[i][v0 ? 1 : 0];
        const bool custom = (preset == "unknown");
        size_t e = 0;
        while (e < d.exprs.size() && !(custom ? d.exprs[e].name == name : d.exprs[e].preset == preset)) e++;
        if (e == d.exprs.size()) {
            W3dVrmExpr x;
            x.preset = preset;
            x.name = custom ? name : preset;
            x.isPreset = !custom;
            d.exprs.push_back(x);
        }
        // bind solo si la expresion todavia no mueve nada de esta malla
        bool bound = false;
        for (size_t b = 0; b < d.exprs[e].binds.size(); b++) if (d.exprs[e].binds[b].mesh == m->name) bound = true;
        if (!bound) {
            W3dVrmBind b;
            b.mesh = m->name;
            b.shape = name;
            b.shapeIndex = (int)k;
            b.weight = 1.0f;
            d.exprs[e].binds.push_back(b);
        }
    }
    if (a) W3dVrmPut(a, d);
    else Notify(std::string(T("Shapes created. Link an armature and press again for expressions")), false);
    Changed(m);
}

void ActionDuplicate() {
    Mesh* m = ActiveMesh();
    Rows* r = Current();
    if (!r || !Prepare(m) || r->sel < 0 || r->sel >= (int)m->shapeKeys.size()) return;
    W3dShapeKey sk = m->shapeKeys[(size_t)r->sel];
    sk.name = FreeName(m, sk.name);
    Append(m, sk);
}

void ActionRemove() {
    Mesh* m = ActiveMesh();
    Rows* r = Current();
    if (!r || !Prepare(m) || r->sel < 0 || r->sel >= (int)m->shapeKeys.size()) return;
    const int k = r->sel;
    const std::string old = m->shapeKeys[(size_t)k].name;
    FixBinds(SceneCollection, m->name, k, old, NULL);
    FixCurves(AnimationObjects, m, k);
    for (size_t i = 0; i < SceneAnimations.size(); i++)
        if (SceneAnimations[i]) FixCurves(SceneAnimations[i]->objects, m, k);
    m->shapeKeys.erase(m->shapeKeys.begin() + k);
    if (k < (int)m->shapeWeights.size()) m->shapeWeights.erase(m->shapeWeights.begin() + k);
    r->shown = -1;
    Changed(m);
}

void Picked(int id) {
    Rows* r = Current();
    if (r) { r->sel = id; r->shown = -1; g_redraw = true; }
}

void OpenPick() {
    Mesh* m = ActiveMesh();
    Rows* r = Current();
    if (!m || !r) return;
    if (!gMenu) { gMenu = new PopupMenu(); gMenu->action = Picked; }
    gMenu->Clear();
    for (int k = 0; k < (int)m->shapeKeys.size(); k++)
        gMenu->Add(m->shapeKeys[(size_t)k].name, k, (int)IconType::list)->green = (k == r->sel);
    PropsOpenMenuUnderButton(gMenu, r->pick->button);
}

// ---- edicion de la geometria de una forma ----
// La forma se SUMA a vertex[] y se edita con las herramientas de siempre; al aplicar,
// la diferencia contra la base pasa a la forma y la base vuelve. Una sesion a la vez.
struct Session {
    Mesh* mesh;
    int key;
    std::vector<float> base, weights;
    std::vector<GLbyte> normals;
    std::vector<int> ctrl;     // si cambia la topologia, no se puede aplicar
    Session() : mesh(NULL), key(-1) {}
} gEdit;

bool InScene(const Object* o, const Object* target) {
    if (!o) return false;
    for (size_t i = 0; i < o->Childrens.size(); i++)
        if (o->Childrens[i] == target || InScene(o->Childrens[i], target)) return true;
    return false;
}
bool SameTopology() {
    return (size_t)gEdit.mesh->vertexSize * 3 == gEdit.base.size() && gEdit.mesh->vertCtrlPoint == gEdit.ctrl;
}
void Regenerate(Mesh* m) {
    m->ComputeBorders(true, m->posRep.size() != (size_t)m->vertexSize);
    m->skinIncOk = false;
    g_redraw = true;
    PropsLayoutDirty();
}
// devuelve la base y los pesos, y cierra la sesion (con la misma topologia)
void Restore() {
    Mesh* m = gEdit.mesh;
    m->UninstantiateData(W3DMD_POS | W3DMD_NOR);
    for (size_t i = 0; i < gEdit.base.size(); i++) m->vertex[i] = gEdit.base[i];
    if (m->normals) for (size_t i = 0; i < gEdit.normals.size(); i++) m->normals[i] = gEdit.normals[i];
    for (size_t k = 0; k < gEdit.weights.size() && k < m->shapeKeys.size(); k++) m->SetShapeWeight((int)k, gEdit.weights[k]);
    gEdit.mesh = NULL;
    Regenerate(m);
}

void ActionEdit() {
    Mesh* m = ActiveMesh();
    Rows* r = Current();
    if (gEdit.mesh || !r || !m || r->sel < 0 || r->sel >= (int)m->shapeKeys.size()) return;
    if (InteractionMode == EditMode) LayoutToggleEditMode();
    if (!Prepare(m)) return;
    m->UninstantiateData(W3DMD_POS | W3DMD_NOR);
    const size_t n = (size_t)m->vertexSize;
    gEdit.mesh = m;
    gEdit.key = r->sel;
    gEdit.base.assign(m->vertex, m->vertex + n * 3);
    if (m->normals) gEdit.normals.assign(m->normals, m->normals + n * 3);
    else gEdit.normals.clear();
    gEdit.ctrl = m->vertCtrlPoint;
    gEdit.weights = m->shapeWeights;
    for (size_t k = 0; k < m->shapeKeys.size(); k++) m->SetShapeWeight((int)k, 0.0f);
    const W3dShapeKey& s = m->shapeKeys[(size_t)r->sel];
    std::map<int, size_t> at;   // control point -> posicion en la forma
    for (size_t j = 0; j < s.idx.size() && j * 3 + 2 < s.d.size(); j++) at[s.idx[j]] = j;
    for (size_t i = 0; i < n; i++) {
        std::map<int, size_t>::const_iterator it = at.find(m->vertCtrlPoint[i]);
        if (it != at.end()) for (int c = 0; c < 3; c++) m->vertex[i * 3 + c] += s.d[it->second * 3 + c];
    }
    Regenerate(m);
    Notify(std::string(T("Edit the mesh, then press Apply. Do not save yet")), false);
}

void ActionApply() {
    if (!gEdit.mesh) return;
    if (InteractionMode == EditMode) LayoutToggleEditMode();   // confirma la edicion
    Mesh* m = gEdit.mesh;
    if (!SameTopology()) { Notify(std::string(T("Vertices changed: undo that first")), true); return; }
    std::map<int, std::pair<float, size_t> > moved;   // control point -> (movimiento, render-vert)
    for (size_t i = 0; i < (size_t)m->vertexSize; i++) {
        float len = 0.0f;
        for (int c = 0; c < 3; c++) len += std::fabs(m->vertex[i * 3 + c] - gEdit.base[i * 3 + c]);
        if (len < 1e-6f) continue;
        std::pair<float, size_t>& best = moved[gEdit.ctrl[i]];
        if (len > best.first) best = std::make_pair(len, i);
    }
    W3dShapeKey& s = m->shapeKeys[(size_t)gEdit.key];
    s.idx.clear();
    s.d.clear();
    for (std::map<int, std::pair<float, size_t> >::const_iterator it = moved.begin(); it != moved.end(); ++it) {
        const size_t i = it->second.second;
        s.idx.push_back(it->first);
        for (int c = 0; c < 3; c++) s.d.push_back(m->vertex[i * 3 + c] - gEdit.base[i * 3 + c]);
    }
    if (s.idx.empty()) { s.idx.push_back(gEdit.ctrl[0]); s.d.resize(3, 0.0f); }
    Restore();
    Changed(m);
}

void ActionCancel() {
    if (!gEdit.mesh) return;
    if (InteractionMode == EditMode) LayoutToggleEditMode();
    if (SameTopology()) { Restore(); return; }
    gEdit.mesh = NULL;
    Notify(std::string(T("Vertices changed: the mesh was left as it is")), true);
    g_redraw = true;
}

// ---- rigging: un grupo de vertices por hueso (el skinning liga grupo y hueso por NOMBRE) ----
Armature* FindArmature(Object* o) {
    if (!o) return NULL;
    for (size_t i = 0; i < o->Childrens.size(); i++) {
        if (o->Childrens[i]->getType() == ObjectType::armature) return (Armature*)o->Childrens[i];
        Armature* a = FindArmature(o->Childrens[i]);
        if (a) return a;
    }
    return NULL;
}
void ActionGroupsFromBones() {
    Mesh* m = ActiveMesh();
    if (!m) return;
    // el del modificador Armature; sin el, el primero de la escena
    Armature* a = m->skinArmature ? (Armature*)m->skinArmature : FindArmature(SceneCollection);
    if (!a) { Notify(std::string(T("There is no armature")), true); return; }
    if (!Prepare(m)) return;
    int added = 0;
    for (size_t b = 0; b < a->bones.size(); b++) {
        bool exists = false;
        for (size_t g = 0; g < m->vertexGroups.size(); g++)
            if (m->vertexGroups[g]->name == a->bones[b].name) exists = true;
        if (exists) continue;
        m->vertexGroups.push_back(new VertexGroup(a->bones[b].name));
        added++;
    }
    m->skinIncOk = false;
    g_redraw = true;
    PropsLayoutDirty();
    char num[16];
    snprintf(num, sizeof(num), "%d ", added);
    Notify(std::string(num) + T("vertex groups created"), false);
}

} // namespace

void PropsShapeKeysBuild(Properties* p) {
    Rows r;
    r.card = new GroupPropertie(T("Edit Shape Keys"));
    r.card->icon = (int)IconType::mesh;
    r.card->visible = false;
    r.pick = new PropButton(T("Shape"));
    r.pick->withLabel = true;
    r.pick->inColumn = true;
    r.pick->button->dropdown = true;
    r.pick->action = OpenPick;
    r.name = new PropText(T("Name"), "");
    r.make = new PropButtonRow();
    r.make->Add(T("Add"), ActionAdd);
    r.make->Add(T("From mix"), ActionFromMix);
    r.make->Add(T("VTuber"), ActionVTuberSet);
    r.more = new PropButtonRow();
    r.more->Add(T("Duplicate"), ActionDuplicate);
    r.more->Add(T("Remove"), ActionRemove);
    r.edit = new PropButtonRow();
    r.edit->Add(T("Edit shape"), ActionEdit);
    r.done = new PropButtonRow();
    r.done->Add(T("Apply"), ActionApply);
    r.done->Add(T("Cancel"), ActionCancel);
    r.card->properties.push_back(r.pick);
    r.card->properties.push_back(r.name);
    r.card->properties.push_back(r.edit);
    r.card->properties.push_back(r.done);
    r.card->properties.push_back(r.make);
    r.card->properties.push_back(r.more);
    r.mesh = NULL;
    r.sel = 0;
    r.shown = -1;
    r.layout = -1;
    p->GroupProperties.push_back(r.card);
    r.rig = new GroupPropertie(T("Rigging"));
    r.rig->icon = (int)IconType::armature;
    r.rig->visible = false;
    PropButton* groups = new PropButton(T("Groups from bones"));
    groups->action = ActionGroupsFromBones;
    r.rig->properties.push_back(groups);
    p->GroupProperties.push_back(r.rig);
    gRows[p] = r;
}

void PropsShapeKeysUpdate(Properties* p, bool visible) {
    std::map<Properties*, Rows>::iterator it = gRows.find(p);
    if (it == gRows.end()) return;
    Rows& r = it->second;
    // sesion de edicion: la malla puede haberse borrado; y los deslizadores no deben sumar encima
    if (gEdit.mesh && !InScene(SceneCollection, gEdit.mesh)) gEdit.mesh = NULL;
    if (gEdit.mesh)
        for (size_t k = 0; k < gEdit.mesh->shapeWeights.size(); k++)
            if (gEdit.mesh->shapeWeights[k] != 0.0f) gEdit.mesh->SetShapeWeight((int)k, 0.0f);
    const bool editing = gEdit.mesh != NULL;
    Mesh* m = visible ? ActiveMesh() : NULL;
    r.card->visible = (m != NULL);
    r.rig->visible = (m != NULL);
    if (m != r.mesh) { r.mesh = m; r.sel = 0; r.shown = -1; r.layout = -1; }
    if (!m) return;
    const int n = (int)m->shapeKeys.size();
    if (r.sel >= n) r.sel = n - 1;
    if (r.sel < 0) r.sel = 0;
    r.pick->hidden = r.name->hidden = (n == 0 || editing);
    for (size_t i = 0; i < r.make->buttons.size(); i++) r.make->buttons[i]->visible = !editing;
    for (size_t i = 0; i < r.edit->buttons.size(); i++) r.edit->buttons[i]->visible = (n > 0 && !editing);
    for (size_t i = 0; i < r.done->buttons.size(); i++) r.done->buttons[i]->visible = editing;
    // una PropButtonRow no tiene 'hidden': sin botones visibles no ocupa lugar
    for (size_t i = 0; i < r.more->buttons.size(); i++) r.more->buttons[i]->visible = (n > 0 && !editing);
    if (n) {
        const std::string now = m->shapeKeys[(size_t)r.sel].name;
        r.pick->button->text = now;
        if (!editing && r.shown == r.sel && TextFieldLive(&r.name->field)) {
            const std::string typed = r.name->field.text;
            if (typed != r.last) {
                r.last = typed;
                // nombre vacio o repetido (a medio escribir): no se aplica
                if (!typed.empty() && FreeName(m, typed) == typed && Prepare(m)) {
                    FixBinds(SceneCollection, m->name, r.sel, now, &typed);
                    m->shapeKeys[(size_t)r.sel].name = typed;
                    Changed(m);
                }
            }
        } else {
            if (r.name->field.text != now) { r.name->field.SetText(now); g_redraw = true; }
            r.last = now;
            r.shown = r.sel;
        }
    }
    const int layout = (n > 0 ? 1 : 0) + (editing ? 2 : 0);
    if (layout != r.layout) { r.layout = layout; PropsLayoutDirty(); g_redraw = true; }
}
