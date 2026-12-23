// ============================================================================
//  PropsVrm.cpp — la pestania "VRM" del panel de propiedades (solo armatures).
//  Una tarjeta plegable por parte del avatar. Por ahora: METADATOS.
//  Los datos viven en la tabla lateral W3dVrmData: solo se escribe al EDITAR.
// ============================================================================
#include "ViewPorts/Properties.h"
#include "ViewPorts/PropertiesInternal.h"
#include "objects/Armature.h"
#include "animation/W3dVrm.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include <cstdio>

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
    r.thumb = new PropButton(T("Remove thumbnail"));
    r.thumb->action = RemoveThumbnail;
    r.card->properties.push_back(r.thumb);
    r.bound = NULL;
    r.layout = -1;
    p->GroupProperties.push_back(r.card);
    BuildLook(p);
    BuildFirstPerson(p);
    BuildHumanoid(p);
    BuildCons(p);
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
    UpdateCons(r, a, v0, rebound);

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
