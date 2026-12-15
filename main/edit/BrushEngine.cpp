// ============================================================================
//  BrushEngine.cpp - el motor de pinceles (ver BrushEngine.h). La cuenta de cada dab es la de libmypaint (la
//  libreria de MyPaint, ISC): asi sus pinceles se ven aca como alla. Escrita de nuevo, en C++03 y sin la libreria.
// ============================================================================
#include "BrushEngine.h"
#include "io/JsonW3d.h"
#include "io/w3dFilesystem.h"
#include "edit/WeightPaint.h"   // BrushGet: el radio del pincel (Shift + arrastrar)
#include "WhiskUI/core/UI.h"   // GlobalScale
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ---------------------------------------------------------------------------------------------- los nombres ----
static const char* kSettingNames[BS_Count] = {
    "opaque", "opaque_multiply", "opaque_linearize", "radius_logarithmic", "hardness", "anti_aliasing",
    "dabs_per_basic_radius", "dabs_per_actual_radius", "dabs_per_second", "radius_by_random",
    "speed1_slowness", "speed2_slowness", "speed1_gamma", "speed2_gamma",
    "offset_by_random", "offset_by_speed", "offset_by_speed_slowness", "slow_tracking", "slow_tracking_per_dab",
    "tracking_noise", "color_h", "color_s", "color_v", "restore_color",
    "change_color_h", "change_color_l", "change_color_hsl_s", "change_color_v", "change_color_hsv_s",
    "smudge", "smudge_length", "smudge_radius_log", "eraser", "stroke_threshold", "stroke_duration_logarithmic",
    "stroke_holdtime", "custom_input", "custom_input_slowness", "elliptical_dab_ratio", "elliptical_dab_angle",
    "direction_filter", "lock_alpha", "colorize", "snap_to_pixel", "pressure_gain_log"
};
// los valores de MyPaint para lo que un .myb no trae
static const float kSettingDefaults[BS_Count] = {
    1.0f, 0.0f, 0.9f, 2.0f, 0.8f, 1.0f,
    0.0f, 2.0f, 0.0f, 0.0f,
    0.04f, 0.8f, 4.0f, 4.0f,
    0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 4.0f,
    0.0f, 0.0f, 0.0f, 1.0f, 90.0f,
    2.0f, 0.0f, 0.0f, 0.0f, 0.0f
};
static const char* kInputNames[BI_Count] = {
    "pressure", "speed1", "speed2", "random", "stroke", "direction", "tilt_declination", "tilt_ascension",
    "custom", "attack_angle", "brush_radius", "direction_angle", "viewzoom"
};

static int SettingIndex(const std::string& n) {
    for (int i = 0; i < BS_Count; i++) if (n == kSettingNames[i]) return i;
    return -1;
}
static int InputIndex(const std::string& n) {
    for (int i = 0; i < BI_Count; i++) if (n == kInputNames[i]) return i;
    return -1;
}

BrushPreset::BrushPreset() : kind(BrushKindMyPaint), smudges(false), blend(BrushBlendNormal), radius(-1.0f), strength(1.0f) {
    for (int i = 0; i < BS_Count; i++) base[i] = kSettingDefaults[i];
}

static bool MapIsUsed(const BrushPreset& p, int setting) {
    for (size_t i = 0; i < p.maps.size(); i++) if (p.maps[i].setting == setting) return true;
    return false;
}

static int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static void ReadBrushExtras(JVal* root, BrushPreset& brush) {
    JVal* extras = JChild(root, "whisk3d", 4);
    if (!extras) return;
    if (JF(extras, "basic", 0) == 1) brush.kind = BrushKindBasic;
    JVal* label = JChild(extras, "name", 2);
    if (label) brush.name = label->str;
    const float blend = JF(extras, "blend", 0);
    if (blend >= 0 && blend < BrushBlendCount) brush.blend = (int)blend;
    brush.radius = std::max(0.0f, std::min(4000.0f, JF(extras, "radius", 40)));
    brush.strength = std::max(0.0f, std::min(1.0f, JF(extras, "strength", 1)));
    const float type = JF(extras, "falloff", FoSmooth);
    if (type >= 0 && type < FoTotal) brush.falloff.type = (int)type;
    JVal* curve = JChild(extras, "curve", 5);
    if (curve && curve->list.size() >= 2) {
        std::vector<W3dFalloffPoint> points;
        for (size_t i = 0; i < curve->list.size(); ++i) {
            JVal* row = curve->list[i];
            if (JRowLen(row) != 2) break;
            const float x = JRowNum(row, 0, -1), y = JRowNum(row, 1, -1);
            if (x < 0 || x > 1 || y < 0 || y > 1 || (!points.empty() && x < points.back().x)) break;
            points.push_back(W3dFalloffPoint(x, y));
        }
        if (points.size() == curve->list.size() && points.front().x == 0 && points.back().x == 1)
            brush.falloff.points.swap(points);
    }
    const float width = JF(extras, "stamp_width", 0), height = JF(extras, "stamp_height", 0);
    if (!(width >= 1 && height >= 1 && width <= 64 && height <= 64)) return;
    const int w = (int)width, h = (int)height;
    JVal* mask = JChild(extras, "stamp_mask", 2);
    if (!mask || mask->str.size() != (size_t)(2*w*h)) return;
    BrushStamp stamp;
    for (size_t i = 0; i < mask->str.size(); i += 2) {
        const int hi = HexDigit(mask->str[i]), lo = HexDigit(mask->str[i+1]);
        if (hi < 0 || lo < 0) return;
        stamp.mask.push_back((unsigned char)(16*hi + lo));
    }
    stamp.width = w;
    stamp.height = h;
    JVal* name = JChild(extras, "stamp_name", 2);
    if (name) stamp.name = name->str;
    brush.stamp = stamp;
}

void BrushRefreshSettings(BrushPreset& p) {
    p.smudges = p.base[BS_Smudge] != 0.0f || MapIsUsed(p, BS_Smudge);
}

bool BrushParseMyb(const char* json, size_t len, BrushPreset& out) {
    if (!json || !len) return false;
    JParser jp(json, len);
    JVal* root = jp.Value();
    bool ok = false;
    if (!jp.error && root && root->type == 4) {
        JVal* st = JChild(root, "settings", 4);
        if (st) {
            ok = true;
            out.kind = BrushKindMyPaint;
            for (int i = 0; i < BS_Count; i++) out.base[i] = kSettingDefaults[i];
            out.maps.clear();
            for (std::map<std::string, JVal*>::iterator it = st->obj.begin(); it != st->obj.end(); ++it) {
                const int s = SettingIndex(it->first);
                if (s < 0 || !it->second || it->second->type != 4) continue;
                out.base[s] = JF(it->second, "base_value", kSettingDefaults[s]);
                JVal* inputs = JChild(it->second, "inputs", 4);
                if (!inputs) continue;
                for (std::map<std::string, JVal*>::iterator jt = inputs->obj.begin(); jt != inputs->obj.end(); ++jt) {
                    const int in = InputIndex(jt->first);
                    JVal* pts = jt->second;
                    if (in < 0 || !pts || pts->type != 5) continue;
                    BrushMap bm; bm.setting = (short)s; bm.input = (short)in;
                    for (size_t k = 0; k < pts->list.size(); k++) {
                        JVal* row = pts->list[k];
                        if (!row || JRowLen(row) < 2) continue;
                        bm.xy.push_back(JRowNum(row, 0, 0.0f));
                        bm.xy.push_back(JRowNum(row, 1, 0.0f));
                    }
                    if (bm.xy.size() >= 4) out.maps.push_back(bm);
                }
            }
            if (!JChild(st, kSettingNames[BS_OpaqueMultiply], 4)) {
                BrushMap pressure;
                pressure.setting = BS_OpaqueMultiply; pressure.input = BI_Pressure;
                pressure.xy.push_back(0); pressure.xy.push_back(0);
                pressure.xy.push_back(1); pressure.xy.push_back(1);
                out.maps.push_back(pressure);
            }
            out.stamp = BrushStamp();
            out.falloff = W3dFalloff();
            out.radius = -1; out.strength = 1; out.blend = BrushBlendNormal;
            ReadBrushExtras(root, out);
            BrushRefreshSettings(out);
        }
    }
    delete root;
    return ok;
}

// ------------------------------------------------------------------------------------- los pinceles cargados ----
static std::vector<BrushPreset> gPresets;
static bool gPresetsLoaded = false;
static int  gActive = 0;
static bool gCloneSourceMode = false;
static BrushPreset gSelectedBrush;
static std::string gPresetsDir;   // "" = res/brushes

// los de Whisk3D (en codigo, siempre estan)
static void AddBuiltins() {
    BrushPreset b;
    b.id = "whisk3d/basic"; b.name = "Basic"; b.group = "Whisk3D"; b.kind = BrushKindBasic;
    gPresets.push_back(b);
    BrushPreset px;
    px.id = "whisk3d/pixel"; px.name = "Pixel Art"; px.group = "Whisk3D"; px.kind = BrushKindPixel;
    gPresets.push_back(px);
    BrushPreset cl;   // (el radio, la fuerza y la caida son los del pincel Basico)
    cl.id = "whisk3d/clone"; cl.name = "Clone"; cl.group = "Whisk3D"; cl.kind = BrushKindClone;
    gPresets.push_back(cl);
}

static std::string Basename(const std::string& id) {
    size_t s = id.find_last_of("/\\");
    return (s == std::string::npos) ? id : id.substr(s + 1);
}
static std::string Pretty(const std::string& file) {
    std::string n = file;
    for (size_t i = 0; i < n.size(); i++) if (n[i] == '_') n[i] = ' ';
    if (!n.empty() && n[0] >= 'a' && n[0] <= 'z') n[0] = (char)(n[0] - 'a' + 'A');
    return n;
}

static bool LoadMybFile(const std::string& path, BrushPreset& p) {
    std::vector<unsigned char> d;
    if (!w3dFileSystem::ReadFileBytes(path, d) || d.empty()) return false;
    return BrushParseMyb((const char*)&d[0], d.size(), p);
}

// una carpeta de pinceles: su order.conf (los grupos y el orden, como MyPaint) y, si no tiene, cada subcarpeta
// como un grupo con sus .myb
static void LoadDir(const std::string& dir) {
    std::vector<unsigned char> conf;
    std::vector<std::string> ids, groups;
    if (w3dFileSystem::ReadFileBytes(dir + "/order.conf", conf) && !conf.empty()) {
        std::string group, line;
        conf.push_back('\n');
        for (size_t i = 0; i < conf.size(); i++) {
            const char c = (char)conf[i];
            if (c != '\n' && c != '\r') { line += c; continue; }
            if (!line.empty() && line[0] != '#') {
                if (line.compare(0, 6, "Group:") == 0) {
                    group = line.substr(6);
                    while (!group.empty() && group[0] == ' ') group.erase(0, 1);
                } else if (group != "Favorites") {   // (los favoritos de MyPaint repiten pinceles de los otros grupos)
                    ids.push_back(line); groups.push_back(group);
                }
            }
            line.clear();
        }
    } else {
        std::vector<w3dFileSystem::DirEntry> sets;
        w3dFileSystem::ListDir(dir, sets);
        for (size_t s = 0; s < sets.size(); s++) {
            if (!sets[s].isDir) continue;
            std::vector<w3dFileSystem::DirEntry> fs;
            w3dFileSystem::ListDir(dir + "/" + sets[s].name, fs);
            for (size_t f = 0; f < fs.size(); f++) {
                const std::string& n = fs[f].name;
                if (fs[f].isDir || n.size() < 5 || n.compare(n.size() - 4, 4, ".myb") != 0) continue;
                ids.push_back(sets[s].name + "/" + n.substr(0, n.size() - 4));
                groups.push_back(Pretty(sets[s].name));
            }
        }
    }
    for (size_t i = 0; i < ids.size(); i++) {
        if (BrushFind(ids[i]) >= 0) continue;
        BrushPreset p;
        if (!LoadMybFile(dir + "/" + ids[i] + ".myb", p)) continue;
        p.id = ids[i];
        p.name = Pretty(Basename(ids[i]));
        p.group = groups[i];
        const std::string prev = dir + "/" + ids[i] + "_prev.png";
        p.sourcePath = dir + "/" + ids[i] + ".myb";
        if (w3dFileSystem::FileExists(prev)) p.preview = prev;
        gPresets.push_back(p);
    }
}

static void EnsurePresets() {
    if (gPresetsLoaded) return;
    gPresetsLoaded = true;
    gPresets.clear();
    AddBuiltins();
    LoadDir(gPresetsDir.empty() ? w3dFileSystem::GetResDir() + "/brushes" : gPresetsDir);
#ifndef W3D_SYMBIAN
    if (gPresetsDir.empty())
#endif
    {
        const std::string library = BrushLibraryPath();
        if (library != w3dFileSystem::GetResDir() + "/brushes") LoadDir(library);
        std::vector<w3dFileSystem::DirEntry> files;
        w3dFileSystem::ListDir(library, files);
        for (size_t i = 0; i < files.size(); ++i) {
            const std::string& name = files[i].name;
            if (!files[i].isDir && name.size() > 4 && name.compare(name.size() - 4, 4, ".myb") == 0)
                BrushAddUserPreset(w3dFileSystem::JoinPath(library, name));
        }
    }
    if (gActive < 0 || gActive >= (int)gPresets.size()) gActive = 0;
    gSelectedBrush = gPresets[gActive];
}

const std::vector<BrushPreset>& BrushPresets() { EnsurePresets(); return gPresets; }
int  BrushActiveIndex() { EnsurePresets(); return gActive; }
void BrushSetActive(int i) {
    EnsurePresets();
    if (i < 0 || i >= (int)gPresets.size()) return;
    if (i != gActive) gCloneSourceMode = false;
    gActive = i;
    gSelectedBrush = gPresets[i];
    const BrushPreset& preset = gSelectedBrush;
    if (preset.radius >= 0) {
        BrushGet().radiusPx = preset.radius;
        BrushGet().force = preset.strength;
    }
}
BrushPreset& BrushEditActive() { EnsurePresets(); return gSelectedBrush; }
bool BrushHasFalloff() { return BrushActive().kind == BrushKindBasic || BrushActive().kind == BrushKindClone; }
bool BrushHasStamp() { return BrushActive().kind == BrushKindBasic || BrushActive().kind == BrushKindMyPaint; }

W3dFalloff& BrushPaintFalloff() {
    BrushPreset& preset = BrushEditActive();
    return preset.radius >= 0 ? preset.falloff : BrushGet().falloff;
}

std::string BrushLibraryPath() {
#if defined(W3D_SYMBIAN)
    return "E:/whisk3d/brushes";
#else
    return w3dFileSystem::GetUserDataDir() + "/brushes";
#endif
}
const BrushPreset& BrushActive() { EnsurePresets(); return gSelectedBrush; }
int BrushFind(const std::string& id) {
    for (size_t i = 0; i < gPresets.size(); i++) if (gPresets[i].id == id) return (int)i;
    return -1;
}
void BrushSetPresetsDirectory(const std::string& dir) {
    gPresetsDir = dir;
    gPresetsLoaded = false;
    gActive = 0;
}

void BrushReloadPresets(const std::string& dir) {
    std::string keep = gPresetsLoaded && gActive < (int)gPresets.size() ? gPresets[(size_t)gActive].id : std::string();
    BrushSetPresetsDirectory(dir);
    EnsurePresets();
    const int k = keep.empty() ? -1 : BrushFind(keep);
    if (k >= 0) BrushSetActive(k);
}

int BrushAddUserPreset(const std::string& path) {
    EnsurePresets();
    BrushPreset preset;
    if (!LoadMybFile(path, preset)) return -1;
    preset.sourcePath = path;
    if (preset.radius < 0)
        preset.radius = std::max(0.25f, std::min(4000.0f, expf(preset.base[BS_RadiusLog])));
    preset.group = "My brushes";
    const std::string file = Basename(path);
    const std::string stem = file.substr(0, file.size() - 4);
    if (preset.name.empty()) preset.name = stem;
    preset.id = "personal/" + stem;
    const std::string preview = path.substr(0, path.size() - 4) + "_prev.png";
    if (w3dFileSystem::FileExists(preview)) preset.preview = preview;
    for (size_t i = 0; i < gPresets.size(); ++i) {
        if (gPresets[i].sourcePath == path) {
            gPresets[i] = preset;
            return (int)i;
        }
    }
    gPresets.push_back(preset);
    return (int)gPresets.size() - 1;
}


static std::string BrushJsonString(const std::string& str) {
    std::string result = "\"";
    for (size_t i = 0; i < str.size(); ++i) {
        const unsigned char c = (unsigned char)str[i];
        if (c == '"' || c == '\\') { result += '\\'; result += (char)c; }
        else if (c < 32) {
            char escape[8];
            snprintf(escape, sizeof(escape), "\\u%04x", (unsigned)c);
            result += escape;
        } else result += (char)c;
    }
    return result + "\"";
}

static std::string BrushJson(const JVal* value) {
    if (!value) return "null";
    if (value->type == 1) return JsonNumText((float)value->num);
    if (value->type == 2) return BrushJsonString(value->str);
    if (value->type == 3) return value->b ? "true" : "false";
    if (value->type == 4) {
        std::string result = "{";
        for (std::map<std::string, JVal*>::const_iterator it = value->obj.begin(); it != value->obj.end(); ++it) {
            if (it != value->obj.begin()) result += ",";
            result += BrushJsonString(it->first) + ":" + BrushJson(it->second);
        }
        return result + "}";
    }
    if (value->type == 5) {
        std::string result = "[";
        if (!value->nums.empty()) {
            for (size_t i = 0; i < value->nums.size(); ++i) {
                if (i) result += ",";
                result += JsonNumText(value->nums[i]);
            }
        } else {
            for (size_t i = 0; i < value->list.size(); ++i) {
                if (i) result += ",";
                result += BrushJson(value->list[i]);
            }
        }
        return result + "]";
    }
    return "null";
}

static void SetBrushJson(JVal* parent, const std::string& key, JVal* value) {
    JVal*& old = parent->obj[key];
    delete old;
    old = value;
}
static JVal* BrushNumber(float n) {
    JVal* val = new JVal();
    val->type = 1; val->num = n;
    return val;
}
static void SetMyPaintBase(JVal* settings, int setting, float value) {
    JVal* entry = JChild(settings, kSettingNames[setting], 4);
    if (!entry) {
        entry = new JVal(); entry->type = 4;
        SetBrushJson(settings, kSettingNames[setting], entry);
    }
    SetBrushJson(entry, "base_value", BrushNumber(value));
    if (!JChild(entry, "inputs", 4)) {
        JVal* inputs = new JVal(); inputs->type = 4;
        SetBrushJson(entry, "inputs", inputs);
    }
}

std::string BrushWriteMyb(const BrushPreset& p, const std::string& name, float radius, float strength) {
    std::string original = p.sourcePath.empty() ? std::string() : w3dFileSystem::ReadTextFile(p.sourcePath);
    JParser parser(original.c_str(), original.size());
    JVal* document = parser.Value();
    if (parser.error || !document || document->type != 4) {
        delete document;
        document = new JVal(); document->type = 4;
    }
    SetBrushJson(document, "version", BrushNumber(3));
    JVal* description = new JVal(); description->type = 2; description->str = name;
    SetBrushJson(document, "description", description);
    JVal* settings = JChild(document, "settings", 4);
    if (!settings) {
        settings = new JVal(); settings->type = 4;
        SetBrushJson(document, "settings", settings);
    }
    if (p.kind == BrushKindBasic) {
        const W3dFalloff& curve = p.radius >= 0 ? p.falloff : BrushGet().falloff;
        SetMyPaintBase(settings, BS_Opaque, strength);
        SetMyPaintBase(settings, BS_OpaqueMultiply, 0);
        const char pressure[] = "{\"pressure\":[[0,0],[1,1]]}";
        JParser pressureParser(pressure, sizeof(pressure)-1);
        SetBrushJson(JChild(settings, kSettingNames[BS_OpaqueMultiply], 4), "inputs", pressureParser.Value());
        SetMyPaintBase(settings, BS_Hardness, std::max(0.01f, curve.Eval(0.5f)));
        SetMyPaintBase(settings, BS_DabsPerActualRadius, 3);
    } else {
        for (int i = 0; i < BS_Count; ++i) {
            JVal* setting = JChild(settings, kSettingNames[i], 4);
            if (setting || p.base[i] != kSettingDefaults[i]) SetMyPaintBase(settings, i, p.base[i]);
        }
    }
    SetMyPaintBase(settings, BS_RadiusLog, logf(std::max(0.25f, radius)));
    const W3dFalloff& falloff = p.radius >= 0 ? p.falloff : BrushGet().falloff;
    std::string extras = "{\"basic\":" + JsonNumText(p.kind == BrushKindBasic ? 1 : 0)
        + ",\"radius\":" + JsonNumText(radius) + ",\"strength\":" + JsonNumText(strength)
        + ",\"blend\":" + JsonNumText((float)p.blend) + ",\"falloff\":" + JsonNumText((float)falloff.type)
        + ",\"name\":" + BrushJsonString(name) + ",\"curve\":[";
    for (size_t i = 0; i < falloff.points.size(); ++i) {
        if (i) extras += ",";
        extras += "[" + JsonNumText(falloff.points[i].x) + "," + JsonNumText(falloff.points[i].y) + "]";
    }
    extras += "]";
    if (!p.stamp.mask.empty()) {
        extras += ",\"stamp_width\":" + JsonNumText((float)p.stamp.width)
            + ",\"stamp_height\":" + JsonNumText((float)p.stamp.height)
            + ",\"stamp_name\":" + BrushJsonString(p.stamp.name) + ",\"stamp_mask\":\"";
        const char* hex = "0123456789abcdef";
        for (size_t i = 0; i < p.stamp.mask.size(); ++i) {
            extras += hex[p.stamp.mask[i] >> 4];
            extras += hex[p.stamp.mask[i] & 15];
        }
        extras += "\"";
    }
    extras += "}";
    JParser extrasParser(extras.c_str(), extras.size());
    SetBrushJson(document, "whisk3d", extrasParser.Value());
    const std::string result = BrushJson(document) + "\n";
    delete document;
    return result;
}

const char* BrushBlendName(int mode) {
    static const char* names[] = { "Normal", "Add", "Subtract", "Multiply", "Screen", "Darken", "Lighten" };
    return names[mode >= 0 && mode < BrushBlendCount ? mode : BrushBlendNormal];
}

void BrushBlendRGB(float dest[3], const float source[3], int mode) {
    for (int i = 0; i < 3; ++i) {
        const float d = dest[i], s = source[i];
        switch (mode) {
        case BrushBlendAdd: dest[i] = std::min(1.0f, d + s); break;
        case BrushBlendSubtract: dest[i] = std::max(0.0f, d - s); break;
        case BrushBlendMultiply: dest[i] = d * s; break;
        case BrushBlendScreen: dest[i] = d + s - d * s; break;
        case BrushBlendDarken: dest[i] = std::min(d, s); break;
        case BrushBlendLighten: dest[i] = std::max(d, s); break;
        default: dest[i] = s; break;
        }
    }
}

float BrushStamp::Sample(float x, float y) const {
    if (mask.empty()) return 1;
    const float fx = (x + 1) * 0.5f * (width - 1), fy = (y + 1) * 0.5f * (height - 1);
    if (fx < 0 || fy < 0 || fx > width - 1 || fy > height - 1) return 0;
    const int ix = (int)fx, iy = (int)fy;
    const int right = std::min(ix + 1, width - 1), bottom = std::min(iy + 1, height - 1);
    const float dx = fx - ix, dy = fy - iy;
    const float top = mask[iy*width+ix] * (1-dx) + mask[iy*width+right] * dx;
    const float lower = mask[bottom*width+ix] * (1-dx) + mask[bottom*width+right] * dx;
    return (top * (1-dy) + lower * dy) / 255.0f;
}

// -------------------------------------------------------------------------------------------------- el lapiz ----
static PenState gPen;
PenState& BrushPen() { return gPen; }
float BrushPressureFor(const BrushPreset& p) {
    if (gPen.active) return gPen.pressure;
    return (p.kind == BrushKindMyPaint) ? 0.5f : 1.0f;   // (MyPaint le da 0.5 al mouse: sus pinceles estan hechos asi)
}

static int  gPixelSize = 1;
static bool gTexelPreview = false;
int&  BrushPixelSize() { if (gPixelSize < 1) gPixelSize = 1; return gPixelSize; }
bool& BrushTexelPreview() { return gTexelPreview; }
void BrushPixelBlock(int tx, int ty, int& x0, int& y0, int& n) {
    n = BrushPixelSize();
    x0 = tx - (n - 1) / 2; y0 = ty - (n - 1) / 2;
}

// ------------------------------------------------------------------------------------------------- el random ----
static unsigned gRng = 0x9E3779B9u;
void BrushSeed(unsigned s) { gRng = s ? s : 0x9E3779B9u; }
static float Rand01() {   // xorshift32 -> [0, 1)
    gRng ^= gRng << 13; gRng ^= gRng >> 17; gRng ^= gRng << 5;
    return (float)(gRng >> 8) / 16777216.0f;
}
static float RandGauss() {   // la de libmypaint: cuatro uniformes, media 0 y desvio 1
    float s = Rand01() + Rand01() + Rand01() + Rand01();
    return s * 1.73205080757f - 3.46410161514f;
}

static double gFixedStep = -1.0;
void BrushFixedStep(double dt) { gFixedStep = dt; }
double BrushFixedStepValue() { return gFixedStep; }

// ----------------------------------------------------------------------------------------------- el trazo ----
enum {
    ST_X, ST_Y, ST_Pressure, ST_PartialDabs, ST_ActualRadius, ST_SmudgeRA, ST_SmudgeGA, ST_SmudgeBA, ST_SmudgeA,
    ST_LastGetRecent, ST_LastR, ST_LastG, ST_LastB, ST_LastA,
    ST_ActualX, ST_ActualY, ST_NormDxSlow, ST_NormDySlow, ST_NormSpeed1Slow, ST_NormSpeed2Slow,
    ST_Stroke, ST_StrokeStarted, ST_CustomInput, ST_ActualRatio, ST_ActualAngle,
    ST_DirDx, ST_DirDy, ST_Declination, ST_Ascension, ST_Count
};
static float  S[ST_Count];
static float  V[BS_Count];           // el valor de cada ajuste en este dab (base + curvas)
static double gLastT = 0.0, gFakeT = 0.0;
static bool   gReset = true;
static float  gSpeedGamma[2], gSpeedM[2], gSpeedQ[2];

static float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float ExpDecay(float T, float t) { return (T <= 0.001f) ? 0.0f : expf(-t / T); }

static float MapCurve(const BrushMap& m, float x) {
    const std::vector<float>& p = m.xy;
    const size_t n = p.size() / 2;
    float x0 = p[0], y0 = p[1], x1 = p[2], y1 = p[3];
    for (size_t i = 2; i < n && x > x1; i++) { x0 = x1; y0 = y1; x1 = p[i*2]; y1 = p[i*2+1]; }
    if (x0 == x1 || y0 == y1) return y0;
    return (y1 * (x - x0) + y0 * (x1 - x)) / (x1 - x0);   // (fuera de los puntos sigue la recta: como MyPaint)
}

static void SpeedMappings(const BrushPreset& p) {
    for (int i = 0; i < 2; i++) {
        const float gamma = expf(p.base[i == 0 ? BS_Speed1Gamma : BS_Speed2Gamma]);
        const float fix1_x = 45.0f, fix1_y = 0.5f, fix2_x = 45.0f, fix2_dy = 0.015f;
        const float c1 = logf(fix1_x + gamma);
        const float m = fix2_dy * (fix2_x + gamma);
        gSpeedGamma[i] = gamma; gSpeedM[i] = m; gSpeedQ[i] = fix1_y - m * c1;
    }
}

static float SmallestAngularDiff(float a, float b) {
    float d = b - a;
    d = fmodf(d + 180.0f, 360.0f); if (d < 0) d += 360.0f;
    return d - 180.0f;
}

static void UpdateStates(const BrushPreset& p, float baseRadiusLog, float step_ddab, float step_dx, float step_dy,
                         float step_dpressure, float step_decl, float step_asc, float step_dtime) {
    if (step_dtime <= 0.0f) step_dtime = 0.001f;
    S[ST_X] += step_dx; S[ST_Y] += step_dy;
    S[ST_Pressure] += step_dpressure;
    S[ST_Declination] += step_decl; S[ST_Ascension] += step_asc;
    const float baseRadius = expf(baseRadiusLog);
    if (S[ST_Pressure] <= 0.0f) S[ST_Pressure] = 0.0f;
    const float pressure = S[ST_Pressure];
    // empieza / termina el "trazo" (la entrada stroke)
    if (!S[ST_StrokeStarted]) {
        if (pressure > p.base[BS_StrokeThreshold] + 0.0001f) { S[ST_StrokeStarted] = 1; S[ST_Stroke] = 0.0f; }
    } else if (pressure <= p.base[BS_StrokeThreshold] * 0.9f + 0.0001f) S[ST_StrokeStarted] = 0;

    const float norm_dx = step_dx / step_dtime / baseRadius, norm_dy = step_dy / step_dtime / baseRadius;
    const float norm_speed = sqrtf(norm_dx * norm_dx + norm_dy * norm_dy);
    const float norm_dist = norm_speed * step_dtime;

    float in[BI_Count];
    in[BI_Pressure] = pressure * expf(p.base[BS_PressureGainLog]);
    in[BI_Speed1] = logf(gSpeedGamma[0] + S[ST_NormSpeed1Slow]) * gSpeedM[0] + gSpeedQ[0];
    in[BI_Speed2] = logf(gSpeedGamma[1] + S[ST_NormSpeed2Slow]) * gSpeedM[1] + gSpeedQ[1];
    in[BI_Random] = Rand01();
    in[BI_Stroke] = S[ST_Stroke] < 1.0f ? S[ST_Stroke] : 1.0f;
    float dirDeg = atan2f(S[ST_DirDy], S[ST_DirDx]) / (2.0f * (float)M_PI) * 360.0f + 180.0f;
    in[BI_Direction] = fmodf(dirDeg, 180.0f);
    in[BI_TiltDeclination] = S[ST_Declination];
    in[BI_TiltAscension] = fmodf(S[ST_Ascension] + 180.0f, 360.0f) - 180.0f;
    in[BI_Custom] = S[ST_CustomInput];
    in[BI_AttackAngle] = SmallestAngularDiff(S[ST_Ascension], fmodf(dirDeg + 90.0f, 360.0f));
    in[BI_BrushRadius] = baseRadiusLog;
    in[BI_Direction360] = fmodf(dirDeg, 360.0f);
    in[BI_ViewZoom] = 0.0f;

    for (int i = 0; i < BS_Count; i++) V[i] = (i == BS_RadiusLog) ? baseRadiusLog : p.base[i];
    for (size_t i = 0; i < p.maps.size(); i++) V[p.maps[i].setting] += MapCurve(p.maps[i], in[p.maps[i].input]);

    {   // el seguimiento lento (por dab)
        const float fac = 1.0f - ExpDecay(V[BS_SlowTrackingPerDab], step_ddab);
        S[ST_ActualX] += (S[ST_X] - S[ST_ActualX]) * fac;
        S[ST_ActualY] += (S[ST_Y] - S[ST_ActualY]) * fac;
    }
    {   // las velocidades filtradas
        float fac = 1.0f - ExpDecay(V[BS_Speed1Slowness], step_dtime);
        S[ST_NormSpeed1Slow] += (norm_speed - S[ST_NormSpeed1Slow]) * fac;
        fac = 1.0f - ExpDecay(V[BS_Speed2Slowness], step_dtime);
        S[ST_NormSpeed2Slow] += (norm_speed - S[ST_NormSpeed2Slow]) * fac;
    }
    {   // la velocidad como vector (para offset_by_speed)
        float tc = expf(V[BS_OffsetBySpeedSlowness] * 0.01f) - 1.0f;
        if (tc < 0.002f) tc = 0.002f;
        const float fac = 1.0f - ExpDecay(tc, step_dtime);
        S[ST_NormDxSlow] += (norm_dx - S[ST_NormDxSlow]) * fac;
        S[ST_NormDySlow] += (norm_dy - S[ST_NormDySlow]) * fac;
    }
    {   // la direccion (filtrada por distancia en dabs; da igual el sentido)
        float dx = step_dx / baseRadius, dy = step_dy / baseRadius;
        const float step_in_dabtime = sqrtf(dx * dx + dy * dy);
        const float fac = 1.0f - ExpDecay(expf(V[BS_DirectionFilter] * 0.5f) - 1.0f, step_in_dabtime);
        const float ox = S[ST_DirDx], oy = S[ST_DirDy];
        if ((ox - dx) * (ox - dx) + (oy - dy) * (oy - dy) > (ox + dx) * (ox + dx) + (oy + dy) * (oy + dy)) { dx = -dx; dy = -dy; }
        S[ST_DirDx] += (dx - S[ST_DirDx]) * fac;
        S[ST_DirDy] += (dy - S[ST_DirDy]) * fac;
    }
    {   // la entrada "custom"
        const float fac = 1.0f - ExpDecay(V[BS_CustomInputSlowness], 0.1f);
        S[ST_CustomInput] += (V[BS_CustomInput] - S[ST_CustomInput]) * fac;
    }
    {   // el avance del trazo
        const float freq = expf(-V[BS_StrokeDurationLog]);
        S[ST_Stroke] += norm_dist * freq;
        if (S[ST_Stroke] < 0) S[ST_Stroke] = 0;
        const float wrap = 1.0f + V[BS_StrokeHoldtime];
        if (S[ST_Stroke] > wrap) {
            if (wrap > 9.9f + 1.0f) S[ST_Stroke] = 1.0f;
            else { S[ST_Stroke] = fmodf(S[ST_Stroke], wrap); if (S[ST_Stroke] < 0) S[ST_Stroke] = 0; }
        }
    }
    S[ST_ActualRadius] = Clamp(expf(V[BS_RadiusLog]), 0.2f, 1000.0f);
    S[ST_ActualRatio] = V[BS_EllipticalDabRatio];
    S[ST_ActualAngle] = V[BS_EllipticalDabAngle];
}

// HSV <-> RGB (0..1) para los cambios de color del pincel
static void RgbToHsv(float r, float g, float b, float& h, float& s, float& v) {
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    v = mx; const float d = mx - mn;
    s = (mx > 0.0f) ? d / mx : 0.0f;
    if (d <= 0.0f) { h = 0.0f; return; }
    if (mx == r) h = (g - b) / d; else if (mx == g) h = 2.0f + (b - r) / d; else h = 4.0f + (r - g) / d;
    h /= 6.0f; if (h < 0) h += 1.0f;
}
static void HsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
    h -= floorf(h); s = Clamp(s, 0, 1); v = Clamp(v, 0, 1);
    const float hh = h * 6.0f; const int i = (int)hh; const float f = hh - i;
    const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i % 6) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break;
                     case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; }
}
static void RgbToHsl(float r, float g, float b, float& h, float& s, float& l) {
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    l = (mx + mn) * 0.5f; const float d = mx - mn;
    if (d <= 0.0f) { h = s = 0.0f; return; }
    s = (l > 0.5f) ? d / (2.0f - mx - mn) : d / (mx + mn);
    if (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f); else if (mx == g) h = (b - r) / d + 2.0f; else h = (r - g) / d + 4.0f;
    h /= 6.0f;
}
static float Hue2Rgb(float p, float q, float t) {
    if (t < 0) t += 1; if (t > 1) t -= 1;
    if (t < 1.0f/6) return p + (q - p) * 6 * t;
    if (t < 0.5f) return q;
    if (t < 2.0f/3) return p + (q - p) * (2.0f/3 - t) * 6;
    return p;
}
static void HslToRgb(float h, float s, float l, float& r, float& g, float& b) {
    h -= floorf(h); s = Clamp(s, 0, 1); l = Clamp(l, 0, 1);
    if (s <= 0.0f) { r = g = b = l; return; }
    const float q = l < 0.5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
    r = Hue2Rgb(p, q, h + 1.0f/3); g = Hue2Rgb(p, q, h); b = Hue2Rgb(p, q, h - 1.0f/3);
}

static void PrepareAndDrawDab(const BrushPreset& p, BrushSurface& surf, float baseRadiusLog, float force, const float rgb[3]) {
    if (V[BS_Opaque] < 0) V[BS_Opaque] = 0;
    float opaque = Clamp(V[BS_Opaque] * V[BS_OpaqueMultiply], 0.0f, 1.0f);
    if (p.base[BS_OpaqueLinearize] != 0.0f) {
        float dpp = (p.base[BS_DabsPerActualRadius] + p.base[BS_DabsPerBasicRadius]) * 2.0f;
        if (dpp < 1.0f) dpp = 1.0f;
        dpp = 1.0f + p.base[BS_OpaqueLinearize] * (dpp - 1.0f);
        opaque = 1.0f - powf(1.0f - opaque, 1.0f / dpp);
    }
    float x = S[ST_ActualX], y = S[ST_ActualY];
    const float baseRadius = expf(baseRadiusLog);
    if (V[BS_OffsetBySpeed] != 0.0f) {
        x += S[ST_NormDxSlow] * V[BS_OffsetBySpeed] * 0.1f * baseRadius;
        y += S[ST_NormDySlow] * V[BS_OffsetBySpeed] * 0.1f * baseRadius;
    }
    if (V[BS_OffsetByRandom] != 0.0f) {
        const float amp = V[BS_OffsetByRandom] < 0.0f ? 0.0f : V[BS_OffsetByRandom];
        x += RandGauss() * amp * baseRadius;
        y += RandGauss() * amp * baseRadius;
    }
    float radius = S[ST_ActualRadius];
    if (V[BS_RadiusByRandom] != 0.0f) {
        const float rl = V[BS_RadiusLog] + RandGauss() * V[BS_RadiusByRandom];
        radius = Clamp(expf(rl), 0.2f, 1000.0f);
        float ac = S[ST_ActualRadius] / radius; ac *= ac;
        if (ac <= 1.0f) opaque *= ac;
    }
    // el SMUDGE: el color que el pincel "arrastra", leido de lo que hay debajo
    if (V[BS_SmudgeLength] < 1.0f && p.smudges) {
        float fac = V[BS_SmudgeLength]; if (fac < 0.01f) fac = 0.01f;
        float r, g, b, a;
        S[ST_LastGetRecent] *= fac;
        if (S[ST_LastGetRecent] < 0.5f * fac) {
            if (S[ST_LastGetRecent] == 0.0f) fac = 0.0f;   // el primero: toma el color de una
            S[ST_LastGetRecent] = 1.0f;
            const float sr = Clamp(radius * expf(V[BS_SmudgeRadiusLog]), 0.2f, 1000.0f);
            float c[4] = { 0, 0, 0, 0 };
            if (!surf.SampleColor(x, y, sr, c)) { c[0] = c[1] = c[2] = 0.0f; c[3] = 0.0f; }
            r = c[0]; g = c[1]; b = c[2]; a = c[3];
            S[ST_LastR] = r; S[ST_LastG] = g; S[ST_LastB] = b; S[ST_LastA] = a;
        } else { r = S[ST_LastR]; g = S[ST_LastG]; b = S[ST_LastB]; a = S[ST_LastA]; }
        S[ST_SmudgeA] = Clamp(fac * S[ST_SmudgeA] + (1 - fac) * a, 0.0f, 1.0f);
        S[ST_SmudgeRA] = fac * S[ST_SmudgeRA] + (1 - fac) * r * a;
        S[ST_SmudgeGA] = fac * S[ST_SmudgeGA] + (1 - fac) * g * a;
        S[ST_SmudgeBA] = fac * S[ST_SmudgeBA] + (1 - fac) * b * a;
    }
    BrushDab d;
    float cr = rgb[0], cg = rgb[1], cb = rgb[2];
    d.eraseAlpha = 1.0f;
    if (V[BS_Smudge] > 0.0f) {
        const float fac = V[BS_Smudge] > 1.0f ? 1.0f : V[BS_Smudge];
        d.eraseAlpha = Clamp((1 - fac) * 1.0f + fac * S[ST_SmudgeA], 0.0f, 1.0f);
        if (d.eraseAlpha > 0) {
            cr = (fac * S[ST_SmudgeRA] + (1 - fac) * cr) / d.eraseAlpha;
            cg = (fac * S[ST_SmudgeGA] + (1 - fac) * cg) / d.eraseAlpha;
            cb = (fac * S[ST_SmudgeBA] + (1 - fac) * cb) / d.eraseAlpha;
        } else { cr = 1.0f; cg = cb = 0.0f; }
    }
    if (V[BS_Eraser] != 0.0f) d.eraseAlpha *= (1.0f - V[BS_Eraser]);
    if (gPen.eraser) d.eraseAlpha = 0.0f;   // la goma del lapiz borra con cualquier pincel
    // los cambios de color (HSV y HSL)
    if (V[BS_ChangeColorH] != 0.0f || V[BS_ChangeColorHsvS] != 0.0f || V[BS_ChangeColorV] != 0.0f) {
        float h, s, v; RgbToHsv(Clamp(cr, 0, 1), Clamp(cg, 0, 1), Clamp(cb, 0, 1), h, s, v);
        HsvToRgb(h + V[BS_ChangeColorH], s + V[BS_ChangeColorHsvS], v + V[BS_ChangeColorV], cr, cg, cb);
    }
    if (V[BS_ChangeColorL] != 0.0f || V[BS_ChangeColorHslS] != 0.0f) {
        float h, s, l; RgbToHsl(Clamp(cr, 0, 1), Clamp(cg, 0, 1), Clamp(cb, 0, 1), h, s, l);
        HslToRgb(h, s + V[BS_ChangeColorHslS], l + V[BS_ChangeColorL], cr, cg, cb);
    }
    float hardness = Clamp(V[BS_Hardness], 0.0f, 1.0f);
    {   // el suavizado de los pinceles duros (como MyPaint: mantiene el radio optico)
        const float fade = radius * (1.0f - hardness), minFade = V[BS_AntiAliasing];
        if (fade < minFade) {
            const float optical = radius - (1.0f - hardness) * radius / 2.0f;
            const float hn = (optical - minFade / 2.0f) / (optical + minFade / 2.0f);
            if (hn < 1.0f) { radius = minFade / (1.0f - hn); hardness = hn < 0 ? 0 : hn; }
        }
    }
    if (V[BS_SnapToPixel] > 0.0f) {
        const float snap = V[BS_SnapToPixel];
        x += (floorf(x) + 0.5f - x) * snap; y += (floorf(y) + 0.5f - y) * snap;
        float sr = floorf(radius * 2.0f + 0.5f) / 2.0f; if (sr < 0.5f) sr = 0.5f;
        if (snap > 0.9999f) sr -= 0.0001f;
        radius += (sr - radius) * snap;
    }
    d.x = x; d.y = y; d.radius = radius; d.hardness = hardness;
    d.opaque = Clamp(opaque * force, 0.0f, 1.0f);
    d.ratio = S[ST_ActualRatio] < 1.0f ? 1.0f : S[ST_ActualRatio];
    d.angleDeg = S[ST_ActualAngle];
    d.color[0] = Clamp(cr, 0, 1); d.color[1] = Clamp(cg, 0, 1); d.color[2] = Clamp(cb, 0, 1);
    d.lockAlpha = Clamp(V[BS_LockAlpha], 0.0f, 1.0f);
    if (d.opaque > 0.0f) surf.DrawDab(d);
}

static float CountDabsTo(const BrushPreset& p, float baseRadiusLog, float x, float y, float dt) {
    if (S[ST_ActualRadius] == 0.0f) S[ST_ActualRadius] = expf(baseRadiusLog);
    S[ST_ActualRadius] = Clamp(S[ST_ActualRadius], 0.2f, 1000.0f);
    const float baseRadius = Clamp(expf(baseRadiusLog), 0.2f, 1000.0f);
    const float xx = x - S[ST_X], yy = y - S[ST_Y];
    float dist;
    if (S[ST_ActualRatio] > 1.0f) {
        const float a = S[ST_ActualAngle] / 360.0f * 2.0f * (float)M_PI, cs = cosf(a), sn = sinf(a);
        const float yyr = (yy * cs - xx * sn) * S[ST_ActualRatio], xxr = yy * sn + xx * cs;
        dist = sqrtf(yyr * yyr + xxr * xxr);
    } else dist = sqrtf(xx * xx + yy * yy);
    return dist / S[ST_ActualRadius] * p.base[BS_DabsPerActualRadius] + dist / baseRadius * p.base[BS_DabsPerBasicRadius] +
           dt * p.base[BS_DabsPerSecond];
}

static void StrokeToImpl(BrushSurface& surf, float x, float y, float pressure, float xtilt, float ytilt, float dtime,
                         float baseRadiusLog, float force, const float rgb[3]) {
    const BrushPreset& p = BrushActive();
    float asc = 0.0f, decl = 90.0f;
    if (xtilt != 0.0f || ytilt != 0.0f) {
        xtilt = Clamp(xtilt, -1, 1); ytilt = Clamp(ytilt, -1, 1);
        asc = 180.0f * atan2f(-xtilt, ytilt) / (float)M_PI;
        decl = 90.0f - sqrtf(xtilt * xtilt + ytilt * ytilt) * 60.0f;
    }
    if (pressure <= 0.0f) pressure = 0.0f;
    if (dtime <= 0.0f) dtime = 0.0001f;
    // EL PRIMER EVENTO del trazo: donde esta el cursor de verdad. (MyPaint sigue al lapiz aunque no apoye, asi que su
    // seguimiento lento ya viene "al dia"; aca el trazo arranca de cero y el filtro lo arrastraba hacia el (0,0))
    if (gReset || dtime > 5.0f) {
        gReset = false;
        for (int i = 0; i < ST_Count; i++) S[i] = 0.0f;
        S[ST_X] = x; S[ST_Y] = y; S[ST_Pressure] = pressure;
        S[ST_ActualX] = x; S[ST_ActualY] = y;
        S[ST_Stroke] = 1.0f;
        S[ST_Declination] = decl; S[ST_Ascension] = asc;
        S[ST_ActualRatio] = p.base[BS_EllipticalDabRatio]; S[ST_ActualAngle] = p.base[BS_EllipticalDabAngle];
        S[ST_ActualRadius] = expf(baseRadiusLog);
        // un toque sin mover tambien pinta (MyPaint no pinta hasta moverse)
        UpdateStates(p, baseRadiusLog, 1.0f, 0, 0, 0, 0, 0, 0.001f);
        PrepareAndDrawDab(p, surf, baseRadiusLog, force, rgb);
        return;
    }
    if (V[BS_TrackingNoise] != 0.0f || p.base[BS_TrackingNoise] != 0.0f) {
        const float br = expf(baseRadiusLog);
        x += RandGauss() * p.base[BS_TrackingNoise] * br;
        y += RandGauss() * p.base[BS_TrackingNoise] * br;
    }
    {
        const float fac = 1.0f - ExpDecay(p.base[BS_SlowTracking], 100.0f * dtime);
        x = S[ST_X] + (x - S[ST_X]) * fac;
        y = S[ST_Y] + (y - S[ST_Y]) * fac;
    }
    float dabsMoved = S[ST_PartialDabs];
    float dabsTodo = CountDabsTo(p, baseRadiusLog, x, y, dtime);
    double dtimeLeft = dtime;
    int guard = 0;
    while (dabsMoved + dabsTodo >= 1.0f && guard++ < 4096) {
        float step_ddab;
        if (dabsMoved > 0) { step_ddab = 1.0f - dabsMoved; dabsMoved = 0; } else step_ddab = 1.0f;
        const float frac = step_ddab / dabsTodo;
        const float sdx = frac * (x - S[ST_X]), sdy = frac * (y - S[ST_Y]);
        const float sdp = frac * (pressure - S[ST_Pressure]);
        const float sdt = frac * (float)dtimeLeft;
        const float sdecl = frac * (decl - S[ST_Declination]);
        const float sasc = frac * SmallestAngularDiff(S[ST_Ascension], asc);
        UpdateStates(p, baseRadiusLog, step_ddab, sdx, sdy, sdp, sdecl, sasc, sdt);
        PrepareAndDrawDab(p, surf, baseRadiusLog, force, rgb);
        dtimeLeft -= sdt;
        dabsTodo = CountDabsTo(p, baseRadiusLog, x, y, (float)dtimeLeft);
    }
    UpdateStates(p, baseRadiusLog, 0.0f, x - S[ST_X], y - S[ST_Y], pressure - S[ST_Pressure],
                 decl - S[ST_Declination], SmallestAngularDiff(S[ST_Ascension], asc), (float)dtimeLeft);
    S[ST_PartialDabs] = dabsMoved + dabsTodo;
}

void BrushStrokeBegin(float x, float y, double t) {
    (void)x; (void)y;
    gReset = true;
    gLastT = t; gFakeT = 0.0;
    SpeedMappings(BrushActive());
}

void BrushStrokeTo(BrushSurface& s, float x, float y, double t, float radiusPx, float force, const float rgb[3]) {
    const BrushPreset& p = BrushActive();
    if (p.kind != BrushKindMyPaint) return;
    double dt;
    if (gFixedStep >= 0.0) dt = gReset ? 0.0 : gFixedStep;
    else { dt = t - gLastT; gLastT = t; }
    const float baseRadiusLog = logf(radiusPx < 0.25f ? 0.25f : radiusPx);
    StrokeToImpl(s, x, y, BrushPressureFor(p), gPen.active ? gPen.tiltX : 0.0f, gPen.active ? gPen.tiltY : 0.0f,
                 (float)dt, baseRadiusLog, force, rgb);
}

void BrushStrokeEnd() { gReset = true; }

// ---------------------------------------------------------------------------------- la forma y la mezcla ----
float BrushDabMask(const BrushDab& d, float px, float py, const BrushStamp* texture) {
    const float xx = px - d.x, yy = py - d.y;
    float rr;
    if (d.ratio > 1.0f) {
        const float a = d.angleDeg / 360.0f * 2.0f * (float)M_PI, cs = cosf(a), sn = sinf(a);
        const float yyr = (yy * cs - xx * sn) * d.ratio, xxr = yy * sn + xx * cs;
        rr = (yyr * yyr + xxr * xxr) / (d.radius * d.radius);
    } else rr = (xx * xx + yy * yy) / (d.radius * d.radius);
    if (rr > 1.0f) return 0.0f;
    float h = d.hardness;
    const float stamp = texture ? texture->Sample(xx / d.radius, yy / d.radius) : 1.0f;
    if (h >= 0.9999f) return stamp;
    if (h <= 0.0001f) h = 0.0001f;
    float opa = (rr <= h) ? 1.0f + rr * (-(1.0f / h - 1.0f)) : h / (1.0f - h) + rr * (-h / (1.0f - h));
    return Clamp(opa, 0.0f, 1.0f) * stamp;
}

void BrushBlendTexel(unsigned char* px, const BrushDab& d, float mask, int blend) {
    float a = mask * d.opaque;
    if (a <= 0.0f) return;
    if (a > 1.0f) a = 1.0f;
    // a premultiplicado, la cuenta de MyPaint, y de vuelta
    float da = px[3] / 255.0f;
    float dr = px[0] / 255.0f * da, dg = px[1] / 255.0f * da, db = px[2] / 255.0f * da;
    float color[3] = { d.color[0], d.color[1], d.color[2] };
    if (blend != BrushBlendNormal && da > 0) {
        for (int i = 0; i < 3; ++i) color[i] = px[i] / 255.0f;
        BrushBlendRGB(color, d.color, blend);
        for (int i = 0; i < 3; ++i) color[i] = d.color[i] + (color[i] - d.color[i]) * da;
    }
    const float lock = d.lockAlpha;
    const float aNormal = a * (1.0f - lock), aLock = a * lock;
    if (aNormal > 0.0f) {   // normal + borrador: va hacia el color con el alfa eraseAlpha
        const float opa_b = 1.0f - aNormal, opa_a = aNormal * d.eraseAlpha;
        dr = opa_a * color[0] + opa_b * dr; dg = opa_a * color[1] + opa_b * dg; db = opa_a * color[2] + opa_b * db;
        da = opa_a + opa_b * da;
    }
    if (aLock > 0.0f) {     // lock alpha: el color cambia, el alfa no
        const float opa_b = 1.0f - aLock;
        dr = aLock * color[0] * da + opa_b * dr; dg = aLock * color[1] * da + opa_b * dg; db = aLock * color[2] * da + opa_b * db;
    }
    if (da > 1.0f / 512.0f) {
        px[0] = (unsigned char)(Clamp(dr / da, 0, 1) * 255.0f + 0.5f);
        px[1] = (unsigned char)(Clamp(dg / da, 0, 1) * 255.0f + 0.5f);
        px[2] = (unsigned char)(Clamp(db / da, 0, 1) * 255.0f + 0.5f);
    }
    px[3] = (unsigned char)(Clamp(da, 0, 1) * 255.0f + 0.5f);
}

// ---------------------------------------------------------------------------------------------------- vista previa ----
class BrushPreviewSurface : public BrushSurface {
public:
    std::vector<unsigned char>& pixels;
    int width, height;
    const BrushPreset& brush;
    const W3dFalloff& falloff;

    BrushPreviewSurface(std::vector<unsigned char>& p, int w, int h, const BrushPreset& b)
        : pixels(p), width(w), height(h), brush(b), falloff(BrushPaintFalloff()) {}

    void DrawDab(const BrushDab& dab) {
        const int x0 = std::max(0, (int)floorf(dab.x - dab.radius));
        const int y0 = std::max(0, (int)floorf(dab.y - dab.radius));
        const int x1 = std::min(width, (int)ceilf(dab.x + dab.radius));
        const int y1 = std::min(height, (int)ceilf(dab.y + dab.radius));
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            float mask = 0;
            if (brush.kind == BrushKindMyPaint) mask = BrushDabMask(dab, x + 0.5f, y + 0.5f, &brush.stamp);
            else {
                const float dx = (x + 0.5f - dab.x) / dab.radius, dy = (y + 0.5f - dab.y) / dab.radius;
                const float distance = sqrtf(dx * dx + dy * dy);
                if (distance <= 1) mask = falloff.Eval(distance) * brush.stamp.Sample(dx, dy);
            }
            BrushBlendTexel(&pixels[(y*width+x)*4], dab, mask);
        }
    }
    bool SampleColor(float x, float y, float, float rgba[4]) {
        const int ix = (int)x, iy = (int)y;
        if (ix < 0 || ix >= width || iy < 0 || iy >= height) return false;
        for (int i = 0; i < 4; ++i) rgba[i] = pixels[(iy*width+ix)*4+i] / 255.0f;
        return true;
    }
};

void BrushPreviewPixels(std::vector<unsigned char>& pixels, int w, int h, bool stroke) {
    pixels.assign(w*h*4, 255);
    const BrushPreset& brush = BrushActive();
    BrushPreviewSurface surface(pixels, w, h, brush);
    const BrushState& settings = BrushGet();
    const float radius = Clamp(settings.radiusPx * 0.45f, 0, h * 0.42f);
    if (radius <= 0) return;

    const PenState pen = gPen;
    const double fixedStep = gFixedStep, lastT = gLastT, fakeT = gFakeT;
    const bool reset = gReset;
    const unsigned rng = gRng;
    float states[ST_Count], values[BS_Count], gamma[2], slope[2], offset[2];
    memcpy(states, S, sizeof(S)); memcpy(values, V, sizeof(V));
    memcpy(gamma, gSpeedGamma, sizeof(gamma)); memcpy(slope, gSpeedM, sizeof(slope)); memcpy(offset, gSpeedQ, sizeof(offset));

    BrushSeed(233);
    gPen = PenState();
    gPen.active = true;
    gFixedStep = 1.0 / 60.0;
    const float length = w * 0.7f + h * 0.55f;
    const unsigned basicSamples = 1 + (unsigned)(length / std::max(1.0f, radius / 3.0f));
    const unsigned samples = !stroke ? 1 : (brush.kind == BrushKindBasic ? basicSamples : 72);
    BrushDab dab = { 0, 0, radius, 1, 1, 1, 0, { 0, 0, 0 }, 1, 0 };
    for (unsigned i = 0; i < samples; ++i) {
        const float t = stroke ? i / (float)(samples - 1) : 0.5f;
        dab.x = w * (0.15f + t * 0.7f);
        dab.y = h * (0.50f + (stroke ? 0.23f*sinf(t*6.2831853f) : 0));
        gPen.pressure = stroke ? 0.15f + 0.85f*sinf(t*3.14159265f) : 1.0f;
        if (brush.kind == BrushKindMyPaint) {
            if (i == 0) BrushStrokeBegin(dab.x, dab.y, 0);
            BrushStrokeTo(surface, dab.x, dab.y, 0, radius, settings.force, dab.color);
        } else if (brush.kind == BrushKindPixel) {
            int x0, y0, size;
            BrushPixelBlock((int)dab.x, (int)dab.y, x0, y0, size);
            for (int y = y0; y < std::min(y0+size, h); ++y) for (int x = x0; x < std::min(x0+size, w); ++x)
                pixels[(y*w+x)*4] = pixels[(y*w+x)*4+1] = pixels[(y*w+x)*4+2] = (unsigned char)(255 * (1 - settings.force));
        } else {
            dab.opaque = settings.force * gPen.pressure;
            surface.DrawDab(dab);
        }
    }
    for (size_t i = 0; i < pixels.size(); i += 4) {
        const unsigned char gray = std::min(pixels[i], std::min(pixels[i+1], pixels[i+2]));
        const unsigned char ink = std::min(gray, pixels[i+3]);
        pixels[i] = pixels[i+1] = pixels[i+2] = ink;
        pixels[i+3] = 255;
    }
    gPen = pen; gFixedStep = fixedStep; gLastT = lastT; gFakeT = fakeT; gReset = reset; gRng = rng;
    memcpy(S, states, sizeof(S)); memcpy(V, values, sizeof(V));
    memcpy(gSpeedGamma, gamma, sizeof(gamma)); memcpy(gSpeedM, slope, sizeof(slope)); memcpy(gSpeedQ, offset, sizeof(offset));
}

// ---------------------------------------------------------------------------------------------------- el clonado ----
static bool  gCloneHas = false, gCloneAligned = false;
static float gCloneU = 0.0f, gCloneV = 0.0f, gCloneDU = 0.0f, gCloneDV = 0.0f;
static int gCloneTileX = 0, gCloneTileY = 0;
void BrushCloneSetSource(float u, float v) { BrushCloneSetSource(u, v, 0, 0); }
void BrushCloneSetSource(float u, float v, int tileX, int tileY) {
    gCloneHas = true;
    gCloneAligned = false;
    gCloneU = u; gCloneV = v;
    gCloneTileX = tileX; gCloneTileY = tileY;
}
bool BrushCloneSource(float& u, float& v, int* tileX, int* tileY) {
    if (!gCloneHas) return false;
    u = gCloneU; v = gCloneV;
    if (tileX) *tileX = gCloneTileX;
    if (tileY) *tileY = gCloneTileY;
    return true;
}
bool BrushCloneHasSource() { return gCloneHas; }
bool BrushCloneSourceMode() { return gCloneSourceMode && BrushActive().kind == BrushKindClone; }
void BrushCloneSetSourceMode(bool enabled) { gCloneSourceMode = enabled; }
bool BrushCloneStroke(float u, float v) {
    if (!gCloneHas) return false;
    if (!gCloneAligned) { gCloneDU = gCloneU - u; gCloneDV = gCloneV - v; gCloneAligned = true; }
    return true;
}
bool BrushCloneOffset(float& du, float& dv) {
    if (!gCloneHas || !gCloneAligned) return false;
    du = gCloneDU; dv = gCloneDV;
    return true;
}

// ------------------------------------------------------------------------- el tamanio con Shift + arrastrar ----
static bool  gRadDrag = false;
static int   gRadX0 = 0, gRadY0 = 0, gRadPix0 = 1;
static float gRadR0 = 1.0f;
bool BrushRadiusDragActive() { return gRadDrag; }
void BrushRadiusDragBegin(int mx, int my) {
    gRadDrag = true; gRadX0 = mx; gRadY0 = my;
    gRadR0 = BrushGet().radiusPx; gRadPix0 = BrushPixelSize();
}
void BrushRadiusDragMove(int mx) {
    if (!gRadDrag) return;
    const int dx = mx - gRadX0;
    if (BrushActive().kind == BrushKindPixel) {   // el Pixel: de a un texel cada 10 px (como la fila del radio)
        int n = gRadPix0 + dx / (10 * (int)GlobalScale > 0 ? 10 * (int)GlobalScale : 10);
        if (n < 1) n = 1; if (n > 64) n = 64;
        BrushPixelSize() = n;
    } else {
        float r = gRadR0 + (float)dx;
        if (r < 1.0f) r = 1.0f; if (r > 2000.0f) r = 2000.0f;
        BrushGet().radiusPx = r;
    }
}
void BrushRadiusDragEnd() { gRadDrag = false; }
void BrushRadiusDragCenter(int& mx, int& my) { mx = gRadX0; my = gRadY0; }
