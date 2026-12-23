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
