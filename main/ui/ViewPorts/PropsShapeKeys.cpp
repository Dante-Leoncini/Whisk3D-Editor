// Mesh data properties for relative shape keys.
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/Notifications.h"
#include "objects/Mesh.h"
#include "objects/Armature.h"
#include "animation/Animation.h"
#include "animation/W3dVrm.h"
#include "animation/VertexAnimation.h"
#include "animation/W3dAnimSet.h"
#include <set>
#include "io/W3dMesh.h"
#include "io/W3dMeshBin.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include "variables.h"
#include "undo/Undo.h"
#include "io/PrefabsEditor.h"
#include "objects/MeshResource.h"
#include "objects/EditMesh.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <cstdio>

// definida en io/W3dMesh.cpp (la cabecera no la declara)
void W3dMeshJoinByPosition(Mesh* m);
extern void UpdateActiveEditMesh();
extern bool PropsNumberGestureActive(const PropertieBase*);
extern void PropsRenameShape(Mesh*, std::string (*)(const std::string&,std::string*), void (*)());

namespace {
class ShapeList : public PropListMeshParts {
public:
    ShapeList() : PropListMeshParts(T("Shape Keys")) { mode=20; minItems=1; }
    int FixedRows() const W3D_OVERRIDE { return 1; }
    int ListCount() const W3D_OVERRIDE { return mesh ? (int)mesh->shapeKeys.size()+1 : 0; }
    std::string ListName(int i) const W3D_OVERRIDE {
        if (!mesh || i<0 || i>=ListCount()) return "";
        return i ? mesh->shapeKeys[i-1].name : T("Original Shape");
    }
    void ListSelect(int i) W3D_OVERRIDE {
        if (i<0 || i>=ListCount()) return;
        selectIndex=i; mesh->activeShape=i-1;
        UpdateActiveEditMesh(); PropsLayoutDirty(); g_redraw=true;
    }
};

struct Rows {
    GroupPropertie *card,*rig;
    ShapeList* list;
    PropFloat *weight,*minimum,*maximum;
    PropBool* visible;
    PropButton *relative,*group;
    float w,lo,hi;
    bool show,details;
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
void CaptureShapes(Mesh*,bool bindings=false,bool topology=false);
bool Prepare(Mesh* m,bool record=false,bool bindings=false) {
    if (!m || W3dMeshReadOnly(m,true) || m->vertexSize <= 0) return false;
    if (!m->pendingEdit.empty() && !W3dMeshBinMaterializeEdit(m)) return false;
    const size_t n = (size_t)m->vertexSize;
    if (record) CaptureShapes(m,bindings,m->vertCtrlPoint.size()!=n);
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
void SettingsChanged(Mesh* m) {
    ++m->shapeSerial;
    m->skinIncOk=false;
    g_redraw=true;
    PropsLayoutDirty();
}
void Changed(Mesh* m) {
    m->UninstantiateData(W3DMD_POS);
    W3dMeshMarkEdited(m);
    m->shapeWeights.resize(m->shapeKeys.size(), 0.0f);
    SettingsChanged(m);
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

// Each animation channel addresses the shape by index. Move its address with the
// shape in every animation owner, including reusable hierarchy clips.
void RemapProperties(std::vector<AnimProperty>& props, int from, int to) {
    for (size_t j = props.size(); j-- > 0;) {
        AnimProperty& p = props[j];
        if (p.Property != AnimShape) continue;
        if (to < 0) {
            if (p.component == from) props.erase(props.begin() + j);
            else if (p.component > from) --p.component;
        } else if (p.component == from) p.component = to;
        else if (p.component == to) p.component = from;
    }
}
void RemapScene(std::vector<AnimationObject>& objects, Mesh* m, int from, int to) {
    for (size_t i = 0; i < objects.size(); ++i)
        if (objects[i].obj == m) RemapProperties(objects[i].Properties, from, to);
}
void RemapAnimation(Mesh* m, int from, int to) {
    RemapScene(AnimationObjects, m, from, to);
    for (size_t i = 0; i < SceneAnimations.size(); ++i)
        if (SceneAnimations[i]) RemapScene(SceneAnimations[i]->objects, m, from, to);
    for (size_t i=0; i<m->animations.size(); ++i)
        if (m->animations[i]) RemapProperties(m->animations[i]->curves, from, to);
    std::set<W3dHierTrack*> changed;
    for (Object* root=m; root; root=root->Parent) {
        W3dAnimSet* set=W3dHierAnimSet(root);
        if (!set) continue;
        const std::string path=W3dHierPath(root,m);
        for (size_t i=0; i<set->data.hierarchies.size(); ++i) {
            W3dClipHier* clip=set->data.hierarchies[i];
            if (!clip) continue;
            for (size_t j=0; j<clip->tracks.size(); ++j) {
                W3dHierTrack& track=clip->tracks[j];
                if (track.path != path || !changed.insert(&track).second) continue;
                RemapProperties(track.props,from,to);
                ++clip->version;
            }
        }
    }
}

// Store only morph data. Re-resolve animation owners when applying history: timeline
// vectors can move after a project save, switching scenes, or editing another key.
struct ShapeHistory {
    Mesh* mesh;
    int active;
    std::vector<W3dShapeKey> keys;
    std::vector<float> weights;
    bool bindings, topology;
    std::vector<int> points, representatives;
    std::map<const void*,std::vector<AnimProperty> > tracks;
    std::map<Armature*,W3dVrmData> rigs;
    explicit ShapeHistory(Mesh* m,bool related) : mesh(m),active(m->activeShape),keys(m->shapeKeys),weights(m->shapeWeights),bindings(related) {}
    void Track(const void* owner,std::vector<AnimProperty>& props,bool restoring) {
        if (!restoring) tracks[owner]=props;
        else if (tracks.count(owner)) props.swap(tracks[owner]);
    }
    void Bindings(bool restoring) {
        if (!bindings) return;
        for (size_t i=0;i<SceneAnimations.size();++i) if (SceneAnimations[i]) {
            std::vector<AnimationObject>& objects=(int)i==ActiveSceneAnim ? AnimationObjects : SceneAnimations[i]->objects;
            for (AnimationObject& obj:objects) if (obj.obj==mesh) {
                Track(SceneAnimations[i],obj.Properties,restoring); obj.UpdateFirstLastFrame();
            }
        }
        for (auto clip:mesh->animations) if (clip) Track(clip,clip->curves,restoring);
        for (Object* obj=mesh;obj;obj=obj->Parent) {
            W3dAnimSet* set=W3dHierAnimSet(obj);
            if (!set) continue;
            const std::string path=W3dHierPath(obj,mesh);
            for (auto clip:set->data.hierarchies) if (clip)
                for (auto& track:clip->tracks) if (track.path==path) {
                    Track(clip,track.props,restoring); if (restoring) ++clip->version;
                }
        }
    }
    void Rigs(Object* obj,bool restoring) {
        if (!bindings || !obj) return;
        if (obj->getType()==ObjectType::armature) {
            Armature* arm=(Armature*)obj;
            if (!restoring && (W3dVrmOf(arm) || arm==mesh->skinArmature)) W3dVrmTake(arm,rigs[arm]);
            if (restoring && rigs.count(arm)) {
                W3dVrmData current; W3dVrmTake(arm,current);
                W3dVrmPut(arm,rigs[arm]); rigs[arm]=current;
            }
        }
        for (auto child:obj->Childrens) Rigs(child,restoring);
    }
};
static void SwapShapeHistory(void* ptr) {
    ShapeHistory& h=*static_cast<ShapeHistory*>(ptr);
    Mesh* m=h.mesh;
    if (!m) return;
    if (h.topology) { h.points.swap(m->vertCtrlPoint); h.representatives.swap(m->posRep); }
    h.keys.swap(m->shapeKeys); h.weights.swap(m->shapeWeights); std::swap(h.active,m->activeShape);
    h.Bindings(true); h.Rigs(SceneCollection,true);
    Changed(m); UpdateActiveEditMesh();
}
static void DropShapeHistory(void* ptr) { delete static_cast<ShapeHistory*>(ptr); }
static void UnlinkShapeHistory(void* ptr,Object* obj) {
    ShapeHistory& h=*static_cast<ShapeHistory*>(ptr);
    if (obj==h.mesh) h.mesh=NULL;
    if (obj->getType()==ObjectType::armature) h.rigs.erase((Armature*)obj);
}
void CaptureShapes(Mesh* m,bool bindings,bool topology) {
    ShapeHistory* history=new ShapeHistory(m,bindings);
    history->topology=topology;
    if (topology) { history->points=m->vertCtrlPoint; history->representatives=m->posRep; }
    history->Bindings(false); history->Rigs(SceneCollection,false);
    UndoExternal cmd; cmd.apply=SwapShapeHistory; cmd.free=DropShapeHistory; cmd.unlink=UnlinkShapeHistory;
    UndoPushExternal(cmd,history);
}
struct ShapeValues {
    Mesh* mesh;
    int index,relative;
    float weight,lo,hi;
    bool visible;
    std::string group;
};
static void SwapShapeValues(void* ptr) {
    ShapeValues& h=*static_cast<ShapeValues*>(ptr);
    Mesh* m=h.mesh;
    if (!m || h.index<0 || h.index>=(int)m->shapeKeys.size()) return;
    W3dShapeKey& key=m->shapeKeys[h.index];
    m->shapeWeights.resize(m->shapeKeys.size(),0.f);
    std::swap(m->shapeWeights[h.index],h.weight); std::swap(key.visible,h.visible);
    std::swap(key.minimum,h.lo); std::swap(key.maximum,h.hi); std::swap(key.relative,h.relative);
    key.group.swap(h.group); SettingsChanged(m);
}
static void UnlinkShapeValues(void* ptr,Object* obj) {
    ShapeValues& h=*static_cast<ShapeValues*>(ptr); if (h.mesh==obj) h.mesh=NULL;
}
static void FreeShapeValues(void* ptr) { delete static_cast<ShapeValues*>(ptr); }
static PropertieBase* shapeGesture=NULL;
void BeforeShapeValue(PropertieBase* row) {
    Mesh* m=ActiveMesh();
    if (!m || m->activeShape<0 || m->activeShape>=(int)m->shapeKeys.size()) return;
    if (row && row==shapeGesture) return;
    if (row && PropsNumberGestureActive(row)) shapeGesture=row;
    int i=m->activeShape;
    const W3dShapeKey& s=m->shapeKeys[i];
    ShapeValues* h=new ShapeValues{m,i,s.relative,i<(int)m->shapeWeights.size()?m->shapeWeights[i]:0.f,s.minimum,s.maximum,s.visible,s.group};
    UndoExternal cmd; cmd.apply=SwapShapeValues; cmd.unlink=UnlinkShapeValues; cmd.free=FreeShapeValues;
    UndoPushExternal(cmd,h);
}

void Append(Mesh* m, const W3dShapeKey& sk) {
    m->shapeKeys.push_back(sk);
    Changed(m);
    m->activeShape=(int)m->shapeKeys.size()-1;
    UpdateActiveEditMesh();
}

void ActionAdd() {
    Mesh* m = ActiveMesh();
    if (!Prepare(m,true)) return;
    W3dShapeKey sk;
    sk.name = FreeName(m, "Key");
    // un punto sin desplazamiento: una forma vacia tambien se tiene que guardar
    sk.idx.push_back(m->vertCtrlPoint[0]);
    sk.d.resize(3, 0.0f);
    Append(m, sk);
}

void ActionFromMix() {
    Mesh* m = ActiveMesh();
    if (!Prepare(m,true)) return;
    int points=0;
    for (size_t i=0; i<m->vertCtrlPoint.size(); ++i) points=std::max(points,m->vertCtrlPoint[i]+1);
    std::vector<float> d((size_t)points*3,0);
    for (size_t k=0; k<m->shapeKeys.size() && k<m->shapeWeights.size(); ++k)
        if (m->shapeKeys[k].visible) m->AddShapeDelta(d,(int)k,m->shapeWeights[k]);
    W3dShapeKey sk;
    sk.name=FreeName(m,"Mix");
    for (int i=0; i<points; ++i) if (d[3*i] || d[3*i+1] || d[3*i+2]) {
        sk.idx.push_back(i); sk.d.insert(sk.d.end(),d.begin()+3*i,d.begin()+3*i+3);
    }
    if (sk.idx.empty()) { sk.idx.push_back(m->vertCtrlPoint[0]); sk.d.resize(3,0); }
    Append(m, sk);
}

// formas vacias para VTuber y sus expresiones VRM. Repetirlo solo completa lo que falta
void ActionVTuberSet() {
    Mesh* m = ActiveMesh();
    if (!Prepare(m,true,true)) return;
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

bool ReadOnly() { return !ActiveMesh() || W3dMeshReadOnly(ActiveMesh(),true); }
bool HasKey(Mesh* m) { return m && m->activeShape>=0 && m->activeShape<(int)m->shapeKeys.size(); }

void ActionDuplicate() {
    Mesh* m=ActiveMesh();
    if (ReadOnly() || !HasKey(m) || !Prepare(m,true)) return;
    W3dShapeKey sk=m->shapeKeys[m->activeShape];
    sk.name=FreeName(m,sk.name);
    Append(m,sk);
}

void ActionRemove() {
    Mesh* m=ActiveMesh();
    if (ReadOnly() || !HasKey(m) || !Prepare(m)) return;
    CaptureShapes(m,true);
    const int k=m->activeShape;
    FixBinds(SceneCollection,m->name,k,m->shapeKeys[k].name,NULL);
    RemapAnimation(m,k,-1);
    m->shapeKeys.erase(m->shapeKeys.begin()+k);
    if (k<(int)m->shapeWeights.size()) m->shapeWeights.erase(m->shapeWeights.begin()+k);
    for (size_t i=0;i<m->shapeKeys.size();++i) {
        int& ref=m->shapeKeys[i].relative;
        if (ref==k) ref=-1; else if (ref>k) --ref;
    }
    m->activeShape=k-1;
    Changed(m); UpdateActiveEditMesh();
}

void SwapIndex(int& i,int a,int b) { if (i==a) i=b; else if (i==b) i=a; }
void SwapBinds(Object* obj,Mesh* m,int a,int b) {
    if (!obj) return;
    if (obj->getType()==ObjectType::armature && W3dVrmOf((Armature*)obj)) {
        W3dVrmData data; W3dVrmTake((Armature*)obj,data);
        for (size_t e=0;e<data.exprs.size();++e) for (size_t j=0;j<data.exprs[e].binds.size();++j) {
            W3dVrmBind& bind=data.exprs[e].binds[j];
            if (bind.mesh==m->name) SwapIndex(bind.shapeIndex,a,b);
        }
        W3dVrmPut((Armature*)obj,data);
    }
    for (size_t i=0;i<obj->Childrens.size();++i) SwapBinds(obj->Childrens[i],m,a,b);
}
void Move(int direction) {
    Mesh* m=ActiveMesh();
    if (ReadOnly() || !HasKey(m) || !Prepare(m)) return;
    int a=m->activeShape, b=a+direction;
    if (b<0 || b>=(int)m->shapeKeys.size()) return;
    CaptureShapes(m,true);
    m->shapeWeights.resize(m->shapeKeys.size(),0);
    std::swap(m->shapeKeys[a],m->shapeKeys[b]); std::swap(m->shapeWeights[a],m->shapeWeights[b]);
    for (size_t i=0;i<m->shapeKeys.size();++i) SwapIndex(m->shapeKeys[i].relative,a,b);
    RemapAnimation(m,a,b);
    SwapBinds(SceneCollection,m,a,b);
    m->activeShape=b; Changed(m); UpdateActiveEditMesh();
}
void Up() { Move(-1); }
void Down() { Move(1); }

std::string oldName;
std::string Unique(const std::string& name,std::string* self) {
    if (name==*self) return name;
    return FreeName(ActiveMesh(),name);
}
void Renamed() {
    Mesh* m=ActiveMesh();
    if (!HasKey(m)) return;
    FixBinds(SceneCollection,m->name,m->activeShape,oldName,&m->shapeKeys[m->activeShape].name);
    Changed(m);
}
void Rename() {
    Mesh* m=ActiveMesh();
    if (ReadOnly() || !HasKey(m)) return;
    oldName=m->shapeKeys[m->activeShape].name;
    PropsRenameShape(m,Unique,Renamed);
}
W3dShapeKey clipboard;
std::vector<int> clipboardPoints;
void Copy() {
    Mesh* m=ActiveMesh();
    if (!Prepare(m)) return;
    clipboard=HasKey(m) ? m->shapeKeys[m->activeShape] : W3dShapeKey();
    clipboardPoints=m->vertCtrlPoint;
}
bool CanPaste() {
    Mesh* m=ActiveMesh();
    return !ReadOnly() && HasKey(m) && !clipboardPoints.empty() && clipboardPoints==m->vertCtrlPoint;
}
void Paste() {
    if (!CanPaste()) return;
    Mesh* m=ActiveMesh();
    W3dShapeKey& s=m->shapeKeys[m->activeShape];
    CaptureShapes(m);
    s.idx=clipboard.idx; s.d=clipboard.d; s.normalDelta=clipboard.normalDelta; s.tangentDelta=clipboard.tangentDelta;
    if (s.idx.empty()) { s.idx.push_back(m->vertCtrlPoint[0]); s.d.assign(3,0); }
    Changed(m);
    if (m->edit && m->editShape>=0) m->edit->SyncPos();
}

void WeightChanged() {
    Mesh* m=ActiveMesh(); Rows* r=Current();
    if (!r || ReadOnly() || !HasKey(m)) return;
    m->SetShapeWeight(m->activeShape,r->w); g_redraw=true;
}
void LimitsChanged(bool low) {
    Mesh* m=ActiveMesh(); Rows* r=Current();
    if (!r || ReadOnly() || !HasKey(m)) return;
    W3dShapeKey& s=m->shapeKeys[m->activeShape];
    if (low) s.minimum=std::min(r->lo,s.maximum);
    else s.maximum=std::max(r->hi,s.minimum);
    m->SetShapeWeight(m->activeShape,std::max(s.minimum,std::min(s.maximum,r->w)));
    SettingsChanged(m);
}
void Minimum() { LimitsChanged(true); }
void Maximum() { LimitsChanged(false); }
void Visibility() {
    Mesh* m=ActiveMesh(); Rows* r=Current();
    if (!r || ReadOnly() || !HasKey(m)) return;
    m->shapeKeys[m->activeShape].visible=r->show; SettingsChanged(m);
}
bool pickingGroup=false;
void Picked(int row) {
    const int id = row - 1;
    Mesh* m=ActiveMesh();
    if (ReadOnly() || !HasKey(m)) return;
    W3dShapeKey& s=m->shapeKeys[m->activeShape];
    BeforeShapeValue(NULL);
    if (pickingGroup) {
        if (id>=0 && id>=(int)m->vertexGroups.size()) return;
        s.group=id<0 ? "" : m->vertexGroups[id]->name;
    } else s.relative=id;
    SettingsChanged(m);
}
void Picker(bool groups) {
    Mesh* m=ActiveMesh(); Rows* r=Current();
    if (!r || ReadOnly() || !HasKey(m)) return;
    pickingGroup=groups;
    if (!gMenu) { gMenu=new PopupMenu(); gMenu->action=Picked; }
    gMenu->Clear(); gMenu->Add(T(groups ? "None" : "Original Shape"),0);
    if (groups) {
        for (size_t i=0;i<m->vertexGroups.size();++i) if (m->vertexGroups[i]) gMenu->Add(m->vertexGroups[i]->name,(int)i+1);
    } else for (size_t i=0;i<m->shapeKeys.size();++i) if ((int)i!=m->activeShape) gMenu->Add(m->shapeKeys[i].name,(int)i+1);
    PropsOpenMenuUnderButton(gMenu,groups ? r->group->button : r->relative->button);
}
void PickGroup() { Picker(true); }
void PickRelative() { Picker(false); }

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

void PropsCaptureShapeRename(Mesh* m) { CaptureShapes(m,true); }
void PropsShapeGestureEnd(PropertieBase* row) { if (shapeGesture==row) shapeGesture=NULL; }

void PropsShapeKeysBuild(Properties* p) {
    Rows& r=gRows[p];
    r.card=new GroupPropertie(T("Shape Keys")); r.card->icon=(int)IconType::mesh;
    r.card->labelsLeft=true; r.card->reserveKeyBtn=true; r.card->visible=false; r.details=false;
    r.list=new ShapeList();
    r.list->SetCollectionActions(Up,Down,ActionRemove,ActionAdd,ActionDuplicate);
    r.list->opRename=Rename; r.list->opReadOnly=ReadOnly;
    r.list->AddExtra("Copy",Copy,(int)IconType::copy,false);
    r.list->SetPasteAction(Paste,CanPaste);
    r.list->AddExtra("New Shape from Mix",ActionFromMix,(int)IconType::plus,false);
    r.list->AddExtra("Create VRM Expressions",ActionVTuberSet,(int)IconType::plus,false);
    r.card->properties.push_back(r.list);
    r.weight=new PropFloat(T("Value")); r.weight->onChange=WeightChanged;
    r.weight->slider=true; r.weight->dragStep=0.01f; r.weight->animProp=AnimShape;
    r.minimum=new PropFloat(T("Range Min")); r.minimum->onChange=Minimum;
    r.maximum=new PropFloat(T("Range Max")); r.maximum->onChange=Maximum;
    r.visible=new PropBool(T("Visible")); r.visible->onChange=Visibility;
    r.weight->onBeforeChange=r.minimum->onBeforeChange=r.maximum->onBeforeChange=r.visible->onBeforeChange=BeforeShapeValue;
    r.relative=new PropButton(T("Relative To")); r.group=new PropButton(T("Vertex Group"));
    r.relative->withLabel=r.group->withLabel=true; r.relative->inColumn=r.group->inColumn=true;
    r.relative->button->dropdown=r.group->button->dropdown=true;
    r.relative->action=PickRelative; r.group->action=PickGroup;
    r.card->properties.push_back(r.weight); r.card->properties.push_back(r.minimum);
    r.card->properties.push_back(r.maximum); r.card->properties.push_back(r.relative);
    r.card->properties.push_back(r.group); r.card->properties.push_back(r.visible);
    p->GroupProperties.push_back(r.card);
    r.rig=new GroupPropertie(T("Rigging")); r.rig->icon=(int)IconType::armature; r.rig->visible=false;
    PropButton* groups=new PropButton(T("Groups from bones")); groups->action=ActionGroupsFromBones;
    r.rig->properties.push_back(groups); p->GroupProperties.push_back(r.rig);
}

void PropsShapeKeysUpdate(Properties* p,bool visible) {
    std::map<Properties*,Rows>::iterator it=gRows.find(p);
    if (it==gRows.end()) return;
    Rows& r=it->second;
    Mesh* m=visible ? ActiveMesh() : NULL;
    r.card->visible=r.rig->visible=(m!=NULL);
    bool follow=r.list->mesh!=m || (m && r.list->selectIndex!=m->activeShape+1);
    r.list->mesh=m;
    if (!m) return;
    if (!HasKey(m)) m->activeShape=-1;
    r.list->selectIndex=m->activeShape+1;
    if (follow) r.list->FitWindow();
    bool details=HasKey(m);
    if (r.details!=details) { r.details=details; PropsLayoutDirty(); }
    r.relative->hidden=r.group->hidden=!details;
    r.weight->value=details ? &r.w : NULL;
    r.minimum->value=details ? &r.lo : NULL; r.maximum->value=details ? &r.hi : NULL;
    r.visible->value=details ? &r.show : NULL;
    if (!details) return;
    const W3dShapeKey& s=m->shapeKeys[m->activeShape];
    r.lo=s.minimum; r.hi=s.maximum; r.show=s.visible;
    r.w=m->activeShape<(int)m->shapeWeights.size() ? m->shapeWeights[m->activeShape] : 0;
    r.weight->hasRange=true; r.weight->minVal=r.lo; r.weight->maxVal=r.hi; r.weight->animComp=m->activeShape;
    r.relative->button->text=s.relative>=0 && s.relative<(int)m->shapeKeys.size() ? m->shapeKeys[s.relative].name : T("Original Shape");
    r.group->button->text=s.group.empty() ? T("None") : s.group;
}
