// ============================================================================
//  PropsVrm.cpp — la pestania "VRM" del panel de propiedades (solo armatures).
//  Una tarjeta plegable por parte del avatar: METADATOS, LOOK AT, FIRST PERSON,
//  HUMANOIDE, EXPRESIONES y NODE CONSTRAINT.
//  Los datos viven en la tabla lateral W3dVrmData: solo se escribe al EDITAR.
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "ViewPorts/Notifications.h"
#include "objects/Armature.h"
#include "objects/Materials.h"
#include "animation/W3dVrm.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include <algorithm>
#include <set>
#include <map>
#include <cstdio>
#include "animation/W3dSpring.h"
#include "importers/VrmMToon.h"
#include "variables.h"
#include <fstream>
#include <iterator>
#include "ViewPorts/PopUp/FileBrowser.h"
#include "ViewPorts/Notifications.h"

// la autodeteccion vive en importers/export_gltf.cpp
void W3dVrmGuessHuman(Armature* arm, std::vector<W3dVrmHumanBone>& out);

namespace {

enum Kind { TEXT, LIST, FLAG, COMBO };

// values separados por '|' (tal cual van al archivo); el primero es el de por defecto
struct Field {
    bool v0;             // true = campo de VRM 0.x, false = de 1.0
    Kind kind;
    const char* key;
    const char* label;
    const char* values;
};

const char* const PERM0 = "Disallow|Allow";
const Field kFields[] = {
    // ---- VRM 1.0 ----
    { false, TEXT,  "name", "Title", "" },
    { false, TEXT,  "version", "Version", "" },
    { false, LIST,  "authors", "Authors", "" },
    { false, TEXT,  "copyrightInformation", "Copyright", "" },
    { false, TEXT,  "contactInformation", "Contact", "" },
    { false, LIST,  "references", "References", "" },
    { false, TEXT,  "thirdPartyLicenses", "Third party", "" },
    { false, COMBO, "avatarPermission", "Avatar use", "onlyAuthor|onlySeparatelyLicensedPerson|everyone" },
    { false, COMBO, "commercialUsage", "Commercial", "personalNonProfit|personalProfit|corporation" },
    { false, COMBO, "creditNotation", "Credit", "required|unnecessary" },
    { false, COMBO, "modification", "Modification", "prohibited|allowModification|allowModificationRedistribution" },
    { false, FLAG,  "allowRedistribution", "Redistribution", "" },
    { false, FLAG,  "allowExcessivelyViolentUsage", "Violent use", "" },
    { false, FLAG,  "allowExcessivelySexualUsage", "Sexual use", "" },
    { false, FLAG,  "allowPoliticalOrReligiousUsage", "Political/religious", "" },
    { false, FLAG,  "allowAntisocialOrHateUsage", "Antisocial/hate", "" },
    { false, TEXT,  "licenseUrl", "License URL", "https://vrm.dev/licenses/1.0/" },
    { false, TEXT,  "otherLicenseUrl", "Other license", "" },
    // ---- VRM 0.x ----
    { true,  TEXT,  "title", "Title", "" },
    { true,  TEXT,  "version", "Version", "" },
    { true,  TEXT,  "author", "Author", "" },
    { true,  TEXT,  "contactInformation", "Contact", "" },
    { true,  TEXT,  "reference", "Reference", "" },
    { true,  COMBO, "allowedUserName", "Avatar use", "OnlyAuthor|ExplicitlyLicensedPerson|Everyone" },
    { true,  COMBO, "violentUssageName", "Violent use", PERM0 },
    { true,  COMBO, "sexualUssageName", "Sexual use", PERM0 },
    { true,  COMBO, "commercialUssageName", "Commercial", PERM0 },
    { true,  TEXT,  "otherPermissionUrl", "Permission URL", "" },
    { true,  COMBO, "licenseName", "License",
      "Redistribution_Prohibited|CC0|CC_BY|CC_BY_NC|CC_BY_SA|CC_BY_NC_SA|CC_BY_ND|CC_BY_NC_ND|Other" },
    { true,  TEXT,  "otherLicenseUrl", "Other license", "" }
};
const int N = (int)(sizeof(kFields) / sizeof(kFields[0]));
typedef char CheckSize[N <= PropsVrmRows::MAX ? 1 : -1];

PopupMenu* gMenu = NULL;
int gRow = -1;

Armature* ActiveArm() {
    return (ActiveObj && ActiveObj->getType() == ObjectType::armature) ? (Armature*)ActiveObj : NULL;
}
bool IsV0(const Armature* a) {
    const W3dVrmData* d = a ? W3dVrmOf(a) : NULL;
    return d && d->spec == 1;
}
std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t from = 0;
    while (from <= s.size()) {
        size_t to = s.find(sep, from);
        if (to == std::string::npos) to = s.size();
        const std::string part = s.substr(from, to - from);
        const size_t a = part.find_first_not_of(' '), b = part.find_last_not_of(' ');
        if (a != std::string::npos) out.push_back(part.substr(a, b - a + 1));
        from = to + 1;
    }
    return out;
}

// valor actual como texto (FLAG: "1" o "")
std::string Read(const Armature* a, const Field& f) {
    const W3dVrmData* d = W3dVrmOf(a);
    const W3dVrmMetaField* m = d ? W3dVrmMetaFind(f.v0 ? d->meta.fields0 : d->meta.fields1, f.key) : NULL;
    if (!m) return f.kind == COMBO ? Split(f.values, '|')[0] : std::string(f.values);
    if (m->type == W3dVrmMetaField::List) {
        std::string s;
        for (size_t i = 0; i < m->list.size(); i++) { if (i) s += ", "; s += m->list[i]; }
        return s;
    }
    if (m->type == W3dVrmMetaField::Bool) return m->b ? "1" : "";
    return m->s;
}

void Erase(std::vector<W3dVrmMetaField>& f, const std::string& key) {
    for (size_t i = 0; i < f.size(); i++) if (f[i].key == key) { f.erase(f.begin() + i); return; }
}

// lleva el campo editado al otro formato (el cruce solo rellena lo que falta)
void Cross(W3dVrmData& d, const Field& f, const std::string& value) {
    const std::string k = f.key;
    std::vector<W3dVrmMetaField>& other = f.v0 ? d.meta.fields1 : d.meta.fields0;
    static const char* const pairs[][2] = {   // {1.0, 0.x}
        { "name", "title" }, { "version", "version" }, { "authors", "author" },
        { "avatarPermission", "allowedUserName" }, { "commercialUsage", "commercialUssageName" },
        { "otherLicenseUrl", "otherLicenseUrl" }, { "licenseUrl", "licenseName" } };
    for (int i = 0; i < 7; i++) {
        if (k != pairs[i][f.v0 ? 1 : 0]) continue;
        if (f.v0 && k == "licenseName") continue;   // 0.x no dice la URL: no pisar la de 1.0
        Erase(other, pairs[i][f.v0 ? 0 : 1]);
    }
    if (f.v0) W3dVrmMetaCross0To1(d); else W3dVrmMetaCross1To0(d);
    // los que el cruce no cubre
    if (k == "contactInformation") W3dVrmMetaAddStr(other, k, value);
    if (!f.v0 && k == "references") {
        const std::vector<std::string> l = Split(value, ',');
        W3dVrmMetaAddStr(d.meta.fields0, "reference", l.empty() ? std::string() : l[0]);
    }
    if (f.v0 && k == "reference") {
        Erase(other, "references");
        W3dVrmMetaField n; n.key = "references"; n.type = W3dVrmMetaField::List;
        if (!value.empty()) n.list.push_back(value);
        other.push_back(n);
    }
    if (!f.v0 && k == "allowExcessivelyViolentUsage") W3dVrmMetaAddStr(d.meta.fields0, "violentUssageName", value.empty() ? "Disallow" : "Allow");
    if (!f.v0 && k == "allowExcessivelySexualUsage") W3dVrmMetaAddStr(d.meta.fields0, "sexualUssageName", value.empty() ? "Disallow" : "Allow");
    if (f.v0 && k == "violentUssageName") W3dVrmMetaAddBool(other, "allowExcessivelyViolentUsage", value == "Allow");
    if (f.v0 && k == "sexualUssageName") W3dVrmMetaAddBool(other, "allowExcessivelySexualUsage", value == "Allow");
}

void Write(Armature* a, const Field& f, const std::string& value) {
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (d.spec == 0) d.spec = 2;
    std::vector<W3dVrmMetaField>& list = f.v0 ? d.meta.fields0 : d.meta.fields1;
    if (f.kind == FLAG) W3dVrmMetaAddBool(list, f.key, !value.empty());
    else if (f.kind == LIST) {
        Erase(list, f.key);
        W3dVrmMetaField n; n.key = f.key; n.type = W3dVrmMetaField::List; n.list = Split(value, ',');
        list.push_back(n);
    }
    else W3dVrmMetaAddStr(list, f.key, value);
    Cross(d, f, value);
    W3dVrmPut(a, d);
    g_redraw = true;
}

void Picked(int id) {
    Armature* a = ActiveArm();
    if (!a || gRow < 0 || gRow >= N) return;
    const std::vector<std::string> v = Split(kFields[gRow].values, '|');
    if (id >= 0 && id < (int)v.size()) Write(a, kFields[gRow], v[id]);
}

void OpenCombo() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    for (int i = 0; i < N; i++) {
        if (kFields[i].kind != COMBO || r.combo[i] != PropButton::running) continue;
        if (!gMenu) { gMenu = new PopupMenu(); gMenu->action = Picked; }
        gMenu->Clear();
        const std::vector<std::string> v = Split(kFields[i].values, '|');
        const std::string now = Read(a, kFields[i]);
        for (int k = 0; k < (int)v.size(); k++) gMenu->Add(v[k], k, (int)IconType::list)->green = (v[k] == now);
        gRow = i;
        PropsOpenMenuUnderButton(gMenu, r.combo[i]->button);
        return;
    }
}

void RemoveThumbnail() {
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    d.thumbnail.clear();
    d.thumbnailMime.clear();
    W3dVrmPut(a, d);
    PropsLayoutDirty();
    g_redraw = true;
}

// ---- tarjeta LOOK AT ----
PopupMenu* gLookMenu = NULL;

// el dato i de la tarjeta (PropsVrmRows::lookNum). Offset con Z arriba, como la tarjeta Transformar
float* LookSlot(W3dVrmLookAt& l, int i) {
    if (i < 3) { static const int axis[3] = { 0, 2, 1 }; return &l.offset[axis[i]]; }
    W3dVrmRange* r[4] = { &l.hIn, &l.hOut, &l.vDown, &l.vUp };
    W3dVrmRange* g = r[(i - 3) / 2];
    return ((i - 3) % 2) ? &g->outputScale : &g->inputMax;
}
W3dVrmLookAt LookOf(const Armature* a) {
    const W3dVrmData* d = a ? W3dVrmOf(a) : NULL;
    return d ? d->lookAt : W3dVrmLookAt();
}
void WriteLook(Armature* a, const W3dVrmLookAt& l) {
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (d.spec == 0) d.spec = 2;
    d.lookAt = l;
    W3dVrmPut(a, d);
    g_redraw = true;
}
void PickedLookType(int id) {
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmLookAt l = LookOf(a);
    l.expression = (id == 1);
    WriteLook(a, l);
}
void OpenLookType() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    const bool expr = LookOf(a).expression;
    if (!gLookMenu) { gLookMenu = new PopupMenu(); gLookMenu->action = PickedLookType; }
    gLookMenu->Clear();
    gLookMenu->Add(T("Bone"), 0, (int)IconType::list)->green = !expr;
    gLookMenu->Add(T("Expression"), 1, (int)IconType::list)->green = expr;
    PropsOpenMenuUnderButton(gLookMenu, PropsActive->vrm.lookType->button);
}

void BuildLook(Properties* p) {
    PropsVrmRows& r = p->vrm;
    r.look = new GroupPropertie(T("VRM Look At"));
    r.look->open = false;
    r.lookOn = new PropBool(T("Custom look at"));
    r.look->properties.push_back(r.lookOn);
    r.lookType = new PropButton(T("Type"));
    r.lookType->withLabel = true;
    r.lookType->inColumn = true;
    r.lookType->button->dropdown = true;
    r.lookType->action = OpenLookType;
    r.look->properties.push_back(r.lookType);
    static const char* const names[PropsVrmRows::LOOK_N] = {
        "Eye offset X", "Eye offset Y", "Eye offset Z",
        "Inner input", "Inner output", "Outer input", "Outer output",
        "Down input", "Down output", "Up input", "Up output" };
    for (int i = 0; i < PropsVrmRows::LOOK_N; i++) {
        r.lookNum[i] = new PropFloat(T(names[i]), i < 3 ? "m" : "");
        if (i < 3) { r.lookNum[i]->SetRange(-10.0f, 10.0f); r.lookNum[i]->fineStep = 0.005f; r.lookNum[i]->thickStep = 0.05f; }
        else       { r.lookNum[i]->SetRange(0.0f, 180.0f);  r.lookNum[i]->fineStep = 0.1f;   r.lookNum[i]->thickStep = 1.0f; }
        r.num[i] = r.numShown[i] = 0.0f;
        r.look->properties.push_back(r.lookNum[i]);
    }
    r.lookVal = r.lookShown = false;
    p->GroupProperties.push_back(r.look);
}

// rebound: armature recien cambiado (cargar, nunca escribir)
void UpdateLook(PropsVrmRows& r, Armature* a, bool rebound) {
    r.look->visible = (a != NULL);
    W3dVrmLookAt l = LookOf(a);
    bool changed = false;
    if (a && !rebound) {
        if (r.lookVal != r.lookShown) { l.present = r.lookVal; changed = true; }
        for (int i = 0; i < PropsVrmRows::LOOK_N; i++)
            if (l.present && r.lookNum[i]->value && r.num[i] != r.numShown[i]) { *LookSlot(l, i) = r.num[i]; changed = true; }
    }
    if (changed) WriteLook(a, l);

    r.lookOn->value = a ? &r.lookVal : NULL;
    r.lookVal = r.lookShown = l.present;
    const bool on = a && l.present;
    if (r.lookType->hidden == on) { PropsLayoutDirty(); g_redraw = true; }
    r.lookType->hidden = !on;
    r.lookType->button->text = T(l.expression ? "Expression" : "Bone");
    for (int i = 0; i < PropsVrmRows::LOOK_N; i++) {
        r.lookNum[i]->value = on ? &r.num[i] : NULL;
        r.num[i] = r.numShown[i] = *LookSlot(l, i);
    }
}

// ---- tarjeta FIRST PERSON ----
PopupMenu* gFpBoneMenu = NULL;
PopupMenu* gFpMeshMenu = NULL;
std::string gFpPicking;   // malla cuyo menu esta abierto

const char* const kFpTypes[4] = { "auto", "both", "thirdPersonOnly", "firstPersonOnly" };
const char* const kFpNames[4] = { "Auto", "Both", "Third person only", "First person only" };

// las mallas skinneadas a este armature (las mismas que exporta el glTF)
void SkinnedMeshes(Object* o, const Armature* a, std::vector<std::string>& out) {
    if (!o) return;
    for (size_t i = 0; i < o->Childrens.size(); i++) {
        Object* c = o->Childrens[i];
        if (c->getType() == ObjectType::mesh && ((Mesh*)c)->skinArmature == a) out.push_back(c->name);
        SkinnedMeshes(c, a, out);
    }
}
int FpType(const W3dVrmData* d, const std::string& mesh) {
    if (d) for (size_t i = 0; i < d->fpMeshes.size(); i++)
        if (d->fpMeshes[i].mesh == mesh)
            for (int k = 0; k < 4; k++) if (d->fpMeshes[i].type == kFpTypes[k]) return k;
    return 0;
}
void PickedFpMesh(int id) {
    Armature* a = ActiveArm();
    if (!a || id < 0 || id > 3 || gFpPicking.empty()) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (d.spec == 0) d.spec = 2;
    size_t i = 0;
    while (i < d.fpMeshes.size() && d.fpMeshes[i].mesh != gFpPicking) i++;
    if (i == d.fpMeshes.size()) { W3dVrmMeshAnno n; n.mesh = gFpPicking; d.fpMeshes.push_back(n); }
    d.fpMeshes[i].type = kFpTypes[id];
    W3dVrmPut(a, d);
    g_redraw = true;
}
void OpenFpMesh() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    for (int i = 0; i < PropsVrmRows::FP_MAX; i++) {
        if (r.fpRow[i] != PropButton::running) continue;
        gFpPicking = r.fpMesh[i];
        if (!gFpMeshMenu) { gFpMeshMenu = new PopupMenu(); gFpMeshMenu->action = PickedFpMesh; }
        gFpMeshMenu->Clear();
        const int now = FpType(W3dVrmOf(a), gFpPicking);
        for (int k = 0; k < 4; k++) gFpMeshMenu->Add(T(kFpNames[k]), k, (int)IconType::list)->green = (k == now);
        PropsOpenMenuUnderButton(gFpMeshMenu, r.fpRow[i]->button);
        return;
    }
}
// id 0 = la cabeza del humanoide; 1.. = hueso id-1
void PickedFpBone(int id) {
    Armature* a = ActiveArm();
    if (!a || id < 0 || id > (int)a->bones.size()) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    d.fpBone = id ? a->bones[(size_t)(id - 1)].name : std::string();
    W3dVrmPut(a, d);
    g_redraw = true;
}
void OpenFpBone() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    const W3dVrmData* d = W3dVrmOf(a);
    const std::string now = d ? d->fpBone : std::string();
    if (!gFpBoneMenu) { gFpBoneMenu = new PopupMenu(); gFpBoneMenu->action = PickedFpBone; }
    gFpBoneMenu->Clear();
    gFpBoneMenu->Add(T("(head)"), 0, (int)IconType::list)->green = now.empty();
    for (int i = 0; i < (int)a->bones.size(); i++)
        gFpBoneMenu->Add(a->bones[(size_t)i].name, i + 1, (int)IconType::armature)->green = (a->bones[(size_t)i].name == now);
    PropsOpenMenuUnderButton(gFpBoneMenu, PropsActive->vrm.fpBoneRow->button);
}

PropButton* FpButton(const std::string& label, void (*action)()) {
    PropButton* b = new PropButton(label);
    b->withLabel = true;
    b->inColumn = true;
    b->button->dropdown = true;
    b->action = action;
    return b;
}

void BuildFirstPerson(Properties* p) {
    PropsVrmRows& r = p->vrm;
    r.first = new GroupPropertie(T("VRM First Person"));
    r.first->open = false;
    r.fpBoneRow = FpButton(T("Head bone"), OpenFpBone);
    r.first->properties.push_back(r.fpBoneRow);
    for (int i = 0; i < PropsVrmRows::FP_MAX; i++) {
        r.fpRow[i] = FpButton("", OpenFpMesh);
        r.first->properties.push_back(r.fpRow[i]);
    }
    r.fpMore = new PropText(T("Not shown"), "");
    r.fpMore->onClick = PropsLayoutDirty;   // solo lectura
    r.first->properties.push_back(r.fpMore);
    r.fpLayout = -1;
    p->GroupProperties.push_back(r.first);
}

void UpdateFirstPerson(PropsVrmRows& r, Armature* a, bool v0) {
    r.first->visible = (a != NULL);
    std::vector<std::string> meshes;
    if (a) SkinnedMeshes(SceneCollection, a, meshes);
    const W3dVrmData* d = a ? W3dVrmOf(a) : NULL;
    const int total = (int)meshes.size();

    r.fpBoneRow->hidden = !(a && v0);
    if (a && v0) r.fpBoneRow->button->text = (d && !d->fpBone.empty()) ? d->fpBone : std::string(T("(head)"));
    for (int i = 0; i < PropsVrmRows::FP_MAX; i++) {
        const bool on = i < total;
        r.fpRow[i]->hidden = !on;
        r.fpMesh[i] = on ? meshes[(size_t)i] : std::string();
        if (!on) continue;
        r.fpRow[i]->name = meshes[(size_t)i];
        r.fpRow[i]->button->text = T(kFpNames[FpType(d, meshes[(size_t)i])]);
    }
    const int extra = total - PropsVrmRows::FP_MAX;
    r.fpMore->hidden = (extra <= 0);
    if (extra > 0) {
        char b[32];
        snprintf(b, sizeof(b), "%d", extra);
        if (r.fpMore->field.text != b) r.fpMore->field.SetText(b);
    }
    const int layout = a ? total * 2 + (v0 ? 1 : 0) : -1;
    if (layout != r.fpLayout) { r.fpLayout = layout; PropsLayoutDirty(); g_redraw = true; }
}

// ---- tarjetas HUMANOID ----
// ranuras con sus nombres de VRM 1.0, en el orden de los grupos (0.x solo cambia los pulgares: SlotName)
#define HUM_FINGERS(s) s "ThumbMetacarpal", s "ThumbProximal", s "ThumbDistal", \
    s "IndexProximal", s "IndexIntermediate", s "IndexDistal", s "MiddleProximal", s "MiddleIntermediate", s "MiddleDistal", \
    s "RingProximal", s "RingIntermediate", s "RingDistal", s "LittleProximal", s "LittleIntermediate", s "LittleDistal"
const char* const kSlots[PropsVrmRows::HUM_N] = {
    "hips", "spine", "chest", "upperChest", "neck", "head", "leftEye", "rightEye", "jaw",
    "leftShoulder", "leftUpperArm", "leftLowerArm", "leftHand", "rightShoulder", "rightUpperArm", "rightLowerArm", "rightHand",
    "leftUpperLeg", "leftLowerLeg", "leftFoot", "leftToes", "rightUpperLeg", "rightLowerLeg", "rightFoot", "rightToes",
    HUM_FINGERS("left"), HUM_FINGERS("right") };
const int kHumStart[PropsVrmRows::HUM_GROUPS + 1] = { 0, 9, 17, 25, 40, 55 };
const char* const kHumTitles[PropsVrmRows::HUM_GROUPS] = {
    "Humanoid: Torso and head", "Humanoid: Arms", "Humanoid: Legs", "Humanoid: Left fingers", "Humanoid: Right fingers" };

PopupMenu* gHumMenu = NULL;
std::string gHumPicking;   // ranura cuyo menu esta abierto

std::string SlotName(int i, bool v0) {
    std::string s = kSlots[i];
    const size_t at = s.find("Thumb");
    if (v0 && at != std::string::npos) {
        const std::string part = s.substr(at + 5);
        if (part == "Metacarpal") return s.substr(0, at + 5) + "Proximal";
        if (part == "Proximal") return s.substr(0, at + 5) + "Intermediate";
    }
    return s;
}
// los que exige cada version (0.x suma chest y neck)
bool Required(const std::string& s, bool v0) {
    static const char* const req[] = { "hips", "spine", "head", "leftUpperArm", "leftLowerArm", "leftHand", "rightUpperArm",
        "rightLowerArm", "rightHand", "leftUpperLeg", "leftLowerLeg", "leftFoot", "rightUpperLeg", "rightLowerLeg", "rightFoot" };
    for (int i = 0; i < 15; i++) if (s == req[i]) return true;
    return v0 && (s == "chest" || s == "neck");
}
std::string HumBone(const W3dVrmData* d, const std::string& slot) {
    if (d) for (size_t i = 0; i < d->human.size(); i++) if (d->human[i].slot == slot) return d->human[i].bone;
    return std::string();
}
// completa las ranuras vacias con la autodeteccion, sin repetir huesos ni pisar lo asignado a mano
void FillHuman(Armature* a, W3dVrmData& d) {
    std::vector<W3dVrmHumanBone> guess;
    W3dVrmGuessHuman(a, guess);
    for (size_t i = 0; i < guess.size(); i++) {
        bool taken = false;
        for (size_t k = 0; k < d.human.size(); k++)
            if (d.human[k].slot == guess[i].slot || d.human[k].bone == guess[i].bone) taken = true;
        if (!taken) d.human.push_back(guess[i]);
    }
}
void PutHuman(Armature* a, const W3dVrmData& d) {
    W3dVrmPut(a, d);
    g_redraw = true;
}
// id 0 = sin hueso; 1.. = hueso id-1
void PickedHum(int id) {
    Armature* a = ActiveArm();
    if (!a || gHumPicking.empty() || id < 0 || id > (int)a->bones.size()) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (d.spec == 0) d.spec = 2;
    // la primera edicion parte de la autodeteccion: con la tabla a medias el exportador ya no adivina
    if (d.human.empty()) FillHuman(a, d);
    const std::string bone = id ? a->bones[(size_t)(id - 1)].name : std::string();
    for (size_t i = d.human.size(); i-- > 0; )   // un hueso va en UNA sola ranura
        if (d.human[i].slot == gHumPicking || (id && d.human[i].bone == bone)) d.human.erase(d.human.begin() + i);
    if (id) { W3dVrmHumanBone h; h.slot = gHumPicking; h.bone = bone; d.human.push_back(h); }
    PutHuman(a, d);
}
void OpenHum() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    for (int i = 0; i < PropsVrmRows::HUM_N; i++) {
        if (r.humRow[i] != PropButton::running) continue;
        gHumPicking = SlotName(i, IsV0(a));
        const std::string now = HumBone(W3dVrmOf(a), gHumPicking);
        if (!gHumMenu) { gHumMenu = new PopupMenu(); gHumMenu->action = PickedHum; }
        gHumMenu->Clear();
        gHumMenu->Add(T("(none)"), 0, (int)IconType::list)->green = now.empty();
        for (int k = 0; k < (int)a->bones.size(); k++)
            gHumMenu->Add(a->bones[(size_t)k].name, k + 1, (int)IconType::armature)->green = (a->bones[(size_t)k].name == now);
        PropsOpenMenuUnderButton(gHumMenu, r.humRow[i]->button);
        return;
    }
}
void HumAssign() {
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (d.spec == 0) d.spec = 2;
    FillHuman(a, d);
    // la heuristica usa nombres 0.x, que en el cuerpo coinciden con 1.0 (no asigna dedos)
    PutHuman(a, d);
}
void HumClear() {
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    d.human.clear();
    PutHuman(a, d);
}

void BuildHumanoid(Properties* p) {
    PropsVrmRows& r = p->vrm;
    r.hum[0] = new GroupPropertie(T("VRM Humanoid"));
    r.hum[0]->open = false;
    r.humStatus = new PropText(T("Required"), "");
    r.humStatus->onClick = PropsLayoutDirty;   // solo lectura
    r.hum[0]->properties.push_back(r.humStatus);
    r.humAuto = new PropButton(T("Assign automatically"));
    r.humAuto->action = HumAssign;
    r.hum[0]->properties.push_back(r.humAuto);
    r.humClear = new PropButton(T("Clear"));
    r.humClear->action = HumClear;
    r.hum[0]->properties.push_back(r.humClear);
    p->GroupProperties.push_back(r.hum[0]);
    for (int g = 0; g < PropsVrmRows::HUM_GROUPS; g++) {
        GroupPropertie* card = new GroupPropertie(T(kHumTitles[g]));
        card->open = false;
        for (int i = kHumStart[g]; i < kHumStart[g + 1]; i++) {
            r.humRow[i] = FpButton(kSlots[i], OpenHum);
            card->properties.push_back(r.humRow[i]);
        }
        r.hum[g + 1] = card;
        p->GroupProperties.push_back(card);
    }
}

void UpdateHumanoid(PropsVrmRows& r, Armature* a, bool v0) {
    for (int g = 0; g <= PropsVrmRows::HUM_GROUPS; g++) r.hum[g]->visible = (a != NULL);
    if (!a) return;
    const W3dVrmData* d = W3dVrmOf(a);
    const bool automatic = !d || d->human.empty();
    int missing = 0;
    for (int i = 0; i < PropsVrmRows::HUM_N; i++) {
        const std::string slot = SlotName(i, v0);
        const bool required = Required(slot, v0);
        const std::string bone = HumBone(d, slot);
        if (bone.empty() && required) missing++;
        std::string label = slot;
        if (label.compare(0, 4, "left") == 0) label = "L " + label.substr(4);
        else if (label.compare(0, 5, "right") == 0) label = "R " + label.substr(5);
        r.humRow[i]->name = required ? label + " *" : label;
        r.humRow[i]->button->text = bone.empty() ? std::string(T("(none)")) : bone;
    }
    std::string status;
    if (automatic) status = T("Automatic on export");
    else if (missing) {
        char b[16];
        snprintf(b, sizeof(b), "%d ", missing);
        status = b;
        status += T("missing (*)");
    }
    else status = T("Complete");
    if (r.humStatus->field.text != status) r.humStatus->field.SetText(status);
}

// ---- tarjeta NODE CONSTRAINT (VRM 1.0) ----
const char* const kConsKinds[3] = { "roll", "aim", "rotation" };
enum ConsMenu { CM_PICK, CM_ADD, CM_SRC, CM_KIND, CM_AXIS };
PopupMenu* gConsMenu = NULL;
int gConsMode = CM_PICK;
std::vector<std::string> gConsItems;   // lo que ofrece el menu abierto
std::string gConsBone;                 // hueso cuya restriccion se esta editando

int ConsFind(const W3dVrmData& d, const std::string& bone) {
    for (size_t i = 0; i < d.constraints.size(); i++) if (d.constraints[i].bone == bone) return (int)i;
    return -1;
}
// eje valido para cada tipo (rotation no lleva)
const char* ConsAxes(const std::string& kind) {
    if (kind == "roll") return "X|Y|Z";
    if (kind == "aim") return "PositiveX|NegativeX|PositiveY|NegativeY|PositiveZ|NegativeZ";
    return "";
}
void PickedCons(int id) {
    Armature* a = ActiveArm();
    if (!a || !PropsActive || id < 0 || id >= (int)gConsItems.size()) return;
    PropsVrmRows& r = PropsActive->vrm;
    const std::string v = gConsItems[(size_t)id];
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (gConsMode == CM_PICK) { r.consSel = id; g_redraw = true; return; }
    if (gConsMode == CM_ADD) {
        if (ConsFind(d, v) >= 0) return;
        W3dVrmConstraint c; c.bone = v; c.kind = "rotation";
        // fuente inicial: el padre (o el primer otro hueso). Sin fuente la restriccion no se guarda
        for (size_t i = 0; i < a->bones.size(); i++)
            if (a->bones[i].name == v && a->bones[i].parent >= 0) c.source = a->bones[(size_t)a->bones[i].parent].name;
        for (size_t i = 0; i < a->bones.size() && c.source.empty(); i++)
            if (a->bones[i].name != v) c.source = a->bones[i].name;
        if (c.source.empty()) return;
        if (d.spec == 0) d.spec = 2;
        d.constraints.push_back(c);
        r.consSel = (int)d.constraints.size() - 1;
    } else {
        const int i = ConsFind(d, gConsBone);
        if (i < 0) return;
        W3dVrmConstraint& c = d.constraints[(size_t)i];
        if (gConsMode == CM_SRC) c.source = v;
        else if (gConsMode == CM_AXIS) c.axis = v;
        else if (c.kind != v) {
            c.kind = v;
            const std::vector<std::string> axes = Split(ConsAxes(v), '|');
            c.axis = axes.empty() ? std::string() : axes[0];
        }
    }
    W3dVrmPut(a, d);
    g_redraw = true;
}
void OpenCons() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    PropButton* b = NULL;
    PropButton* const rows[5] = { r.consPick, r.consAdd, r.consSrc, r.consKind, r.consAxis };
    for (int i = 0; i < 5; i++) if (rows[i] == PropButton::running) { gConsMode = i; b = rows[i]; }
    if (!b) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    gConsBone = r.consBone;
    const int sel = ConsFind(d, gConsBone);
    std::string now;
    gConsItems.clear();
    if (gConsMode == CM_PICK) {
        for (size_t i = 0; i < d.constraints.size(); i++) gConsItems.push_back(d.constraints[i].bone);
        now = gConsBone;
    } else if (gConsMode == CM_ADD) {
        for (size_t i = 0; i < a->bones.size(); i++)
            if (ConsFind(d, a->bones[i].name) < 0) gConsItems.push_back(a->bones[i].name);
    } else if (sel < 0) return;
    else if (gConsMode == CM_SRC) {
        for (size_t i = 0; i < a->bones.size(); i++)
            if (a->bones[i].name != gConsBone) gConsItems.push_back(a->bones[i].name);
        now = d.constraints[(size_t)sel].source;
    } else if (gConsMode == CM_KIND) {
        for (int i = 0; i < 3; i++) gConsItems.push_back(kConsKinds[i]);
        now = d.constraints[(size_t)sel].kind;
    } else {
        gConsItems = Split(ConsAxes(d.constraints[(size_t)sel].kind), '|');
        now = d.constraints[(size_t)sel].axis;
    }
    if (gConsItems.empty()) return;
    if (!gConsMenu) { gConsMenu = new PopupMenu(); gConsMenu->action = PickedCons; }
    gConsMenu->Clear();
    for (int k = 0; k < (int)gConsItems.size(); k++)
        gConsMenu->Add(gConsItems[(size_t)k], k, (int)IconType::list)->green = (gConsItems[(size_t)k] == now);
    PropsOpenMenuUnderButton(gConsMenu, b->button);
}
void RemoveCons() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    const int i = ConsFind(d, PropsActive->vrm.consBone);
    if (i < 0) return;
    d.constraints.erase(d.constraints.begin() + i);
    W3dVrmPut(a, d);
    g_redraw = true;
}

void BuildCons(Properties* p) {
    PropsVrmRows& r = p->vrm;
    r.cons = new GroupPropertie(T("VRM Node Constraint"));
    r.cons->open = false;
    r.consPick = FpButton(T("Constraint"), OpenCons);
    r.consAdd = new PropButton(T("Add constraint"));
    r.consAdd->action = OpenCons;
    r.consSrc = FpButton(T("Source bone"), OpenCons);
    r.consKind = FpButton(T("Type"), OpenCons);
    r.consAxis = FpButton(T("Axis"), OpenCons);
    r.consWeight = new PropFloat(T("Weight"), "");
    r.consWeight->SetRange(0.0f, 1.0f);
    r.consWeight->fineStep = 0.01f;
    r.consWeight->thickStep = 0.1f;
    r.consDel = new PropButton(T("Remove constraint"));
    r.consDel->action = RemoveCons;
    r.cons->properties.push_back(r.consPick);
    r.cons->properties.push_back(r.consSrc);
    r.cons->properties.push_back(r.consKind);
    r.cons->properties.push_back(r.consAxis);
    r.cons->properties.push_back(r.consWeight);
    r.cons->properties.push_back(r.consAdd);
    r.cons->properties.push_back(r.consDel);
    r.weight = r.weightShown = 1.0f;
    r.consSel = 0;
    r.consLayout = -1;
    p->GroupProperties.push_back(r.cons);
}

void UpdateCons(PropsVrmRows& r, Armature* a, bool v0, bool rebound) {
    r.cons->visible = (a != NULL) && !v0;
    if (rebound) { r.consSel = 0; r.consBone.clear(); }
    if (!a || v0) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    // el peso: solo si lo mostrado es de ESTA restriccion
    const int shown = ConsFind(d, r.consBone);
    if (!rebound && shown >= 0 && r.consWeight->value && r.weight != r.weightShown) {
        d.constraints[(size_t)shown].weight = r.weight;
        r.weightShown = r.weight;
        W3dVrmPut(a, d);
        g_redraw = true;
    }
    const int n = (int)d.constraints.size();
    if (r.consSel >= n) r.consSel = n - 1;
    if (r.consSel < 0) r.consSel = 0;
    const W3dVrmConstraint* c = n ? &d.constraints[(size_t)r.consSel] : NULL;
    r.consBone = c ? c->bone : std::string();
    const bool axis = c && c->kind != "rotation";
    r.consPick->hidden = r.consSrc->hidden = r.consKind->hidden = r.consDel->hidden = !c;
    r.consAxis->hidden = !axis;
    r.consWeight->value = c ? &r.weight : NULL;
    if (c) {
        r.consPick->button->text = c->bone;
        r.consSrc->button->text = c->source;
        r.consKind->button->text = c->kind;
        r.consAxis->button->text = c->axis;
        r.weight = r.weightShown = c->weight;
    }
    const int layout = (c ? 1 : 0) + (axis ? 2 : 0);
    if (layout != r.consLayout) { r.consLayout = layout; PropsLayoutDirty(); g_redraw = true; }
}

// ---- tarjeta EXPRESSIONS ----
// Lista de expresiones (presets y custom) y edicion de sus binds morph/color/textura,
// sobre W3dVrmData::exprs. Los nombres y la lista de presets siguen al plugin de Blender;
// Whisk3D no aplica la preview en runtime, asi que la tarjeta edita los datos que el
// exportador vuelve a escribir.

static const char* const kExprPresets1[] = {
    "happy", "angry", "sad", "relaxed", "surprised", "neutral",
    "aa", "ih", "ou", "ee", "oh", "blink", "blinkLeft", "blinkRight",
    "lookUp", "lookDown", "lookLeft", "lookRight"
};
static const char* const kExprPresets0[] = {
    "neutral", "joy", "angry", "sorrow", "fun", "a", "i", "u", "e", "o",
    "blink", "blink_l", "blink_r", "lookup", "lookdown", "lookleft", "lookright", "unknown"
};
static const char* const kExprOverrides[] = { "none", "block", "blend" };
static const char* const kExprColorTypes1[] = {
    "color", "emissionColor", "shadeColor", "matcapColor", "rimColor", "outlineColor"
};
static const char* const kExprColorProps0[] = {
    "_Color", "_EmissionColor", "_ShadeColor", "_MatCapColor", "_RimColor", "_OutlineColor"
};
static const char* const kExprTexProps0[] = {
    "_MainTex_ST", "_MainTex_ST_S", "_MainTex_ST_T"
};
const int kExprPresetCustom = 1000000;

enum ExprMenuMode {
    EM_EXPR, EM_PRESET, EM_OV_BLINK, EM_OV_LOOK, EM_OV_MOUTH,
    EM_MORPH, EM_COLOR, EM_TEX,
    EM_MORPH_MESH, EM_MORPH_SHAPE,
    EM_COLOR_MAT, EM_COLOR_TYPE,
    EM_TEX_MAT, EM_TEX_PROP
};

PopupMenu* gExprMenu = NULL;
std::vector<std::string> gExprItems;
int gExprMenuMode = -1;

static W3dVrmExpr* ExprCur(W3dVrmData& d, PropsVrmRows& r) {
    if (r.exprSel < 0 || r.exprSel >= (int)d.exprs.size()) return NULL;
    return &d.exprs[(size_t)r.exprSel];
}
static W3dVrmBind* MorphCur(W3dVrmData& d, PropsVrmRows& r) {
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e || r.morphSel < 0 || r.morphSel >= (int)e->binds.size()) return NULL;
    return &e->binds[(size_t)r.morphSel];
}
static W3dVrmColorBind* ColorCur(W3dVrmData& d, PropsVrmRows& r) {
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e || r.colorSel < 0 || r.colorSel >= (int)e->colorBinds.size()) return NULL;
    return &e->colorBinds[(size_t)r.colorSel];
}
static W3dVrmTexBind* TexCur(W3dVrmData& d, PropsVrmRows& r) {
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e || r.texSel < 0 || r.texSel >= (int)e->texBinds.size()) return NULL;
    return &e->texBinds[(size_t)r.texSel];
}

static void CollectMeshes(Object* node, std::vector<Mesh*>& out) {
    if (!node) return;
    for (size_t i = 0; i < node->Childrens.size(); i++) {
        Object* c = node->Childrens[i];
        if (c->getType() == ObjectType::mesh) out.push_back((Mesh*)c);
        CollectMeshes(c, out);
    }
}
static std::vector<Mesh*> ShapeMeshes() {
    std::vector<Mesh*> all, out;
    CollectMeshes(SceneCollection, all);
    const Armature* a = ActiveArm();
    std::vector<Mesh*> any;
    for (size_t i = 0; i < all.size(); i++) {
        if (!all[i] || all[i]->shapeKeys.empty()) continue;
        any.push_back(all[i]);
        if (all[i]->skinArmature == a) out.push_back(all[i]);
    }
    // primero las del avatar activo; si ninguna esta skinneada a el, todas
    return out.empty() ? any : out;
}
static Mesh* FindMeshByName(const std::string& name) {
    if (name.empty()) return NULL;
    std::vector<Mesh*> all;
    CollectMeshes(SceneCollection, all);
    for (size_t i = 0; i < all.size(); i++)
        if (all[i] && all[i]->name == name) return all[i];
    return NULL;
}
static int FindMaterialIndex(const std::string& name) {
    for (size_t i = 0; i < Materials.size(); i++)
        if (Materials[i] && Materials[i]->name == name) return (int)i;
    return -1;
}
static Material* FirstMaterial() {
    for (size_t i = 0; i < Materials.size(); i++) if (Materials[i]) return Materials[i];
    return NULL;
}
static std::string FloatStr(float v) {
    char b[40];
    snprintf(b, sizeof(b), "%g", (double)v);
    return std::string(b);
}
static std::string TargetStr(const std::vector<float>& t) {
    std::string s;
    for (size_t i = 0; i < t.size(); i++) {
        if (i) s += ",";
        s += FloatStr(t[i]);
    }
    return s;
}
static std::string ExprLabel(const W3dVrmData& d, int i) {
    if (i < 0 || i >= (int)d.exprs.size()) return std::string(T("(none)"));
    const W3dVrmExpr& e = d.exprs[(size_t)i];
    if (!e.name.empty()) return e.name;
    return e.preset.empty() ? std::string(T("Expression")) : e.preset;
}
static std::string MorphBindLabel(const W3dVrmExpr& e, int idx) {
    if (idx < 0 || idx >= (int)e.binds.size()) return std::string(T("(none)"));
    const W3dVrmBind& b = e.binds[(size_t)idx];
    std::string s = b.mesh;
    s += " :: ";
    s += b.shape.empty() ? std::string("#") + FloatStr((float)b.shapeIndex) : b.shape;
    s += " (";
    s += FloatStr(b.weight);
    s += ")";
    return s;
}
static std::string ColorBindLabel(const W3dVrmData& d, const W3dVrmExpr& e, int idx) {
    if (idx < 0 || idx >= (int)e.colorBinds.size()) return std::string(T("(none)"));
    const W3dVrmColorBind& b = e.colorBinds[(size_t)idx];
    std::string key = d.spec == 2 ? b.type : b.prop;
    if (key.empty()) key = b.type.empty() ? b.prop : b.type;
    std::string s = b.material;
    if (!key.empty()) s += " ";
    s += key;
    s += " [";
    s += TargetStr(b.target);
    s += "]";
    return s;
}
static std::string TexBindLabel(const W3dVrmData& d, const W3dVrmExpr& e, int idx) {
    if (idx < 0 || idx >= (int)e.texBinds.size()) return std::string(T("(none)"));
    const W3dVrmTexBind& b = e.texBinds[(size_t)idx];
    std::string s = b.material;
    if (d.spec == 1 && !b.prop.empty()) { s += " "; s += b.prop; }
    s += " [";
    s += TargetStr(b.target);
    s += "]";
    return s;
}
static std::string UniqueExprName(W3dVrmData& d, const std::string& base) {
    std::set<std::string> used;
    for (size_t i = 0; i < d.exprs.size(); i++) used.insert(d.exprs[i].name);
    if (!used.count(base)) return base;
    for (int n = 2;; n++) {
        char b[64];
        snprintf(b, sizeof(b), "%s_%d", base.c_str(), n);
        std::string s = b;
        if (!used.count(s)) return s;
    }
}
static void ResetBindSels(PropsVrmRows& r, int exprSel) {
    r.morphSel = -1;
    r.colorSel = -1;
    r.texSel = -1;
    r.boundExpr = exprSel;
}
static void CommitExprName(Armature* a, PropsVrmRows& r, const std::string& name) {
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (r.exprSel < 0 || r.exprSel >= (int)d.exprs.size()) return;
    d.exprs[(size_t)r.exprSel].name = name;
    W3dVrmPut(a, d);
    g_redraw = true;
}

static void ActionExprBinary() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (r.exprSel < 0 || r.exprSel >= (int)d.exprs.size()) return;
    d.exprs[(size_t)r.exprSel].isBinary = r.exprBinaryShown;
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionMorphWeight() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmBind* b = MorphCur(d, r);
    if (!b || !r.morphWeight || !r.morphWeight->value) return;
    b->weight = *r.morphWeight->value;
    W3dVrmPut(a, d);
    g_redraw = true;
}
// color y textura: sin esto el Update pisaba lo tecleado con el valor guardado
static void ActionColorTarget() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmColorBind* b = ColorCur(d, r);
    if (!b) return;
    for (size_t i = 0; i < b->target.size() && i < 4; i++) b->target[i] = r.colorTargetShown[i];
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionTexTarget() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmTexBind* b = TexCur(d, r);
    if (!b) return;
    for (size_t i = 0; i < b->target.size() && i < 4; i++) b->target[i] = r.texTargetShown[i];
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionMorphAdd() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e) return;
    std::vector<Mesh*> ms = ShapeMeshes();
    if (ms.empty()) { Notify(std::string(T("No mesh with shape keys")), true); return; }
    W3dVrmBind b;
    b.mesh = ms[0]->name;
    b.shape = ms[0]->shapeKeys[0].name;
    b.shapeIndex = 0;
    b.weight = 1.0f;
    e->binds.push_back(b);
    r.morphSel = (int)e->binds.size() - 1;
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionMorphRemove() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e || r.morphSel < 0 || r.morphSel >= (int)e->binds.size()) return;
    e->binds.erase(e->binds.begin() + r.morphSel);
    r.morphSel = e->binds.empty() ? -1 : (r.morphSel < (int)e->binds.size() ? r.morphSel : (int)e->binds.size() - 1);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionMorphMove(int dir) {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e) return;
    int n = (int)e->binds.size();
    if (r.morphSel < 0 || r.morphSel >= n) return;
    int j = r.morphSel + dir;
    if (j < 0 || j >= n) return;
    std::swap(e->binds[(size_t)r.morphSel], e->binds[(size_t)j]);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionColorAdd() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e) return;
    Material* m = FirstMaterial();
    if (!m) { Notify(std::string(T("No material")), true); return; }
    W3dVrmColorBind b;
    b.material = m->name;
    b.materialIndex = FindMaterialIndex(m->name);
    if (d.spec == 2) {
        b.type = "color";
        b.prop.clear();
    } else {
        b.prop = "_Color";
        b.type = W3dVrmColorPropToType("_Color");
    }
    b.target.push_back(1.0f); b.target.push_back(1.0f);
    b.target.push_back(1.0f); b.target.push_back(1.0f);
    e->colorBinds.push_back(b);
    r.colorSel = (int)e->colorBinds.size() - 1;
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionColorRemove() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e || r.colorSel < 0 || r.colorSel >= (int)e->colorBinds.size()) return;
    e->colorBinds.erase(e->colorBinds.begin() + r.colorSel);
    r.colorSel = e->colorBinds.empty() ? -1 : (r.colorSel < (int)e->colorBinds.size() ? r.colorSel : (int)e->colorBinds.size() - 1);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionColorMove(int dir) {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e) return;
    int n = (int)e->colorBinds.size();
    if (r.colorSel < 0 || r.colorSel >= n) return;
    int j = r.colorSel + dir;
    if (j < 0 || j >= n) return;
    std::swap(e->colorBinds[(size_t)r.colorSel], e->colorBinds[(size_t)j]);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionTexAdd() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e) return;
    Material* m = FirstMaterial();
    if (!m) { Notify(std::string(T("No material")), true); return; }
    W3dVrmTexBind b;
    b.material = m->name;
    b.materialIndex = FindMaterialIndex(m->name);
    if (d.spec == 1) b.prop = "_MainTex_ST";
    else b.prop.clear();
    b.target.push_back(1.0f); b.target.push_back(1.0f);
    b.target.push_back(0.0f); b.target.push_back(0.0f);
    e->texBinds.push_back(b);
    r.texSel = (int)e->texBinds.size() - 1;
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionTexRemove() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e || r.texSel < 0 || r.texSel >= (int)e->texBinds.size()) return;
    e->texBinds.erase(e->texBinds.begin() + r.texSel);
    r.texSel = e->texBinds.empty() ? -1 : (r.texSel < (int)e->texBinds.size() ? r.texSel : (int)e->texBinds.size() - 1);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionTexMove(int dir) {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    if (!e) return;
    int n = (int)e->texBinds.size();
    if (r.texSel < 0 || r.texSel >= n) return;
    int j = r.texSel + dir;
    if (j < 0 || j >= n) return;
    std::swap(e->texBinds[(size_t)r.texSel], e->texBinds[(size_t)j]);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionExprAdd() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr e;
    if (d.spec == 0) d.spec = 2;   // armature sin datos VRM: nace 1.0
    e.name = UniqueExprName(d, std::string(T("Expression")));
    e.preset.clear();
    e.isPreset = false;
    e.isBinary = false;
    d.exprs.push_back(e);
    r.exprSel = (int)d.exprs.size() - 1;
    ResetBindSels(r, r.exprSel);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionExprRemove() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (r.exprSel < 0 || r.exprSel >= (int)d.exprs.size()) return;
    d.exprs.erase(d.exprs.begin() + r.exprSel);
    if (d.exprs.empty()) r.exprSel = -1;
    else r.exprSel = r.exprSel < (int)d.exprs.size() ? r.exprSel : (int)d.exprs.size() - 1;
    ResetBindSels(r, r.exprSel);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void ActionExprMove(int dir) {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    int n = (int)d.exprs.size();
    if (r.exprSel < 0 || r.exprSel >= n) return;
    int j = r.exprSel + dir;
    if (j < 0 || j >= n) return;
    std::swap(d.exprs[(size_t)r.exprSel], d.exprs[(size_t)j]);
    W3dVrmPut(a, d);
    g_redraw = true;
}
static void PickedExprMenu(int id) {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Armature* a = ActiveArm();
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    switch (gExprMenuMode) {
        case EM_EXPR:
            if (id >= 0 && id < (int)d.exprs.size()) {
                r.exprSel = id;
                ResetBindSels(r, id);
            }
            break;
        case EM_PRESET: {
            W3dVrmExpr* e = ExprCur(d, r);
            if (!e) break;
            if (d.spec == 1) {
                if (id >= 0 && id < (int)(sizeof(kExprPresets0) / sizeof(kExprPresets0[0])))
                    e->preset = kExprPresets0[id];
            } else {
                if (id == kExprPresetCustom) {
                    e->isPreset = false;
                    e->preset.clear();
                } else if (id >= 0 && id < (int)(sizeof(kExprPresets1) / sizeof(kExprPresets1[0]))) {
                    bool taken = false;   // dos expresiones con el mismo preset = JSON con claves repetidas
                    for (size_t i = 0; i < d.exprs.size(); i++)
                        if ((int)i != r.exprSel && d.exprs[i].isPreset && d.exprs[i].preset == kExprPresets1[id]) taken = true;
                    if (taken) { Notify(std::string(T("Preset already used")), true); break; }
                    e->isPreset = true;
                    e->preset = kExprPresets1[id];
                    e->name = e->preset;
                }
            }
            break;
        }
        case EM_OV_BLINK:
            if (r.exprSel >= 0 && r.exprSel < (int)d.exprs.size())
                d.exprs[(size_t)r.exprSel].overrideBlink = (id == 0 ? "none" : (id == 1 ? "block" : "blend"));
            break;
        case EM_OV_LOOK:
            if (r.exprSel >= 0 && r.exprSel < (int)d.exprs.size())
                d.exprs[(size_t)r.exprSel].overrideLookAt = (id == 0 ? "none" : (id == 1 ? "block" : "blend"));
            break;
        case EM_OV_MOUTH:
            if (r.exprSel >= 0 && r.exprSel < (int)d.exprs.size())
                d.exprs[(size_t)r.exprSel].overrideMouth = (id == 0 ? "none" : (id == 1 ? "block" : "blend"));
            break;
        case EM_MORPH:
            if (r.exprSel >= 0 && r.exprSel < (int)d.exprs.size()) {
                W3dVrmExpr* e = &d.exprs[(size_t)r.exprSel];
                r.morphSel = (id >= 0 && id < (int)e->binds.size()) ? id : -1;
            }
            break;
        case EM_COLOR:
            if (r.exprSel >= 0 && r.exprSel < (int)d.exprs.size()) {
                W3dVrmExpr* e = &d.exprs[(size_t)r.exprSel];
                r.colorSel = (id >= 0 && id < (int)e->colorBinds.size()) ? id : -1;
            }
            break;
        case EM_TEX:
            if (r.exprSel >= 0 && r.exprSel < (int)d.exprs.size()) {
                W3dVrmExpr* e = &d.exprs[(size_t)r.exprSel];
                r.texSel = (id >= 0 && id < (int)e->texBinds.size()) ? id : -1;
            }
            break;
        case EM_MORPH_MESH: {
            W3dVrmBind* b = MorphCur(d, r);
            if (!b || id < 0 || id >= (int)gExprItems.size()) break;
            Mesh* m = FindMeshByName(gExprItems[(size_t)id]);
            if (!m || m->shapeKeys.empty()) break;
            int keep = -1;
            for (size_t k = 0; k < m->shapeKeys.size(); k++)
                if (m->shapeKeys[k].name == b->shape) { keep = (int)k; break; }
            if (keep < 0) keep = 0;
            b->mesh = m->name;
            b->shape = m->shapeKeys[(size_t)keep].name;
            b->shapeIndex = keep;
            break;
        }
        case EM_MORPH_SHAPE: {
            W3dVrmBind* b = MorphCur(d, r);
            if (!b || id < 0) break;
            Mesh* m = FindMeshByName(b->mesh);
            if (!m || id >= (int)m->shapeKeys.size()) break;
            b->shape = m->shapeKeys[(size_t)id].name;
            b->shapeIndex = id;
            break;
        }
        case EM_COLOR_MAT: {
            W3dVrmColorBind* b = ColorCur(d, r);
            if (!b || id < 0 || id >= (int)gExprItems.size()) break;
            b->material = gExprItems[(size_t)id];
            b->materialIndex = FindMaterialIndex(b->material);
            break;
        }
        case EM_COLOR_TYPE: {
            W3dVrmColorBind* b = ColorCur(d, r);
            if (!b) break;
            if (d.spec == 1) {
                if (id >= 0 && id < (int)(sizeof(kExprColorProps0) / sizeof(kExprColorProps0[0]))) {
                    b->prop = kExprColorProps0[id];
                    b->type = W3dVrmColorPropToType(b->prop);
                }
            } else {
                if (id >= 0 && id < (int)(sizeof(kExprColorTypes1) / sizeof(kExprColorTypes1[0]))) {
                    b->type = kExprColorTypes1[id];
                    b->prop.clear();
                }
            }
            break;
        }
        case EM_TEX_MAT: {
            W3dVrmTexBind* b = TexCur(d, r);
            if (!b || id < 0 || id >= (int)gExprItems.size()) break;
            b->material = gExprItems[(size_t)id];
            b->materialIndex = FindMaterialIndex(b->material);
            break;
        }
        case EM_TEX_PROP: {
            W3dVrmTexBind* b = TexCur(d, r);
            if (!b || d.spec != 1) break;
            if (id >= 0 && id < (int)(sizeof(kExprTexProps0) / sizeof(kExprTexProps0[0])))
                b->prop = kExprTexProps0[id];
            break;
        }
        default:
            break;
    }
    W3dVrmPut(a, d);
    g_redraw = true;
}

static void OpenExprMenu() {
    if (!PropsActive) return;
    PropsVrmRows& r = PropsActive->vrm;
    Button* b = NULL;
    if (PropButton::running) b = PropButton::running->button;
    if (!b) return;
    Armature* a = ActiveArm();
    if (!a) return;
    int mode = -1;
    if (b == r.exprPick->button) mode = EM_EXPR;
    else if (b == r.exprPreset->button) mode = EM_PRESET;
    else if (b == r.exprOvBlink->button) mode = EM_OV_BLINK;
    else if (b == r.exprOvLook->button) mode = EM_OV_LOOK;
    else if (b == r.exprOvMouth->button) mode = EM_OV_MOUTH;
    else if (b == r.morphPick->button) mode = EM_MORPH;
    else if (b == r.colorPick->button) mode = EM_COLOR;
    else if (b == r.texPick->button) mode = EM_TEX;
    else if (b == r.morphMesh->button) mode = EM_MORPH_MESH;
    else if (b == r.morphShape->button) mode = EM_MORPH_SHAPE;
    else if (b == r.colorMat->button) mode = EM_COLOR_MAT;
    else if (b == r.colorType->button) mode = EM_COLOR_TYPE;
    else if (b == r.texMat->button) mode = EM_TEX_MAT;
    else if (b == r.texProp->button) mode = EM_TEX_PROP;
    if (mode < 0) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, r);
    gExprMenuMode = mode;
    gExprItems.clear();
    if (!gExprMenu) {
        gExprMenu = new PopupMenu();
        gExprMenu->action = PickedExprMenu;
    }
    gExprMenu->Clear();
    if (mode == EM_EXPR) {
        if (!e) { gExprMenu->Add(T("(no expressions)"), -1, (int)IconType::list); }
        else for (int i = 0; i < (int)d.exprs.size(); i++)
            gExprMenu->Add(ExprLabel(d, i), i, (int)IconType::list)->green = (i == r.exprSel);
    } else if (mode == EM_PRESET) {
        if (!e) { gExprMenu->Add(T("(no expression)"), -1, (int)IconType::list); }
        else if (d.spec == 1) {
            for (int i = 0; i < (int)(sizeof(kExprPresets0) / sizeof(kExprPresets0[0])); i++)
                gExprMenu->Add(kExprPresets0[i], i, (int)IconType::list)->green = (e->preset == kExprPresets0[i]);
        } else {
            for (int i = 0; i < (int)(sizeof(kExprPresets1) / sizeof(kExprPresets1[0])); i++)
                gExprMenu->Add(kExprPresets1[i], i, (int)IconType::list)->green = (e->isPreset && e->preset == kExprPresets1[i]);
            gExprMenu->Add(T("(custom)"), kExprPresetCustom, (int)IconType::list)->green = !e->isPreset;
        }
    } else if (mode == EM_OV_BLINK || mode == EM_OV_LOOK || mode == EM_OV_MOUTH) {
        if (!e) {
            gExprMenu->Add(T("(no expression)"), -1, (int)IconType::list);
        } else {
            std::string ov = mode == EM_OV_BLINK ? e->overrideBlink : (mode == EM_OV_LOOK ? e->overrideLookAt : e->overrideMouth);
            for (int i = 0; i < 3; i++)
                gExprMenu->Add(kExprOverrides[i], i, (int)IconType::list)->green = (ov == kExprOverrides[i]);
        }
    } else if (mode == EM_MORPH) {
        if (!e || e->binds.empty()) gExprMenu->Add(T("(no morph binds)"), -1, (int)IconType::list);
        else for (int i = 0; i < (int)e->binds.size(); i++)
            gExprMenu->Add(MorphBindLabel(*e, i), i, (int)IconType::list)->green = (i == r.morphSel);
    } else if (mode == EM_COLOR) {
        if (!e || e->colorBinds.empty()) gExprMenu->Add(T("(no color binds)"), -1, (int)IconType::list);
        else for (int i = 0; i < (int)e->colorBinds.size(); i++)
            gExprMenu->Add(ColorBindLabel(d, *e, i), i, (int)IconType::list)->green = (i == r.colorSel);
    } else if (mode == EM_TEX) {
        if (!e || e->texBinds.empty()) gExprMenu->Add(T("(no texture binds)"), -1, (int)IconType::list);
        else for (int i = 0; i < (int)e->texBinds.size(); i++)
            gExprMenu->Add(TexBindLabel(d, *e, i), i, (int)IconType::list)->green = (i == r.texSel);
    } else if (mode == EM_MORPH_MESH || mode == EM_MORPH_SHAPE) {
        W3dVrmBind* b = MorphCur(d, r);
        if (!b) { gExprMenu->Add(T("(no morph bind)"), -1, (int)IconType::list); }
        else if (mode == EM_MORPH_MESH) {
            std::vector<Mesh*> ms = ShapeMeshes();
            gExprItems.clear();
            for (size_t i = 0; i < ms.size(); i++) gExprItems.push_back(ms[i]->name);
            if (gExprItems.empty()) gExprMenu->Add(T("(no mesh with shape keys)"), -1, (int)IconType::list);
            else for (int i = 0; i < (int)gExprItems.size(); i++)
                gExprMenu->Add(gExprItems[i], i, (int)IconType::list)->green = (gExprItems[i] == b->mesh);
        } else {
            Mesh* m = FindMeshByName(b->mesh);
            if (!m) gExprMenu->Add(T("(mesh missing)"), -1, (int)IconType::list);
            else for (size_t i = 0; i < m->shapeKeys.size(); i++)
                gExprMenu->Add(m->shapeKeys[i].name, (int)i, (int)IconType::list)->green = (i == (size_t)b->shapeIndex);
        }
    } else if (mode == EM_COLOR_MAT || mode == EM_TEX_MAT) {
        W3dVrmColorBind* cb = mode == EM_COLOR_MAT ? ColorCur(d, r) : NULL;
        W3dVrmTexBind* tb = mode == EM_TEX_MAT ? TexCur(d, r) : NULL;
        const std::string now = cb ? cb->material : (tb ? tb->material : std::string());
        gExprItems.clear();
        for (size_t i = 0; i < Materials.size(); i++)
            if (Materials[i]) gExprItems.push_back(Materials[i]->name);
        if (gExprItems.empty()) gExprMenu->Add(T("(no material)"), -1, (int)IconType::list);
        else for (int i = 0; i < (int)gExprItems.size(); i++)
            gExprMenu->Add(gExprItems[i], i, (int)IconType::list)->green = (gExprItems[i] == now);
    } else if (mode == EM_COLOR_TYPE) {
        W3dVrmColorBind* b = ColorCur(d, r);
        if (!b) gExprMenu->Add(T("(no color bind)"), -1, (int)IconType::list);
        else if (d.spec == 1) {
            std::string now = b->prop.empty() ? b->type : b->prop;
            for (int i = 0; i < (int)(sizeof(kExprColorProps0) / sizeof(kExprColorProps0[0])); i++)
                gExprMenu->Add(kExprColorProps0[i], i, (int)IconType::list)->green = (now == kExprColorProps0[i]);
        } else {
            for (int i = 0; i < (int)(sizeof(kExprColorTypes1) / sizeof(kExprColorTypes1[0])); i++)
                gExprMenu->Add(kExprColorTypes1[i], i, (int)IconType::list)->green = (b->type == kExprColorTypes1[i]);
        }
    } else if (mode == EM_TEX_PROP) {
        W3dVrmTexBind* b = TexCur(d, r);
        if (!b) gExprMenu->Add(T("(no texture bind)"), -1, (int)IconType::list);
        else {
            std::string now = b->prop;
            for (int i = 0; i < (int)(sizeof(kExprTexProps0) / sizeof(kExprTexProps0[0])); i++) {
                gExprItems.push_back(kExprTexProps0[i]);
                gExprMenu->Add(kExprTexProps0[i], i, (int)IconType::list)->green = (now == kExprTexProps0[i]);
            }
        }
    }
    PropsOpenMenuUnderButton(gExprMenu, b);
}

static void ActionExprMoveUp() { ActionExprMove(-1); }
static void ActionExprMoveDown() { ActionExprMove(1); }
static void ActionMorphMoveUp() { ActionMorphMove(-1); }
static void ActionMorphMoveDown() { ActionMorphMove(1); }
static void ActionColorMoveUp() { ActionColorMove(-1); }
static void ActionColorMoveDown() { ActionColorMove(1); }
static void ActionTexMoveUp() { ActionTexMove(-1); }
static void ActionTexMoveDown() { ActionTexMove(1); }

static void SetRowEnabled(PropButtonRow* row, bool add, bool del, bool up, bool down) {
    if (!row) return;
    if (row->buttons.size() > 0) row->buttons[0]->visible = add;
    if (row->buttons.size() > 1) row->buttons[1]->visible = del;
    if (row->buttons.size() > 2) row->buttons[2]->visible = up;
    if (row->buttons.size() > 3) row->buttons[3]->visible = down;
}

// ---- vista previa: aplica los binds morph a las shape keys (color y textura no) ----
std::map<std::string, std::vector<float> > gPrevWeights;   // malla -> pesos antes de la preview

static void RestorePreview() {
    for (std::map<std::string, std::vector<float> >::const_iterator it = gPrevWeights.begin(); it != gPrevWeights.end(); ++it) {
        Mesh* m = FindMeshByName(it->first);
        if (!m) continue;
        for (size_t k = 0; k < it->second.size() && k < m->shapeKeys.size(); k++) m->SetShapeWeight((int)k, it->second[k]);
    }
    gPrevWeights.clear();
    g_redraw = true;
}
static void ZeroForPreview(Mesh* m) {
    if (!m || gPrevWeights.count(m->name)) return;
    std::vector<float>& w = gPrevWeights[m->name];
    for (size_t k = 0; k < m->shapeKeys.size(); k++) {
        w.push_back(k < m->shapeWeights.size() ? m->shapeWeights[k] : 0.0f);
        m->SetShapeWeight((int)k, 0.0f);
    }
}
static void ActionExprPreview() {
    Armature* a = ActiveArm();
    if (!a || !PropsActive) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    W3dVrmExpr* e = ExprCur(d, PropsActive->vrm);
    if (!e) return;
    RestorePreview();   // partir siempre del estado original
    std::vector<Mesh*> ms = ShapeMeshes();
    for (size_t i = 0; i < ms.size(); i++) ZeroForPreview(ms[i]);
    for (size_t i = 0; i < e->binds.size(); i++) {
        const W3dVrmBind& b = e->binds[i];
        Mesh* m = FindMeshByName(b.mesh);
        if (!m) continue;
        ZeroForPreview(m);
        int sk = b.shapeIndex;
        for (size_t k = 0; k < m->shapeKeys.size(); k++)
            if (m->shapeKeys[k].name == b.shape) { sk = (int)k; break; }
        if (sk >= 0 && sk < (int)m->shapeKeys.size()) m->SetShapeWeight(sk, b.weight);
    }
    g_redraw = true;
}

static void BuildExpressions(Properties* p) {
    PropsVrmRows& r = p->vrm;
    r.expr = new GroupPropertie(T("VRM Expressions"));
    r.expr->open = false;
    r.exprPick = FpButton(T("Expression"), OpenExprMenu);
    r.expr->properties.push_back(r.exprPick);
    r.exprRow = new PropButtonRow();
    r.exprRow->Add(T("Add"), ActionExprAdd);
    r.exprRow->Add(T("Remove"), ActionExprRemove);
    r.exprRow->Add(T("Move up"), ActionExprMoveUp);
    r.exprRow->Add(T("Move down"), ActionExprMoveDown);
    r.expr->properties.push_back(r.exprRow);
    r.exprName = new PropText(T("Name"), "");
    r.expr->properties.push_back(r.exprName);
    r.exprPreset = FpButton(T("Preset"), OpenExprMenu);
    r.expr->properties.push_back(r.exprPreset);
    r.exprBinary = new PropBool(T("Binary"));
    r.exprBinary->onChange = ActionExprBinary;
    r.expr->properties.push_back(r.exprBinary);
    r.exprOvBlink = FpButton(T("Blink override"), OpenExprMenu);
    r.expr->properties.push_back(r.exprOvBlink);
    r.exprOvLook = FpButton(T("Look at override"), OpenExprMenu);
    r.expr->properties.push_back(r.exprOvLook);
    r.exprOvMouth = FpButton(T("Mouth override"), OpenExprMenu);
    r.expr->properties.push_back(r.exprOvMouth);
    r.exprStatus = new PropText(T("Expressions"), "");
    r.exprStatus->onClick = PropsLayoutDirty;   // solo lectura
    r.expr->properties.push_back(r.exprStatus);
    PropButtonRow* preview = new PropButtonRow();
    preview->Add(T("Preview"), ActionExprPreview);
    preview->Add(T("Restore"), RestorePreview);
    r.expr->properties.push_back(preview);

    r.morphPick = FpButton(T("Morph bind"), OpenExprMenu);
    r.expr->properties.push_back(r.morphPick);
    r.morphRow = new PropButtonRow();
    r.morphRow->Add(T("Add"), ActionMorphAdd);
    r.morphRow->Add(T("Remove"), ActionMorphRemove);
    r.morphRow->Add(T("Move up"), ActionMorphMoveUp);
    r.morphRow->Add(T("Move down"), ActionMorphMoveDown);
    r.expr->properties.push_back(r.morphRow);
    r.morphMesh = FpButton(T("Mesh"), OpenExprMenu);
    r.expr->properties.push_back(r.morphMesh);
    r.morphShape = FpButton(T("Shape key"), OpenExprMenu);
    r.expr->properties.push_back(r.morphShape);
    r.morphWeight = new PropFloat(T("Weight"), "");
    r.morphWeight->SetRange(0.0f, 1.0f);
    r.morphWeight->fineStep = 0.01f;
    r.morphWeight->thickStep = 0.1f;
    r.morphWeight->onChange = ActionMorphWeight;
    r.expr->properties.push_back(r.morphWeight);

    r.colorPick = FpButton(T("Color bind"), OpenExprMenu);
    r.expr->properties.push_back(r.colorPick);
    r.colorRow = new PropButtonRow();
    r.colorRow->Add(T("Add"), ActionColorAdd);
    r.colorRow->Add(T("Remove"), ActionColorRemove);
    r.colorRow->Add(T("Move up"), ActionColorMoveUp);
    r.colorRow->Add(T("Move down"), ActionColorMoveDown);
    r.expr->properties.push_back(r.colorRow);
    r.colorMat = FpButton(T("Material"), OpenExprMenu);
    r.expr->properties.push_back(r.colorMat);
    r.colorType = FpButton(T("Type / property"), OpenExprMenu);
    r.expr->properties.push_back(r.colorType);
    const char* colorLabels[4] = { "R", "G", "B", "A" };
    for (int i = 0; i < 4; i++) {
        r.colorTarget[i] = new PropFloat(colorLabels[i], "");
        r.colorTarget[i]->onChange = ActionColorTarget;
        r.expr->properties.push_back(r.colorTarget[i]);
    }

    r.texPick = FpButton(T("Texture bind"), OpenExprMenu);
    r.expr->properties.push_back(r.texPick);
    r.texRow = new PropButtonRow();
    r.texRow->Add(T("Add"), ActionTexAdd);
    r.texRow->Add(T("Remove"), ActionTexRemove);
    r.texRow->Add(T("Move up"), ActionTexMoveUp);
    r.texRow->Add(T("Move down"), ActionTexMoveDown);
    r.expr->properties.push_back(r.texRow);
    r.texMat = FpButton(T("Material"), OpenExprMenu);
    r.expr->properties.push_back(r.texMat);
    r.texProp = FpButton(T("Property"), OpenExprMenu);
    r.expr->properties.push_back(r.texProp);
    const char* texLabels[4] = { "Value 1", "Value 2", "Value 3", "Value 4" };
    for (int i = 0; i < 4; i++) {
        r.texTarget[i] = new PropFloat(texLabels[i], "");
        r.texTarget[i]->onChange = ActionTexTarget;
        r.expr->properties.push_back(r.texTarget[i]);
    }

    p->GroupProperties.push_back(r.expr);
}

static void UpdateExpressions(PropsVrmRows& r, Armature* a, bool rebound) {
    r.expr->visible = (a != NULL);
    if (!a) return;
    W3dVrmData d;
    W3dVrmTake(a, d);
    const bool v0 = (d.spec == 1);
    if (rebound) {
        r.exprSel = -1;
        r.morphSel = r.colorSel = r.texSel = -1;
        r.boundExpr = -1;
        r.exprLayout = -1;
    }
    if (d.exprs.empty()) r.exprSel = -1;
    else if (r.exprSel < 0 || r.exprSel >= (int)d.exprs.size()) r.exprSel = 0;
    if (r.boundExpr != r.exprSel) {
        r.morphSel = r.colorSel = r.texSel = -1;
        r.boundExpr = r.exprSel;
    }
    W3dVrmExpr* e = ExprCur(d, r);
    if (e) {
        if (r.morphSel < 0 || r.morphSel >= (int)e->binds.size()) r.morphSel = e->binds.empty() ? -1 : 0;
        if (r.colorSel < 0 || r.colorSel >= (int)e->colorBinds.size()) r.colorSel = e->colorBinds.empty() ? -1 : 0;
        if (r.texSel < 0 || r.texSel >= (int)e->texBinds.size()) r.texSel = e->texBinds.empty() ? -1 : 0;
    } else {
        r.morphSel = r.colorSel = r.texSel = -1;
    }
    const bool hasExpr = (e != NULL);
    const bool hasMorph = hasExpr && r.morphSel >= 0 && r.morphSel < (int)e->binds.size();
    const bool hasColor = hasExpr && r.colorSel >= 0 && r.colorSel < (int)e->colorBinds.size();
    const bool hasTex = hasExpr && r.texSel >= 0 && r.texSel < (int)e->texBinds.size();
    const bool canMorph = hasExpr && !ShapeMeshes().empty();
    const bool canColor = hasExpr && !Materials.empty();
    const bool canTex = hasExpr && !Materials.empty();

    r.exprPick->hidden = !hasExpr;
    r.exprPick->button->text = hasExpr ? ExprLabel(d, r.exprSel) : std::string(T("(none)"));
    r.exprName->hidden = !hasExpr;
    if (hasExpr) {
        if (!rebound && TextFieldLive(&r.exprName->field)) {
            if (r.exprName->field.text != r.exprNameShown) {
                r.exprNameShown = r.exprName->field.text;
                CommitExprName(a, r, r.exprNameShown);
            }
        } else {
            if (r.exprName->field.text != e->name) { r.exprName->field.SetText(e->name); g_redraw = true; }
            r.exprNameShown = e->name;
        }
    }
    std::string presetLabel;
    if (hasExpr)
        presetLabel = v0 ? (e->preset.empty() ? std::string(T("unknown")) : e->preset)
                         : (e->isPreset ? (e->preset.empty() ? e->name : e->preset) : std::string(T("(custom)")));
    r.exprPreset->hidden = !hasExpr;
    r.exprPreset->button->text = presetLabel;
    r.exprBinary->value = hasExpr ? &r.exprBinaryShown : NULL;
    if (hasExpr && r.exprBinaryShown != e->isBinary) r.exprBinaryShown = e->isBinary;
    r.exprOvBlink->hidden = !hasExpr || v0;
    r.exprOvLook->hidden = !hasExpr || v0;
    r.exprOvMouth->hidden = !hasExpr || v0;
    if (hasExpr && !v0) {
        r.exprOvBlink->button->text = e->overrideBlink.empty() ? std::string(T("none")) : e->overrideBlink;
        r.exprOvLook->button->text = e->overrideLookAt.empty() ? std::string(T("none")) : e->overrideLookAt;
        r.exprOvMouth->button->text = e->overrideMouth.empty() ? std::string(T("none")) : e->overrideMouth;
    }

    char status[192];
    snprintf(status, sizeof(status), "%d expr | %d morph | %d color | %d tex",
             (int)d.exprs.size(),
             e ? (int)e->binds.size() : 0,
             e ? (int)e->colorBinds.size() : 0,
             e ? (int)e->texBinds.size() : 0);
    if (r.exprStatus->field.text != status) { r.exprStatus->field.SetText(status); g_redraw = true; }

    if (hasMorph) r.morphPick->button->text = MorphBindLabel(*e, r.morphSel);
    else if (hasExpr) r.morphPick->button->text = e->binds.empty() ? std::string(T("(no morph binds)")) : std::string(T("(none)"));
    else r.morphPick->button->text = std::string(T("(none)"));
    r.morphPick->hidden = !hasMorph;
    r.morphMesh->hidden = !hasMorph;
    r.morphShape->hidden = !hasMorph;
    r.morphWeight->value = hasMorph ? &r.morphWeightShown : NULL;
    if (hasMorph) {
        const W3dVrmBind& b = e->binds[(size_t)r.morphSel];
        r.morphMesh->button->text = b.mesh.empty() ? std::string(T("(none)")) : b.mesh;
        Mesh* m = FindMeshByName(b.mesh);
        if (m && b.shapeIndex >= 0 && b.shapeIndex < (int)m->shapeKeys.size())
            r.morphShape->button->text = m->shapeKeys[(size_t)b.shapeIndex].name;
        else
            r.morphShape->button->text = b.shape.empty() ? std::string(T("(none)")) : b.shape;
        r.morphWeight->value = &r.morphWeightShown;
        r.morphWeightShown = b.weight;
    } else {
        r.morphWeight->value = NULL;
    }
    SetRowEnabled(r.exprRow, true, hasExpr, hasExpr && r.exprSel > 0, hasExpr && r.exprSel < (int)d.exprs.size() - 1);
    SetRowEnabled(r.morphRow, canMorph, hasMorph, hasMorph && r.morphSel > 0,
                  hasMorph && e && r.morphSel < (int)e->binds.size() - 1);

    if (hasColor) r.colorPick->button->text = ColorBindLabel(d, *e, r.colorSel);
    else if (hasExpr) r.colorPick->button->text = e->colorBinds.empty() ? std::string(T("(no color binds)")) : std::string(T("(none)"));
    else r.colorPick->button->text = std::string(T("(none)"));
    r.colorPick->hidden = !hasColor;
    r.colorMat->hidden = !hasColor;
    r.colorType->hidden = !hasColor;
    if (hasColor) {
        const W3dVrmColorBind& b = e->colorBinds[(size_t)r.colorSel];
        r.colorMat->button->text = b.material.empty() ? std::string(T("(none)")) : b.material;
        std::string key = v0 ? (b.prop.empty() ? b.type : b.prop) : (b.type.empty() ? b.prop : b.type);
        r.colorType->button->text = key.empty() ? std::string(T("(none)")) : key;
        int n = (int)b.target.size();
        if (n < 1) n = 1;
        if (n > 4) n = 4;
        r.colorNShown = n;
        for (int i = 0; i < 4; i++) {
            const bool show = (i < n);
            r.colorTarget[i]->value = show ? &r.colorTargetShown[i] : NULL;
            if (show) r.colorTargetShown[i] = b.target[(size_t)i];
        }
    } else {
        for (int i = 0; i < 4; i++) { r.colorTarget[i]->value = NULL; }
    }
    SetRowEnabled(r.colorRow, canColor, hasColor, hasColor && r.colorSel > 0,
                  hasColor && e && r.colorSel < (int)e->colorBinds.size() - 1);

    if (hasTex) r.texPick->button->text = TexBindLabel(d, *e, r.texSel);
    else if (hasExpr) r.texPick->button->text = e->texBinds.empty() ? std::string(T("(no texture binds)")) : std::string(T("(none)"));
    else r.texPick->button->text = std::string(T("(none)"));
    r.texPick->hidden = !hasTex;
    r.texMat->hidden = !hasTex;
    r.texProp->hidden = !hasTex || d.spec != 1;
    if (hasTex) {
        const W3dVrmTexBind& b = e->texBinds[(size_t)r.texSel];
        r.texMat->button->text = b.material.empty() ? std::string(T("(none)")) : b.material;
        r.texProp->button->text = v0 ? (b.prop.empty() ? std::string(T("_MainTex_ST")) : b.prop)
                                    : std::string(T("(1.0)"));
        int n = (int)b.target.size();
        if (n < 1) n = 1;
        if (n > 4) n = 4;
        r.texNShown = n;
        for (int i = 0; i < 4; i++) {
            const bool show = (i < n);
            r.texTarget[i]->value = show ? &r.texTargetShown[i] : NULL;
            if (show) r.texTargetShown[i] = b.target[(size_t)i];
        }
        const char* labels0[4] = { "Value 1", "Value 2", "Value 3", "Value 4" };
        const char* labels1[4] = { "Scale X", "Scale Y", "Offset X", "Offset Y" };
        const char* (*labels)[4] = v0 ? &labels0 : &labels1;
        for (int i = 0; i < 4; i++)
            if (r.texTarget[i]->name != (*labels)[i]) r.texTarget[i]->name = (*labels)[i];
    } else {
        for (int i = 0; i < 4; i++) r.texTarget[i]->value = NULL;
    }
    SetRowEnabled(r.texRow, canTex, hasTex, hasTex && r.texSel > 0,
                  hasTex && e && r.texSel < (int)e->texBinds.size() - 1);

    const int layout = (r.colorNShown << 8) | (r.texNShown << 12) | (hasExpr ? 1 : 0) | (hasMorph ? 2 : 0) | (hasColor ? 4 : 0) | (hasTex ? 8 : 0) |
                       (v0 ? 16 : 0) | (canMorph ? 32 : 0) | (canColor ? 64 : 0) | (canTex ? 128 : 0);
    if (layout != r.exprLayout) { r.exprLayout = layout; PropsLayoutDirty(); g_redraw = true; }
}

// ---- miniatura: PNG o JPEG, se guardan los bytes tal cual dentro del proyecto ----
void PickedThumbnail(const std::string& path) {
    Armature* a = ActiveArm();
    if (!a) return;
    std::ifstream f(path.c_str(), std::ios::binary);
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const bool png = bytes.size() > 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G';
    const bool jpg = bytes.size() > 3 && bytes[0] == 0xFF && bytes[1] == 0xD8;
    if (!png && !jpg) { Notify(std::string(T("The thumbnail must be a PNG or JPEG")), true); return; }
    W3dVrmData d;
    W3dVrmTake(a, d);
    if (d.spec == 0) d.spec = 2;
    d.thumbnail.swap(bytes);
    d.thumbnailMime = png ? "image/png" : "image/jpeg";
    W3dVrmPut(a, d);
    Notify(std::string(T("Thumbnail loaded")), false);
    PropsLayoutDirty();
    g_redraw = true;
}
void ChooseThumbnail() {
    if (!ActiveArm()) return;
    OpenFileBrowser(T("Load image"), T("Open"), ".png .jpg .jpeg", PickedThumbnail);
}

// ---- tarjeta SPRING COLLIDERS: colliders (uno a la vez) y con que grupos choca cada cadena ----
// filas locales (no en Properties.h): no recompila medio editor
struct SpringRows {
    GroupPropertie* card;
    PropButton *pick, *bone, *groups, *add, *del, *chain, *mask;
    PropBool* capsule;
    PropFloat* num[7];          // radio, offset XYZ, punta XYZ
    float val[7], shownVal[7];
    bool cap, shownCap;
    int sel, shown, layout;
    std::string chainBone;
};
std::map<Properties*, SpringRows> gSpringRows;
enum SpringMenu { SM_PICK, SM_ADD, SM_BONE, SM_GROUPS, SM_CHAIN, SM_MASK };
PopupMenu* gSpringMenu = NULL;
int gSpringMode = SM_PICK;
std::vector<std::string> gSpringItems;

SpringRows* SpringCurrent() {
    std::map<Properties*, SpringRows>::iterator it = gSpringRows.find(PropsActive);
    return it == gSpringRows.end() ? NULL : &it->second;
}
// grupos = bits (sin nombre en los datos). Se muestran 1..16; el resto se conserva
std::string GroupText(unsigned m) {
    if (m == 0xFFFFFFFFu) return T("All");
    std::string s;
    for (int g = 0; g < 32; g++) {
        if (!(m & (1u << g))) continue;
        char b[8];
        snprintf(b, sizeof(b), "%d", g + 1);
        if (!s.empty()) s += ", ";
        s += b;
    }
    return s.empty() ? std::string(T("(none)")) : s;
}
float* ColSlot(W3dSpringCol& c, int i) {
    if (i == 0) return &c.radius;
    Vector3& v = (i < 4) ? c.offset : c.tail;
    const int axis = (i - 1) % 3;
    return axis == 0 ? &v.x : (axis == 1 ? &v.y : &v.z);
}
void PutSpring(Armature* a, const W3dSpringData& d) {
    W3dSpringPut(a, d);
    W3dSpringWake(a);
    g_redraw = true;
}
bool IsUnder(const Armature* a, int bone, const std::string& root) {
    for (int guard = 0; bone >= 0 && guard < (int)a->bones.size() + 1; guard++) {
        if (a->bones[(size_t)bone].name == root) return true;
        bone = a->bones[(size_t)bone].parent;
    }
    return false;
}

void PickedSpring(int id) {
    Armature* a = ActiveArm();
    SpringRows* r = SpringCurrent();
    if (!a || !r || id < 0 || id >= (int)gSpringItems.size()) return;
    const std::string v = gSpringItems[(size_t)id];
    W3dSpringData d;
    W3dSpringTake(a, d);
    if (gSpringMode == SM_PICK) { r->sel = id; r->shown = -1; g_redraw = true; return; }
    if (gSpringMode == SM_CHAIN) { r->chainBone = v; g_redraw = true; return; }
    if (gSpringMode == SM_ADD) {
        W3dSpringCol c;
        c.bone = v;
        c.radius = 0.05f;
        d.cols.push_back(c);
        r->sel = (int)d.cols.size() - 1;
        r->shown = -1;
    } else if (gSpringMode == SM_MASK) {
        // toda la cadena: el exportador junta las mascaras de sus huesos
        unsigned mask = 0xFFFFFFFFu;
        for (size_t i = 0; i < d.list.size(); i++) if (d.list[i].first == r->chainBone) mask = d.list[i].second.colMask;
        mask = id == 0 ? 0xFFFFFFFFu : (mask == 0xFFFFFFFFu ? (1u << (id - 1)) : (mask ^ (1u << (id - 1))));
        for (size_t i = 0; i < d.list.size(); i++)
            for (size_t b = 0; b < a->bones.size(); b++)
                if (a->bones[b].name == d.list[i].first && IsUnder(a, (int)b, r->chainBone)) d.list[i].second.colMask = mask;
    } else {
        if (r->sel < 0 || r->sel >= (int)d.cols.size()) return;
        W3dSpringCol& c = d.cols[(size_t)r->sel];
        if (gSpringMode == SM_BONE) c.bone = v;
        else c.groups = id == 0 ? 0xFFFFFFFFu : (c.groups == 0xFFFFFFFFu ? (1u << (id - 1)) : (c.groups ^ (1u << (id - 1))));
    }
    PutSpring(a, d);
}

void OpenSpring() {
    Armature* a = ActiveArm();
    SpringRows* r = SpringCurrent();
    if (!a || !r) return;
    PropButton* const rows[6] = { r->pick, r->add, r->bone, r->groups, r->chain, r->mask };
    PropButton* b = NULL;
    for (int i = 0; i < 6; i++) if (rows[i] == PropButton::running) { gSpringMode = i; b = rows[i]; }
    if (!b) return;
    W3dSpringData d;
    W3dSpringTake(a, d);
    gSpringItems.clear();
    unsigned mask = 0;
    std::string now;
    const bool sel = r->sel >= 0 && r->sel < (int)d.cols.size();
    if (gSpringMode == SM_PICK) {
        for (size_t i = 0; i < d.cols.size(); i++) {
            char n[16];
            snprintf(n, sizeof(n), "%d: ", (int)i + 1);
            gSpringItems.push_back(n + d.cols[i].bone);
        }
    } else if (gSpringMode == SM_ADD || gSpringMode == SM_BONE) {
        for (size_t i = 0; i < a->bones.size(); i++) gSpringItems.push_back(a->bones[i].name);
        if (gSpringMode == SM_BONE && sel) now = d.cols[(size_t)r->sel].bone;
    } else if (gSpringMode == SM_CHAIN) {
        for (size_t i = 0; i < d.list.size(); i++) gSpringItems.push_back(d.list[i].first);
        now = r->chainBone;
    } else {
        if (gSpringMode == SM_GROUPS) { if (!sel) return; mask = d.cols[(size_t)r->sel].groups; }
        else for (size_t i = 0; i < d.list.size(); i++) if (d.list[i].first == r->chainBone) mask = d.list[i].second.colMask;
        gSpringItems.push_back(T("All"));
        for (int g = 1; g <= 16; g++) {
            char n[8];
            snprintf(n, sizeof(n), "%d", g);
            gSpringItems.push_back(n);
        }
    }
    if (gSpringItems.empty()) return;
    if (!gSpringMenu) { gSpringMenu = new PopupMenu(); gSpringMenu->action = PickedSpring; }
    gSpringMenu->Clear();
    const bool isMask = gSpringMode == SM_GROUPS || gSpringMode == SM_MASK;
    for (int k = 0; k < (int)gSpringItems.size(); k++) {
        const bool on = isMask ? (k == 0 ? mask == 0xFFFFFFFFu : (mask != 0xFFFFFFFFu && (mask & (1u << (k - 1)))))
                        : (gSpringMode == SM_PICK ? k == r->sel : gSpringItems[(size_t)k] == now);
        gSpringMenu->Add(gSpringItems[(size_t)k], k, (int)IconType::list)->green = on;
    }
    PropsOpenMenuUnderButton(gSpringMenu, b->button);
}

void RemoveCollider() {
    Armature* a = ActiveArm();
    SpringRows* r = SpringCurrent();
    if (!a || !r) return;
    W3dSpringData d;
    W3dSpringTake(a, d);
    if (r->sel < 0 || r->sel >= (int)d.cols.size()) return;
    d.cols.erase(d.cols.begin() + r->sel);
    r->shown = -1;
    PutSpring(a, d);
}

void BuildSpring(Properties* p) {
    SpringRows r;
    r.card = new GroupPropertie(T("VRM Spring Colliders"));
    r.card->open = false;
    r.pick = FpButton(T("Collider"), OpenSpring);
    r.bone = FpButton(T("Bone"), OpenSpring);
    r.groups = FpButton(T("In groups"), OpenSpring);
    r.chain = FpButton(T("Chain root"), OpenSpring);
    r.mask = FpButton(T("Collides with"), OpenSpring);
    r.add = new PropButton(T("Add collider"));
    r.add->action = OpenSpring;
    r.del = new PropButton(T("Remove collider"));
    r.del->action = RemoveCollider;
    r.capsule = new PropBool(T("Capsule"));
    static const char* const names[7] = { "Radius", "Offset X", "Offset Y", "Offset Z", "Tail X", "Tail Y", "Tail Z" };
    for (int i = 0; i < 7; i++) {
        r.num[i] = new PropFloat(T(names[i]), "m");
        r.num[i]->SetRange(i == 0 ? 0.0f : -10.0f, 10.0f);
        r.num[i]->fineStep = 0.005f;
        r.num[i]->thickStep = 0.05f;
        r.val[i] = r.shownVal[i] = 0.0f;
    }
    r.card->properties.push_back(r.pick);
    r.card->properties.push_back(r.bone);
    r.card->properties.push_back(r.num[0]);
    for (int i = 1; i < 4; i++) r.card->properties.push_back(r.num[i]);
    r.card->properties.push_back(r.capsule);
    for (int i = 4; i < 7; i++) r.card->properties.push_back(r.num[i]);
    r.card->properties.push_back(r.groups);
    r.card->properties.push_back(r.add);
    r.card->properties.push_back(r.del);
    r.card->properties.push_back(r.chain);
    r.card->properties.push_back(r.mask);
    r.cap = r.shownCap = false;
    r.sel = 0;
    r.shown = -1;
    r.layout = -1;
    p->GroupProperties.push_back(r.card);
    gSpringRows[p] = r;
}

void UpdateSpring(Properties* p, Armature* a, bool rebound) {
    std::map<Properties*, SpringRows>::iterator it = gSpringRows.find(p);
    if (it == gSpringRows.end()) return;
    SpringRows& r = it->second;
    r.card->visible = (a != NULL);
    if (rebound) { r.sel = 0; r.shown = -1; r.chainBone.clear(); r.layout = -1; }
    if (!a) return;
    W3dSpringData d;
    W3dSpringTake(a, d);
    const int n = (int)d.cols.size();
    if (r.sel >= n) r.sel = n - 1;
    if (r.sel < 0) r.sel = 0;
    // lo tecleado, solo si las filas muestran ESTE collider
    if (n && r.shown == r.sel) {
        W3dSpringCol& c = d.cols[(size_t)r.sel];
        bool changed = false;
        if (r.cap != r.shownCap) { c.capsule = r.cap; changed = true; }
        for (int i = 0; i < 7; i++)
            if (r.num[i]->value && r.val[i] != r.shownVal[i]) { *ColSlot(c, i) = r.val[i]; changed = true; }
        if (changed) PutSpring(a, d);
    }
    W3dSpringCol c = n ? d.cols[(size_t)r.sel] : W3dSpringCol();
    r.pick->hidden = r.bone->hidden = r.groups->hidden = r.del->hidden = (n == 0);
    r.capsule->value = n ? &r.cap : NULL;
    r.cap = r.shownCap = c.capsule;
    for (int i = 0; i < 7; i++) {
        r.num[i]->value = (n && (i < 4 || c.capsule)) ? &r.val[i] : NULL;
        r.val[i] = r.shownVal[i] = *ColSlot(c, i);
    }
    if (n) {
        char num[16];
        snprintf(num, sizeof(num), "%d: ", r.sel + 1);
        r.pick->button->text = num + c.bone;
        r.bone->button->text = c.bone;
        r.groups->button->text = GroupText(c.groups);
        r.shown = r.sel;
    }
    bool found = false;
    unsigned mask = 0;
    for (size_t i = 0; i < d.list.size(); i++)
        if (d.list[i].first == r.chainBone) { found = true; mask = d.list[i].second.colMask; }
    if (!found) {
        r.chainBone = d.list.empty() ? std::string() : d.list[0].first;
        mask = d.list.empty() ? 0 : d.list[0].second.colMask;
    }
    r.chain->hidden = r.mask->hidden = d.list.empty();
    r.chain->button->text = r.chainBone;
    r.mask->button->text = GroupText(mask);
    const int layout = (n ? 1 : 0) + (c.capsule ? 2 : 0) + (d.list.empty() ? 0 : 4);
    if (layout != r.layout) { r.layout = layout; PropsLayoutDirty(); g_redraw = true; }
}

// ---- tarjeta MTOON: un material a la vez (de las mallas del avatar) ----
enum { MT_N = 14 };   // sombra RGB, shift, toony, rim RGB, power, lift, contorno RGB, grosor
struct MToonRows {
    GroupPropertie* card;
    PropButton *pick, *enable, *mode;
    PropFloat* num[MT_N];
    float val[MT_N], shownVal[MT_N];
    int sel, layout;
    const Material* shown;   // material que muestran las filas
};
std::map<Properties*, MToonRows> gMToonRows;
PopupMenu* gMToonMenu = NULL;
int gMToonMenuKind = 0;      // 0 material, 1 modo de contorno
const char* const kOutlineModes[3] = { "None", "World", "Screen width" };

MToonRows* MToonCurrent() {
    std::map<Properties*, MToonRows>::iterator it = gMToonRows.find(PropsActive);
    return it == gMToonRows.end() ? NULL : &it->second;
}
std::vector<Material*> AvatarMaterials(const Armature* a) {
    std::vector<Mesh*> all, mine;
    CollectMeshes(SceneCollection, all);
    for (size_t i = 0; i < all.size(); i++) if (all[i] && all[i]->skinArmature == a) mine.push_back(all[i]);
    const std::vector<Mesh*>& use = mine.empty() ? all : mine;
    std::vector<Material*> out;
    for (size_t i = 0; i < use.size(); i++)
        for (size_t g = 0; use[i] && g < use[i]->materialsGroup.size(); g++) {
            Material* m = use[i]->materialsGroup[g].material;
            if (m && std::find(out.begin(), out.end(), m) == out.end()) out.push_back(m);
        }
    return out;
}
Material* MToonMaterial(const Armature* a, const MToonRows& r) {
    const std::vector<Material*> l = AvatarMaterials(a);
    return (r.sel >= 0 && r.sel < (int)l.size()) ? l[(size_t)r.sel] : NULL;
}
float* MToonSlot(W3dMToon& p, int i) {
    if (i < 3) return &p.shadeColor[i];
    if (i == 3) return &p.shadingShift;
    if (i == 4) return &p.shadingToony;
    if (i < 8) return &p.rimColor[i - 5];
    if (i == 8) return &p.rimFresnelPower;
    if (i == 9) return &p.rimLift;
    if (i < 13) return &p.outlineColor[i - 10];
    return &p.outlineWidth;
}
// aplicar sin recompilar el shader en cada paso del arrastre
void ApplyMToon(Material* m, const W3dMToon& p, const std::string& shader) {
    const bool same = m->shaderOn && m->shaderFile == shader;
    const int id = m->shaderId, state = m->shaderState;
    W3dMToonApply(m, p, shader);
    if (same) { m->shaderId = id; m->shaderState = state; }
    g_redraw = true;
}
void EnableMToon() {
    Armature* a = ActiveArm();
    MToonRows* r = MToonCurrent();
    if (!a || !r) return;
    Material* m = MToonMaterial(a, *r);
    if (!m) return;
    // el shader se deja al lado del proyecto (al guardar entra en el .w3d)
    const size_t cut = w3dPath.find_last_of("/\\");
    if (cut == std::string::npos) { Notify(std::string(T("Save the project first")), true); return; }
    W3dMToon p;
    p.shadeColor[0] = 0.75f; p.shadeColor[1] = 0.65f; p.shadeColor[2] = 0.7f;
    ApplyMToon(m, p, W3dMToonShaderFile(w3dPath.substr(0, cut + 1)));
    PropsLayoutDirty();
}
void PickedMToon(int id) {
    Armature* a = ActiveArm();
    MToonRows* r = MToonCurrent();
    if (!a || !r) return;
    if (gMToonMenuKind == 0) { r->sel = id; r->shown = NULL; g_redraw = true; return; }
    Material* m = MToonMaterial(a, *r);
    W3dMToon p;
    Texture* tex[4];
    if (!m || id < 0 || id > 2 || !W3dMToonRead(m, p, tex)) return;
    p.outlineMode = id;
    if (id && p.outlineWidth <= 0.0f) p.outlineWidth = 0.002f;
    ApplyMToon(m, p, m->shaderFile);
}
void OpenMToon() {
    Armature* a = ActiveArm();
    MToonRows* r = MToonCurrent();
    if (!a || !r) return;
    gMToonMenuKind = (PropButton::running == r->mode) ? 1 : 0;
    if (!gMToonMenu) { gMToonMenu = new PopupMenu(); gMToonMenu->action = PickedMToon; }
    gMToonMenu->Clear();
    if (gMToonMenuKind == 0) {
        const std::vector<Material*> l = AvatarMaterials(a);
        for (int i = 0; i < (int)l.size(); i++)
            gMToonMenu->Add(l[(size_t)i]->name, i, (int)IconType::list)->green = (i == r->sel);
    } else {
        W3dMToon p;
        Texture* tex[4];
        Material* m = MToonMaterial(a, *r);
        if (!m || !W3dMToonRead(m, p, tex)) return;
        for (int k = 0; k < 3; k++)
            gMToonMenu->Add(T(kOutlineModes[k]), k, (int)IconType::list)->green = (k == p.outlineMode);
    }
    PropsOpenMenuUnderButton(gMToonMenu, gMToonMenuKind ? r->mode->button : r->pick->button);
}

void BuildMToon(Properties* p) {
    MToonRows r;
    r.card = new GroupPropertie(T("VRM MToon"));
    r.card->open = false;
    r.pick = FpButton(T("Material"), OpenMToon);
    r.enable = new PropButton(T("Enable MToon"));
    r.enable->action = EnableMToon;
    r.mode = FpButton(T("Outline"), OpenMToon);
    r.card->properties.push_back(r.pick);
    r.card->properties.push_back(r.enable);
    static const char* const names[MT_N] = {
        "Shade R", "Shade G", "Shade B", "Shading shift", "Toony", "Rim R", "Rim G", "Rim B", "Rim power", "Rim lift",
        "Outline R", "Outline G", "Outline B", "Outline width" };
    for (int i = 0; i < MT_N; i++) {
        r.num[i] = new PropFloat(T(names[i]), "");
        r.num[i]->SetRange(i == 3 ? -1.0f : 0.0f, i == 8 ? 100.0f : (i == 13 ? 0.1f : 1.0f));
        r.num[i]->fineStep = i == 13 ? 0.0005f : 0.01f;
        r.num[i]->thickStep = i == 13 ? 0.005f : (i == 8 ? 1.0f : 0.1f);
        r.val[i] = r.shownVal[i] = 0.0f;
        if (i == 10) r.card->properties.push_back(r.mode);
        r.card->properties.push_back(r.num[i]);
    }
    r.sel = 0;
    r.layout = -1;
    r.shown = NULL;
    p->GroupProperties.push_back(r.card);
    gMToonRows[p] = r;
}

void UpdateMToon(Properties* p, Armature* a, bool rebound) {
    std::map<Properties*, MToonRows>::iterator it = gMToonRows.find(p);
    if (it == gMToonRows.end()) return;
    MToonRows& r = it->second;
    r.card->visible = (a != NULL);
    if (rebound) { r.sel = 0; r.shown = NULL; r.layout = -1; }
    if (!a) return;
    const std::vector<Material*> l = AvatarMaterials(a);
    if (r.sel >= (int)l.size()) r.sel = 0;
    Material* m = l.empty() ? NULL : l[(size_t)r.sel];
    W3dMToon mt;
    Texture* tex[4];
    const bool is = m && W3dMToonRead(m, mt, tex);
    if (is && r.shown == m) {
        bool changed = false;
        for (int i = 0; i < MT_N; i++)
            if (r.num[i]->value && r.val[i] != r.shownVal[i]) { *MToonSlot(mt, i) = r.val[i]; changed = true; }
        if (changed) ApplyMToon(m, mt, m->shaderFile);
    }
    r.pick->hidden = !m;
    if (m) r.pick->button->text = m->name;
    r.enable->hidden = !m || is;
    r.mode->hidden = !is;
    if (is) r.mode->button->text = T(kOutlineModes[mt.outlineMode]);
    for (int i = 0; i < MT_N; i++) {
        r.num[i]->value = (is && (i < 10 || mt.outlineMode != 0)) ? &r.val[i] : NULL;
        r.val[i] = r.shownVal[i] = *MToonSlot(mt, i);
    }
    r.shown = is ? m : NULL;
    const int layout = (m ? 1 : 0) + (is ? 2 : 0) + (is && mt.outlineMode != 0 ? 4 : 0);
    if (layout != r.layout) { r.layout = layout; PropsLayoutDirty(); g_redraw = true; }
}

} // namespace

void PropsVrmBuild(Properties* p) {
    if (!p) return;
    PropsVrmRows& r = p->vrm;
    r.card = new GroupPropertie(T("VRM Metadata"));
    r.format = new PropText(T("Format"), "");
    r.format->onClick = PropsLayoutDirty;   // solo lectura
    r.card->properties.push_back(r.format);
    for (int i = 0; i < N; i++) {
        const Field& f = kFields[i];
        r.text[i] = NULL; r.flag[i] = NULL; r.combo[i] = NULL;
        r.value[i] = r.shown[i] = false;
        if (f.kind == FLAG) {
            r.flag[i] = new PropBool(T(f.label));
            r.card->properties.push_back(r.flag[i]);
        } else if (f.kind == COMBO) {
            r.combo[i] = new PropButton(T(f.label));
            r.combo[i]->withLabel = true;
            r.combo[i]->inColumn = true;
            r.combo[i]->button->dropdown = true;
            r.combo[i]->action = OpenCombo;
            r.card->properties.push_back(r.combo[i]);
        } else {
            r.text[i] = new PropText(T(f.label), "");
            r.card->properties.push_back(r.text[i]);
        }
    }
    PropButton* choose = new PropButton(T("Choose thumbnail"));
    choose->action = ChooseThumbnail;
    r.card->properties.push_back(choose);
    r.thumb = new PropButton(T("Remove thumbnail"));
    r.thumb->action = RemoveThumbnail;
    r.card->properties.push_back(r.thumb);
    r.bound = NULL;
    r.layout = -1;
    p->GroupProperties.push_back(r.card);
    BuildLook(p);
    BuildFirstPerson(p);
    BuildHumanoid(p);
    BuildExpressions(p);
    BuildCons(p);
    BuildSpring(p);
    BuildMToon(p);
}

void PropsVrmUpdate(Properties* p, bool visible) {
    if (!p || !p->vrm.card) return;
    PropsVrmRows& r = p->vrm;
    Armature* a = visible ? ActiveArm() : NULL;
    r.card->visible = (a != NULL);
    const bool v0 = IsV0(a);
    const bool rebound = (a != r.bound);   // recien cambiado: cargar, nunca escribir
    r.bound = a;
    const W3dVrmData* d = a ? W3dVrmOf(a) : NULL;
    const bool thumb = d && !d->thumbnail.empty();
    const int layout = a ? (v0 ? 1 : 0) + (thumb ? 2 : 0) : -1;
    if (layout != r.layout) { r.layout = layout; PropsLayoutDirty(); g_redraw = true; }

    r.format->hidden = !a;
    const std::string format = v0 ? "VRM 0.x" : "VRM 1.0";
    if (r.format->field.text != format) r.format->field.SetText(format);
    r.thumb->hidden = !thumb;
    UpdateLook(r, a, rebound);
    UpdateFirstPerson(r, a, v0);
    UpdateHumanoid(r, a, v0);
    UpdateExpressions(r, a, rebound);
    UpdateCons(r, a, v0, rebound);
    UpdateSpring(p, a, rebound);
    UpdateMToon(p, a, rebound);

    for (int i = 0; i < N; i++) {
        const Field& f = kFields[i];
        const bool on = a && f.v0 == v0;
        const std::string now = on ? Read(a, f) : std::string();
        if (r.text[i]) {
            PropText* t = r.text[i];
            t->hidden = !on;
            if (!on) continue;
            if (!rebound && TextFieldLive(&t->field)) {
                if (t->field.text != r.last[i]) { r.last[i] = t->field.text; Write(a, f, r.last[i]); }
            } else {
                if (t->field.text != now) { t->field.SetText(now); g_redraw = true; }
                r.last[i] = now;
            }
        } else if (r.flag[i]) {
            r.flag[i]->value = on ? &r.value[i] : NULL;
            if (!on) continue;
            if (!rebound && r.value[i] != r.shown[i]) { r.shown[i] = r.value[i]; Write(a, f, r.value[i] ? "1" : ""); }
            else r.value[i] = r.shown[i] = !now.empty();
        } else {
            r.combo[i]->hidden = !on;
            if (on) r.combo[i]->button->text = now;
        }
    }
}
