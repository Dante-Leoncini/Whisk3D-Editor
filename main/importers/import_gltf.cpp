#include "GltfTransform.h"
#include "../../thirdparty/meshoptimizer/meshoptimizer.h"
#ifdef W3D_GLTF_CODECS
#include "draco/compression/decode.h"
#include "../../thirdparty/basisu/transcoder/basisu_transcoder.h"
#endif
#include "animation/W3dSpring.h"
#include "animation/W3dVrm.h"    // datos VRM del armature: humanoide/expresiones/meta
#include "W3dLang.h"   // T(): los avisos salen en el idioma del editor
#include "import_gltf.h"
#include "W3dRoots.h"
#include "undo/Undo.h"
#include "io/ProjectResources.h"
#include "io/W3dContainer.h"
#include "animation/W3dAnimSet.h"
#include "VrmMToon.h"          // materiales MToon de los VRM (shader embebido + entradas)
#include "importers/import_obj.h" // Wavefront / Face / FaceCorner / ExtractBaseName / EnqueueTexture
#include "objects/Mesh.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h" // Armature clips + SkelMatrixToEulerFBX/SkelMatRotEuler + PrepareSkin
#include "animation/Animation.h"         // AnimProperty / keyFrame + enum AnimPosition/Rotation/Scale
#include "edit/Modifier.h"               // modificador Armature (auto-add al importar)
#include "objects/Materials.h"           // Material
#include "objects/Textures.h"            // TextureTake (las capas de textura extra se cargan sincronicas)
#include "graphics/w3dTexture.h"         // DecodeImage / SavePNG (separar los canales de metalico/rugosidad)
#include "objects/Empty.h"               // los nodos sin malla que tienen hijos (la jerarquia del glTF)
#include "objects/Camera.h"              // las camaras del glTF
#include "objects/Light.h"               // las luces de KHR_lights_punctual
#include "W3dNames.h"                    // LA regla de nombres unicos (partes de malla del .glb)
#include "objects/Objects.h"             // CollectionActive
#include "w3dFilesystem.h"               // w3dFileSystem::ReadFileBytes / FileExists
#include "ViewPorts/LayoutInput.h"       // Notificar (toast)
#include "ViewPorts/PopUp/ProgressPopup.h" // barra de progreso (import: clave en el N95 lento, faltaba en glTF)
#include "math/Quaternion.h"
#include "math/Matrix4.h"
#include "math/Vector3.h"
#include "w3dlog.h"
#include <vector>
#include <string>
#include <map>
#include <set>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <stdint.h>

// ============================================================================
//  Importador glTF 2.0 (.gltf + buffer externo/base64, y .glb binario).
//  El modelo de skinning de glTF es LIMPIO: huesos = nodos (TRS), inverseBindMatrices
//  dadas, animaciones = keyframes de TRS por nodo, todo en Y-up. Mapea al FK ESTANDAR
//  del core (Armature::skinGltf): skinMatrix = worldFK * inverseBindMatrix (sin biped,
//  sin figure-scale, sin NodeToYup). A diferencia del FBX no hay que reconstruir nada.
// ============================================================================

extern void W3dUndoCreatedGltfScene(const std::string&);
extern void W3dRenameGltfScene(int,const std::string&);
namespace {

// ---------------------------------------------------------------------------
//  JSON parser minimo (recursivo). glTF es JSON puro; no hace falta libreria.
// ---------------------------------------------------------------------------
struct JVal {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } t;
    bool b; double num; std::string str;
    std::vector<JVal> arr;
    std::vector<std::pair<std::string, JVal> > members; // objeto (orden preservado, lookup lineal)
    JVal() : t(NUL), b(false), num(0) {}
    const JVal* find(const char* k) const {
        if (t != OBJ) return NULL;
        for (size_t i = 0; i < members.size(); i++) if (members[i].first == k) return &members[i].second;
        return NULL;
    }
    bool has(const char* k) const { return find(k) != NULL; }
    double numOr(double d) const { return t == NUM ? num : d; }
    int intOr(int d) const { return t == NUM ? (int)num : d; }
    const std::string& sOr() const { static std::string e; return t == STR ? str : e; }
    size_t size() const { return t == ARR ? arr.size() : (t == OBJ ? members.size() : 0); }
    // helpers para leer un campo tipado de un objeto
    int    getI(const char* k, int d) const { const JVal* v = find(k); return v ? v->intOr(d) : d; }
    double getN(const char* k, double d) const { const JVal* v = find(k); return v ? v->numOr(d) : d; }
    std::string getS(const char* k, const char* d) const { const JVal* v = find(k); return v && v->t == STR ? v->str : std::string(d); }
    bool   getB(const char* k, bool d) const { const JVal* v = find(k); return (v && v->t == BOOL) ? v->b : d; }
};

// (depth: no mas de 128 niveles de [ y {: unos pocos KB de "[[[[..." agotaban la pila -antes en la PSP y el N95-.
//  Cada valor se arma EN SU LUGAR del padre: antes se armaba aparte y se copiaba entero, subarbol por subarbol)
struct JParser {
    const char* p; const char* end; bool ok; int depth;
    JParser(const char* s, size_t n) : p(s), end(s + n), ok(true), depth(0) {}
    void skipWs() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
    bool parse(JVal& out) { skipWs(); return value(out); }
    bool value(JVal& v) {
        skipWs(); if (p >= end) { ok = false; return false; }
        char c = *p;
        if (c == '{') return object(v);
        if (c == '[') return array(v);
        if (c == '"') { v.t = JVal::STR; return string(v.str); }
        if (c == 't' || c == 'f') return boolean(v);
        if (c == 'n') { if (end - p >= 4 && strncmp(p, "null", 4) == 0) { p += 4; v.t = JVal::NUL; return true; } ok = false; return false; }
        return number(v);
    }
    bool object(JVal& v) {
        if (++depth > 128) { ok = false; return false; }
        v.t = JVal::OBJ; p++; // '{'
        skipWs(); if (p < end && *p == '}') { p++; depth--; return true; }
        while (p < end) {
            skipWs(); if (p >= end || *p != '"') { ok = false; return false; }
            std::string key; if (!string(key)) return false;
            skipWs(); if (p >= end || *p != ':') { ok = false; return false; } p++;
            v.members.push_back(std::make_pair(key, JVal()));
            if (!value(v.members.back().second)) return false;
            skipWs(); if (p >= end) { ok = false; return false; }
            if (*p == ',') { p++; continue; }
            if (*p == '}') { p++; depth--; return true; }
            ok = false; return false;
        }
        ok = false; return false;
    }
    bool array(JVal& v) {
        if (++depth > 128) { ok = false; return false; }
        v.t = JVal::ARR; p++; // '['
        skipWs(); if (p < end && *p == ']') { p++; depth--; return true; }
        while (p < end) {
            v.arr.push_back(JVal());
            if (!value(v.arr.back())) return false;
            skipWs(); if (p >= end) { ok = false; return false; }
            if (*p == ',') { p++; continue; }
            if (*p == ']') { p++; depth--; return true; }
            ok = false; return false;
        }
        ok = false; return false;
    }
    bool string(std::string& out) {
        out.clear(); p++; // '"'
        while (p < end) {
            char c = *p++;
            if (c == '"') return true;
            if (c == '\\') {
                if (p >= end) break;
                char e = *p++;
                switch (e) {
                    case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break;
                    case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break;
                    case 'b': out += '\b'; break; case 'f': out += '\f'; break;
                    case 'u': {
                        if (end - p < 4) { ok = false; return false; }
                        int cp = 0; for (int i = 0; i < 4; i++) { char h = *p++; cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= h - '0';
                            else if (h >= 'a' && h <= 'f') cp |= h - 'a' + 10;
                            else if (h >= 'A' && h <= 'F') cp |= h - 'A' + 10; }
                        // UTF-8 (BMP): suficiente para nombres de glTF
                        if (cp < 0x80) out += (char)cp;
                        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
                        else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
                        break;
                    }
                    default: out += e; break;
                }
            } else out += c;
        }
        ok = false; return false;
    }
    bool boolean(JVal& v) {
        if (end - p >= 4 && strncmp(p, "true", 4) == 0) { p += 4; v.t = JVal::BOOL; v.b = true; return true; }
        if (end - p >= 5 && strncmp(p, "false", 5) == 0) { p += 5; v.t = JVal::BOOL; v.b = false; return true; }
        ok = false; return false;
    }
    bool number(JVal& v) {
        const char* s = p;
        while (p < end && (*p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E' || (*p >= '0' && *p <= '9'))) p++;
        if (p == s) { ok = false; return false; }
        v.t = JVal::NUM; v.num = atof(std::string(s, p - s).c_str());
        return true;
    }
};

// ---------------------------------------------------------------------------
//  base64 (data URIs embebidas)
// ---------------------------------------------------------------------------
int b64val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62; if (c == '/') return 63;
    return -1;
}
void b64decode(const char* s, size_t n, std::vector<unsigned char>& out) {
    int acc = 0, bits = 0;
    for (size_t i = 0; i < n; i++) {
        int v = b64val(s[i]); if (v < 0) continue;
        acc = (acc << 6) | v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back((unsigned char)((acc >> bits) & 0xFF)); }
    }
}

// ---------------------------------------------------------------------------
//  utilidades
// ---------------------------------------------------------------------------
std::string DirOf(const std::string& path) {
    size_t s = path.find_last_of("/\\");
    return (s == std::string::npos) ? std::string("") : path.substr(0, s + 1);
}
// URL-decode minimo (los uri de glTF pueden tener %20)
std::string UrlDecode(const std::string& s) {
    std::string o; for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            int hi = s[i+1], lo = s[i+2];
            #define HEX(c) ((c>='0'&&c<='9')?c-'0':(c>='a'&&c<='f')?c-'a'+10:(c>='A'&&c<='F')?c-'A'+10:0)
            o += (char)((HEX(hi) << 4) | HEX(lo)); i += 2;
            #undef HEX
        } else o += s[i];
    }
    return o;
}

Matrix4 MatTransL(const Vector3& t) { Matrix4 m; m.Identity(); m.m[12] = t.x; m.m[13] = t.y; m.m[14] = t.z; return m; }
Matrix4 MatScaleL(const Vector3& s) { Matrix4 m; m.Identity(); m.m[0] = s.x; m.m[5] = s.y; m.m[10] = s.z; return m; }
Vector3 MatTransVec(const Matrix4& m) { return Vector3(m.m[12], m.m[13], m.m[14]); }
// aplica una matriz a un PUNTO (column-major m[col*4+fila])
Vector3 MatXform(const Matrix4& m, const Vector3& v) {
    return Vector3(m.m[0]*v.x + m.m[4]*v.y + m.m[8]*v.z + m.m[12],
                   m.m[1]*v.x + m.m[5]*v.y + m.m[9]*v.z + m.m[13],
                   m.m[2]*v.x + m.m[6]*v.y + m.m[10]*v.z + m.m[14]);
}
// descompone una matriz LOCAL en T / euler(XYZ, convencion FBX) / S (columnas)
void DecomposeTRS(const Matrix4& M, Vector3& T, Vector3& R, Vector3& S) {
    T = Vector3(M.m[12], M.m[13], M.m[14]);
    float sx = sqrtf(M.m[0]*M.m[0] + M.m[1]*M.m[1] + M.m[2]*M.m[2]);
    float sy = sqrtf(M.m[4]*M.m[4] + M.m[5]*M.m[5] + M.m[6]*M.m[6]);
    float sz = sqrtf(M.m[8]*M.m[8] + M.m[9]*M.m[9] + M.m[10]*M.m[10]);
    S = Vector3(sx ? sx : 1.0f, sy ? sy : 1.0f, sz ? sz : 1.0f);
    Matrix4 Rot; Rot.Identity();
    if (sx > 1e-8f) { Rot.m[0] = M.m[0]/sx; Rot.m[1] = M.m[1]/sx; Rot.m[2] = M.m[2]/sx; }
    if (sy > 1e-8f) { Rot.m[4] = M.m[4]/sy; Rot.m[5] = M.m[5]/sy; Rot.m[6] = M.m[6]/sy; }
    if (sz > 1e-8f) { Rot.m[8] = M.m[8]/sz; Rot.m[9] = M.m[9]/sz; Rot.m[10] = M.m[10]/sz; }
    R = SkelMatrixToEulerFBX(Rot, 0);
}
Matrix4 QuatMat(float x, float y, float z, float w) { Quaternion q(w, x, y, z); Matrix4 m; m.Identity(); q.ToMatrix(m.m); return m; }

// ---------------------------------------------------------------------------
//  modelo glTF + lectura de accessors
// ---------------------------------------------------------------------------
struct GltfDoc {
    bool embeddedOnly;
    JVal root;
    std::vector<std::vector<unsigned char> > buffers; // datos crudos de cada buffer
    std::string dir;

    const JVal* arr(const char* name) const { const JVal* v = root.find(name); return (v && v->t == JVal::ARR) ? v : NULL; }

    // devuelve el puntero al inicio de un bufferView + su stride
    const unsigned char* viewPtr(int bvIdx, size_t& stride, size_t& length) const {
        const JVal* bvs = arr("bufferViews"); if (!bvs || bvIdx < 0 || bvIdx >= (int)bvs->size()) return NULL;
        const JVal& bv = bvs->arr[bvIdx];
        int buf = bv.getI("buffer", 0);
        size_t off = (size_t)bv.getI("byteOffset", 0);
        length = (size_t)bv.getI("byteLength", 0);
        stride = (size_t)bv.getI("byteStride", 0);
        if (buf < 0 || buf >= (int)buffers.size()) return NULL;
        if (off >= buffers[buf].size()) return NULL;
        // la vista no puede pasarse del buffer (archivo truncado): se recorta
        if (length > buffers[buf].size() - off) length = buffers[buf].size() - off;
        return &buffers[buf][off];
    }

    // EL ACCESSOR ENTRA EN SU VISTA: 'count' elementos de 'elem' bytes, cada 'stride', desde 'accOff'. Los numeros
    // vienen del archivo: un byteOffset o byteStride negativo pasado a size_t, o un count grande (en 32 bits), hacia
    // dar la vuelta a la cuenta "accOff + (count - 1) * stride + elem <= len" y se leia antes o despues del buffer
    static bool Fits(int accOff, int count, size_t stride, size_t elem, size_t len) {
        if (accOff < 0 || count < 0 || stride == 0 || stride > 255 || elem > len) return false;
        if (count == 0) return true;
        if ((size_t)accOff > len - elem) return false;
        return (size_t)(count - 1) <= (len - elem - (size_t)accOff) / stride;
    }
    static size_t compSize(int ct) { switch (ct) { case 5120: case 5121: return 1; case 5122: case 5123: return 2; case 5125: case 5126: return 4; } return 0; }
    static int    numComp(const std::string& t) { if (t == "SCALAR") return 1; if (t == "VEC2") return 2; if (t == "VEC3") return 3; if (t == "VEC4") return 4; if (t == "MAT2") return 4; if (t == "MAT3") return 9; if (t == "MAT4") return 16; return 1; }

    // un componente a float (aplica normalized)
    static float compF(const unsigned char* pc, int ct, bool norm) {
        switch (ct) {
            case 5126: { float v; memcpy(&v, pc, 4); return v; }
            case 5125: { uint32_t v; memcpy(&v, pc, 4); return (float)v; }
            case 5123: { uint16_t v; memcpy(&v, pc, 2); return norm ? v / 65535.0f : (float)v; }
            case 5122: { int16_t v; memcpy(&v, pc, 2); return norm ? (std::max(-1.0f, v / 32767.0f)) : (float)v; }
            case 5121: { uint8_t v = *pc; return norm ? v / 255.0f : (float)v; }
            case 5120: { int8_t v = (int8_t)*pc; return norm ? (std::max(-1.0f, v / 127.0f)) : (float)v; }
        }
        return 0.0f;
    }
    // lee un accessor como floats (aplica normalized). out.size = count*numComp.
    // SPARSE: el accessor puede no traer bufferView (base de ceros) y/o traer "sparse" = solo los elementos que cambian
    // (indices + valores). El VRM 1.0 de UniVRM lo usa en casi todos los morph targets: sin esto quedaban en cero
    bool readFloats(int accIdx, std::vector<float>& out, int& count, int& ncomp) const {
        const JVal* accs = arr("accessors"); if (!accs || accIdx < 0 || accIdx >= (int)accs->size()) return false;
        const JVal& a = accs->arr[accIdx];
        const JVal* sp = a.find("sparse");
        int bv = a.getI("bufferView", -1); /* A missing base bufferView is initialized with zeros. */
        int ct = a.getI("componentType", 5126);
        count = a.getI("count", 0);
        std::string type = a.getS("type", "SCALAR");
        ncomp = numComp(type);
        bool norm = false; { const JVal* n = a.find("normalized"); if (n && n->t == JVal::BOOL) norm = n->b; }
        size_t cs = compSize(ct); if (cs == 0) return false;
        if (count < 0 || count > (1 << 24) || ncomp <= 0) return false;   // (un count corrupto no tiene que pedir toda la memoria)
        out.assign((size_t)count * ncomp, 0.0f);
        if (bv >= 0) {
            const int accOffI = a.getI("byteOffset", 0);
            size_t stride = 0, len = 0; const unsigned char* base = viewPtr(bv, stride, len); if (!base) return false;
            if (stride == 0) stride = cs * ncomp;
            // (el accessor tiene que ENTRAR en su bufferView: un .bin truncado o un count corrupto se leia afuera)
            if (!Fits(accOffI, count, stride, (size_t)ncomp * cs, len)) return false;
            const size_t accOff = (size_t)accOffI;
            for (int i = 0; i < count; i++) {
                const unsigned char* e = base + accOff + (size_t)i * stride;
                for (int c = 0; c < ncomp; c++) out[(size_t)i * ncomp + c] = compF(e + (size_t)c * cs, ct, norm);
            }
        }
        if (sp) {
            const int sc = sp->getI("count", 0);
            const JVal* si = sp->find("indices"); const JVal* sv = sp->find("values");
            if (!si || !sv || sc < 0 || sc > count) return false;
            const int ict = si->getI("componentType", 5125);
            if (ict != 5121 && ict != 5123 && ict != 5125) return false;
            const size_t ics = compSize(ict);
            size_t strI = 0, lenI = 0; const unsigned char* bI = viewPtr(si->getI("bufferView", -1), strI, lenI);
            size_t strV = 0, lenV = 0; const unsigned char* bV = viewPtr(sv->getI("bufferView", -1), strV, lenV);
            if (!bI || !bV) return false;
            const int offI = si->getI("byteOffset", 0), offV = sv->getI("byteOffset", 0);
            // (indices y valores van pegados, sin stride; tienen que entrar en sus vistas)
            if (!Fits(offI, sc, ics, ics, lenI) || !Fits(offV, sc, cs * ncomp, cs * ncomp, lenV)) return false;
            for (int i = 0; i < sc; i++) {
                const unsigned char* pi = bI + (size_t)offI + (size_t)i * ics; uint32_t idx = 0;
                if (ics == 4) memcpy(&idx, pi, 4); else if (ics == 2) { uint16_t t; memcpy(&t, pi, 2); idx = t; } else idx = *pi;
                if (idx >= (uint32_t)count) return false;
                const unsigned char* pv = bV + (size_t)offV + (size_t)i * cs * ncomp;
                for (int c = 0; c < ncomp; c++) out[(size_t)idx * ncomp + c] = compF(pv + (size_t)c * cs, ct, norm);
            }
        }
        return true;
    }
    bool unsignedValues(const JVal& source, int count, int type, std::vector<uint32_t>& result) const {
        if (type != 5121 && type != 5123 && type != 5125) return false;
        const size_t width = compSize(type);
        size_t stride = 0, length = 0;
        const unsigned char* data = viewPtr(source.getI("bufferView", -1), stride, length);
        const int offset = source.getI("byteOffset", 0);
        if (!stride) stride = width;
        if (!data || !Fits(offset, count, stride, width, length)) return false;
        result.resize(count);
        for (int i = 0; i < count; ++i) {
            const unsigned char* value = data + offset + i * stride;
            if (type == 5125) memcpy(&result[i], value, 4);
            else if (type == 5123) { uint16_t n; memcpy(&n, value, 2); result[i] = n; }
            else result[i] = *value;
        }
        return true;
    }

    bool readIndices(int index, std::vector<uint32_t>& result) const {
        const JVal* accessors = arr("accessors");
        if (!accessors || index < 0 || index >= (int)accessors->size()) return false;
        const JVal& accessor = accessors->arr[index];
        const int count = accessor.getI("count", 0);
        const int type = accessor.getI("componentType", -1);
        if (count <= 0 || count > (1<<24) || accessor.getS("type","") != "SCALAR") return false;
        if (accessor.has("bufferView")) {
            if (!unsignedValues(accessor, count, type, result)) return false;
        } else result.assign(count, 0);
        const JVal* sparse = accessor.find("sparse");
        if (!sparse) return true;
        const int n = sparse->getI("count", 0);
        const JVal* ids = sparse->find("indices");
        const JVal* vals = sparse->find("values");
        std::vector<uint32_t> positions, values;
        if (!ids || !vals || n <= 0 || n > count ||
            !unsignedValues(*ids,n,ids->getI("componentType",-1),positions) ||
            !unsignedValues(*vals,n,type,values)) return false;
        for (int i=0; i<n; ++i) {
            if (positions[i] >= (uint32_t)count) return false;
            result[positions[i]] = values[i];
        }
        return true;
    }
    // lee un accessor MAT4 -> matrices
    bool readMats(int accIdx, std::vector<Matrix4>& out) const {
        std::vector<float> f; int cnt = 0, nc = 0; if (!readFloats(accIdx, f, cnt, nc) || nc != 16) return false;
        out.resize(cnt); for (int i = 0; i < cnt; i++) for (int k = 0; k < 16; k++) out[i].m[k] = f[(size_t)i * 16 + k];
        return true;
    }
};

// ---------------------------------------------------------------------------
//  PIELES QUE COMPARTEN ESQUELETO (VRM, VRoid, Unity: cada malla -cara, cuerpo, pelo- trae SU piel con un subconjunto de
//  los MISMOS nodos). Sin esto salia un armature por piel, todos en el mismo lugar y con los huesos repetidos (y los
//  spring bones repartidos entre ellos). Se fusionan las pieles que comparten algun joint en UNA: los joints son la union,
//  las IBM se toman de la piel que nombra cada joint, los nodos apuntan a la piel fusionada y los JOINTS_0 de sus mallas
//  se reindexan EN EL BUFFER. Las pieles absorbidas quedan vacias (sin joints -> no crean armature). Si a alguna le faltan
//  las IBM, o un JOINTS_0 no es u8/u16, ese grupo se deja como venia. Los glTF con varios personajes (joints distintos) no cambian.
// ---------------------------------------------------------------------------
struct SkinJointFix { unsigned char* base; size_t off, stride; int count, ct; const std::vector<int>* map; };
static JVal JNumV(double v) { JVal j; j.t = JVal::NUM; j.num = v; return j; }
static JVal JStrV(const char* v) { JVal j; j.t = JVal::STR; j.str = v; return j; }
static std::string GltfSetIndex(int set) { char digits[16]; snprintf(digits, sizeof(digits), "%d", set); return digits; }
static void SetInt(JVal& obj, const char* key, int value) {
    for (size_t i = 0; i < obj.members.size(); ++i) {
        if (obj.members[i].first == key) { obj.members[i].second = JNumV(value); return; }
    }
    obj.members.push_back(std::make_pair(std::string(key), JNumV(value)));
}

// Materialize once, before any accessor or skin remapping touches the view.
static bool DecodeMeshoptViews(GltfDoc& doc) {
    JVal* views = const_cast<JVal*>(doc.arr("bufferViews"));
    if (!views) return true;
    for (size_t i = 0; i < views->size(); ++i) {
        JVal& view = views->arr[i];
        const JVal* ext = view.find("extensions");
        const JVal* codec = ext ? ext->find("EXT_meshopt_compression") : NULL;
        const JVal* khr=ext ? ext->find("KHR_meshopt_compression") : NULL;
        if (codec && khr) return false;
        if (khr) codec=khr;
        if (!codec) continue;
        const int buffer = codec->getI("buffer", -1), offset = codec->getI("byteOffset", 0);
        const int len = codec->getI("byteLength", 0), stride = codec->getI("byteStride", 0);
        const int count = codec->getI("count", 0), size = view.getI("byteLength", 0);
        if (buffer < 0 || (size_t)buffer >= doc.buffers.size() || offset < 0 || len <= 0 ||
            (size_t)offset > doc.buffers[buffer].size() || (size_t)len > doc.buffers[buffer].size() - offset ||
            count <= 0 || stride <= 0 || stride > 256 || size <= 0 || size > (1<<28) ||
            size / stride != count || size % stride) return false;
        const std::string mode = codec->getS("mode", ""), filter = codec->getS("filter", "NONE");
        const unsigned char* source = &doc.buffers[buffer][offset];
        std::vector<unsigned char> decoded(size);
        int status = -1;
        if (mode == "ATTRIBUTES" && stride % 4 == 0)
            status = meshopt_decodeVertexBuffer(&decoded[0], count, stride, source, len);
        else if (mode == "TRIANGLES" && (stride == 2 || stride == 4) && count % 3 == 0)
            status = meshopt_decodeIndexBuffer(&decoded[0], count, stride, source, len);
        else if (mode == "INDICES" && (stride == 2 || stride == 4))
            status = meshopt_decodeIndexSequence(&decoded[0], count, stride, source, len);
        if (status != 0) return false;
        if (filter != "NONE") {
            if (mode != "ATTRIBUTES") return false;
            if (filter == "OCTAHEDRAL" && (stride == 4 || stride == 8)) meshopt_decodeFilterOct(&decoded[0], count, stride);
            else if (filter == "QUATERNION" && stride == 8) meshopt_decodeFilterQuat(&decoded[0], count, stride);
            else if (khr && filter=="COLOR" && (stride==4 || stride==8)) meshopt_decodeFilterColor(&decoded[0],count,stride);
            else if (filter == "EXPONENTIAL") meshopt_decodeFilterExp(&decoded[0], count, stride);
            else return false;
        }
        SetInt(view, "buffer", (int)doc.buffers.size());
        SetInt(view, "byteOffset", 0);
        doc.buffers.push_back(std::vector<unsigned char>());
        doc.buffers.back().swap(decoded);
    }
    return true;
}
#ifdef W3D_GLTF_CODECS
static int NewDecodedAccessor(GltfDoc& doc, JVal& accessors, JVal& views, JVal accessor,
                              std::vector<unsigned char>& data) {
    JVal view; view.t=JVal::OBJ;
    SetInt(view,"buffer",(int)doc.buffers.size());
    SetInt(view,"byteLength",(int)data.size());
    SetInt(accessor,"bufferView",(int)views.size());
    SetInt(accessor,"byteOffset",0);
    views.arr.push_back(view);
    doc.buffers.push_back(std::vector<unsigned char>());
    doc.buffers.back().swap(data);
    accessors.arr.push_back(accessor);
    return (int)accessors.size()-1;
}

template<class T>
static bool DracoValues(const draco::PointAttribute& attr, int count, std::vector<unsigned char>& bytes) {
    const int components=attr.num_components();
    if (components<1 || components>4) return false;
    bytes.resize((size_t)count*components*sizeof(T));
    for (int i=0;i<count;++i) {
        T v[4];
        if (!attr.ConvertValue(attr.mapped_index(draco::PointIndex(i)),(int8_t)components,v)) return false;
        memcpy(&bytes[(size_t)i*components*sizeof(T)],v,components*sizeof(T));
    }
    return true;
}

static bool DecodeDraco(GltfDoc& doc) {
    JVal* meshes=const_cast<JVal*>(doc.arr("meshes"));
    if (!meshes) return true;
    JVal* accs=const_cast<JVal*>(doc.arr("accessors"));
    JVal* views=const_cast<JVal*>(doc.arr("bufferViews"));
    for (size_t m=0;m<meshes->size();++m) {
        JVal* primitives=const_cast<JVal*>(meshes->arr[m].find("primitives"));
        if (!primitives) continue;
        for (size_t k=0;k<primitives->size();++k) {
            JVal& pr=primitives->arr[k];
            const JVal* ext=pr.find("extensions");
            const JVal* dr=ext?ext->find("KHR_draco_mesh_compression"):NULL;
            if (!dr) continue;
            JVal* attrs=const_cast<JVal*>(pr.find("attributes"));
            const JVal* ids=dr->find("attributes");
            size_t stride=0,len=0;
            const unsigned char* raw=doc.viewPtr(dr->getI("bufferView",-1),stride,len);
            if (!views || !accs || !ids || !attrs || !raw || !len) return false;
            draco::DecoderBuffer buffer; buffer.Init((const char*)raw,len);
            draco::Decoder decoder;
            auto result=decoder.DecodeMeshFromBuffer(&buffer);
            if (!result.ok()) return false;
            const draco::Mesh& mesh=*result.value();
            const int count=mesh.num_points();
            if (count<=0 || count>(1<<24) || mesh.num_faces()>(1<<24)) return false;
            for (size_t a=0;a<ids->members.size();++a) {
                const std::string name=ids->members[a].first;
                const int id=attrs->getI(name.c_str(),-1);
                if (id<0 || id>=(int)accs->size()) return false;
                const JVal accessor=accs->arr[id];
                const draco::PointAttribute* attr=mesh.GetAttributeByUniqueId(ids->members[a].second.intOr(-1));
                if (!attr || accessor.getI("count",0)!=count ||
                    GltfDoc::numComp(accessor.getS("type",""))!=attr->num_components()) return false;
                std::vector<unsigned char> bytes;
                bool ok=false;
                switch (accessor.getI("componentType",0)) {
                    case 5120: ok=DracoValues<int8_t>(*attr,count,bytes); break;
                    case 5121: ok=DracoValues<uint8_t>(*attr,count,bytes); break;
                    case 5122: ok=DracoValues<int16_t>(*attr,count,bytes); break;
                    case 5123: ok=DracoValues<uint16_t>(*attr,count,bytes); break;
                    case 5125: ok=DracoValues<uint32_t>(*attr,count,bytes); break;
                    case 5126: ok=DracoValues<float>(*attr,count,bytes); break;
                }
                if (!ok) return false;
                SetInt(*attrs,name.c_str(),NewDecodedAccessor(doc,*accs,*views,accessor,bytes));
            }
            std::vector<unsigned char> indices((size_t)mesh.num_faces()*12);
            for (uint32_t f=0;f<mesh.num_faces();++f) {
                const auto& tri=mesh.face(draco::FaceIndex(f));
                for (int j=0;j<3;++j) { uint32_t v=tri[j].value(); memcpy(&indices[12*f+4*j],&v,4); }
            }
            JVal accessor; accessor.t=JVal::OBJ;
            SetInt(accessor,"componentType",5125); SetInt(accessor,"count",(int)indices.size()/4);
            accessor.members.push_back(std::make_pair(std::string("type"),JStrV("SCALAR")));
            SetInt(pr,"indices",NewDecodedAccessor(doc,*accs,*views,accessor,indices));
            SetInt(pr,"mode",4);
        }
    }
    return true;
}

static bool BasisToPng(std::vector<unsigned char>& bytes) {
    if (bytes.empty() || bytes.size()>0xffffffffu) return false;
    static const bool initialized=(basist::basisu_transcoder_init(),true);
    (void)initialized;
    basist::ktx2_transcoder decoder;
    if (!decoder.init(&bytes[0],(uint32_t)bytes.size())) return false;
    const unsigned w=decoder.get_width(),h=decoder.get_height();
    if (!w || !h || w>(1u<<25)/h || decoder.get_layers()>1 || decoder.get_faces()!=1 || !decoder.start_transcoding()) return false;
    std::vector<unsigned char> pixels((size_t)w*h*4);
    if (!decoder.transcode_image_level(0,0,0,&pixels[0],w*h,basist::transcoder_texture_format::cTFRGBA32)) return false;
    int len=0; unsigned char* png=w3dEngine::EncodePNGRGBA(&pixels[0],w,h,false,&len);
    if (!png) return false;
    bytes.assign(png,png+len); delete[] png;
    return true;
}
#endif

static void MergeSharedSkins(GltfDoc& doc) {
    JVal* skins = NULL; JVal* nodesV = NULL; JVal* meshesV = NULL;
    for (size_t i = 0; i < doc.root.members.size(); i++) {
        if (doc.root.members[i].first == "skins") skins = &doc.root.members[i].second;
        else if (doc.root.members[i].first == "nodes") nodesV = &doc.root.members[i].second;
        else if (doc.root.members[i].first == "meshes") meshesV = &doc.root.members[i].second;
    }
    if (!skins || skins->t != JVal::ARR || skins->arr.size() < 2 || !nodesV || nodesV->t != JVal::ARR) return;
    const size_t nS = skins->arr.size();
    std::vector<std::vector<int> > jn(nS);
    for (size_t s = 0; s < nS; s++) { const JVal* j = skins->arr[s].find("joints");
        if (j && j->t == JVal::ARR) for (size_t k = 0; k < j->arr.size(); k++) jn[s].push_back(j->arr[k].intOr(-1)); }
    std::vector<int> grp(nS); for (size_t s = 0; s < nS; s++) grp[s] = (int)s;
    for (size_t a = 0; a < nS; a++) for (size_t b = a + 1; b < nS; b++) {
        if (jn[a].empty() || jn[b].empty() || grp[a] == grp[b]) continue;
        bool shared = false;
        for (size_t x = 0; x < jn[a].size() && !shared; x++) for (size_t y = 0; y < jn[b].size(); y++) if (jn[a][x] == jn[b][y]) { shared = true; break; }
        if (shared) { const int ga = grp[a], gb = grp[b]; for (size_t t = 0; t < nS; t++) if (grp[t] == gb) grp[t] = ga; }
    }
    std::set<unsigned long long> doneAcc;   // un JOINTS_0 se reindexa una sola vez
    for (size_t rep = 0; rep < nS; rep++) {
        if (grp[rep] != (int)rep) continue;
        std::vector<int> mem; for (size_t s = 0; s < nS; s++) if (grp[s] == (int)rep) mem.push_back((int)s);
        if (mem.size() < 2) continue;
        // la union (la piel representante primero: sus indices no cambian) + sus IBM
        std::vector<int> uni; std::vector<Matrix4> uIbm; std::map<int, int> at;
        std::vector<std::vector<int> > remap(mem.size());
        bool ok = true;
        for (size_t m = 0; m < mem.size() && ok; m++) {
            std::vector<Matrix4> ib; const int acc = skins->arr[(size_t)mem[m]].getI("inverseBindMatrices", -1);
            if (acc < 0 || !doc.readMats(acc, ib) || ib.size() < jn[(size_t)mem[m]].size()) { ok = false; break; }
            const std::vector<int>& J = jn[(size_t)mem[m]];
            remap[m].resize(J.size());
            for (size_t k = 0; k < J.size(); k++) {
                std::map<int, int>::iterator it = at.find(J[k]);
                if (it == at.end()) { at[J[k]] = (int)uni.size(); remap[m][k] = (int)uni.size(); uni.push_back(J[k]); uIbm.push_back(ib[k]); }
                else remap[m][k] = it->second;
            }
        }
        if (!ok) { w3dLogf("ImportGLTF: pieles que comparten esqueleto sin IBM: no se fusionan"); continue; }
        // los JOINTS_0 de las mallas de las pieles absorbidas
        const JVal* accsV = doc.arr("accessors");
        std::vector<SkinJointFix> fixes; bool fixOk = true;
        for (size_t n = 0; n < nodesV->arr.size() && fixOk; n++) {
            const JVal& nd = nodesV->arr[n]; const int sk = nd.getI("skin", -1), me = nd.getI("mesh", -1);
            if (sk < 0 || me < 0 || !meshesV || me >= (int)meshesV->size()) continue;
            size_t m = 0; while (m < mem.size() && mem[m] != sk) m++;
            if (m == mem.size() || m == 0) continue;   // (la piel representante no cambia de indices)
            const JVal* prs = meshesV->arr[(size_t)me].find("primitives"); if (!prs) continue;
            for (size_t q = 0; q < prs->size() && fixOk; q++) {
                const JVal* at0 = prs->arr[q].find("attributes"); if (!at0) continue;
                for (int set = 0; ; ++set) {
                const int ja = at0->getI(("JOINTS_" + GltfSetIndex(set)).c_str(), -1); if (ja < 0) break;
                if (!accsV || ja >= (int)accsV->size()) { fixOk = false; break; }
                const unsigned long long key = (unsigned long long)ja;
                if (doneAcc.count(key)) continue;
                const JVal& a = accsV->arr[(size_t)ja]; const int ct = a.getI("componentType", 0);
                const int bv = a.getI("bufferView", -1);
                size_t stride = 0, len = 0; const unsigned char* b0 = doc.viewPtr(bv, stride, len);
                if (!b0 || (ct != 5121 && ct != 5123) || a.getS("type", "") != "VEC4") { fixOk = false; break; }
                const size_t cs = (ct == 5121) ? 1 : 2; if (stride == 0) stride = cs * 4;
                const int cnt = a.getI("count", 0), off = a.getI("byteOffset", 0);
                if (!GltfDoc::Fits(off, cnt, stride, cs * 4, len)) { fixOk = false; break; }
                SkinJointFix f; f.base = const_cast<unsigned char*>(b0); f.off = (size_t)off; f.stride = stride; f.count = cnt; f.ct = ct; f.map = &remap[m];
                fixes.push_back(f); doneAcc.insert(key);
                }
            }
        }
        if (!fixOk) { w3dLogf("ImportGLTF: JOINTS_0 no reindexable: las pieles no se fusionan"); continue; }
        for (size_t f = 0; f < fixes.size(); f++) {
            const SkinJointFix& x = fixes[f]; const size_t cs = (x.ct == 5121) ? 1 : 2;
            for (int i = 0; i < x.count; i++) for (int c = 0; c < 4; c++) {
                unsigned char* e = x.base + x.off + (size_t)i * x.stride + c * cs;
                unsigned v = (cs == 1) ? *e : (unsigned)(e[0] | (e[1] << 8));
                if (v < x.map->size()) v = (unsigned)(*x.map)[v];
                if (cs == 1) *e = (unsigned char)v; else { e[0] = (unsigned char)(v & 255); e[1] = (unsigned char)(v >> 8); }
            }
        }
        // la piel fusionada: joints = union, IBM nuevas en un buffer nuevo
        std::vector<unsigned char> raw(uIbm.size() * 64);
        for (size_t k = 0; k < uIbm.size(); k++) memcpy(&raw[k * 64], uIbm[k].m, 64);
        doc.buffers.push_back(raw); const int newBuf = (int)doc.buffers.size() - 1;
        JVal* bvs = NULL; JVal* accs = NULL;
        for (size_t i = 0; i < doc.root.members.size(); i++) {
            if (doc.root.members[i].first == "bufferViews") bvs = &doc.root.members[i].second;
            else if (doc.root.members[i].first == "accessors") accs = &doc.root.members[i].second;
        }
        if (!bvs || !accs || bvs->t != JVal::ARR || accs->t != JVal::ARR) continue;
        JVal nbv; nbv.t = JVal::OBJ; nbv.members.push_back(std::make_pair(std::string("buffer"), JNumV(newBuf)));
        nbv.members.push_back(std::make_pair(std::string("byteLength"), JNumV((double)raw.size())));
        bvs->arr.push_back(nbv); const int nbvIdx = (int)bvs->arr.size() - 1;
        JVal nac; nac.t = JVal::OBJ; nac.members.push_back(std::make_pair(std::string("bufferView"), JNumV(nbvIdx)));
        nac.members.push_back(std::make_pair(std::string("componentType"), JNumV(5126)));
        nac.members.push_back(std::make_pair(std::string("count"), JNumV((double)uIbm.size())));
        nac.members.push_back(std::make_pair(std::string("type"), JStrV("MAT4")));
        accs->arr.push_back(nac); const int nacIdx = (int)accs->arr.size() - 1;
        JVal& rs = skins->arr[rep];
        JVal jl; jl.t = JVal::ARR; for (size_t k = 0; k < uni.size(); k++) jl.arr.push_back(JNumV(uni[k]));
        for (size_t i = 0; i < rs.members.size(); i++) {
            if (rs.members[i].first == "joints") rs.members[i].second = jl;
            else if (rs.members[i].first == "inverseBindMatrices") rs.members[i].second = JNumV(nacIdx);
        }
        for (size_t m = 1; m < mem.size(); m++) {   // absorbidas: vacias, y sus nodos apuntan a la fusionada
            JVal empty; empty.t = JVal::OBJ; skins->arr[(size_t)mem[m]] = empty;
        }
        for (size_t n = 0; n < nodesV->arr.size(); n++) {
            JVal& nd = nodesV->arr[n];
            for (size_t i = 0; i < nd.members.size(); i++)
                if (nd.members[i].first == "skin") { const int sk = nd.members[i].second.intOr(-1);
                    for (size_t m = 1; m < mem.size(); m++) if (mem[m] == sk) nd.members[i].second = JNumV((double)rep); }
        }
        w3dLogf("ImportGLTF: %d pieles comparten esqueleto: fusionadas en una (%d huesos)", (int)mem.size(), (int)uni.size());
    }
}

// (control-point, hueso, peso) -> vertexGroups. A NIVEL DE ARCHIVO: un tipo LOCAL no puede ser argumento de template
// (std::vector<WeightCP>) en C++03/STLport (Symbian: "a template argument may not reference a local type").
struct WeightCP { int cp; int joint; float w; };

// ---------------------------------------------------------------------------
//  QUADS / NGONS DESDE UN glTF. El glTF solo lleva triangulos; si la primitiva trae extras.w3d_polygons se rearman
//  los poligonos originales y la malla entra editable como en el programa de origen (un quad = UNA cara en Edit Mode,
//  no dos triangulos). Formato RLE: [lados, cuantos, lados, cuantos...] en el ORDEN en que salen los triangulos: un
//  poligono de n lados consume sus n-2 triangulos SEGUIDOS. Asi los emiten el exportador de Blender (loop_triangles,
//  poligono por poligono, filtrados por material) y ExportGLTF de Whisk3D (abanico de cada cara de faces3d). Lo escribe
//  el convertidor de Blender (bongo_cat/convertir_w3d) y ExportGLTF.
//
//  El contorno de cada poligono sale de sus triangulos y no de suponer una triangulacion (Blender corta cada quad por
//  su diagonal mas corta, no en abanico): las aristas internas aparecen dos veces, una en cada sentido, y se descartan;
//  las que quedan son el borde, que se recorre en el sentido de los triangulos (la normal no cambia). Un poligono cuyo
//  borde no es UN lazo de n vertices (degenerado: dos esquinas iguales) queda en triangulos; si la cuenta total no da
//  (el archivo no es pareja de sus extras), la primitiva entera queda en triangulos, como antes.
// ---------------------------------------------------------------------------
static bool PolygonFromTris(const std::vector<Face>& tris, size_t t0, int n, Face& out) {
    out.corners.clear();
    std::vector<int> from, to; from.reserve((size_t)(n - 2) * 3); to.reserve((size_t)(n - 2) * 3);
    std::map<int, FaceCorner> cornerOf;
    for (int k = 0; k < n - 2; k++) {
        const Face& f = tris[t0 + (size_t)k];
        for (int c = 0; c < 3; c++) {
            from.push_back(f.corners[(size_t)c].vertex); to.push_back(f.corners[(size_t)((c + 1) % 3)].vertex);
            cornerOf[f.corners[(size_t)c].vertex] = f.corners[(size_t)c];
        }
    }
    if ((int)cornerOf.size() != n) return false;           // esquinas repetidas o de mas: degenerado
    std::map<int, int> next;                               // borde: vertice -> el siguiente
    for (size_t i = 0; i < from.size(); i++) {
        bool inner = false;
        for (size_t j = 0; j < from.size() && !inner; j++) inner = (from[j] == to[i] && to[j] == from[i]);
        if (inner) continue;
        if (next.count(from[i])) return false;             // dos aristas de borde salen del mismo vertice
        next[from[i]] = to[i];
    }
    if ((int)next.size() != n) return false;
    int v = tris[t0].corners[0].vertex;
    for (int k = 0; k < n; k++) {
        std::map<int, int>::const_iterator it = next.find(v);
        if (it == next.end()) { out.corners.clear(); return false; }
        out.corners.push_back(cornerOf[v]);
        v = it->second;
    }
    if (v != tris[t0].corners[0].vertex) { out.corners.clear(); return false; }   // mas de un lazo
    return true;
}

// los triangulos de UNA primitiva -> sus poligonos (con extras.w3d_polygons) o tal cual (sin)
static void PushPrimitiveFaces(const JVal& prim, const std::vector<Face>& tris, bool anyDropped, std::vector<Face>& faces) {
    const JVal* ex = prim.find("extras");
    const JVal* rle = ex ? ex->find("w3d_polygons") : NULL;
    bool ok = rle && rle->t == JVal::ARR && rle->size() % 2 == 0 && !anyDropped;
    if (ok) {
        size_t total = 0;
        for (size_t i = 0; i + 1 < rle->size() && ok; i += 2) {
            const int n = rle->arr[i].intOr(0), cnt = rle->arr[i + 1].intOr(-1);
            if (n < 3 || cnt < 0) ok = false; else total += (size_t)(n - 2) * (size_t)cnt;
        }
        if (ok && total != tris.size()) {
            w3dLogfW("[glTF] extras.w3d_polygons no coincide con los triangulos de la primitiva (%d vs %d): queda triangulada",
                     (int)total, (int)tris.size());
            ok = false;
        }
    }
    if (!ok) { faces.insert(faces.end(), tris.begin(), tris.end()); return; }
    size_t t = 0; int split = 0;
    for (size_t i = 0; i + 1 < rle->size(); i += 2) {
        const int n = rle->arr[i].intOr(3), cnt = rle->arr[i + 1].intOr(0);
        for (int c = 0; c < cnt; c++, t += (size_t)(n - 2)) {
            if (n == 3) { faces.push_back(tris[t]); continue; }
            Face poly;
            if (PolygonFromTris(tris, t, n, poly)) faces.push_back(poly);
            else { split++; for (int k = 0; k < n - 2; k++) faces.push_back(tris[t + (size_t)k]); }
        }
    }
    if (split) w3dLogfW("[glTF] %d poligonos degenerados quedaron en triangulos", split);
}

// ---------------------------------------------------------------------------
//  COLOR: los factores de glTF (baseColorFactor, emissiveFactor, el color de las luces) son LINEALES; Whisk3D trabaja
//  en valores de PANTALLA (sin gestion de color). Pasados tal cual, todo lo que traia un color plano de Blender entraba
//  mas oscuro y saturado. Las TEXTURAS no se tocan: ya vienen en sRGB. Un .glb que escribio el propio Whisk3D (trae
//  los extras w3d_*) se lee tal cual: su exportador escribe los valores de pantalla y el ida y vuelta queda exacto.
// ---------------------------------------------------------------------------
float LinASrgb(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c <= 0.0031308f) return 12.92f * c;
    float s = 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
    return s > 1.0f ? 1.0f : s;
}

// ---------------------------------------------------------------------------
// Images live in the project container, including before its first save.
std::string ExtDeMime(const std::string& mime) {
    if (mime == "image/jpeg") return ".jpg";
    if (mime == "image/webp") return ".webp";
    return ".png";
}
std::string NombreSeguro(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        o += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')
             ? c : '_';
    }
    return o;
}
static std::string ProjectImage(const std::string& path) {
    std::vector<unsigned char> bytes;
    if (!w3dFileSystem::ReadFileBytes(path,bytes) || bytes.empty()) {
        w3dLogfW("ImportGLTF: no pude leer %s",path.c_str());
        return std::string();
    }
    return W3dImportTextureBytes(path,bytes);
}
// la ruta (o "" si no hay / no se pudo) de la imagen 'im'. 'cache': imagen -> ruta (una sola materializacion por imagen)
std::string RutaImagen(const GltfDoc& doc, int im, const std::string& baseName, std::map<int, std::string>& cache) {
    std::map<int, std::string>::iterator it = cache.find(im);
    if (it != cache.end()) return it->second;
    std::string out;
    const JVal* jimg = doc.arr("images");
    if (jimg && im >= 0 && im < (int)jimg->size()) {
        const JVal& ji = jimg->arr[im];
        const std::string uri = ji.getS("uri", "");
        {
            std::vector<unsigned char> bytes;
            std::string mime = ji.getS("mimeType", "");
            if (!uri.empty() && uri.compare(0,5,"data:")!=0) {
                w3dFileSystem::ReadFileBytes(doc.dir+UrlDecode(uri),bytes);
            } else if (!uri.empty()) {   // data:image/png;base64,....
                const size_t coma = uri.find(',');
                if (mime.empty()) { const size_t pc = uri.find(';'); if (pc != std::string::npos && pc > 5) mime = uri.substr(5, pc - 5); }
                if (coma != std::string::npos) b64decode(uri.c_str() + coma + 1, uri.size() - coma - 1, bytes);
            } else {
                size_t stride = 0, len = 0;
                const unsigned char* p = doc.viewPtr(ji.getI("bufferView", -1), stride, len);
                if (p && len) bytes.assign(p, p + len);
            }
            if (!bytes.empty()) {
                if (bytes.size()>=12 && !memcmp(&bytes[0],"\xABKTX 20\xBB\r\n\x1A\n",12)) {
#ifdef W3D_GLTF_CODECS
                    if (!BasisToPng(bytes)) return std::string();
                    mime="image/png";
#else
                    return std::string();
#endif
                }
                if (mime.empty() && !uri.empty() && uri.compare(0,5,"data:")!=0) {
                    out=W3dImportTextureBytes(UrlDecode(uri),bytes);
                    cache[im]=out;
                    return out;
                }
                char num[16]; snprintf(num, sizeof num, "%d", im);
                std::string nm = ji.getS("name", "");
                nm = NombreSeguro(nm.empty() ? std::string("imagen") + num : nm);
                const size_t pt = nm.rfind('.');
                if (pt != std::string::npos && pt > 0) nm = nm.substr(0, pt);   // (la extension la da el mime)
                out = W3dImportTextureBytes(NombreSeguro(baseName) + "_" + nm + ExtDeMime(mime), bytes);
            }
        }
    }
    cache[im] = out;
    return out;
}
// la imagen de una textureInfo ({"index": t, "texCoord": k}) de un material
std::string RutaTextura(const GltfDoc& doc, const JVal* info, const std::string& baseName,
                        std::map<int, std::string>& cache) {
    if (!info) return std::string();
    const JVal* jtex = doc.arr("textures");
    const int ti = info->getI("index", -1);
    if (!jtex || ti < 0 || ti >= (int)jtex->size()) return std::string();
    const JVal& texture=jtex->arr[ti];
    const JVal* ext=texture.find("extensions");
    const JVal* basis=ext?ext->find("KHR_texture_basisu"):NULL;
    if (basis) {
        std::string decoded=RutaImagen(doc,basis->getI("source",-1),baseName,cache);
        if (!decoded.empty()) return decoded;
    }
    return RutaImagen(doc,texture.getI("source",-1),baseName,cache);
}
// Los extras antiguos de Whisk3D tenían una ruta. Los nuevos usan una
// textureInfo para que sus imágenes puedan estar en el mismo GLB/glTF.
std::string RutaTexturaExtra(const GltfDoc& doc, const JVal* info, const std::string& baseName,
                             std::map<int, std::string>& cache) {
    if (!info) return std::string();
    if (info->t == JVal::OBJ) return RutaTextura(doc, info, baseName, cache);
    if (!doc.embeddedOnly && info->t == JVal::STR && !info->str.empty() && info->str.compare(0, 5, "data:") != 0)
        return ProjectImage(doc.dir + UrlDecode(info->str));
    return std::string();
}
// el sampler de una textura: filtro (NEAREST = pixel perfect) y repeticion (CLAMP = sin repetir)
int ReadSampler(const GltfDoc& doc, const JVal* info) {
    const JVal* jtex = doc.arr("textures");
    const JVal* jsam = doc.arr("samplers");
    const int ti = info ? info->getI("index", -1) : -1;
    if (!jtex || !jsam || ti < 0 || ti >= (int)jtex->size()) return 0;
    const int si = jtex->arr[ti].getI("sampler", -1);
    if (si < 0 || si >= (int)jsam->size()) return 0;
    const JVal& s = jsam->arr[si];
    return W3dSampling::Pack(s.getI("magFilter",9729),s.getI("minFilter",9987),
                             s.getI("wrapS",10497),s.getI("wrapT",10497));
}
// UNA COPIA DE LA IMAGEN CON UN CANAL (o el color multiplicado por un factor): los mapas de Whisk3D leen el R de su
// textura (rugosidad, metalico) o su RGB tal cual (emision), y glTF empaqueta rugosidad en G y metalico en B, y
// multiplica los mapas por su factor. Cada canal generado queda dentro del proyecto.
// canal 0..2 = ese canal a gris; -1 = RGB por el factor de cada canal
std::string CopiaCanal(const std::string& src, int canal, const float fac[3], const char* sufijo) {
    if (src.empty()) return std::string();
    unsigned char* rgba = NULL; int w = 0, h = 0;
    if (!w3dEngine::DecodeImage(src.c_str(), &rgba, &w, &h) || !rgba || w <= 0 || h <= 0) {
        w3dLogfW("ImportGLTF: no pude decodificar %s para separar sus canales", src.c_str());
        return std::string();
    }
    const size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++) {
        unsigned char* px = rgba + i * 4;
        const unsigned char channel = canal>=0 ? px[canal] : 0;
        for (int c = 0; c < 3; c++) {
            const float v = (float)(canal>=0 ? channel : px[c]) * (canal >= 0 ? fac[0] : fac[c]);
            px[c] = (unsigned char)(v > 255.0f ? 255.0f : (v < 0.0f ? 0.0f : v + 0.5f));
        }
        px[3] = 255;
    }
    std::string dst = src;
    const size_t pt = dst.rfind('.'), sl = dst.find_last_of("/\\");
    (void)sl;
    if (pt != std::string::npos && (sl == std::string::npos || pt > sl)) dst = dst.substr(0, pt);
    dst += std::string("_") + sufijo + ".png";
    int length=0;
    unsigned char* png=w3dEngine::EncodePNG(rgba,w,h,false,&length);
    w3dEngine::FreeImage(rgba);
    if (!png) return std::string();
    std::vector<unsigned char> bytes(png,png+length);
    delete[] png;
    return W3dImportTextureBytes(dst,bytes);
}

// ---------------------------------------------------------------------------
//  LA JERARQUIA DEL glTF. Antes cada malla entraba con su transform de MUNDO colgada de la coleccion (o de TODAS
//  colgadas del armature, si el archivo tenia uno) y sin el nombre de su nodo: un hijo animado se movia en el espacio
//  de su padre del glTF pero estaba ubicado en el del mundo, y todo se llamaba "<archivo>.NNN".
//  Ahora cada nodo que es algo (malla, camara, luz, o un nodo vacio con hijos o animado) es un objeto con su NOMBRE,
//  colgado del objeto de su ancestro mas cercano, con su transform LOCAL a ese padre. Los huesos no son objetos, y un
//  ancestro de huesos (el nodo del armature, que el esqueleto ya horneo en el reposo de sus huesos) tampoco: lo que
//  cuelga de el va al armature, que esta en el origen.
// ---------------------------------------------------------------------------
Object* PadreDeNodo(int nd, const std::vector<int>& parentNode, const std::vector<Object*>& nodeObj,
                    const std::vector<char>& sinObjeto, const std::vector<Matrix4>& globalM,
                    const std::vector<Object*>& armDeNodo, Object* coleccion, Matrix4& mundoPadre) {
    mundoPadre.Identity();
    int p = parentNode[nd], guard = 0;
    while (p >= 0 && guard++ < (int)parentNode.size()) {
        if (nodeObj[p]) { mundoPadre = globalM[p]; return nodeObj[p]; }
        // (un hueso o el nodo del armature: SU armature -el de esa piel-, en el origen)
        if (sinObjeto[p] && armDeNodo[(size_t)p]) return armDeNodo[(size_t)p];
        p = parentNode[p];
    }
    return coleccion;
}
// pos / rotacion / escala LOCALES del objeto (respecto de su padre en Whisk3D) a partir del mundo del nodo. Sin pasar
// por euler: FromMatrix es exacto (y la puerta SetRot deja los displays al dia)
void UbicarObjeto(Object* o, const Matrix4& mundoPadre, const Matrix4& mundo, bool sinEscala) {
    const Matrix4 W = mundoPadre.Inverse() * mundo;
    Vector3 scale;
    const Quaternion rotation=GltfRotationScale(W,scale);
    o->pos=Vector3(W.m[12],W.m[13],W.m[14]);
    o->scale=sinEscala ? Vector3(1,1,1) : scale;
    o->SetRot(rotation);
}
// el nombre del objeto de un nodo: el del NODO (el del objeto en Blender), si no el de su malla, si no "<archivo>.NNN"
std::string NombreNodo(const JVal& node, const JVal* gm, const std::string& baseName, int k) {
    std::string n = node.getS("name", "");
    if (n.empty() && gm) n = gm->getS("name", "");
    if (n.empty()) { n = baseName; if (k > 0) { char buf[16]; snprintf(buf, sizeof(buf), ".%03d", k); n += buf; } }
    return n;
}
// LA CAMARA de un nodo ("camera": indice en "cameras"). Mira a su -Z local con +Y arriba, igual que en Whisk3D.
Object* CrearCamara(const GltfDoc& doc, const JVal& node, Object* padre) {
    const JVal* cams = doc.arr("cameras");
    const int ci = node.getI("camera", -1);
    if (!cams || ci < 0 || ci >= (int)cams->size()) return NULL;
    const JVal& jc = cams->arr[ci];
    Camera* c = new Camera(padre);
    if (jc.getS("type", "perspective") == "orthographic") {
        c->orthographic = true;
        const JVal* o = jc.find("orthographic");
        if (o) {
            c->orthoHalfHeight=(float)o->getN("ymag",0);
            if (c->orthoHalfHeight>0) c->aspect=(float)o->getN("xmag",c->orthoHalfHeight)/c->orthoHalfHeight;
            c->nearClip = (float)o->getN("znear", c->nearClip); c->farClip = (float)o->getN("zfar", c->farClip); }
    } else {
        const JVal* pe = jc.find("perspective");
        if (pe) {
            c->fov = (float)(pe->getN("yfov", 0.785398) * 57.2957795);   // (glTF: vertical, en radianes, como Whisk3D)
            c->nearClip = (float)pe->getN("znear", c->nearClip);
            if (pe->has("zfar")) c->farClip = (float)pe->getN("zfar", c->farClip);   // (sin zfar = infinito: el de fabrica)
            if (pe->has("aspectRatio")) c->aspect = (float)pe->getN("aspectRatio", 0.0);   // el encuadre de origen
        }
    }
    return c;
}
// LA LUZ de un nodo (KHR_lights_punctual). Unidades: punto/foco en candelas, sol en lux (los usa Blender con 683 lm/W).
// En Whisk3D la intensidad multiplica el color y la puntual cae con 1/d^2: se toma 1 W = 683 lm, como el exportador de
// Blender, y la radiancia W/(4 pi) / pi que da su mismo brillo sobre un blanco mate.
Object* CrearLuz(const GltfDoc& doc, const JVal& node, Object* padre, bool& esSol) {
    esSol = false;
    const JVal* ext = node.find("extensions");
    const JVal* kl = ext ? ext->find("KHR_lights_punctual") : NULL;
    if (!kl) return NULL;
    const JVal* rext = doc.root.find("extensions");
    const JVal* rkl = rext ? rext->find("KHR_lights_punctual") : NULL;
    const JVal* lights = rkl ? rkl->find("lights") : NULL;
    const int li = kl->getI("light", -1);
    if (!lights || lights->t != JVal::ARR || li < 0 || li >= (int)lights->size()) return NULL;
    const JVal& jl = lights->arr[li];
    Light* l = Light::Create(padre);
    if (!l) { w3dLogfW("ImportGLTF: se llego al maximo de luces: '%s' no entra", node.getS("name", "").c_str()); return NULL; }
    const JVal* col = jl.find("color");
    for (int k = 0; k < 3; k++) l->diffuse[k] = LinASrgb((col && col->size() == 3) ? (float)col->arr[k].numOr(1) : 1.0f);
    const std::string tipo = jl.getS("type", "point");
    const float inten = (float)jl.getN("intensity", 1.0);
    if (tipo == "directional") {
        esSol = true;
        W3dLightSetType(l, 1);
        l->intensity = inten / 683.0f;
    } else {
        W3dLightSetType(l, tipo == "spot" ? 2 : 0);
        l->intensity = inten / 683.0f / 3.14159265f;
        l->attConstant = 0.05f; l->attLinear = 0.0f; l->attQuadratic = 1.0f;   // (fisica: 1/d^2, sin dividir por 0)
        if (jl.has("range")) l->distance = (float)jl.getN("range", 0.0);
        if (tipo == "spot") {
            const JVal* sp = jl.find("spot");
            const float outer = sp ? (float)sp->getN("outerConeAngle", 0.785398) : 0.785398f;
            const float inner = sp ? (float)sp->getN("innerConeAngle", 0.0) : 0.0f;
            l->spotCutoff = outer * 57.2957795f;
            l->spotExponent = (outer > 1e-5f) ? 8.0f * (1.0f - inner / outer) : 0.0f;   // (borde duro = 0)
        }
    }
    return l;
}

// Time accessors are in seconds. Sparse authoring keys do not imply a low playback rate.
int ClipTiming(const GltfDoc& doc, const JVal& anim, const JVal& samplers, bool blockbench, float& duration) {
    duration=0;
    float shortest=1e9f;
    for (size_t i=0;i<samplers.size();++i) {
        std::vector<float> times;
        int count=0, components=0;
        if (!doc.readFloats(samplers.arr[i].getI("input",-1),times,count,components) || components!=1) continue;
        for (int k=0;k<count;++k) {
            duration=(std::max)(duration,times[k]);
            if (k && times[k]-times[k-1]>1e-5f) shortest=(std::min)(shortest,times[k]-times[k-1]);
        }
    }
    const JVal* extra=anim.find("extras");
    int fps=extra ? extra->getI("frameRate",0) : 0;
    if (fps<=0) {
        fps=shortest<1e8f ? (int)(1.f/shortest+0.5f) : 30;
        if (blockbench) fps=(std::max)(60,fps);
        for (size_t s=0;s<samplers.size();++s)
            if (samplers.arr[s].getS("interpolation","LINEAR")=="CUBICSPLINE") fps=std::max(fps,30);
    }
    return fps<1 ? 30 : (std::min)(240,fps);
}

// glTF stores a cubic quaternion as four Hermite curves, followed by normalization.
// Euler channels in the editor can reproduce that motion on the clip's frame grid.
static bool SampleCubicRotation(int fps,std::vector<float>& times,std::vector<float>& values) {
    if (times.empty() || values.size()!=times.size()*12 || fps<=0) return false;
    const double begin=(double)times.front()*fps, end=(double)times.back()*fps;
    if (!(begin>=0 && end>=begin && end<2147483645. && end-begin<=1000000.)) return false;
    std::vector<float> keys, quats;
    size_t left=0;
    for (int f=(int)(begin+.5); f<=(int)(end+.5); ++f) {
        float t=std::max(times.front(),std::min(times.back(),(float)f/fps));
        while (left+1<times.size() && times[left+1]<=t) ++left;
        const size_t right=std::min(left+1,times.size()-1);
        const float dt=times[right]-times[left], u=dt>0 ? (t-times[left])/dt : 0;
        float q[4], norm=0;
        for (int k=0;k<4;++k) {
            q[k]=(2*u*u*u-3*u*u+1)*values[12*left+4+k]+(u*u*u-2*u*u+u)*dt*values[12*left+8+k]+
                 (-2*u*u*u+3*u*u)*values[12*right+4+k]+(u*u*u-u*u)*dt*values[12*right+k];
            norm+=q[k]*q[k];
        }
        if (!(norm>0)) return false;
        const float inv=1/sqrtf(norm);
        for (int k=0;k<4;++k) quats.push_back(q[k]*inv);
        keys.push_back((float)f/fps);
    }
    times.swap(keys); values.swap(quats);
    return true;
}

static void ImportHermiteHandles(AnimProperty& curve,int axis,int fps,const std::vector<float>& times,
                                 const std::vector<float>& values,const Matrix4& linear) {
    if (times.size()!=curve.keyframes.size() || values.size()!=times.size()*9) return;
    for (size_t i=0;i<times.size();++i) {
        keyFrame key=curve.keyframes.Key(i);
        key.handleType=HFree;
        key.inDF=i ? (curve.keyframes.Frame(i-1)-key.frame)/3.f : 0;
        key.outDF=i+1<times.size() ? (curve.keyframes.Frame(i+1)-key.frame)/3.f : 0;
        const float* src=&values[9*i];
        const Vector3 in=linear*Vector3(src[0],src[1],src[2]);
        const Vector3 out=linear*Vector3(src[6],src[7],src[8]);
        key.inDV=in[axis]*key.inDF/fps;
        key.outDV=out[axis]*key.outDF/fps;
        curve.keyframes[i]=key;
    }
}

void ImportCurve(AnimProperty& curve, const std::vector<int>& frames, const std::vector<Vector3>& values,
                 int axis, const std::string& interpolation) {
    for (size_t k=0;k<frames.size();++k) {
        const Vector3& value=values[k];
        SetKeyCurve(curve,frames[k],axis==0 ? value.x : axis==1 ? value.y : value.z);
    }
    const int mode=interpolation=="STEP" ? KfConstant : interpolation=="LINEAR" ? KfLinear : KfBezier;
    for (size_t k=0;k<curve.keyframes.size();++k) curve.keyframes[k].Interpolation=mode;
}


// ============================================================================
//  MATERIALES: reuso por nombre SOLO si es el mismo material
//
//  El reuso por nombre existe para que reabrir un proyecto no multiplique los materiales
//  (cada .glb del .w3d trae su copia de "Piel"). Pero hacerlo A CIEGAS COLAPSA materiales
//  DISTINTOS que comparten nombre: dos .glb de Blender traen "Material" cada uno y el
//  segundo se quedaba con el color/textura del primero, en silencio y sin vuelta atras.
//  Ahora se compara el CONTENIDO; si difiere, el material nuevo entra con nombre unico.
// ============================================================================
static bool MatAlmostEqual(float a, float b) { float d = a - b; if (d < 0) d = -d; return d <= 1e-4f; }
// la ruta de la textura de un material YA existente: la cargada, o la que tiene ENCOLADA
// (el import no decodifica en el momento -> recien importado, mat->texture sigue NULL).
static std::string MatTexturePath(const Material* m) {
    if (m->texture && !m->texture->path.empty()) return m->texture->path;
    return PendingTextureOf(m);
}
static bool SameMaterialImported(const Material* old, const Material& newValue, const std::string& texPath) {
    for (int k = 0; k < 4; k++) if (!MatAlmostEqual(old->diffuse[k], newValue.diffuse[k])) return false;
    if (!MatAlmostEqual(old->shininess, newValue.shininess)) return false;
    if (!std::equal(old->mapSampling,old->mapSampling+W3D_MAPS,newValue.mapSampling)) return false;
    if (old->perPixel != newValue.perPixel) return false;
    if (old->lighting    != newValue.lighting)    return false;
    if (old->culling     != newValue.culling)     return false;
    if (old->textureOn   != newValue.textureOn)   return false;
    if (old->filtered    != newValue.filtered)    return false;
    if (old->repeat      != newValue.repeat)      return false;
    if (old->transparent != newValue.transparent) return false;
    if (old->depth_test  != newValue.depth_test)  return false;
    if (old->vertexColor != newValue.vertexColor) return false;
    if (old->chrome      != newValue.chrome)      return false;
    if (old->normalMap   != newValue.normalMap)   return false;
    if (old->reflectMode != newValue.reflectMode) return false;
    if (!MatAlmostEqual(old->alphaTest, newValue.alphaTest)) return false;   // recorte por alfa (glTF MASK)
    if (old->textureB != newValue.textureB || !MatAlmostEqual(old->mixB, newValue.mixB)) return false;   // mezcla de texturas
    if (old->toon != newValue.toon || !MatAlmostEqual(old->outline, newValue.outline)) return false;   // toon y su borde
    // shader escrito (el MToon de un VRM) y si el material escribe el z
    if (old->shaderOn != newValue.shaderOn || old->shaderFile != newValue.shaderFile ||
        !W3dShaderValuesEqual(old->shaderValues, newValue.shaderValues) || old->depth_write != newValue.depth_write || old->order_pass != newValue.order_pass) return false;
    if (MatTexturePath(old) != texPath)        return false;
    if (old->uvMap[W3D_MAP_BASE] != newValue.uvMap[W3D_MAP_BASE] ||
        old->uvMap[W3D_MAP_NORMAL] != newValue.uvMap[W3D_MAP_NORMAL]) return false;
    // lo PBR de glTF (emision, metalico/rugosidad, normal map y los mapas con textura): antes no se leia
    for (int k = 0; k < 4; k++) if (!MatAlmostEqual(old->emission[k], newValue.emission[k]) ||
                                    !MatAlmostEqual(old->specular[k], newValue.specular[k])) return false;
    if (!MatAlmostEqual(old->rtRoughness, newValue.rtRoughness) || !MatAlmostEqual(old->rtMetallic, newValue.rtMetallic))
        return false;
    if (old->normalScale != newValue.normalScale || old->occlusionStrength != newValue.occlusionStrength) return false;
    if (!MatAlmostEqual(old->emissionStrength, newValue.emissionStrength)) return false;
    if (!MatAlmostEqual(old->transmission, newValue.transmission) || !MatAlmostEqual(old->ior, newValue.ior)) return false;
    if (old->normalTexture != newValue.normalTexture) return false;
    for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++)
        if (old->mapTex[k] != newValue.mapTex[k] || old->mapWithTexture[k] != newValue.mapWithTexture[k] ||
            old->uvMap[k] != newValue.uvMap[k]) return false;
    // las capas de textura extra (w3d_layers): misma cantidad, misma textura, mezcla y UV
    if (old->layers.size() != newValue.layers.size()) return false;
    for (size_t c = 0; c < newValue.layers.size(); c++)
        if (old->layers[c].tex != newValue.layers[c].tex || old->layers[c].blend != newValue.layers[c].blend ||
            old->layers[c].uvMap != newValue.layers[c].uvMap || old->layers[c].on != newValue.layers[c].on) return false;
    return true;
}
// pasa los campos leidos del glTF al material definitivo (todo MENOS el nombre, que ya
// uniquifico el constructor, y las texturas, que van por la cola de carga diferida).
static void CopyFieldsMaterial(const Material& src, Material* dst) {
    for (int k = 0; k < 4; k++) dst->diffuse[k] = src.diffuse[k];
    dst->shininess   = src.shininess;
    dst->lighting    = src.lighting;
    dst->perPixel = src.perPixel;
    dst->culling     = src.culling;
    dst->textureOn   = src.textureOn;
    dst->filtered    = src.filtered;
    dst->repeat      = src.repeat;
    dst->transparent = src.transparent;
    dst->depth_test  = src.depth_test;
    dst->vertexColor = src.vertexColor;
    dst->chrome      = src.chrome;
    dst->normalMap   = src.normalMap;
    dst->reflectMode = src.reflectMode;
    dst->alphaTest   = src.alphaTest;   // recorte por alfa (glTF MASK / w3d_alphaCut)
    dst->textureB    = src.textureB;    // mezcla de texturas (w3d_textureB / w3d_mixB), como las capas
    dst->mixB        = src.mixB;
    dst->toon        = src.toon;       // sombreado toon (w3d_toon / w3d_toonMix)
    dst->outline     = src.outline;    // borde del dibujo animado (w3d_outline)
    dst->depth_write = src.depth_write;   // (MToon transparente: sin escribir z salvo "transparentWithZWrite")
    dst->order_pass = src.order_pass;     // (MToon transparente: pase 2, el de los transparentes)
    dst->shaderOn = src.shaderOn; dst->shaderFile = src.shaderFile; dst->shaderValues = src.shaderValues;   // MToon (VrmMToon.h)
    dst->shaderId = 0; dst->shaderState = 0;   // (se compila al dibujar)
    dst->layers      = src.layers;
    // lo PBR de glTF
    for (int k = 0; k < 4; k++) { dst->emission[k] = src.emission[k]; dst->specular[k] = src.specular[k]; }
    dst->rtRoughness   = src.rtRoughness;
    dst->rtMetallic    = src.rtMetallic;
    dst->emissionStrength = src.emissionStrength;
    dst->normalScale = src.normalScale; dst->occlusionStrength = src.occlusionStrength;
    dst->transmission  = src.transmission;
    dst->ior           = src.ior;
    std::copy(src.mapSampling,src.mapSampling+W3D_MAPS,dst->mapSampling);
    dst->normalTexture = src.normalTexture;
    dst->uvMap[W3D_MAP_BASE] = src.uvMap[W3D_MAP_BASE];
    dst->uvMap[W3D_MAP_NORMAL] = src.uvMap[W3D_MAP_NORMAL];
    for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) {
        dst->mapTex[k] = src.mapTex[k]; dst->mapWithTexture[k] = src.mapWithTexture[k]; dst->uvMap[k] = src.uvMap[k];
    }
}

// ============================================================================
//  MToon (VRM): el material del VRM pasa a usar el shader embebido (VrmMToon.h) con sus entradas llenas.
//  VRM 1.0: extension VRMC_materials_mtoon del material (colores lineales -> pantalla). VRM 0.x: materialProperties[i]
//  de la extension "VRM" (shader "VRM/MToon"; sus colores ya son de pantalla salvo la emision) con la conversion de
//  valores de UniVRM. No se leen: normal map de MToon, animacion de UV, texturas de grosor/sombra, giEqualization.
//  Devuelve true si el material era MToon. Va DESPUES de leer el resto del material (usa alphaTest / transparent).
// ============================================================================
static float MtNum(const JVal* o, const char* k, float d) { return o ? (float)o->getN(k, d) : d; }
static float MtAt(const JVal* a, int k, float d) { return (a && a->t == JVal::ARR && k < (int)a->size()) ? (float)a->arr[(size_t)k].numOr(d) : d; }
static const JVal* MtVec(const JVal* o, const char* k) { return o ? o->find(k) : NULL; }
// la ruta de la imagen de la textura glTF 'ti' (-1 = no hay)
static std::string MtTexIdx(const GltfDoc& doc, int ti, const std::string& baseName, std::map<int, std::string>& cache) {
    const JVal* jtex = doc.arr("textures");
    if (!jtex || ti < 0 || ti >= (int)jtex->size()) return std::string();
    return RutaImagen(doc, jtex->arr[(size_t)ti].getI("source", -1), baseName, cache);
}
static float MtClamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
static bool ImportMToon(const GltfDoc& doc, const JVal& jm, size_t index, Material& tmp, std::string& texPath,
                        const std::string& baseName, std::map<int, std::string>& imgCache, std::string& shaderPath) {
    const JVal* jext = jm.find("extensions");
    const JVal* m1 = jext ? jext->find("VRMC_materials_mtoon") : NULL;
    const JVal* m0 = NULL;
    if (!m1) {
        const JVal* rx = doc.root.find("extensions");
        const JVal* vrm = rx ? rx->find("VRM") : NULL;
        const JVal* mp = vrm ? vrm->find("materialProperties") : NULL;
        if (mp && mp->t == JVal::ARR && index < mp->size() && mp->arr[index].getS("shader", "") == "VRM/MToon") m0 = &mp->arr[index];
    }
    if (!m1 && !m0) return false;
    W3dMToon p;
    float emissive[3] = { 0.0f, 0.0f, 0.0f };   // de pantalla
    if (m1) {
        // ---- VRM 1.0 (todo lineal) ----
        const JVal* pbr = jm.find("pbrMetallicRoughness");
        const JVal* bc = pbr ? pbr->find("baseColorFactor") : NULL;
        if (bc && bc->size() == 4) for (int k = 0; k < 4; k++) tmp.diffuse[k] = k < 3 ? LinASrgb(MtAt(bc, k, 1.0f)) : MtAt(bc, k, 1.0f);
        const JVal* sc = m1->find("shadeColorFactor");
        for (int k = 0; k < 3; k++) p.shadeColor[k] = LinASrgb(MtAt(sc, k, 0.0f));
        p.shadingShift = (float)m1->getN("shadingShiftFactor", 0.0);
        p.shadingToony = (float)m1->getN("shadingToonyFactor", 0.9);
        p.shadeTex = RutaTextura(doc, m1->find("shadeMultiplyTexture"), baseName, imgCache);
        p.matcapTex = RutaTextura(doc, m1->find("matcapTexture"), baseName, imgCache);
        const JVal* mf = m1->find("matcapFactor");
        if (!p.matcapTex.empty()) for (int k = 0; k < 3; k++) p.matcapColor[k] = LinASrgb(MtAt(mf, k, 1.0f));   // (sin textura no hay matcap)
        const JVal* rc = m1->find("parametricRimColorFactor");
        for (int k = 0; k < 3; k++) p.rimColor[k] = LinASrgb(MtAt(rc, k, 0.0f));
        p.rimFresnelPower = (float)m1->getN("parametricRimFresnelPowerFactor", 5.0);
        p.rimLift = (float)m1->getN("parametricRimLiftFactor", 0.0);
        p.rimLightingMix = (float)m1->getN("rimLightingMixFactor", 1.0);
        p.rimTex = RutaTextura(doc, m1->find("rimMultiplyTexture"), baseName, imgCache);
        const std::string om = m1->getS("outlineWidthMode", "none");
        p.outlineMode = om == "worldCoordinates" ? 1 : (om == "screenCoordinates" ? 2 : 0);
        p.outlineWidth = (float)m1->getN("outlineWidthFactor", 0.0);
        const JVal* oc = m1->find("outlineColorFactor");
        for (int k = 0; k < 3; k++) p.outlineColor[k] = LinASrgb(MtAt(oc, k, 0.0f));
        p.outlineLightingMix = (float)m1->getN("outlineLightingMixFactor", 1.0);
        p.zWrite = m1->getB("transparentWithZWrite", false);
        const JVal* jef = jm.find("emissiveFactor");
        const JVal* jes = jext ? jext->find("KHR_materials_emissive_strength") : NULL;
        const float fuerza = jes ? (float)jes->getN("emissiveStrength", 1.0) : 1.0f;
        for (int k = 0; k < 3; k++) emissive[k] = LinASrgb(MtClamp01(MtAt(jef, k, 0.0f) * fuerza));
        p.emissiveTex = RutaTextura(doc, jm.find("emissiveTexture"), baseName, imgCache);
    } else {
        // ---- VRM 0.x (colores de pantalla, salvo _EmissionColor) ----
        const JVal* fp = m0->find("floatProperties");
        const JVal* vp = m0->find("vectorProperties");
        const JVal* tp = m0->find("textureProperties");
        const JVal* col = MtVec(vp, "_Color");
        if (col) for (int k = 0; k < 4; k++) tmp.diffuse[k] = MtAt(col, k, 1.0f);
        const JVal* sh = MtVec(vp, "_ShadeColor");
        p.shadeColor[0] = MtAt(sh, 0, 0.97f); p.shadeColor[1] = MtAt(sh, 1, 0.81f); p.shadeColor[2] = MtAt(sh, 2, 0.86f);
        const float toony0 = MtNum(fp, "_ShadeToony", 0.9f), shift0 = MtNum(fp, "_ShadeShift", 0.0f);
        p.shadingToony = W3dMToonShadingToony(toony0, shift0);   // (UniVRM MToon10Migrator)
        p.shadingShift = W3dMToonShadingShift(toony0, shift0);
        const JVal* rc = MtVec(vp, "_RimColor");
        for (int k = 0; k < 3; k++) p.rimColor[k] = MtAt(rc, k, 0.0f);
        p.rimFresnelPower = MtNum(fp, "_RimFresnelPower", 1.0f);
        p.rimLift = MtNum(fp, "_RimLift", 0.0f);
        p.rimLightingMix = 1.0f;   // (la migracion de UniVRM lo deja en 1)
        const int idxMain = tp ? tp->getI("_MainTex", -1) : -1, idxShade = tp ? tp->getI("_ShadeTexture", -1) : -1;
        const std::string mainTex = MtTexIdx(doc, idxMain, baseName, imgCache);
        p.shadeTex = MtTexIdx(doc, idxShade, baseName, imgCache);
        if (p.shadeTex.empty()) p.shadeTex = mainTex;   // (sin textura de sombra, UniVRM usa la principal)
        if (texPath.empty()) texPath = mainTex;
        p.matcapTex = MtTexIdx(doc, tp ? tp->getI("_SphereAdd", -1) : -1, baseName, imgCache);
        if (!p.matcapTex.empty()) for (int k = 0; k < 3; k++) p.matcapColor[k] = 1.0f;
        p.rimTex = MtTexIdx(doc, tp ? tp->getI("_RimTexture", -1) : -1, baseName, imgCache);
        p.emissiveTex = MtTexIdx(doc, tp ? tp->getI("_EmissionMap", -1) : -1, baseName, imgCache);
        const JVal* ec = MtVec(vp, "_EmissionColor");   // lineal en 0.x
        for (int k = 0; k < 3; k++) emissive[k] = LinASrgb(MtClamp01(MtAt(ec, k, 0.0f)));
        const int owm = (int)(MtNum(fp, "_OutlineWidthMode", 0.0f) + 0.5f);
        const float ow = MtNum(fp, "_OutlineWidth", 0.0f);
        if (owm == 1) { p.outlineMode = 1; p.outlineWidth = ow * 0.01f; }            // centimetros -> metros
        else if (owm == 2) { p.outlineMode = 2; p.outlineWidth = ow * 0.01f * 0.5f; }   // (UniVRM: 1/200)
        const JVal* oc = MtVec(vp, "_OutlineColor");
        for (int k = 0; k < 3; k++) p.outlineColor[k] = MtAt(oc, k, 0.0f);
        p.outlineLightingMix = MtNum(fp, "_OutlineColorMode", 0.0f) > 0.5f ? MtNum(fp, "_OutlineLightingMix", 1.0f) : 0.0f;
        // modo de mezcla y de caras
        const int bm = (int)(MtNum(fp, "_BlendMode", 0.0f) + 0.5f);
        tmp.transparent = bm >= 2;
        tmp.alphaTest = bm == 1 ? MtNum(fp, "_Cutoff", 0.5f) : 0.0f;
        p.zWrite = bm == 3;
        if (fp && fp->has("_CullMode")) tmp.culling = (int)(MtNum(fp, "_CullMode", 2.0f) + 0.5f) == 2;
    }
    for (int k = 0; k < 3; k++) tmp.emission[k] = emissive[k];
    if (shaderPath.empty()) shaderPath = W3dMToonShaderFile(doc.dir);
    W3dMToonApply(&tmp, p, shaderPath);
    return true;
}

// ============================================================================
//  ImportGLTF
// ============================================================================
// ---------------------------------------------------------------------------
//  VRM: SPRING BONES (pelo/ropa) a la tabla de animation/W3dSpring.h. Lee VRM 1.0 (VRMC_springBone: colliders en el
//  root, springs con joints) y VRM 0.x (VRM.secondaryAnimation: boneGroups + colliderGroups). Un nodo pasa a hueso si
//  es joint de alguna piel; el resto se ignora y se cuenta. Offsets de VRM 0.x: se toman tal cual (espacio glTF).
// ---------------------------------------------------------------------------
static bool VrmVec(const JVal* v, Vector3& out) {
    if (!v) return false;
    if (v->t == JVal::ARR && v->size() >= 3) { out = Vector3((float)v->arr[0].numOr(0), (float)v->arr[1].numOr(0), (float)v->arr[2].numOr(0)); return true; }
    if (v->t == JVal::OBJ) { out = Vector3((float)v->getN("x", 0), (float)v->getN("y", 0), (float)v->getN("z", 0)); return true; }
    return false;
}
static void ImportVrmSprings(const GltfDoc& doc, const JVal* nodes, const std::vector<Armature*>& arms,
                             const std::vector< std::map<int, int> >& jointsOfSkin, const std::vector<Matrix4>& globalM, int nNodes) {
    const JVal* exts = doc.root.find("extensions");
    const JVal* v1 = exts ? exts->find("VRMC_springBone") : NULL;
    const JVal* vrm0 = exts ? exts->find("VRM") : NULL;
    const JVal* sec = vrm0 ? vrm0->find("secondaryAnimation") : NULL;
    if (!v1 && !sec) return;
    int nSprings = 0, nCols = 0, skipped = 0;
    struct Hit { Armature* a; int bone; };
    struct F { static bool Bone(int node, const std::vector<Armature*>& arms, const std::vector< std::map<int, int> >& js, Hit& h) {
        for (size_t si = 0; si < js.size(); si++) { std::map<int, int>::const_iterator it = js[si].find(node);
            if (it != js[si].end() && arms[si]) { h.a = arms[si]; h.bone = it->second; return true; } }
        return false; } };
    #define VRM_NODE_OK(n) ((n) >= 0 && (n) < nNodes)
    // punto del mundo (glTF) -> espacio local del nodo
    struct L { static Vector3 Local(const Matrix4& G, const Vector3& p) { Matrix4 inv; if (!Matrix4::InvertAffine(G, inv)) inv.Identity(); return inv * p; } };
    #define VRM_HEAD(n) Vector3(globalM[n].m[12], globalM[n].m[13], globalM[n].m[14])
    if (v1) {
        const JVal* cols = v1->find("colliders"); const JVal* grps = v1->find("colliderGroups"); const JVal* sprs = v1->find("springs");
        std::vector<unsigned> bits(cols ? cols->size() : 0, 0u);
        if (grps && grps->t == JVal::ARR) for (size_t g = 0; g < grps->size(); g++) {
            const JVal* ci = grps->arr[g].find("colliders");
            if (ci && ci->t == JVal::ARR) for (size_t k = 0; k < ci->size(); k++) { int c = ci->arr[k].intOr(-1); if (c >= 0 && c < (int)bits.size()) bits[c] |= 1u << (g % 32); }
        }
        if (cols && cols->t == JVal::ARR) for (size_t c = 0; c < cols->size(); c++) {
            const JVal& co = cols->arr[c]; const int node = co.getI("node", -1); Hit h;
            const JVal* sh = co.find("shape"); if (!sh || !VRM_NODE_OK(node) || !F::Bone(node, arms, jointsOfSkin, h)) { skipped++; continue; }
            const JVal* sp = sh->find("sphere"); const JVal* cp = sh->find("capsule"); const JVal* d = sp ? sp : cp; if (!d) { skipped++; continue; }
            W3dSpringCol sc; sc.bone = h.a->bones[h.bone].name; VrmVec(d->find("offset"), sc.offset); sc.radius = (float)d->getN("radius", 0);
            if (cp) { sc.capsule = true; if (!VrmVec(cp->find("tail"), sc.tail)) sc.tail = sc.offset; }
            sc.groups = bits[c]; W3dSpringAddCol(h.a, sc); nCols++;
        }
        if (sprs && sprs->t == JVal::ARR) for (size_t si = 0; si < sprs->size(); si++) {
            const JVal& sp = sprs->arr[si]; const JVal* jn = sp.find("joints"); if (!jn || jn->t != JVal::ARR) continue;
            unsigned mask = 0; const JVal* cg = sp.find("colliderGroups");
            if (cg && cg->t == JVal::ARR) for (size_t k = 0; k < cg->size(); k++) { int g = cg->arr[k].intOr(-1); if (g >= 0) mask |= 1u << (g % 32); }
            // joint k simula el tramo hacia el joint k+1 (con SUS parametros); el ultimo joint es la punta y no se simula
            for (size_t k = 0; k + 1 < jn->size(); k++) {
                const JVal& j = jn->arr[k]; const int n0 = j.getI("node", -1), n1 = jn->arr[k + 1].getI("node", -1); Hit h;
                if (!VRM_NODE_OK(n0) || !VRM_NODE_OK(n1) || !F::Bone(n0, arms, jointsOfSkin, h)) { skipped++; continue; }
                W3dSpringParams* p = W3dSpringGet(h.a, h.a->bones[h.bone].name, true); if (!p) continue;
                p->enabled = true; p->stiffness = (float)j.getN("stiffness", 1.0); p->drag = (float)j.getN("dragForce", 0.5);
                p->gravityPower = (float)j.getN("gravityPower", 0.0); p->hitRadius = (float)j.getN("hitRadius", 0.0);
                Vector3 gd(0, -1, 0); VrmVec(j.find("gravityDir"), gd); p->gravityDir = (gd.LengthSq() > 1e-8f) ? gd.Normalized() : Vector3(0, -1, 0);
                p->hasAxis = true; p->axis = L::Local(globalM[n0], VRM_HEAD(n1)); p->colMask = mask; nSprings++;
            }
        }
    }
    if (sec) {
        const JVal* cgs = sec->find("colliderGroups"); const JVal* bgs = sec->find("boneGroups");
        if (cgs && cgs->t == JVal::ARR) for (size_t g = 0; g < cgs->size(); g++) {
            const int node = cgs->arr[g].getI("node", -1); const JVal* cl = cgs->arr[g].find("colliders"); Hit h;
            if (!cl || cl->t != JVal::ARR || !VRM_NODE_OK(node) || !F::Bone(node, arms, jointsOfSkin, h)) { skipped++; continue; }
            for (size_t k = 0; k < cl->size(); k++) {
                W3dSpringCol sc; sc.bone = h.a->bones[h.bone].name; VrmVec(cl->arr[k].find("offset"), sc.offset);
                sc.radius = (float)cl->arr[k].getN("radius", 0); sc.groups = 1u << (g % 32); W3dSpringAddCol(h.a, sc); nCols++;
            }
        }
        if (bgs && bgs->t == JVal::ARR) for (size_t gi = 0; gi < bgs->size(); gi++) {
            const JVal& bg = bgs->arr[gi]; const JVal* roots = bg.find("bones"); if (!roots || roots->t != JVal::ARR) continue;
            unsigned mask = 0; const JVal* cg = bg.find("colliderGroups");
            if (cg && cg->t == JVal::ARR) for (size_t k = 0; k < cg->size(); k++) { int g = cg->arr[k].intOr(-1); if (g >= 0) mask |= 1u << (g % 32); }
            const float stiff = (float)bg.getN("stiffiness", bg.getN("stiffness", 1.0));   // (VRM 0.x lo escribe asi: "stiffiness")
            const float grav = (float)bg.getN("gravityPower", 0.0), drag = (float)bg.getN("dragForce", 0.4), hit = (float)bg.getN("hitRadius", 0.02);
            Vector3 gd(0, -1, 0); VrmVec(bg.find("gravityDir"), gd); if (gd.LengthSq() < 1e-8f) gd = Vector3(0, -1, 0); gd = gd.Normalized();
            // todo el SUBARBOL de cada raiz se simula (como UniVRM): cada nodo hacia su primer hijo, o 7 cm mas alla si es hoja
            std::vector<int> stack; std::set<int> seen;
            for (size_t k = 0; k < roots->size(); k++) stack.push_back(roots->arr[k].intOr(-1));
            while (!stack.empty()) {
                const int n = stack.back(); stack.pop_back();
                if (!VRM_NODE_OK(n) || seen.count(n)) continue; seen.insert(n);
                const JVal* kids = nodes ? nodes->arr[n].find("children") : NULL; int first = -1;
                if (kids && kids->t == JVal::ARR) for (size_t c = 0; c < kids->size(); c++) { int ci = kids->arr[c].intOr(-1); if (VRM_NODE_OK(ci)) { if (first < 0) first = ci; stack.push_back(ci); } }
                Hit h; if (!F::Bone(n, arms, jointsOfSkin, h)) { skipped++; continue; }
                Vector3 tip;
                if (first >= 0) tip = VRM_HEAD(first);
                else { int pa = -1; if (nodes) for (int q = 0; q < nNodes && pa < 0; q++) { const JVal* ck = nodes->arr[q].find("children");
                           if (ck && ck->t == JVal::ARR) for (size_t c = 0; c < ck->size(); c++) if (ck->arr[c].intOr(-1) == n) { pa = q; break; } }
                       Vector3 d = (pa >= 0) ? VRM_HEAD(n) - VRM_HEAD(pa) : Vector3(0, -1, 0);
                       tip = VRM_HEAD(n) + ((d.LengthSq() > 1e-12f) ? d.Normalized() : Vector3(0, -1, 0)) * 0.07f; }
                W3dSpringParams* p = W3dSpringGet(h.a, h.a->bones[h.bone].name, true); if (!p) continue;
                p->enabled = true; p->stiffness = stiff; p->drag = drag; p->gravityPower = grav; p->gravityDir = gd; p->hitRadius = hit;
                p->hasAxis = true; p->axis = L::Local(globalM[n], tip); p->colMask = mask; nSprings++;
            }
        }
    }
    #undef VRM_NODE_OK
    #undef VRM_HEAD
    for (size_t i = 0; i < arms.size(); i++) if (arms[i]) W3dSpringWake(arms[i]);
    char msg[160]; snprintf(msg, sizeof msg, T("VRM: %d spring bone(s), %d collider(s)%s"), nSprings, nCols, skipped ? T(" (some nodes are not bones: skipped)") : "");
    Notify(msg, false);
    w3dLogf("ImportGLTF: VRM springs=%d colliders=%d omitidos=%d", nSprings, nCols, skipped);
}

// ---------------------------------------------------------------------------
//  VRM: HUMANOIDE, EXPRESIONES Y METADATOS
//  A la tabla lateral animation/W3dVrm.h. El humanoides se guarda por NOMBRE de hueso (no
//  por indice) para que sobreviva a un guardado/reapertura; las expresiones conservan sus
//  binds originales (malla + shape key + peso) porque los nombres de las shape keys de un
//  VRM suelen ser "0", "1"... y no se pueden deducir del preset. Si el VRM no trae una
//  seccion, queda vacia y el exportador usa la heuristica de siempre.
// ---------------------------------------------------------------------------
// bytes originales y mime de una imagen del glTF (bufferView, data URI o archivo externo)
static bool VrmImageData(const GltfDoc& doc, int im, std::vector<unsigned char>& bytes, std::string& mime) {
    bytes.clear();
    const JVal* jimg = doc.arr("images");
    if (!jimg || im < 0 || im >= (int)jimg->size()) return false;
    const JVal& ji = jimg->arr[im];
    if (ji.t != JVal::OBJ) return false;
    mime = ji.getS("mimeType", "");
    const std::string uri = ji.getS("uri", "");
    if (!uri.empty() && uri.compare(0, 5, "data:") != 0) {
        return false;  // Una miniatura VRM debe viajar dentro del avatar.
    } else if (!uri.empty()) {   // data:image/png;base64,....
        const size_t coma = uri.find(',');
        if (coma == std::string::npos) return false;
        if (mime.empty()) { const size_t pc = uri.find(';'); if (pc != std::string::npos && pc > 5) mime = uri.substr(5, pc - 5); }
        b64decode(uri.c_str() + coma + 1, uri.size() - coma - 1, bytes);
    } else {
        size_t stride = 0, len = 0;
        const unsigned char* p = doc.viewPtr(ji.getI("bufferView", -1), stride, len);
        if (!p || !len) return false;
        bytes.assign(p, p + len);
    }
    if (bytes.empty()) return false;
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') mime = "image/png";
    else if (bytes.size() >= 3 && bytes[0] == 0xff && bytes[1] == 0xd8 && bytes[2] == 0xff) mime = "image/jpeg";
    else return false;
    return true;
}
static void VrmReadMeta(const JVal* jm, std::vector<W3dVrmMetaField>& out) {
    if (!jm || jm->t != JVal::OBJ) return;
    for (size_t i = 0; i < jm->members.size(); i++) {
        const std::string& key = jm->members[i].first;
        const JVal& v = jm->members[i].second;
        // la miniatura es un indice del archivo original: se lee aparte (VrmImageData) y el exportador genera el nuevo indice
        if (key == "texture" || key == "thumbnailImage") continue;
        W3dVrmMetaField f; f.key = key;
        if (v.t == JVal::NUM) { f.type = W3dVrmMetaField::Num; f.num = v.num; }
        else if (v.t == JVal::STR) { f.type = W3dVrmMetaField::Str; f.s = v.str; }
        else if (v.t == JVal::BOOL) { f.type = W3dVrmMetaField::Bool; f.b = v.b; }
        else if (v.t == JVal::ARR) {
            f.type = W3dVrmMetaField::List;
            for (size_t k = 0; k < v.arr.size(); k++) if (v.arr[k].t == JVal::STR) f.list.push_back(v.arr[k].str);
        } else continue;
        out.push_back(f);
    }
}
static Mesh* VrmMeshOfNode(int node, const std::map<int, Object*>& nodeToObj) {
    std::map<int, Object*>::const_iterator it = nodeToObj.find(node);
    if (it == nodeToObj.end() || !it->second || it->second->getType() != ObjectType::mesh) return NULL;
    return (Mesh*)it->second;
}
static void VrmReadFloatArray(const JVal* ja, std::vector<float>& out) {
    if (!ja || ja->t != JVal::ARR) return;
    for (size_t i = 0; i < ja->size(); i++) out.push_back((float)ja->arr[i].numOr(0));
}
static std::string VrmMatNameAt(const std::vector<Material*>& mats, int mi) {
    if (mi < 0 || mi >= (int)mats.size() || !mats[(size_t)mi]) return "";
    return mats[(size_t)mi]->name;
}
static int VrmGltfMatIndex(const JVal* jmats, const std::string& name) {
    if (!jmats || jmats->t != JVal::ARR || name.empty()) return -1;
    for (size_t i = 0; i < jmats->size(); i++)
        if (jmats->arr[i].getS("name", "mat") == name) return (int)i;
    return -1;
}
static void VrmReadExpr1Body(const JVal& je, const std::vector<Material*>& mats, W3dVrmExpr& ex) {
    if (je.t != JVal::OBJ) return;
    ex.isBinary = je.getB("isBinary", false);
    ex.overrideBlink = je.getS("overrideBlink", "");
    ex.overrideLookAt = je.getS("overrideLookAt", "");
    ex.overrideMouth = je.getS("overrideMouth", "");
    const JVal* cb = je.find("materialColorBinds");
    if (cb && cb->t == JVal::ARR) for (size_t k = 0; k < cb->size(); k++) {
        const JVal& b = cb->arr[k]; if (b.t != JVal::OBJ) continue;
        W3dVrmColorBind w; w.materialIndex = b.getI("material", -1);
        w.material = VrmMatNameAt(mats, w.materialIndex);
        if (w.material.empty()) continue;
        w.type = b.getS("type", "");
        if (w.type.empty()) continue;
        VrmReadFloatArray(b.find("targetValue"), w.target);
        ex.colorBinds.push_back(w);
    }
    const JVal* tb = je.find("textureTransformBinds");
    if (tb && tb->t == JVal::ARR) for (size_t k = 0; k < tb->size(); k++) {
        const JVal& b = tb->arr[k]; if (b.t != JVal::OBJ) continue;
        W3dVrmTexBind w; w.materialIndex = b.getI("material", -1);
        w.material = VrmMatNameAt(mats, w.materialIndex);
        if (w.material.empty()) continue;
        float sx = 1.0f, sy = 1.0f, ox = 0.0f, oy = 0.0f;
        const JVal* sc = b.find("scale");
        if (sc && sc->t == JVal::ARR) {
            if (sc->size() > 0) sx = (float)sc->arr[0].numOr(1.0);
            if (sc->size() > 1) sy = (float)sc->arr[1].numOr(1.0);
        }
        const JVal* of = b.find("offset");
        if (of && of->t == JVal::ARR) {
            if (of->size() > 0) ox = (float)of->arr[0].numOr(0.0);
            if (of->size() > 1) oy = (float)of->arr[1].numOr(0.0);
        }
        w.target.push_back(sx); w.target.push_back(sy); w.target.push_back(ox); w.target.push_back(oy);
        ex.texBinds.push_back(w);
    }
}
static void VrmAddExpr1(const JVal* jo, bool isPreset, const std::map<int, Object*>& nodeToObj,
                        const std::vector<Material*>& mats, W3dVrmData& d) {
    if (!jo || jo->t != JVal::OBJ) return;
    for (size_t i = 0; i < jo->members.size(); i++) {
        W3dVrmExpr ex; ex.name = jo->members[i].first; ex.preset = ex.name; ex.isPreset = isPreset;
        const JVal& je = jo->members[i].second;
        const JVal* mb = je.find("morphTargetBinds");
        if (mb && mb->t == JVal::ARR) for (size_t k = 0; k < mb->size(); k++) {
            const JVal& b = mb->arr[k];
            Mesh* m = VrmMeshOfNode(b.getI("node", -1), nodeToObj);
            const int idx = b.getI("index", -1);
            if (!m || idx < 0 || idx >= (int)m->shapeKeys.size()) continue;
            W3dVrmBind w; w.mesh = m->name; w.shape = m->shapeKeys[(size_t)idx].name;
            w.shapeIndex = idx; w.weight = (float)b.getN("weight", 1.0);
            ex.binds.push_back(w);
        }
        VrmReadExpr1Body(je, mats, ex);
        d.exprs.push_back(ex);
    }
}
static void VrmReadExpr0Materials(const JVal& g, const JVal* jmats, const std::vector<Material*>& mats, W3dVrmExpr& ex) {
    const JVal* mv = g.find("materialValues");
    if (!mv || mv->t != JVal::ARR) return;
    for (size_t k = 0; k < mv->size(); k++) {
        const JVal& v = mv->arr[k]; if (v.t != JVal::OBJ) continue;
        const std::string prop = v.getS("propertyName", "");
        if (prop.empty()) continue;
        const std::string materialName = v.getS("materialName", "");
        std::vector<float> target; VrmReadFloatArray(v.find("targetValue"), target);
        int mi = VrmGltfMatIndex(jmats, materialName);
        std::string resolved = VrmMatNameAt(mats, mi);
        if (resolved.empty() && !materialName.empty()) {
            for (size_t q = 0; q < mats.size(); q++)
                if (mats[q] && mats[q]->name == materialName) { resolved = mats[q]->name; mi = (int)q; break; }
        }
        if (resolved.empty()) continue;
        const std::string type = W3dVrmColorPropToType(prop);
        if (!type.empty() || !W3dVrmTexPropIsUV(prop)) {
            W3dVrmColorBind w; w.material = resolved; w.materialIndex = mi;
            w.type = type; w.prop = prop; w.target = target;
            ex.colorBinds.push_back(w);
        } else {
            W3dVrmTexBind w; w.material = resolved; w.materialIndex = mi;
            w.prop = prop; w.target = target;
            ex.texBinds.push_back(w);
        }
    }
}
// una curva de mirada: 1.0 = {inputMaxValue, outputScale}; 0.x = {xRange, yRange, curve}
static void VrmReadRange(const JVal* j, W3dVrmRange& r) {
    if (!j || j->t != JVal::OBJ) return;
    r.inputMax = (float)j->getN("inputMaxValue", j->getN("xRange", r.inputMax));
    r.outputScale = (float)j->getN("outputScale", j->getN("yRange", r.outputScale));
    const JVal* c = j->find("curve");
    if (c && c->t == JVal::ARR) for (size_t i = 0; i < c->size(); i++) r.curve.push_back((float)c->arr[i].numOr(0));
}
static void VrmAddMeshAnno(Mesh* m, const std::string& type, W3dVrmData& d) {
    if (!m) return;
    for (size_t i = 0; i < d.fpMeshes.size(); i++) if (d.fpMeshes[i].mesh == m->name) return;
    W3dVrmMeshAnno an; an.mesh = m->name; an.type = type;
    d.fpMeshes.push_back(an);
}
static void ImportVrmData(const GltfDoc& doc, const std::vector<Armature*>& arms,
                          const std::vector< std::map<int, int> >& jointsOfSkin,
                          const std::vector<Mesh*>& meshOfGltf,
                          const std::map<int, Object*>& nodeToObj,
                          const std::vector<Material*>& mats) {
    const JVal* exts = doc.root.find("extensions");
    const JVal* v1 = exts ? exts->find("VRMC_vrm") : NULL;
    const JVal* vrm0 = exts ? exts->find("VRM") : NULL;
    if (!v1 && !vrm0) return;
    Armature* target = NULL;
    // el armature del hueso humanoide (o el primero con esqueleto)
    const JVal* h0 = vrm0 ? vrm0->find("humanoid") : NULL;
    const JVal* hb0 = h0 ? h0->find("humanBones") : NULL;
    const JVal* h1 = v1 ? v1->find("humanoid") : NULL;
    const JVal* hb1 = h1 ? h1->find("humanBones") : NULL;
    { bool got = false;
      if (hb0 && hb0->t == JVal::ARR) for (size_t i = 0; i < hb0->size() && !got; i++) {
          const int nd = hb0->arr[i].getI("node", -1);
          for (size_t si = 0; si < jointsOfSkin.size(); si++) if (jointsOfSkin[si].count(nd) && arms[si]) { target = arms[si]; got = true; break; }
      }
      if (!got && hb1 && hb1->t == JVal::OBJ) for (size_t i = 0; i < hb1->members.size() && !got; i++) {
          const int nd = hb1->members[i].second.getI("node", -1);
          for (size_t si = 0; si < jointsOfSkin.size(); si++) if (jointsOfSkin[si].count(nd) && arms[si]) { target = arms[si]; got = true; break; }
      }
      if (!target) for (size_t i = 0; i < arms.size() && !target; i++) target = arms[i]; }
    if (!target) return;

    W3dVrmData d; d.fromVrm = true; d.spec = v1 ? 2 : 1;
    // ---- VRMC_node_constraint: copiado tal cual (por NOMBRE de hueso); Whisk3D todavia no lo evalua ----
    if (v1) {
        const JVal* nodes = doc.arr("nodes");
        int skipped = 0;
        if (nodes) for (size_t ni = 0; ni < nodes->size(); ni++) {
            const JVal* ne = nodes->arr[ni].find("extensions");
            const JVal* nc = ne ? ne->find("VRMC_node_constraint") : NULL;
            const JVal* con = nc ? nc->find("constraint") : NULL;
            if (!con || con->t != JVal::OBJ) continue;
            W3dVrmConstraint c;
            const char* kinds[3] = { "roll", "aim", "rotation" };
            const JVal* body = NULL;
            for (int k = 0; k < 3 && !body; k++) { body = con->find(kinds[k]); if (body) c.kind = kinds[k]; }
            if (!body || body->t != JVal::OBJ) continue;
            c.weight = (float)body->getN("weight", 1.0);
            c.axis = c.kind == "roll" ? body->getS("rollAxis", "X") : (c.kind == "aim" ? body->getS("aimAxis", "PositiveY") : std::string());
            const int srcNode = body->find("source") ? body->getI("source", -1) : body->getI("sourceNode", -1);
            for (size_t si = 0; si < jointsOfSkin.size(); si++) {
                if (arms[si] != target) continue;
                std::map<int, int>::const_iterator ja = jointsOfSkin[si].find((int)ni), jb = jointsOfSkin[si].find(srcNode);
                if (ja != jointsOfSkin[si].end() && jb != jointsOfSkin[si].end()) {
                    c.bone = target->bones[(size_t)ja->second].name; c.source = target->bones[(size_t)jb->second].name; break;
                }
            }
            if (c.bone.empty() || c.source.empty()) { skipped++; continue; }
            d.constraints.push_back(c);
        }
        if (!d.constraints.empty() || skipped) w3dLogf("ImportGLTF: VRMC_node_constraint: %d copiados, %d descartados (el nodo o su fuente no es un hueso)", (int)d.constraints.size(), skipped);
    }
    // ---- humanoides: ranura -> hueso (por nombre) ----
    if (hb0 && hb0->t == JVal::ARR) for (size_t i = 0; i < hb0->size(); i++) {
        const std::string slot = hb0->arr[i].getS("bone", "");
        const int nd = hb0->arr[i].getI("node", -1);
        if (slot.empty()) continue;
        for (size_t si = 0; si < jointsOfSkin.size(); si++) {
            std::map<int, int>::const_iterator it = jointsOfSkin[si].find(nd);
            if (it != jointsOfSkin[si].end() && arms[si] == target) {
                W3dVrmHumanBone h; h.slot = slot; h.bone = target->bones[(size_t)it->second].name;
                d.human.push_back(h); break;
            }
        }
    }
    if (hb1 && hb1->t == JVal::OBJ) for (size_t i = 0; i < hb1->members.size(); i++) {
        const std::string slot = hb1->members[i].first;
        const int nd = hb1->members[i].second.getI("node", -1);
        for (size_t si = 0; si < jointsOfSkin.size(); si++) {
            std::map<int, int>::const_iterator it = jointsOfSkin[si].find(nd);
            if (it != jointsOfSkin[si].end() && arms[si] == target) {
                W3dVrmHumanBone h; h.slot = slot; h.bone = target->bones[(size_t)it->second].name;
                d.human.push_back(h); break;
            }
        }
    }
    if (h0) {
        d.hp.armStretch = (float)h0->getN("armStretch", d.hp.armStretch);
        d.hp.legStretch = (float)h0->getN("legStretch", d.hp.legStretch);
        d.hp.upperArmTwist = (float)h0->getN("upperArmTwist", d.hp.upperArmTwist);
        d.hp.lowerArmTwist = (float)h0->getN("lowerArmTwist", d.hp.lowerArmTwist);
        d.hp.upperLegTwist = (float)h0->getN("upperLegTwist", d.hp.upperLegTwist);
        d.hp.lowerLegTwist = (float)h0->getN("lowerLegTwist", d.hp.lowerLegTwist);
        d.hp.feetSpacing = (float)h0->getN("feetSpacing", d.hp.feetSpacing);
        d.hp.hasTranslationDoF = h0->getB("hasTranslationDoF", d.hp.hasTranslationDoF);
    }
    // ---- metadatos ----
    if (vrm0) {
        VrmReadMeta(vrm0->find("meta"), d.meta.fields0);
        if (!d.meta.fields0.empty()) W3dVrmMetaCross0To1(d);
    }
    if (v1) {
        VrmReadMeta(v1->find("meta"), d.meta.fields1);
        if (!d.meta.fields1.empty()) W3dVrmMetaCross1To0(d);
    }
    // ---- miniatura: bytes originales; el indice (texture en 0.x / images en 1.0) se regenera al exportar ----
    if (v1) {
        const JVal* m1 = v1->find("meta");
        const int im = (m1 && m1->t == JVal::OBJ) ? m1->getI("thumbnailImage", -1) : -1;
        if (im >= 0 && !VrmImageData(doc, im, d.thumbnail, d.thumbnailMime))
            w3dLogfW("ImportGLTF: VRM thumbnailImage %d no se pudo leer", im);
    } else if (vrm0) {
        const JVal* m0 = vrm0->find("meta");
        const int ti = (m0 && m0->t == JVal::OBJ) ? m0->getI("texture", -1) : -1;
        const JVal* jtex = doc.arr("textures");
        const int im = (ti >= 0 && jtex && ti < (int)jtex->size()) ? jtex->arr[ti].getI("source", -1) : -1;
        if (im >= 0 && !VrmImageData(doc, im, d.thumbnail, d.thumbnailMime))
            w3dLogfW("ImportGLTF: VRM meta.texture %d (imagen %d) no se pudo leer", ti, im);
    }
    // ---- mirada y primera persona ----
    const JVal* fp0 = vrm0 ? vrm0->find("firstPerson") : NULL;
    if (fp0 && fp0->t == JVal::OBJ) {
        const int nd = fp0->getI("firstPersonBone", -1);
        for (size_t si = 0; si < jointsOfSkin.size(); si++) {
            std::map<int, int>::const_iterator it = jointsOfSkin[si].find(nd);
            if (it != jointsOfSkin[si].end() && arms[si] == target) { d.fpBone = target->bones[(size_t)it->second].name; break; }
        }
        Vector3 o(d.lookAt.offset[0], d.lookAt.offset[1], d.lookAt.offset[2]);
        VrmVec(fp0->find("firstPersonBoneOffset"), o);
        d.lookAt.present = true;
        // CONVENCION INTERNA del offset: el marco local del hueso de Whisk3D (el del glTF de un 0.x: el modelo mira a -Z).
        // Un 0.x guarda el offset en ejes de Unity (no lo convierte, ver UniVRM MigrateVector3): la Z va al reves.
        // Importar y exportar 0.x invierten la Z; un 1.0 ya viene en el marco del hueso (el exportador 1.0 envuelve todo en un
        // nodo raiz girado 180 grados, el marco local no cambia) y pasa tal cual. Asi no hace falta saber el origen (spec)
        d.lookAt.offset[0] = o.x; d.lookAt.offset[1] = o.y; d.lookAt.offset[2] = -o.z;
        d.lookAt.expression = fp0->getS("lookAtTypeName", "Bone") == "BlendShape";
        VrmReadRange(fp0->find("lookAtHorizontalInner"), d.lookAt.hIn);
        VrmReadRange(fp0->find("lookAtHorizontalOuter"), d.lookAt.hOut);
        VrmReadRange(fp0->find("lookAtVerticalDown"), d.lookAt.vDown);
        VrmReadRange(fp0->find("lookAtVerticalUp"), d.lookAt.vUp);
        const JVal* ma = fp0->find("meshAnnotations");
        if (ma && ma->t == JVal::ARR) for (size_t i = 0; i < ma->size(); i++) {
            const int mi = ma->arr[i].getI("mesh", -1);
            if (mi < 0 || mi >= (int)meshOfGltf.size()) continue;
            std::string t = ma->arr[i].getS("firstPersonFlag", "Auto");
            if (t == "Both") t = "both";
            else if (t == "ThirdPersonOnly") t = "thirdPersonOnly";
            else if (t == "FirstPersonOnly") t = "firstPersonOnly";
            else t = "auto";
            VrmAddMeshAnno(meshOfGltf[(size_t)mi], t, d);
        }
    }
    const JVal* la1 = v1 ? v1->find("lookAt") : NULL;
    if (la1 && la1->t == JVal::OBJ) {
        Vector3 o(d.lookAt.offset[0], d.lookAt.offset[1], d.lookAt.offset[2]);
        VrmVec(la1->find("offsetFromHeadBone"), o);
        d.lookAt.present = true;
        d.lookAt.offset[0] = o.x; d.lookAt.offset[1] = o.y; d.lookAt.offset[2] = o.z;
        d.lookAt.expression = la1->getS("type", "bone") == "expression";
        VrmReadRange(la1->find("rangeMapHorizontalInner"), d.lookAt.hIn);
        VrmReadRange(la1->find("rangeMapHorizontalOuter"), d.lookAt.hOut);
        VrmReadRange(la1->find("rangeMapVerticalDown"), d.lookAt.vDown);
        VrmReadRange(la1->find("rangeMapVerticalUp"), d.lookAt.vUp);
    }
    const JVal* fp1 = v1 ? v1->find("firstPerson") : NULL;
    const JVal* ma1 = fp1 ? fp1->find("meshAnnotations") : NULL;
    if (ma1 && ma1->t == JVal::ARR) for (size_t i = 0; i < ma1->size(); i++)
        VrmAddMeshAnno(VrmMeshOfNode(ma1->arr[i].getI("node", -1), nodeToObj), ma1->arr[i].getS("type", "auto"), d);
    // ---- expresiones ----
    if (vrm0) {
        const JVal* jmats = doc.arr("materials");
        const JVal* bsm = vrm0->find("blendShapeMaster");
        const JVal* gs = bsm ? bsm->find("blendShapeGroups") : NULL;
        if (gs && gs->t == JVal::ARR) for (size_t i = 0; i < gs->size(); i++) {
            W3dVrmExpr ex;
            ex.name = gs->arr[i].getS("name", "");
            ex.preset = gs->arr[i].getS("presetName", "unknown");
            ex.isBinary = gs->arr[i].getB("isBinary", false);
            const JVal* bs = gs->arr[i].find("binds");
            if (bs && bs->t == JVal::ARR) for (size_t k = 0; k < bs->size(); k++) {
                const int mi = bs->arr[k].getI("mesh", -1);
                const int idx = bs->arr[k].getI("index", -1);
                if (mi < 0 || mi >= (int)meshOfGltf.size() || !meshOfGltf[(size_t)mi]) continue;
                Mesh* m = meshOfGltf[(size_t)mi];
                if (idx < 0 || idx >= (int)m->shapeKeys.size()) continue;
                W3dVrmBind w; w.mesh = m->name; w.shape = m->shapeKeys[(size_t)idx].name;
                w.shapeIndex = idx; w.weight = (float)(bs->arr[k].getN("weight", 100.0) / 100.0);
                ex.binds.push_back(w);
            }
            VrmReadExpr0Materials(gs->arr[i], jmats, mats, ex);
            d.exprs.push_back(ex);
        }
    }
    if (v1) {
        const JVal* ex = v1->find("expressions");
        if (ex) { VrmAddExpr1(ex->find("preset"), true, nodeToObj, mats, d);
                  VrmAddExpr1(ex->find("custom"), false, nodeToObj, mats, d); }
    }
    if (!W3dVrmEmpty(d)) W3dVrmPut(target, d);
    w3dLogf("ImportGLTF: VRM humanoides=%d expresiones=%d meta0=%d meta1=%d miniatura=%d", (int)d.human.size(), (int)d.exprs.size(),
            (int)d.meta.fields0.size(), (int)d.meta.fields1.size(), (int)d.thumbnail.size());
}

static void CopyToRenderVertices(const Mesh& mesh,const std::vector<float>& source,int width,std::vector<float>& output) {
    if (source.empty()) return;
    output.resize((size_t)mesh.vertexSize*width,0);
    for (size_t v=0;v<mesh.vertCtrlPoint.size();++v) {
        int cp=mesh.vertCtrlPoint[v];
        if (cp<0 || ((size_t)cp+1)*width>source.size()) continue;
        std::copy(source.begin()+(size_t)cp*width,source.begin()+((size_t)cp+1)*width,output.begin()+v*width);
    }
}

static bool ImportScene(GltfDoc& doc, const std::string& filepath, bool forLibrary, const JVal* sceneDef,
                        std::map<int,std::string>& imgCache) {
    // ---- nodos: matriz LOCAL + GLOBAL (FK) ----
    const JVal* nodes = doc.arr("nodes");
    int nNodes = nodes ? (int)nodes->size() : 0;
    std::vector<bool> included(nNodes,sceneDef==NULL);
    std::set<int> usedSkins;
    if (sceneDef) {
        std::vector<int> pending;
        const JVal* roots=sceneDef->find("nodes");
        if (roots) for (const JVal& n:roots->arr) pending.push_back(n.intOr(-1));
        while (!pending.empty()) {
            int id=pending.back(); pending.pop_back();
            if (id<0 || id>=nNodes || included[id]) continue;
            included[id]=true;
            const JVal& node=nodes->arr[id];
            usedSkins.insert(node.getI("skin",-1));
            const JVal* children=node.find("children");
            if (children) for (const JVal& child:children->arr) pending.push_back(child.intOr(-1));
        }
        if (std::find(included.begin(),included.end(),true)==included.end()) return true;
    }
    std::vector<Matrix4> localM(nNodes), globalM(nNodes);
    std::vector<int> parentNode(nNodes, -1);
    for (int i = 0; i < nNodes; i++) {
        const JVal& n = nodes->arr[i];
        Matrix4 L; L.Identity();
        const JVal* mtx = n.find("matrix");
        if (mtx && mtx->t == JVal::ARR && mtx->size() == 16) { for (int k = 0; k < 16; k++) L.m[k] = (float)mtx->arr[k].numOr(0); }
        else {
            Vector3 T(0,0,0), S(1,1,1); Matrix4 R; R.Identity();
            const JVal* tr = n.find("translation"); if (tr && tr->size() == 3) T = Vector3((float)tr->arr[0].numOr(0), (float)tr->arr[1].numOr(0), (float)tr->arr[2].numOr(0));
            const JVal* sc = n.find("scale");       if (sc && sc->size() == 3) S = Vector3((float)sc->arr[0].numOr(1), (float)sc->arr[1].numOr(1), (float)sc->arr[2].numOr(1));
            const JVal* ro = n.find("rotation");    if (ro && ro->size() == 4) R = QuatMat((float)ro->arr[0].numOr(0), (float)ro->arr[1].numOr(0), (float)ro->arr[2].numOr(0), (float)ro->arr[3].numOr(1));
            L = MatTransL(T) * R * MatScaleL(S);
        }
        localM[i] = L;
        const JVal* kids = n.find("children");
        if (kids && kids->t == JVal::ARR) for (size_t c = 0; c < kids->size(); c++) { int ci = kids->arr[c].intOr(-1); if (ci >= 0 && ci < nNodes) parentNode[ci] = i; }
    }
    // (un archivo con un CICLO en los children -A hijo de B y B de A- colgaba las vueltas por la cadena de padres: se
    //  corta el enlace que lo cierra)
    for (int i = 0; i < nNodes; i++) {
        int p = parentNode[i], steps = 0;
        while (p >= 0 && p != i && steps++ < nNodes) p = parentNode[p];
        if (p == i || steps > nNodes) parentNode[i] = -1;
    }
    // GLOBAL por FK, sin recursion (una cadena de miles de nodos agotaba la pila de la PSP): cada nodo junta su cadena de
    // padres hasta uno ya resuelto y la resuelve de arriba para abajo
    { std::vector<char> done(nNodes, 0);
      std::vector<int> chain;
      for (int i = 0; i < nNodes; i++) {
          chain.clear();
          for (int k = i; k >= 0 && !done[k]; k = parentNode[k]) chain.push_back(k);
          for (size_t c = chain.size(); c-- > 0;) {
              const int k = chain[c], pa = parentNode[k];
              globalM[k] = (pa >= 0) ? globalM[pa] * localM[k] : localM[k];
              done[k] = 1;
          }
      }
    }

    Object* collection = CollectionActive;
    std::string baseName = ExtractBaseName(filepath);

    // ---- las pieles -> un Armature POR PIEL ----
    //  Antes solo la primera: en un glTF con varios personajes (la escena de Marte de Bongo Cat: el gato y tres aliens
    //  bailando, cada uno con su armature de Blender) los demas quedaban sin esqueleto, en la pose de reposo, y sus
    //  canales de animacion se perdian
    const JVal* skins = doc.arr("skins");
    const size_t nSkins = (skins && skins->t == JVal::ARR) ? skins->size() : 0;
    const JVal* anims = doc.arr("animations");
    const JVal* asset = doc.root.find("asset");
    const bool blockbench = asset && asset->getS("generator","").find("Blockbench") != std::string::npos;
    // A prefab needs its own animation owner. Keep bone-only imports on the skeleton path.
    Object* clipOwner = NULL;
    if (forLibrary && anims && anims->size()) {
        std::set<int> joints;
        for (size_t i=0; i<nSkins; ++i) {
            const JVal* jointList=skins->arr[i].find("joints");
            if (jointList) for (size_t j=0;j<jointList->size();++j) joints.insert(jointList->arr[j].intOr(-1));
        }
        for (size_t i=0; i<anims->size() && !clipOwner; ++i) {
            const JVal* channels=anims->arr[i].find("channels");
            if (!channels) continue;
            for (size_t j=0;j<channels->size();++j) {
                const JVal* target=channels->arr[j].find("target");
                if (!target) continue;
                const int node=target->getI("node",-1);
                const std::string path=target->getS("path","");
                if (node<0 || node>=nNodes || joints.count(node) ||
                    (path!="translation" && path!="rotation" && path!="scale")) continue;
                clipOwner=new Empty(collection);
                clipOwner->SetNameObj(baseName);
                collection=clipOwner;
                break;
            }
        }
    }
    std::vector<Armature*> arms(nSkins, (Armature*)NULL);      // el de cada piel (NULL: una piel sin joints)
    std::vector< std::map<int, int> > jointsOfSkin(nSkins);    // por piel: nodo glTF -> indice de hueso
    std::map<int, int> skinOfJoint;                            // nodo glTF -> su piel (la primera que lo nombra)
    // VERTICES EN EL ESPACIO DEL MUNDO: en un glTF/VRM de UniGLTF los vertices estan en el espacio LOCAL del nodo de la malla y
    // las inverseBindMatrices traen la matriz de ese nodo (M = jointMundo * IBM, igual para todos los huesos). El skinning lo
    // compensa, pero el Edit Mode / weight paint mostraban los vertices CRUDOS: la malla quedaba a 1,15 m del esqueleto
    // (mega-angel; el frog tiene el nodo en el origen y no lo notaba). Se hornea M en los vertices y se la saca de las IBM.
    std::vector<Matrix4> skinBakeM(nSkins); std::vector<char> skinBake(nSkins, 0);
    // VRM: sus huesos tienen rotacion identidad (+Y mundial) -> la punta por +Y los deja TODOS verticales. Se orientan al hijo.
    bool vrmFile = false; { const JVal* rx = doc.root.find("extensions"); vrmFile = rx && (rx->find("VRM") || rx->find("VRMC_vrm")); }
    for (size_t si = 0; si < nSkins; si++) {
        if (sceneDef && !usedSkins.count((int)si)) continue;
        Armature*& arm = arms[si];
        std::map<int, int>& jointOfNode = jointsOfSkin[si];
        const JVal& sk = skins->arr[si];
        const JVal* joints = sk.find("joints");
        int nJoints = (joints && joints->t == JVal::ARR) ? (int)joints->size() : 0;
        if (nJoints > 0) {
            std::vector<int> jointNode(nJoints);
            for (int j = 0; j < nJoints; j++) {
                int nd = joints->arr[j].intOr(-1);
                if (nd >= nNodes) nd = -1;   // (un nodo que no existe: parentNode[nd] / globalM[nd] leian afuera)
                jointNode[j] = nd; jointOfNode[nd] = j;
            }
            std::vector<Matrix4> ibm; { int ibmAcc = sk.getI("inverseBindMatrices", -1); if (ibmAcc >= 0) doc.readMats(ibmAcc, ibm); }

            // HUESOS QUE NO PESAN: un nodo ANCESTRO de algun joint que tiene canales de animacion tambien es hueso
            // (va DESPUES de los joints: los indices de JOINTS_0 de los vertices no cambian; no pesa en ningun
            // vertice). Antes sus canales se descartaban y solo su transform de REPOSO entraba horneado en el hijo:
            // en un rig Biped de 3ds Max exportado de Unity (Bip001 = el padre de la pelvis, el que lleva la postura
            // del cuerpo, y los padres de las armas no pesan) la pelvis quedaba en reposo y las piernas torcidas
            // (encontrado con Layla de Mobile Legends: quieta, un pie apoyado y el otro levantado). Un intermedio
            // SIN animacion sigue horneado en el reposo / el prefijo del hijo, como antes.
            {
                std::set<int> animated;
                const JVal* janims = doc.arr("animations");
                if (janims) for (size_t ai = 0; ai < janims->size(); ai++) {
                    const JVal* chs = janims->arr[ai].find("channels");
                    if (chs) for (size_t c = 0; c < chs->size(); c++) {
                        const JVal* tg = chs->arr[c].find("target"); if (!tg) continue;
                        std::string pa = tg->getS("path", "");
                        if (pa == "translation" || pa == "rotation" || pa == "scale") animated.insert(tg->getI("node", -1));
                    }
                }
                std::set<int> ancestors;
                for (int j = 0; j < nJoints; j++) {
                    int p = (jointNode[j] >= 0 && jointNode[j] < nNodes) ? parentNode[jointNode[j]] : -1;
                    int guard = 0;
                    while (p >= 0 && guard++ < nNodes) { ancestors.insert(p); p = parentNode[p]; }
                }
                for (std::set<int>::iterator it = ancestors.begin(); it != ancestors.end(); ++it)
                    if (animated.count(*it) && !jointOfNode.count(*it)) {
                        jointOfNode[*it] = (int)jointNode.size();
                        jointNode.push_back(*it);
                    }
            }
            const int nBones = (int)jointNode.size();

            arm = new Armature(collection, Vector3(0, 0, 0));
            // el NOMBRE del armature: el de la piel, o el del nodo que cuelga los huesos (el objeto armature de
            // Blender, que no es hueso); si no hay ninguno, "<archivo>_rig" como antes
            { std::string nArm = sk.getS("name", "");
              if (nArm.empty() && jointNode[0] >= 0 && parentNode[jointNode[0]] >= 0 && !jointOfNode.count(parentNode[jointNode[0]]))
                  nArm = nodes->arr[parentNode[jointNode[0]]].getS("name", "");
              arm->SetNameObj(nArm.empty() ? baseName + "_rig" : nArm); } // nombre UNICO
            arm->skinGltf = true;
            arm->bones.resize(nBones);
            Matrix4 Mb; bool bake = false;
            if (!ibm.empty() && jointNode[0] >= 0) {
                const Matrix4 M0 = globalM[jointNode[0]] * ibm[0]; float dev = 0.0f, idev = 0.0f;
                for (int j = 0; j < nJoints && j < (int)ibm.size(); j++) if (jointNode[j] >= 0) {
                    const Matrix4 Mj = globalM[jointNode[j]] * ibm[j];
                    for (int k = 0; k < 16; k++) { const float d = fabsf(Mj.m[k] - M0.m[k]); if (d > dev) dev = d; }
                }
                for (int k = 0; k < 16; k++) { const float d = fabsf(M0.m[k] - ((k % 5 == 0) ? 1.0f : 0.0f)); if (d > idev) idev = d; }
                if (dev < 1e-3f && idev > 1e-4f) { Mb = M0; bake = true; skinBakeM[si] = M0; skinBake[si] = 1;
                    w3dLogf("ImportGLTF: piel %d: los vertices estaban en el espacio del nodo de la malla (desplazamiento %.3f, %.3f, %.3f): se llevan al mundo", (int)si, M0.m[12], M0.m[13], M0.m[14]); }
            }
            const Matrix4 MbInv = bake ? Mb.Inverse() : Matrix4();
            for (int j = 0; j < nBones; j++) {
                int nd = jointNode[j];
                W3dBone& b = arm->bones[j];
                b.name = (nd >= 0 && nd < nNodes) ? nodes->arr[nd].getS("name", "bone") : std::string("bone");
                // padre = hueso ancestro mas cercano
                int bp = -1; { int p = (nd >= 0) ? parentNode[nd] : -1; while (p >= 0) { std::map<int,int>::iterator it = jointOfNode.find(p); if (it != jointOfNode.end()) { bp = it->second; break; } p = parentNode[p]; } }
                b.parent = bp;
                // restLocal = relativo al hueso-padre (para el root incluye el prefijo de ancestros no-hueso = matriz Z-up)
                Matrix4 gj = (nd >= 0) ? globalM[nd] : Matrix4();
                Matrix4 restLocal = (bp >= 0) ? (globalM[jointNode[bp]].Inverse() * gj) : gj;
                DecomposeTRS(restLocal, b.restT, b.restR, b.restS);
                b.poseT=b.restT; b.poseR=b.restR; b.poseS=b.restS;
                b.preRot = Vector3(0,0,0); b.postRot = Vector3(0,0,0);
                b.rotPivot = Vector3(0,0,0); b.rotOffset = Vector3(0,0,0); b.sclPivot = Vector3(0,0,0); b.sclOffset = Vector3(0,0,0);
                b.rotOrder = 0; b.hasRest = true; b.hasSkin = true;
                b.bind = gj; b.head = MatTransVec(gj); b.tail = b.head;
                b.skinInvBind = (j < (int)ibm.size()) ? (bake ? ibm[j] * MbInv : ibm[j]) : gj.Inverse();
                b.skinA = b.skinInvBind;
            }
            // la PUNTA de cada hueso (glTF no la guarda): por su +Y -la convencion de Blender y de los exportadores-
            // con el largo hasta la cabeza de su primer hijo; una hoja hereda el largo del padre y una raiz suelta
            // (los huesos de deformacion de un rig de Blender no tienen padre) una decima del esqueleto. Antes la
            // punta era la cabeza: el motor la inventaba 5 unidades hacia +Z y el marco de sus constraints salia mal.
            {
                std::vector<float> len(nBones, -1.0f);
                for (int j = 0; j < nBones; j++)
                    for (int k = 0; k < nBones; k++) if (arm->bones[k].parent == j) {
                        len[j] = (arm->bones[k].head - arm->bones[j].head).Length(); break; }
                Vector3 mn = arm->bones[0].head, mx = mn;
                for (int j = 1; j < nBones; j++) { const Vector3& h = arm->bones[j].head;
                    if (h.x < mn.x) mn.x = h.x; if (h.y < mn.y) mn.y = h.y; if (h.z < mn.z) mn.z = h.z;
                    if (h.x > mx.x) mx.x = h.x; if (h.y > mx.y) mx.y = h.y; if (h.z > mx.z) mx.z = h.z; }
                float def = 0.1f * (mx - mn).Length();
                if (def < 1e-6f) def = 0.1f;
                for (int j = 0; j < nBones; j++) if (len[j] < 1e-6f) {
                    float L = -1.0f; int p = arm->bones[j].parent, guard = 0;
                    while (p >= 0 && p < nBones && L < 1e-6f && guard++ < nBones) { L = len[p]; p = arm->bones[p].parent; }
                    len[j] = (L > 1e-6f) ? L : def;
                }
                for (int j = 0; j < nBones; j++) {
                    W3dBone& b = arm->bones[j];
                    const Vector3 y(b.bind.m[4], b.bind.m[5], b.bind.m[6]);
                    const float ly = y.Length();
                    b.tail = (ly > 1e-8f) ? b.head + y * (len[j] / ly) : b.head + Vector3(0, len[j], 0);
                    if (vrmFile) {   // como el importador de VRM de Blender: la punta va a la cabeza del hijo que sigue la direccion del hueso
                        Vector3 ref = (b.parent >= 0) ? (b.head - arm->bones[(size_t)b.parent].head) : Vector3(0, 0, 0);
                        const bool hasRef = ref.LengthSq() > 1e-12f; if (hasRef) ref = ref.Normalized(); else ref = (ly > 1e-8f) ? y * (1.0f / ly) : Vector3(0, 1, 0);
                        int best = -1; float bd = -2.0f;
                        for (int k = 0; k < nBones; k++) if (arm->bones[(size_t)k].parent == j) {
                            const Vector3 d = arm->bones[(size_t)k].head - b.head; const float L = d.Length(); if (L < 1e-5f) continue;
                            const float dt = d.Dot(ref) / L; if (dt > bd) { bd = dt; best = k; }
                        }
                        if (best >= 0) b.tail = arm->bones[(size_t)best].head;
                        else if (hasRef) b.tail = b.head + ref * len[j];   // hoja: sigue la direccion del padre
                    }
                }
            }
            PrepareSkin(arm); // en el path glTF: skinMatrix = worldFK * inverseBindMatrix
            for (int j = 0; j < nBones; j++) { arm->bones[j].poseHead = arm->bones[j].head; arm->bones[j].poseTail = arm->bones[j].tail; }
            if (nBones > nJoints) w3dLogf("ImportGLTF: %d hueso(s) animado(s) que no pesan en la piel", nBones - nJoints);
        }
        for (std::map<int, int>::iterator it = jointOfNode.begin(); it != jointOfNode.end(); ++it)
            if (!skinOfJoint.count(it->first)) skinOfJoint[it->first] = (int)si;
    }

    ImportVrmSprings(doc, nodes, arms, jointsOfSkin, globalM, nNodes);   // VRM 0.x / 1.0: pelo y ropa

    // ---- animaciones -> clips ----
    for (size_t si = 0; si < arms.size() && anims; si++) {
        // (cada piel con SU armature: una animacion que mueve huesos de dos pieles da un clip en cada una)
        Armature* arm = arms[si];
        if (!arm) continue;
        std::map<int, int>& jointOfNode = jointsOfSkin[si];
        for (size_t ai = 0; ai < anims->size(); ai++) {
            const JVal& an = anims->arr[ai];
            const JVal* chans = an.find("channels"); const JVal* samps = an.find("samplers");
            if (!chans || !samps) continue;
            // una animacion que NO toca ningun hueso (la de la camara, la de un objeto: Blender exporta una por accion)
            // no es un clip del esqueleto: antes entraba igual, como un clip VACIO por cada una
            { bool tocaHueso = false;
              for (size_t c = 0; c < chans->size() && !tocaHueso; c++) { const JVal* tg = chans->arr[c].find("target");
                  if (tg && jointOfNode.count(tg->getI("node", -1))) tocaHueso = true; }
              if (!tocaHueso) continue; }
            SkeletalAnimation* clip = new SkeletalAnimation(an.getS("name", "Animation"));
            float tMax;
            const int fps=ClipTiming(doc,an,*samps,blockbench,tMax);
            clip->FrameRate = fps; clip->startFrame = 1; clip->endFrame = (int)(tMax * fps + 0.5f) + 1;

            for (size_t c = 0; c < chans->size(); c++) {
                const JVal& ch = chans->arr[c];
                const JVal* tgt = ch.find("target"); if (!tgt) continue;
                int nd = tgt->getI("node", -1); std::string path = tgt->getS("path", "");
                std::map<int,int>::iterator jit = jointOfNode.find(nd);
                if (jit == jointOfNode.end()) continue; // canal a un nodo que no es hueso (ej: morph) -> ignorar
                int bone = jit->second;
                int prop = (path == "translation") ? AnimPosition : (path == "rotation") ? AnimRotation : (path == "scale") ? AnimScale : -1;
                if (prop < 0) continue;
                int sampIdx = ch.getI("sampler", -1); if (sampIdx < 0 || sampIdx >= (int)samps->size()) continue;
                const JVal& sm = samps->arr[sampIdx];
                std::vector<float> times; int tc = 0, tnc = 0; if (!doc.readFloats(sm.getI("input", -1), times, tc, tnc)) continue;
                std::vector<float> vals; int vc = 0, vnc = 0; if (!doc.readFloats(sm.getI("output", -1), vals, vc, vnc)) continue;
                std::string interp = sm.getS("interpolation", "LINEAR");
                if (interp=="CUBICSPLINE" && prop==AnimRotation) {
                    if (!SampleCubicRotation(fps,times,vals)) continue;
                    tc=(int)times.size(); interp="LINEAR";
                }
                int stepV = (interp == "CUBICSPLINE") ? 3 : 1; // CUBICSPLINE: [inTangent, value, outTangent] -> tomamos value
                int voff  = (interp == "CUBICSPLINE") ? 1 : 0;
                // la salida puede venir MAS CORTA que la entrada (archivo roto):
                // clampear tc para no indexar vals[] fuera de rango
                { size_t comps = (prop == AnimRotation) ? 4u : 3u;
                  size_t groups = vals.size() / comps;
                  size_t maxTc = (groups > (size_t)voff) ? ((groups - 1 - voff) / stepV + 1) : 0;
                  if ((size_t)tc > maxTc) tc = (int)maxTc; }
                // prefijo de ancestros no-hueso (root joint): bakea la matriz Z-up en los keyframes
                Matrix4 prefix; prefix.Identity();
                { int npd = (nd >= 0) ? parentNode[nd] : -1;
                  int bpNode = -1; // node del hueso-padre (lo busca el if de abajo)
                  if (arm->bones[bone].parent >= 0) { // buscar el node del hueso-padre
                      for (std::map<int,int>::iterator it = jointOfNode.begin(); it != jointOfNode.end(); ++it) if (it->second == arm->bones[bone].parent) { bpNode = it->first; break; } }
                  if (npd != bpNode) { Matrix4 gNp = (npd >= 0) ? globalM[npd] : Matrix4(); Matrix4 gBp = (bpNode >= 0) ? globalM[bpNode] : Matrix4(); prefix = gBp.Inverse() * gNp; }
                }
                bool hasPrefix = false; for (int k = 0; k < 16; k++) { float id = (k % 5 == 0) ? 1.0f : 0.0f; if (fabsf(prefix.m[k] - id) > 1e-5f) { hasPrefix = true; break; } }
                float psp = 1.0f; if (hasPrefix) { psp = sqrtf(prefix.m[0]*prefix.m[0] + prefix.m[1]*prefix.m[1] + prefix.m[2]*prefix.m[2]); if (psp < 1e-6f) psp = 1.0f; }

                BoneTrack& tr = clip->TrackOf(bone);
                // Los samplers de glTF traen los 3 componentes JUNTOS por key. Se arma primero la lista de valores
                // (y para la rotacion se corrige la continuidad euler, que NECESITA los 3 juntos) y recien despues se
                // reparten en las 3 CURVAS independientes (una por componente).
                std::vector<int> kfr((size_t)tc); std::vector<Vector3> kv((size_t)tc);
                for (int k = 0; k < tc; k++) {
                    kfr[k] = (int)(times[k] * fps + 0.5f) + 1;
                    if (prop == AnimRotation) {
                        size_t o = ((size_t)k * stepV + voff) * 4;
                        Matrix4 Rm = QuatMat(vals[o], vals[o+1], vals[o+2], vals[o+3]);
                        if (hasPrefix) {
                            Rm = prefix * Rm;
                            // SIN LA ESCALA del prefijo (esa va en la pista de escala, por psp): SkelMatrixToEulerFBX lee el
                            // seno de Y directo de la matriz y con la escala adentro salia achicado. Los aliens de Marte
                            // (armature a escala 0.22) tenian la Y de la cadera en 7.5 grados en vez de 37: al agacharse o
                            // girar, el cuerpo entero quedaba torcido hasta 70 grados
                            for (int c = 0; c < 3; c++) {
                                const float l = sqrtf(Rm.m[c*4]*Rm.m[c*4] + Rm.m[c*4+1]*Rm.m[c*4+1] + Rm.m[c*4+2]*Rm.m[c*4+2]);
                                if (l > 1e-8f) { Rm.m[c*4] /= l; Rm.m[c*4+1] /= l; Rm.m[c*4+2] /= l; }
                            }
                        }
                        kv[k] = SkelMatrixToEulerFBX(Rm, 0);
                    } else {
                        size_t o = ((size_t)k * stepV + voff) * 3;
                        Vector3 v(vals[o], vals[o+1], vals[o+2]);
                        if (hasPrefix) { if (prop == AnimPosition) v = MatXform(prefix, v); else v = v * psp; }
                        kv[k] = v;
                    }
                }
                // EULER CONTINUO (rotacion): cada keyframe se saco del cuaternion por separado, asi que puede (a) SALTAR
                // 360 al cruzar +-180, y (b) FLIPEAR de representacion cerca del gimbal (y~+-90) -> la interpolacion lineal
                // gira por el lado largo o pega un tiron (el "hombro rotado de mas"). Se elige, por keyframe, la euler mas
                // CONTINUA con la anterior: se prueba la representacion alterna (x+180,180-y,z+180) -MISMA rotacion, se
                // verifica por matriz- y se destuerce cada componente a <180 del anterior; gana la que menos se aleja.
                if (prop == AnimRotation) for (size_t k = 1; k < kv.size(); k++) {
                    float px = kv[k-1].x, py = kv[k-1].y, pz = kv[k-1].z;
                    float ax = kv[k].x, ay = kv[k].y, az = kv[k].z;                       // candidato A: tal cual
                    float bx = kv[k].x + 180.0f, by = 180.0f - kv[k].y, bz = kv[k].z + 180.0f; // B: flip de gimbal
                    #define UNW(v, ref) do { while ((v)-(ref) > 180.0f) (v)-=360.0f; while ((v)-(ref) < -180.0f) (v)+=360.0f; } while(0)
                    UNW(ax,px); UNW(ay,py); UNW(az,pz); UNW(bx,px); UNW(by,py); UNW(bz,pz);
                    #undef UNW
                    float dA = fabsf(ax-px)+fabsf(ay-py)+fabsf(az-pz);
                    float dB = fabsf(bx-px)+fabsf(by-py)+fabsf(bz-pz);
                    bool useB = false;
                    if (dB < dA) { // el flip es mas continuo: aceptarlo SOLO si es la misma rotacion (guarda de seguridad)
                        Matrix4 MA = SkelMatRotEuler(Vector3(ax,ay,az), 0), MB = SkelMatRotEuler(Vector3(bx,by,bz), 0);
                        float diff = 0; for (int q = 0; q < 16; q++){ float d = MA.m[q]-MB.m[q]; diff += d*d; }
                        useB = (diff < 0.001f);
                    }
                    if (useB) kv[k] = Vector3(bx,by,bz); else kv[k] = Vector3(ax,ay,az);
                }
                // repartir en las 3 curvas. OJO: PropertyOf puede CREAR la propiedad (realloc del vector) -> se
                // resuelve una por bloque y se usa dentro del bloque (nunca dos referencias vivas a la vez).
                for (int axis=0;axis<3;++axis) {
                    AnimProperty& curve=tr.PropertyOf(prop,axis);
                    ImportCurve(curve,kfr,kv,axis,interp);
                    if (interp=="CUBICSPLINE") {
                        Matrix4 basis=prefix; basis.m[12]=basis.m[13]=basis.m[14]=0;
                        if (prop==AnimScale) { basis.Identity(); basis.m[0]=basis.m[5]=basis.m[10]=psp; }
                        ImportHermiteHandles(curve,axis,fps,times,vals,basis);
                    }
                }
            }
            arm->animations.push_back(clip);
        }
        // el TAMANO del esqueleto que grabo cada clip (el retarget "rotaciones" de otro personaje con la misma
        // jerarquia lo escala contra este; ver W3dArmatureRestSize)
        { const float size = W3dArmatureRestSize(arm);
          for (size_t ci = 0; ci < arm->animations.size(); ci++) if (arm->animations[ci]) arm->animations[ci]->heightRest = size; }
        if (!arm->animations.empty()) arm->activeAnim = 0;
        w3dLogf("ImportGLTF: %d animacion(es)", (int)arm->animations.size());
    }

    // ---- materiales ----
    const JVal* meshes=doc.arr("meshes");
    std::set<int> coloredMaterials;
    if (meshes) for (size_t i=0;i<meshes->size();++i) {
        const JVal* primitives=meshes->arr[i].find("primitives");
        if (!primitives) continue;
        for (size_t j=0;j<primitives->size();++j) {
            const JVal& p=primitives->arr[j];
            const JVal* attrs=p.find("attributes");
            if (attrs && attrs->has("COLOR_0")) coloredMaterials.insert(p.getI("material",-1));
        }
    }
    std::vector<Material*> mats;
    const JVal* jmats = doc.arr("materials");

    std::string mtoonShader;               // la ruta del shader MToon (se deja en disco la primera vez que un material lo pide)
    if (jmats) for (size_t i = 0; i < jmats->size(); i++) {
        const JVal& jm = jmats->arr[i];
        const std::string nameMat = jm.getS("name", "mat");
        // El material del glTF se lee PRIMERO a un temporal que NO se registra (el flag de
        // "material por defecto" del ctor saltea el alta en Materials y el uniquificado), para
        // poder DECIDIR si hay que crear uno o alcanza con reusar el homonimo que ya existe.
        Material tmp(nameMat, true, coloredMaterials.count((int)i)!=0);
        if (jm.find("extensions") && jm.find("extensions")->has("KHR_materials_unlit")) tmp.lighting=false;
        std::string texPath;
        bool inactiveBase = false;
        const JVal* ex = jm.find("extras");
        // ¿lo escribio Whisk3D? (trae sus extras w3d_*): sus colores ya son de PANTALLA y sus numeros de brillo van
        // en los extras -> se leen tal cual (el ida y vuelta queda exacto). Lo de cualquier otro programa es lineal.
        bool deWhisk = false;
        if (ex && ex->t == JVal::OBJ) for (size_t q = 0; q < ex->members.size() && !deWhisk; q++)
            if (ex->members[q].first.compare(0, 4, "w3d_") == 0) deWhisk = true;
        // Los archivos nuevos de Whisk3D incluyen los mapas originales en
        // extras. Evitar extraer y cargar también sus copias PBR combinadas.
        const bool originalMR = ex && ex->has("w3d_roughness") && ex->has("w3d_metallic");
        const bool originalEmission = ex && ex->has("w3d_emission");
        float metal = 1.0f, rough = 1.0f;   // (los defaults de glTF: sin factor, metalico y rugoso)
        const JVal* pbr = jm.find("pbrMetallicRoughness");
        if (pbr) { const JVal* bc = pbr->find("baseColorFactor");
            if (bc && bc->size() == 4) for (int k = 0; k < 4; k++) {
                const float v = (float)bc->arr[k].numOr(1);
                tmp.diffuse[k] = (k < 3 && (!deWhisk || ex->getB("w3d_linearFactors", false))) ? LinASrgb(v) : v;
            }
            const JVal* bct = pbr->find("baseColorTexture");
            texPath = RutaTextura(doc, bct, baseName, imgCache);   // (tambien las EMBEBIDAS de un .glb)
            if (bct) {
                int code=ReadSampler(doc,bct); tmp.mapSampling[W3D_MAP_BASE]=code;
                if (code) { tmp.filtered=W3dSampling::Mag(code)==9729;
                    tmp.repeat=W3dSampling::S(code)!=33071 || W3dSampling::T(code)!=33071; }
                tmp.uvMap[W3D_MAP_BASE] = bct->getI("texCoord", 0);
            }
            metal = (float)pbr->getN("metallicFactor", 1.0);
            rough = (float)pbr->getN("roughnessFactor", 1.0);
            // METALICO / RUGOSIDAD CON TEXTURA: glTF los empaqueta en UNA imagen (G = rugosidad, B = metalico) y los
            // multiplica por su factor; los mapas de Whisk3D leen el R de SU textura -> una copia por canal
            const JVal* mrt = pbr->find("metallicRoughnessTexture");
            tmp.mapSampling[W3D_MAP_ROUGHNESS]=tmp.mapSampling[W3D_MAP_METALLIC]=ReadSampler(doc,mrt);
            const std::string mr = originalMR ? std::string() : RutaTextura(doc, mrt, baseName, imgCache);
            if (!mr.empty()) {
                const int uvk = mrt->getI("texCoord", 0);
                const float fr[3] = { rough, rough, rough }, fm[3] = { metal, metal, metal };
                Texture* tr = TextureTake(CopiaCanal(mr, 1, fr, "rugosidad"));
                Texture* tm = TextureTake(CopiaCanal(mr, 2, fm, "metalico"));
                if (tr) { tmp.mapTex[W3D_MAP_ROUGHNESS] = tr; tmp.mapWithTexture[W3D_MAP_ROUGHNESS] = true; tmp.uvMap[W3D_MAP_ROUGHNESS] = uvk; }
                if (tm) { tmp.mapTex[W3D_MAP_METALLIC] = tm; tmp.mapWithTexture[W3D_MAP_METALLIC] = true; tmp.uvMap[W3D_MAP_METALLIC] = uvk; }
            }
        }
        if (!deWhisk) { tmp.rtMetallic = metal; tmp.rtRoughness = rough; }   // (el brillo de GL sale de estos dos)
        for (int n=0; n<2; ++n) {
            const int slot=n ? W3D_MAP_OCCLUSION : W3D_MAP_NORMAL;
            const JVal* info=jm.find(n ? "occlusionTexture" : "normalTexture");
            if (!info) continue;
            tmp.mapSampling[slot]=ReadSampler(doc,info);
            tmp.uvMap[slot]=info->getI("texCoord",0);
            if (n) tmp.occlusionStrength=(float)info->getN("strength",1);
            else tmp.normalScale=(float)info->getN("scale",1);
            std::string path=RutaTextura(doc,info,baseName,imgCache);
            if (path.empty()) continue;
            Texture* texture=TextureTake(path);
            *tmp.MapSlot(slot)=texture;
            if (texture) tmp.perPixel=true;
            if (n) tmp.mapWithTexture[slot]=texture!=NULL;
            else tmp.normalMap=texture!=NULL;
        }
        // EMISION: emissiveFactor * KHR_materials_emissive_strength; con textura, el mapa de emision (su RGB ya
        // multiplicado por el factor: el mapa reemplaza al numero) y el numero queda para el pipeline fijo, que no
        // lee mapas y MODULA la emision con la textura base
        { float ef[3] = { 0, 0, 0 };
          const JVal* jef = jm.find("emissiveFactor");
          if (jef && jef->size() == 3) for (int k = 0; k < 3; k++) ef[k] = (float)jef->arr[k].numOr(0);
          float fuerza = 1.0f;
          const JVal* jext = jm.find("extensions");
          const JVal* jes = jext ? jext->find("KHR_materials_emissive_strength") : NULL;
          if (jes) fuerza = (float)jes->getN("emissiveStrength", 1.0);
          for (int k = 0; k < 3; k++) ef[k] *= fuerza;
          for (int k = 0; k < 3; k++) { const float v = ef[k] > 1.0f ? 1.0f : ef[k]; tmp.emission[k] = deWhisk ? v : LinASrgb(v); }
          const JVal* et = jm.find("emissiveTexture");
          tmp.mapSampling[W3D_MAP_EMISSION]=ReadSampler(doc,et);
          const std::string ep = originalEmission ? std::string() : RutaTextura(doc, et, baseName, imgCache);
          if (!ep.empty() && (ef[0] > 0.0f || ef[1] > 0.0f || ef[2] > 0.0f)) {
              const bool uno = ef[0] > 0.999f && ef[0] < 1.001f && ef[1] > 0.999f && ef[1] < 1.001f && ef[2] > 0.999f && ef[2] < 1.001f;
              Texture* t = TextureTake(uno ? ep : CopiaCanal(ep, -1, ef, "emision"));
              if (t) { tmp.mapTex[W3D_MAP_EMISSION] = t; tmp.mapWithTexture[W3D_MAP_EMISSION] = true;
                       tmp.uvMap[W3D_MAP_EMISSION] = et->getI("texCoord", 0); }
          }
          // TRANSMISION / IOR (vidrio en el trazado de rayos)
          const JVal* jtr = jext ? jext->find("KHR_materials_transmission") : NULL;
          if (jtr) {
              tmp.transmission=(float)jtr->getN("transmissionFactor",0);
              const JVal* info=jtr->find("transmissionTexture");
              const std::string path=RutaTextura(doc,info,baseName,imgCache);
              if (info && !path.empty()) {
                  float factor[3]={tmp.transmission,tmp.transmission,tmp.transmission};
                  Texture* texture=TextureTake(tmp.transmission==1 ? path : CopiaCanal(path,0,factor,"transmision"));
                  if (texture) {
                      tmp.mapTex[W3D_MAP_TRANSMISSION]=texture;
                      tmp.mapWithTexture[W3D_MAP_TRANSMISSION]=true;
                      tmp.mapSampling[W3D_MAP_TRANSMISSION]=ReadSampler(doc,info);
                      tmp.uvMap[W3D_MAP_TRANSMISSION]=info->getI("texCoord",0);
                  }
              }
          }
          const JVal* jior = jext ? jext->find("KHR_materials_ior") : NULL;
          if (jior) tmp.ior = (float)jior->getN("ior", 1.5);
          else if (jtr) tmp.ior = 1.5f;   // (el default de glTF)
        }
        // doubleSided (estandar) -> culling. Default glTF: doubleSided=false -> culling ON.
        tmp.culling = !jm.getB("doubleSided", false);
        // alphaMode MASK (estandar): recorte por alfa con alphaCutoff (default 0.5 en glTF), sin blend
        if (std::string(jm.getS("alphaMode", "OPAQUE")) == "MASK") { tmp.alphaTest = (float)jm.getN("alphaCutoff", 0.5); tmp.transparent = false; }
        // alphaMode BLEND: transparencia de verdad (antes se dibujaba opaco)
        else if (std::string(jm.getS("alphaMode", "OPAQUE")) == "BLEND") tmp.transparent = true;
        // extras: los flags de Whisk3D (round-trip exacto). Si no estan (glTF de otro programa), quedan los defaults.
        if (ex) {
            tmp.lighting    = ex->getB("w3d_lighting",    tmp.lighting);
            tmp.culling     = ex->getB("w3d_culling",     tmp.culling);
            tmp.textureOn   = ex->getB("w3d_textureOn",   tmp.textureOn);
            tmp.filtered    = ex->getB("w3d_filtered",    tmp.filtered);
            tmp.repeat      = ex->getB("w3d_repeat",      tmp.repeat);
            tmp.transparent = ex->getB("w3d_transparent", tmp.transparent);
            tmp.alphaTest   = (float)ex->getN("w3d_alphaCut", tmp.alphaTest);
            tmp.depth_test  = ex->getB("w3d_depthTest",   tmp.depth_test);
            tmp.vertexColor = ex->getB("w3d_vertexColor", tmp.vertexColor);
            tmp.chrome      = ex->getB("w3d_chrome",      tmp.chrome);
            tmp.normalMap   = ex->getB("w3d_normalMap",   tmp.normalMap);
            tmp.reflectMode = ex->getI("w3d_reflectMode", tmp.reflectMode);
            tmp.shininess   = (float)ex->getN("w3d_shininess", tmp.shininess);
            tmp.outline     = (float)ex->getN("w3d_outline", tmp.outline);
            tmp.rtRoughness = (float)ex->getN("w3d_roughness", tmp.rtRoughness);
            tmp.rtMetallic = (float)ex->getN("w3d_metallic", tmp.rtMetallic);
            tmp.emissionStrength = (float)ex->getN("w3d_emissionStrength", tmp.emissionStrength);
            const JVal* emission = ex->find("w3d_emission");
            if (emission && emission->size() == 3)
                for (int k = 0; k < 3; k++) tmp.emission[k] = (float)emission->arr[k].numOr(0);
            // Las texturas desactivadas también pueden viajar en los extras.
            if (const JVal* bt = ex->find("w3d_baseTexture")) {
                texPath = RutaTexturaExtra(doc, bt, baseName, imgCache);
                tmp.uvMap[W3D_MAP_BASE] = bt->getI("texCoord", 0);
                inactiveBase = true;
            }
            if (const JVal* nt = ex->find("w3d_normalTexture")) {
                const std::string path = RutaTexturaExtra(doc, nt, baseName, imgCache);
                if (!path.empty()) {
                    Texture* t = TextureTake(path);
                    if (t) {
                        TextureRelease(tmp.normalTexture);
                        tmp.normalTexture = t;
                        tmp.uvMap[W3D_MAP_NORMAL] = nt->getI("texCoord", 0);
                    }
                }
            }
            // MEZCLA DE TEXTURAS (w3d_textureB, w3d_mixB: 0..1).
            tmp.mixB     = (float)ex->getN("w3d_mixB", tmp.mixB);
            {
                std::string tb = RutaTexturaExtra(doc, ex->find("w3d_textureB"), baseName, imgCache);
                if (!tb.empty()) {
                    tmp.textureB = TextureTake(tb);
                    if (!tmp.textureB) w3dLogfW("ImportGLTF: no pude cargar la textura B '%s'", tb.c_str());
                }
            }
            // SOMBREADO TOON (w3d_toon: uri de la rampa; w3d_toonMix: "restar" o "multiplicar"): la rampa va en
            // la textureB (Materials.h); se carga sincronica por ruta como la textura B
            {
                std::string tr = RutaTexturaExtra(doc, ex->find("w3d_toon"), baseName, imgCache);
                if (!tr.empty()) {
                    Texture* t = TextureTake(tr);
                    if (!t) w3dLogfW("ImportGLTF: no pude cargar la rampa toon '%s'", tr.c_str());
                    else {
                        TextureRelease(tmp.textureB);
                        tmp.textureB = t;
                        tmp.toon = (ex->getS("w3d_toonMix", "subtract") == "multiply") ? 2 : 1;
                    }
                }
            }
            // CAPAS DE TEXTURA extra (w3d_layers): [{"textura": uri, "mezcla": n, "uv": k, "on": bool}]. Se cargan
            // sincronicas por el cache por ruta (TextureTake), como el normal map y las capas de un .mtl.
            const JVal* jc = ex->find("w3d_layers");
            if (jc && jc->t == JVal::ARR) for (size_t c = 0; c < jc->size(); c++) {
                const JVal& ce = jc->arr[c];
                std::string uri = RutaTexturaExtra(doc, ce.find("texture"), baseName, imgCache);
                if (uri.empty()) continue;
                TexLayer tl;
                tl.tex = TextureTake(uri);
                if (!tl.tex) { w3dLogfW("ImportGLTF: no pude cargar la capa de textura '%s'", uri.c_str()); continue; }
                tl.blend = ce.getI("mix", 0); tl.uvMap = ce.getI("uv", 0); tl.on = ce.getB("on", true);
                tmp.layers.push_back(tl);
            }
            const JVal* maps = ex->find("w3d_mapTextures");
            if (maps && maps->t == JVal::ARR) for (size_t c = 0; c < maps->size(); c++) {
                const JVal& entry = maps->arr[c];
                const int map = W3dMatMapByKey(entry.getS("map", ""));
                if (map < W3D_MAP_EMISSION || map >= W3D_MAPS) continue;
                const JVal* info = entry.find("texture");
                const std::string path = RutaTexturaExtra(doc, info, baseName, imgCache);
                if (path.empty()) continue;
                Texture* t = TextureTake(path);
                if (!t) continue;
                TextureRelease(tmp.mapTex[map]);
                tmp.mapTex[map] = t;
                tmp.mapWithTexture[map] = entry.getB("on", true);
                tmp.uvMap[map] = info->getI("texCoord", 0);
            }
        }
        // MToon (VRM): shader embebido + sus entradas (VrmMToon.h). Pisa color/emision/recorte/contorno de lo de arriba
        ImportMToon(doc, jm, i, tmp, texPath, baseName, imgCache, mtoonShader);
        // REUSO por nombre, pero SOLO si es REALMENTE el mismo material (mismo contenido). Sin esto,
        // dos .glb distintos con un material "Material" (el default de Blender) COLAPSABAN en el
        // primero: el segundo import se quedaba con el color/textura del otro, en silencio. Reusar
        // el homonimo identico si importa: es lo que evita que reabrir un proyecto multiplique los
        // materiales (Default.001.002...). (El .obj/.mtl y el .wobj reusan por nombre A PROPOSITO:
        // ahi el 'usemtl' es una REFERENCIA al material del .mtl, no una copia; eso no se toca.)
        Material* old = FindMaterialByName(nameMat);
        if (old && SameMaterialImported(old, tmp, texPath)) {
            TextureRelease(tmp.normalTexture);
            TextureRelease(tmp.textureB);
            for (size_t c = 0; c < tmp.layers.size(); c++) TextureRelease(tmp.layers[c].tex);
            for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) TextureRelease(tmp.mapTex[k]);
            mats.push_back(old);
            continue;
        }
        Material* mat = new Material(nameMat);   // el ctor uniquifica: homonimo DISTINTO -> "X.001"
        CopyFieldsMaterial(tmp, mat);            // (el nombre no se toca: ya lo puso el ctor)
        if (!texPath.empty()) {
            if (inactiveBase) mat->texture = TextureTake(texPath);
            else EnqueueTexture(mat, texPath);
        }
        if (old) w3dLogfW("ImportGLTF: ya habia un material '%s' con OTRO contenido -> se creo '%s'",
                            nameMat.c_str(), mat->name.c_str());
        mats.push_back(mat);
    }

    // ---- mallas: una por NODO con "mesh" (mezcla las primitivas del mesh en mesh-parts) ----
    Material* implicitColored=NULL;
    std::vector<Mesh*> meshOfGltf((meshes && meshes->t == JVal::ARR) ? meshes->size() : 0, (Mesh*)NULL); // indice glTF -> malla (binds VRM 0.x)
    int imported = 0;
    std::map<int, Object*> nodeToObj; // nodo glTF -> objeto creado (para importar las animaciones de OBJETO)
    ProgressUpdate(0.4f);
    int nMeshNodes = 0; if (meshes && nodes) for (int q = 0; q < nNodes; q++) if (nodes->arr[q].getI("mesh", -1) >= 0) nMeshNodes++;
    int meshNodeIdx = 0;

    // ---- QUE NODOS SON OBJETOS (ver PadreDeNodo) ----
    // sin objeto: los huesos y sus ancestros sin malla (el nodo del armature: horneado en el reposo de los huesos)
    std::vector<char> sinObjeto((size_t)nNodes, 0);
    std::vector<Object*> armDeNodo((size_t)nNodes, (Object*)NULL);   // el armature de un hueso (o de su nodo armature)
    for (std::map<int, int>::iterator it = skinOfJoint.begin(); it != skinOfJoint.end(); ++it) {
        int k = it->first; if (k < 0 || k >= nNodes) continue;
        Object* a = arms[(size_t)it->second];
        sinObjeto[(size_t)k] = 1;
        if (!armDeNodo[(size_t)k]) armDeNodo[(size_t)k] = a;
        int p = parentNode[k], guard = 0;
        while (p >= 0 && guard++ < nNodes) {
            if (nodes->arr[p].getI("mesh", -1) < 0) { sinObjeto[(size_t)p] = 1; if (!armDeNodo[(size_t)p]) armDeNodo[(size_t)p] = a; }
            p = parentNode[p];
        }
    }
    // ORDEN: los padres antes que los hijos (para colgar cada objeto del de su padre, que ya existe)
    std::vector<int> prof((size_t)nNodes, 0), orden;
    for (int k = 0; k < nNodes; k++) { int p = parentNode[k], d = 0; while (p >= 0 && d < nNodes) { d++; p = parentNode[p]; } prof[(size_t)k] = d; }
    for (int d = 0; d <= nNodes && (int)orden.size() < nNodes; d++)
        for (int k = 0; k < nNodes; k++) if (prof[(size_t)k] == d) orden.push_back(k);
    std::vector<Object*> nodeObj((size_t)nNodes, (Object*)NULL);   // el objeto de cada nodo (NULL = ninguno)
    std::vector<Matrix4> mundoPadreDe((size_t)nNodes);              // el mundo del padre en Whisk3D (las curvas de objeto)
    for (size_t k = 0; k < mundoPadreDe.size(); k++) mundoPadreDe[k].Identity();   // (Matrix4 es POD: nace en ceros)
    std::set<int> soles;                                            // (luces direccionales: llevan +90 en X)

    for (size_t oi = 0; oi < orden.size(); oi++) {
        const int nd = orden[oi];
        if (!included[nd]) continue;
        const JVal& node = nodes->arr[nd];
        if (sinObjeto[(size_t)nd]) continue;
        int mi = node.getI("mesh", -1);
        if (!meshes || mi < 0 || mi >= (int)meshes->size()) {
            // ---- CAMARA, LUZ o VACIO ----
            Matrix4 mp;
            Object* padre = PadreDeNodo(nd, parentNode, nodeObj, sinObjeto, globalM, armDeNodo, collection, mp);
            bool esSol = false;
            Object* o = node.has("camera") ? CrearCamara(doc, node, padre) : NULL;
            if (!o) o = CrearLuz(doc, node, padre, esSol);
            if (!o) o = new Empty(padre);
            const std::string nm = node.getS("name", "");
            o->SetNameObj(nm.empty() ? o->name : nm);   // nombre UNICO en la escena destino
            // el SOL de Whisk3D alumbra desde su +Y local (la lampara apunta a su -Y); el de glTF apunta a su -Z
            Matrix4 W = globalM[nd];
            if (esSol) { W = W * QuatMat(0.70710678f, 0.0f, 0.0f, 0.70710678f); soles.insert(nd); }
            const bool sinEscala = (o->getType() == ObjectType::camera || o->getType() == ObjectType::light);
            UbicarObjeto(o, mp, W, sinEscala);
            nodeObj[(size_t)nd] = o; nodeToObj[nd] = o; mundoPadreDe[(size_t)nd] = mp;
            continue;
        }
        ProgressUpdate(0.4f + 0.6f * (nMeshNodes ? (float)(meshNodeIdx++) / (float)nMeshNodes : 0.0f)); // 40%..100% por malla
        const int skinIdx = node.getI("skin", -1);
        Armature* arm = (skinIdx >= 0 && skinIdx < (int)arms.size()) ? arms[(size_t)skinIdx] : NULL;   // (el de SU piel)
        bool skinned = arm != NULL;
        const JVal& gm = meshes->arr[mi];
        const JVal* prims = gm.find("primitives"); if (!prims || prims->t != JVal::ARR) continue;

        Wavefront Wobj; Wobj.Reset();
        // por-primitiva: control-points (posiciones), normales/uv por corner, caras, material group
        std::vector<WeightCP> weights; // (control-point, hueso, peso) -> vertexGroups (WeightCP definido a nivel de archivo)
        int cpBase = 0;
        // MORPH TARGETS -> shape keys: delta POSITION por control-point (denso mientras se lee; esparso al guardar)
        std::vector<float> sourceTangents;
        std::vector<std::vector<float> > morphNormals,morphTangents;
        std::map<int,std::vector<float> > extraTexcoords;
        std::vector< std::vector<float> > shapesCp;
        for (size_t p = 0; p < prims->size(); p++) {
            const JVal& pr = prims->arr[p];
            const JVal* at = pr.find("attributes"); if (!at) continue;
            int posA = at->getI("POSITION", -1); if (posA < 0) continue;
            std::vector<float> POS; int pc = 0, pnc = 0; if (!doc.readFloats(posA, POS, pc, pnc) || pnc < 3) continue;
            std::vector<float> NRM; int nc = 0, nnc = 0; { int a = at->getI("NORMAL", -1); if (a >= 0) doc.readFloats(a, NRM, nc, nnc); }
            // (piel con matriz del nodo horneada en las IBM: ver skinBakeM) POSICION y NORMAL al mundo; los deltas de morph, solo la parte lineal
            const bool bakeM = skinned && skinIdx >= 0 && skinIdx < (int)nSkins && skinBake[(size_t)skinIdx];
            Matrix4 normalBasis; normalBasis.Identity();
            std::vector<float> normalScale,tangentScale;
            Matrix4 bakeLin; if (bakeM) { bakeLin = skinBakeM[(size_t)skinIdx]; bakeLin.m[12] = bakeLin.m[13] = bakeLin.m[14] = 0.0f; }
            if (bakeM) {
                const Matrix4& BM = skinBakeM[(size_t)skinIdx];
                for (int i = 0; i < pc; i++) { float* q = &POS[(size_t)i * pnc]; const Vector3 v = BM * Vector3(q[0], q[1], q[2]); q[0] = v.x; q[1] = v.y; q[2] = v.z; }
                Matrix4 inverse; normalBasis=bakeLin; normalScale.resize(nc,1);
                if (Matrix4::InvertAffine(bakeLin,inverse))
                    for (int c=0;c<3;++c) for (int r=0;r<3;++r) normalBasis.m[4*c+r]=inverse.m[4*r+c];
                if (nnc >= 3) for (int i = 0; i < nc; i++) { float* q = &NRM[(size_t)i * nnc]; Vector3 v = normalBasis * Vector3(q[0], q[1], q[2]); normalScale[i]=v.Length(); v = v.Normalized(); q[0] = v.x; q[1] = v.y; q[2] = v.z; }
            }
            if (at->has("TANGENT")) {
                int count=0,width=0; std::vector<float> tangent;
                if (doc.readFloats(at->getI("TANGENT",-1),tangent,count,width) && width==4 && count==pc) {
                    sourceTangents.resize((size_t)cpBase*4,0);
                    if (bakeM) {
                        tangentScale.resize(pc,1);
                        float sign=Vector3::Cross(Vector3(bakeLin.m[0],bakeLin.m[1],bakeLin.m[2]),Vector3(bakeLin.m[4],bakeLin.m[5],bakeLin.m[6])).Dot(Vector3(bakeLin.m[8],bakeLin.m[9],bakeLin.m[10]))<0?-1.f:1.f;
                        for (int i=0;i<pc;++i) {
                            float* v=&tangent[4*i];
                            Vector3 t=bakeLin*Vector3(v[0],v[1],v[2]);
                            tangentScale[i]=t.Length(); t=t.Normalized();
                            v[0]=t.x; v[1]=t.y; v[2]=t.z; v[3]*=sign;
                        }
                    }
                    sourceTangents.insert(sourceTangents.end(),tangent.begin(),tangent.end());
                }
            }
            std::vector<float> UV;  int uc = 0, unc = 0; { int a = at->getI("TEXCOORD_0", -1); if (a >= 0) doc.readFloats(a, UV, uc, unc); }
            // TEXCOORD_1: la SEGUNDA capa UV (el unwrap de un lightmap) -> Wobj.uv2 / FaceCorner::uv2 -> Mesh::uvExtra[1]
            std::vector<float> UV2; int u2c = 0, u2nc = 0; { int a = at->getI("TEXCOORD_1", -1); if (a >= 0) doc.readFloats(a, UV2, u2c, u2nc); }
            // COLOR_0 (vertex color, ej: la iluminacion HORNEADA de un escenario): por vertice -> por control-point
            std::vector<float> COL; int cc = 0, cnc = 0; { int a = at->getI("COLOR_0", -1); if (a >= 0) doc.readFloats(a, COL, cc, cnc); }
            std::vector<uint32_t> IDX;
            const int indexAccessor = pr.getI("indices", -1);
            if (indexAccessor >= 0) { if (!doc.readIndices(indexAccessor, IDX)) continue; }
            else { IDX.resize(pc); for (int i = 0; i < pc; ++i) IDX[i] = i; }
            const int mode = pr.getI("mode", 4);
            if (mode == 5 || mode == 6) {
                std::vector<uint32_t> triangles;
                for (size_t i = 2; i < IDX.size(); ++i) {
                    const bool swap = mode == 5 && (i % 2);
                    triangles.push_back(IDX[mode == 6 ? 0 : swap ? i-1 : i-2]);
                    triangles.push_back(IDX[swap ? i-2 : i-1]);
                    triangles.push_back(IDX[i]);
                }
                IDX.swap(triangles);
            }
            // glTF numbers the UV sets consecutively. Keep the source control point for
            // every set so split render vertices also receive their matching coordinates.
            for (int layer=2; layer<(int)at->size(); ++layer) {
                char key[32]; snprintf(key,sizeof key,"TEXCOORD_%d",layer);
                int accessor=at->getI(key,-1);
                if (accessor<0) break;
                std::vector<float> data; int size=0, components=0;
                if (!doc.readFloats(accessor,data,size,components) || size!=pc || components!=2) continue;
                std::vector<float>& target=extraTexcoords[layer];
                target.resize((size_t)cpBase*2,0);
                target.insert(target.end(),data.begin(),data.end());
            }
            // control-points de esta primitiva -> Wobj.vertex. Estatica: se dejan en LOCAL (el objeto lleva el
            // transform del nodo, ver abajo) para que cada objeto tenga su ORIGEN propio y se
            // pueda rotar desde su centro. Skinned: espacio escena crudo (lo ubica el armature).
            for (int i = 0; i < pc; i++) { Vector3 v(POS[(size_t)i*pnc], POS[(size_t)i*pnc+1], POS[(size_t)i*pnc+2]);
                Wobj.vertex.push_back(v.x); Wobj.vertex.push_back(v.y); Wobj.vertex.push_back(v.z); }
            // vertex color por control-point (paralelo a Wobj.vertex). Si ESTA primitiva no trae COLOR_0 pero otra
            // si, se completa en blanco para que el arreglo quede alineado con las posiciones.
            if (cnc >= 3 && cc >= pc) {
                if (Wobj.vertexColor.size() < (size_t)cpBase * 4) Wobj.vertexColor.resize((size_t)cpBase * 4, 255);
                for (int i = 0; i < pc; i++) for (int e = 0; e < 4; e++) {
                    float f = (e < cnc) ? COL[(size_t)i*cnc+e] : 1.0f;
                    if (f < 0.0f) f = 0.0f; if (f > 1.0f) f = 1.0f;
                    Wobj.vertexColor.push_back((GLubyte)(f * 255.0f + 0.5f));
                }
            } else if (!Wobj.vertexColor.empty()) Wobj.vertexColor.resize((size_t)(cpBase + pc) * 4, 255);
            // MORPH TARGETS de esta primitiva (targets[k].POSITION = delta por vertice)
            { const JVal* tg = pr.find("targets");
              if (tg && tg->t == JVal::ARR) {
                  if (shapesCp.size() < tg->size()) shapesCp.resize(tg->size());
                  morphNormals.resize(shapesCp.size()); morphTangents.resize(shapesCp.size());
                  for (size_t k = 0; k < tg->size(); k++) {
                      for (int dir=0;dir<2;++dir) {
                          const int accessor=tg->arr[k].getI(dir ? "TANGENT" : "NORMAL",-1);
                          if (accessor<0) continue;
                          std::vector<float> values; int count=0,width=0;
                          if (!doc.readFloats(accessor,values,count,width) || count!=pc || width!=3) continue;
                          if (bakeM) for (int i=0;i<pc;++i) {
                              Vector3 v(values[3*i],values[3*i+1],values[3*i+2]);
                              v=(dir ? bakeLin : normalBasis)*v;
                              const std::vector<float>& scale=dir ? tangentScale : normalScale;
                              if (i<(int)scale.size() && scale[i]>0) v=v*(1.f/scale[i]);
                              for (int axis=0;axis<3;++axis) values[3*i+axis]=v[axis];
                          }
                          std::vector<float>& target=dir ? morphTangents[k] : morphNormals[k];
                          target.resize((size_t)cpBase*3,0);
                          target.insert(target.end(),values.begin(),values.end());
                      }
                      std::vector<float>& fk = shapesCp[k];
                      fk.resize((size_t)(cpBase + pc) * 3, 0.0f);
                      int a = tg->arr[k].getI("POSITION", -1); if (a < 0) continue;
                      std::vector<float> D; int dc = 0, dnc = 0; if (!doc.readFloats(a, D, dc, dnc) || dnc < 3) continue;
                      if (bakeM) for (int i = 0; i < dc; i++) { float* q = &D[(size_t)i * dnc]; const Vector3 v = bakeLin * Vector3(q[0], q[1], q[2]); q[0] = v.x; q[1] = v.y; q[2] = v.z; }
                      for (int i = 0; i < pc && i < dc; i++)
                          for (int e = 0; e < 3; e++) fk[(size_t)(cpBase + i) * 3 + e] = D[(size_t)i * dnc + e];
                  }
              } }

            // pesos por control-point (skinned): joint LOCAL de la primitiva -> hueso global
            const JVal* jointsArr = skinned ? skins->arr[(size_t)skinIdx].find("joints") : NULL;
            // (jc / wc >= pc: un accessor de pesos o de joints mas corto que las posiciones se leia afuera)
            for (int set = 0; jointsArr; ++set) {
                const std::string suffix = GltfSetIndex(set);
                const int ja = at->getI(("JOINTS_" + suffix).c_str(), -1);
                const int wa = at->getI(("WEIGHTS_" + suffix).c_str(), -1);
                if (ja < 0 || wa < 0) break;
                std::vector<float> joints, values;
                int jc, jnc, wc, wnc;
                if (!doc.readFloats(ja, joints, jc, jnc) || !doc.readFloats(wa, values, wc, wnc) ||
                    jnc != 4 || wnc != 4 || jc != pc || wc != pc) continue;
                for (int i = 0; i < pc; ++i) for (int e = 0; e < 4; ++e) {
                    const float w = values[i*4+e];
                    const int joint = (int)joints[i*4+e];
                    if (!(w > 0) || joint < 0 || joint >= (int)jointsArr->size()) continue;
                    WeightCP pw; pw.cp = cpBase + i; pw.joint = joint; pw.w = w; weights.push_back(pw);
                }
            }

            if (mode >= 0 && mode <= 3) {
                for (size_t k = 0; k < IDX.size(); ++k) {
                    if (IDX[k] >= (unsigned)pc) continue;
                    size_t next = k;
                    if (mode == 1) { if ((k % 2) || k+1 == IDX.size()) continue; next=k+1; }
                    if (mode == 2) next=(k+1)%IDX.size();
                    if (mode == 3) { if (k+1 == IDX.size()) break; next=k+1; }
                    if (IDX[next] >= (unsigned)pc) continue;
                    Wobj.looseEdges.push_back(cpBase+(int)IDX[k]);
                    Wobj.looseEdges.push_back(cpBase+(int)IDX[next]);
                }
                IDX.clear();
            }
            // caras (triangulos) -> Face con corners (cp + normal + uv por corner; en glTF son por-vertice)
            // Las esquinas de un MISMO vertice del glTF comparten su normal y sus UV (una entrada por vertice, no por
            // esquina): ConvertToES1 las junta en UN vertice de render, que es lo que dice el indice del glTF. Con una
            // entrada por esquina salian 3 vertices por triangulo (3 a 5 veces mas memoria, VBO y skinning)
            int matGroupStart = (int)Wobj.faces.size();
            std::vector<int> nrmOf((size_t)pc, -1), uvOf((size_t)pc, -1), uv2Of((size_t)pc, -1);
            std::vector<Face> primTris; primTris.reserve(IDX.size() / 3);   // (-> poligonos con extras.w3d_polygons)
            bool primDropped = false;
            for (size_t f = 0; f + 2 < IDX.size(); f += 3) {
                Face face;
                for (int t = 0; t < 3; t++) { int vi = (int)IDX[f + t];
                    // indice fuera de ESTA primitiva (archivo roto): descartar la cara
                    // entera (sino apuntaba en silencio a los control-points de la siguiente)
                    if (vi < 0 || vi >= pc) { face.corners.clear(); break; }
                    FaceCorner fc; fc.vertex = cpBase + vi; fc.color = -1; fc.normal = -1; fc.uv = -1;
                    if (nnc >= 3 && vi < nc) {
                        if (nrmOf[(size_t)vi] < 0) {
                            Wobj.normals.push_back((GLbyte)(int)(NRM[(size_t)vi*nnc] * 127.0f));
                            Wobj.normals.push_back((GLbyte)(NRM[(size_t)vi*nnc+1] * 127.0f)); Wobj.normals.push_back((GLbyte)(NRM[(size_t)vi*nnc+2] * 127.0f));
                            nrmOf[(size_t)vi] = (int)(Wobj.normals.size() / 3) - 1;
                        }
                        fc.normal = nrmOf[(size_t)vi]; }
                    if (unc >= 2 && vi < uc) {
                        if (uvOf[(size_t)vi] < 0) {
                            Wobj.uv.push_back(UV[(size_t)vi*unc]); Wobj.uv.push_back(UV[(size_t)vi*unc+1]);
                            uvOf[(size_t)vi] = (int)(Wobj.uv.size() / 2) - 1;
                        }
                        fc.uv = uvOf[(size_t)vi]; }
                    if (u2nc >= 2 && vi < u2c) {
                        if (uv2Of[(size_t)vi] < 0) {
                            Wobj.uv2.push_back(UV2[(size_t)vi*u2nc]); Wobj.uv2.push_back(UV2[(size_t)vi*u2nc+1]);
                            uv2Of[(size_t)vi] = (int)(Wobj.uv2.size() / 2) - 1;
                        }
                        fc.uv2 = uv2Of[(size_t)vi]; }
                    face.corners.push_back(fc);
                }
                if (face.corners.size() == 3) primTris.push_back(face); else primDropped = true;
            }
            PushPrimitiveFaces(pr, primTris, primDropped, Wobj.faces);
            // material group de esta primitiva. El NOMBRE de la parte viaja en "extras" (lo escribe
            // ExportGLTF: el glTF no tiene un "name" por primitiva). Sin ese dato se rearmaba del
            // material -> una malla con DOS partes del mismo material volvia con dos partes homonimas
            // y se perdian los nombres que le puso el usuario. Igual se uniquifica: un .glb de otro
            // programa (o editado a mano) puede traer dos extras iguales.
            int matIdx = pr.getI("material", -1);
            Material* mat = (matIdx >= 0 && matIdx < (int)mats.size()) ? mats[matIdx] : NULL;
            if (!mat && cc==pc && cnc>=3) {
                if (!implicitColored) {
                    implicitColored=new Material("glTF Vertex Color",false,true);
                    implicitColored->rtMetallic=implicitColored->rtRoughness=1;
                    for (int c=0;c<4;++c) implicitColored->diffuse[c]=1;
                }
                mat=implicitColored;
            }
            int cnt = (int)Wobj.faces.size() - matGroupStart;
            if (cnt > 0) { MaterialGroup mg; mg.material = mat;
                std::string namePart = mat ? mat->name : std::string("Mesh");
                { const JVal* pex = pr.find("extras"); if (pex) namePart = pex->getS("w3d_part", namePart.c_str()); }
                { std::vector<std::string> taken;
                  for (size_t q = 0; q < Wobj.materialsGroup.size(); q++) taken.push_back(Wobj.materialsGroup[q].name);
                  mg.name = W3dUniqueNameInValues(namePart, "Mesh", taken, -1); }
                mg.start = matGroupStart; mg.count = 0; mg.startDrawn = 0; mg.indicesDrawnCount = 0; Wobj.materialsGroup.push_back(mg); }
            cpBase += pc;
        }
        if (Wobj.faces.empty() && Wobj.looseEdges.empty()) continue;

        // la piel va colgada del armature, en el origen (la ubica el esqueleto); lo demas, de su padre del glTF
        Matrix4 mp;
        Object* parentMesh = skinned ? (Object*)arm
                                     : PadreDeNodo(nd, parentNode, nodeObj, sinObjeto, globalM, armDeNodo, collection, mp);
        Mesh* mesh = new Mesh(parentMesh, Vector3(0, 0, 0));
        mesh->SetNameObj(NombreNodo(node, &gm, baseName, imported)); // el nombre del NODO, UNICO en la escena destino
        if (mi >= 0 && mi < (int)meshOfGltf.size() && !meshOfGltf[(size_t)mi]) meshOfGltf[(size_t)mi] = mesh; // bind de VRM 0.x
        nodeToObj[nd] = mesh;   // para las animaciones de objeto (channels que apuntan a este nodo)
        // malla estatica: el objeto se queda con su PROPIO origen = el transform del nodo, LOCAL a su padre. Los
        // vertices ya quedaron en LOCAL (relativos a ese origen). Skinned: origen en (0,0,0).
        if (!skinned) {
            UbicarObjeto(mesh, mp, globalM[nd], false);
            nodeObj[(size_t)nd] = mesh; mundoPadreDe[(size_t)nd] = mp;
        }
        int a0 = 0, a1 = 0, a2 = 0;
        Wobj.ConvertToES1(mesh, &a0, &a1, &a2, &mesh->vertCtrlPoint);
        for (std::map<int,std::vector<float> >::const_iterator layer=extraTexcoords.begin(); layer!=extraTexcoords.end(); ++layer) {
            if ((int)mesh->uvExtra.size()<=layer->first) mesh->uvExtra.resize(layer->first+1);
            CopyToRenderVertices(*mesh,layer->second,2,mesh->uvExtra[layer->first]);
        }
        CopyToRenderVertices(*mesh,sourceTangents,4,mesh->authoredTangents);
        if (!mesh->authoredTangents.empty()) {
            // glTF permits other primitives in the same mesh to omit tangents.
            // Fill those vertices with the basis derived from their own normals and UVs.
            for (int v=0;v<mesh->vertexSize;++v) if (!mesh->authoredTangents[4*v+3]) {
                std::vector<float> authored; authored.swap(mesh->authoredTangents);
                mesh->ComputeTangents();
                for (int i=v;i<mesh->vertexSize;++i) if (!authored[4*i+3]) {
                    float fallback[4]={1,0,0,1};
                    const float* source=mesh->tangents ? mesh->tangents+4*i : fallback;
                    std::copy(source,source+4,authored.begin()+4*i);
                }
                mesh->authoredTangents.swap(authored); mesh->tangentsValid=false;
                break;
            }
        }
        // SHAPE KEYS (morph targets): esparsas por control-point, con el nombre de mesh.extras.targetNames
        if (!shapesCp.empty()) {
            const JVal* mex = gm.find("extras");
            const JVal* tn = mex ? mex->find("targetNames") : NULL;
            for (size_t k = 0; k < shapesCp.size(); k++) {
                W3dShapeKey sk;
                char nb[32]; snprintf(nb, sizeof nb, "Shape %d", (int)k);
                sk.name = (tn && tn->t == JVal::ARR && k < tn->size() && tn->arr[k].t == JVal::STR) ? tn->arr[k].str : std::string(nb);
                const std::vector<float>& fk = shapesCp[k];
                for (size_t c = 0; c * 3 + 2 < fk.size(); c++)
                    if (fk[c*3] != 0.0f || fk[c*3+1] != 0.0f || fk[c*3+2] != 0.0f) {
                        sk.idx.push_back((int)c); sk.d.push_back(fk[c*3]); sk.d.push_back(fk[c*3+1]); sk.d.push_back(fk[c*3+2]);
                    }
                CopyToRenderVertices(*mesh,morphNormals[k],3,sk.normalDelta);
                CopyToRenderVertices(*mesh,morphTangents[k],3,sk.tangentDelta);
                mesh->shapeKeys.push_back(sk);
            }
            const JVal* weights=node.find("weights");
            if (!weights) weights=gm.find("weights");
            mesh->shapeWeights.assign(mesh->shapeKeys.size(),0);
            if (weights && weights->t==JVal::ARR)
                for (size_t k=0;k<weights->size() && k<mesh->shapeKeys.size();++k)
                    mesh->SetShapeWeight((int)k,(float)weights->arr[k].numOr(0));
        }
        mesh->ComputeBorders();
        if (!mesh->normals && mesh->vertexSize > 0) { mesh->normals = new GLbyte[mesh->vertexSize * 3]; mesh->meshSmooth = true; mesh->RecalculateNormals(); }
        else if (mesh->normals && mesh->vertexSize > 0) mesh->meshSmooth = MeshShadingImportedIsSmooth(mesh);
#ifndef W3D_SYMBIAN
        mesh->OptimizeCacheRender();
#endif
        // vertex groups (pesos por hueso) desde 'pesos' (por control-point)
        if (skinned && !weights.empty()) {
            std::map<int, VertexGroup*> grpOf; // hueso -> grupo
            for (size_t i = 0; i < weights.size(); i++) { WeightCP& pw = weights[i];
                std::map<int, VertexGroup*>::iterator it = grpOf.find(pw.joint);
                VertexGroup* g;
                if (it == grpOf.end()) { g = new VertexGroup(arm->bones[pw.joint].name); grpOf[pw.joint] = g; mesh->vertexGroups.push_back(g); }
                else g = it->second;
                g->verts.push_back(pw.cp); g->weights.push_back(pw.w);
            }
            if (!mesh->vertexGroups.empty()) mesh->activeGroup = 0;
            // la malla con piel queda PEGADA a su esqueleto aunque el glTF no traiga animaciones: posarlo a mano, un
            // clip hecho en el editor o los constraints de hueso (IK, Copy Transforms...) la tienen que deformar. Antes
            // solo se enganchaba con clips y un rig sin animar quedaba suelto: se movian los huesos y la malla no.
            Modifier* amod = new Modifier(ModifierType::Armature, "Armature"); amod->target = arm;
            mesh->modifiers.push_back(amod); mesh->activeModifier = (int)mesh->modifiers.size() - 1;
            mesh->skinArmature = arm;
        }
        imported++;
    }

    ImportVrmData(doc, arms, jointsOfSkin, meshOfGltf, nodeToObj, mats);   // humanoide/expresiones/meta del VRM

    // ---- animaciones de OBJETO ----
    //  Blender exporta UNA animacion glTF por ACCION (la de la camara, la de cada tecla de un piano...) y en el archivo
    //  original corren JUNTAS, en la misma linea de tiempo. Antes cada una abria su propia ESCENA (siete teclas = siete
    //  escenas, y la camara en otra). Ahora van juntas a UNA escena mientras no toquen el mismo nodo; una animacion que
    //  vuelve a mover un nodo ya animado es OTRA TOMA (caminar / correr) y abre otra escena. Si el esqueleto tiene un
    //  solo clip, la escena lo toca con su TIRA desde el frame 1 (sin ella el timeline de la escena no mueve al rig).
    //  Las rotaciones van al euler de los OBJETOS (Quaternion::ToEulerXYZ, R = Rx*Ry*Rz: el de SetRotEuler y el del
    //  exportador). Antes salian en el orden FBX de los huesos (Rz*Ry*Rx) y una rotacion en mas de un eje entraba torcida.
    //  Los tiempos -> frames con el fps del archivo (extras.frameRate o, si no esta, el menor paso entre keys, como los
    //  clips; antes 30 fijo). Interpolacion: STEP -> constante, LINEAR -> lineal, CUBICSPLINE -> bezier (sus valores).
    if (anims && !nodeToObj.empty()) {
        std::vector< std::vector<int> > grupos;
        std::vector< std::set<int> > nodosGrupo;
        for (size_t a = 0; a < anims->size(); a++) {
            const JVal* chans = anims->arr[a].find("channels"); if (!chans) continue;
            std::set<int> ns;
            for (size_t c = 0; c < chans->size(); c++) { const JVal* t = chans->arr[c].find("target");
                if (t && nodeToObj.count(t->getI("node", -1))) ns.insert(t->getI("node", -1)); }
            if (ns.empty()) continue;
            size_t g = (blockbench || clipOwner) ? grupos.size() : 0;
            for (; g < grupos.size(); g++) {
                bool choca = false;
                for (std::set<int>::iterator it = ns.begin(); it != ns.end() && !choca; ++it) if (nodosGrupo[g].count(*it)) choca = true;
                if (!choca) break;
            }
            if (g == grupos.size()) { grupos.push_back(std::vector<int>()); nodosGrupo.push_back(std::set<int>()); }
            grupos[g].push_back((int)a);
            nodosGrupo[g].insert(ns.begin(), ns.end());
        }
        if (!grupos.empty()) InitSceneAnimations();
        const Quaternion qSol(0.70710678f, 0.70710678f, 0.0f, 0.0f);   // +90 en X (el sol: ver CrearLuz)
        for (size_t g = 0; g < grupos.size(); g++) {
            const std::string name=grupos[g].size()==1 ? anims->arr[(size_t)grupos[g][0]].getS("name","Scene") : baseName;
            std::vector<AnimationObject> prefabCurves;
            W3dClipHier* clip = NULL;
            if (clipOwner) {
                clip=W3dHierNewClip(clipOwner,name);
                if (!clip) { return false; }
            } else {
                NewScene();
                RenameActiveScene(name);
                ActiveAnimKind=0;
            }
            std::vector<AnimationObject>& curves=clip ? prefabCurves : AnimationObjects;
            int maxFrame = 1, fpsEsc = 0;
            for (size_t ga = 0; ga < grupos[g].size(); ga++) {
                const JVal& an = anims->arr[(size_t)grupos[g][ga]];
                const JVal* chans = an.find("channels"); const JVal* samps = an.find("samplers");
                if (!chans || !samps) continue;
                float duration;
                const int fps=ClipTiming(doc,an,*samps,blockbench,duration);
                if (fpsEsc == 0) fpsEsc = fps;
                for (size_t c = 0; c < chans->size(); c++) {
                    const JVal& ch = chans->arr[c];
                    const JVal* tgt = ch.find("target"); if (!tgt) continue;
                    const int nd = tgt->getI("node", -1);
                    std::map<int, Object*>::iterator mit = nodeToObj.find(nd);
                    if (mit == nodeToObj.end()) continue;   // (un hueso: ya lo hizo el clip)
                    Object* obj = mit->second;
                    const std::string path = tgt->getS("path", "");
                    const int prop = (path=="translation")?AnimPosition:(path=="rotation")?AnimRotation:(path=="scale")?AnimScale:(path=="weights" && obj->getType()==ObjectType::mesh)?AnimShape:-1;
                    if (prop < 0) continue;
                    const int sampIdx = ch.getI("sampler", -1); if (sampIdx < 0 || sampIdx >= (int)samps->size()) continue;
                    const JVal& sm = samps->arr[(size_t)sampIdx];
                    std::vector<float> times; int tc=0,tnc=0; if (!doc.readFloats(sm.getI("input",-1), times, tc, tnc)) continue;
                    std::vector<float> vals; int vc=0,vnc=0; if (!doc.readFloats(sm.getI("output",-1), vals, vc, vnc)) continue;
                    std::string interp = sm.getS("interpolation","LINEAR");
                    if (interp=="CUBICSPLINE" && prop==AnimRotation) {
                        if (!SampleCubicRotation(fps,times,vals)) continue;
                        tc=(int)times.size(); interp="LINEAR";
                    }
                    const int stepV = (interp=="CUBICSPLINE")?3:1, voff = (interp=="CUBICSPLINE")?1:0;
                    if (prop==AnimShape) {
                        const size_t width=static_cast<Mesh*>(obj)->shapeKeys.size();
                        if (!width || tnc!=1 || vnc!=1 || tc<=0 || (size_t)tc>times.size() ||
                            (size_t)tc!=vals.size()/width/stepV) continue;
                        AnimationObject* target=NULL;
                        for (size_t i=0;i<curves.size();++i) if (curves[i].obj==obj) { target=&curves[i]; break; }
                        if (!target) { curves.push_back(AnimationObject()); target=&curves.back(); target->obj=obj; }
                        for (size_t axis=0;axis<width;++axis) {
                            AnimProperty& curve=ListProperty(target->Properties,AnimShape,(int)axis);
                            for (int i=0;i<tc;++i) {
                                keyFrame key;
                                key.frame=(int)(times[i]*fps+0.5f)+1;
                                key.value=vals[((size_t)i*stepV+voff)*width+axis];
                                key.Interpolation=interp=="STEP"?KfConstant:interp=="CUBICSPLINE"?KfBezier:KfLinear;
                                if (stepV==3) {
                                    key.handleType=HFree;
                                    key.inDF=i ? -(times[i]-times[i-1])*fps/3 : 0;
                                    key.outDF=i+1<tc ? (times[i+1]-times[i])*fps/3 : 0;
                                    key.inDV=key.inDF/fps*vals[(size_t)i*3*width+axis];
                                    key.outDV=key.outDF/fps*vals[((size_t)i*3+2)*width+axis];
                                }
                                if (!curve.keyframes.empty() && curve.keyframes.back().frame==key.frame) curve.keyframes.back()=key;
                                else curve.keyframes.push_back(key);
                                maxFrame=std::max(maxFrame,key.frame);
                            }
                        }
                        target->UpdateFirstLastFrame(); continue;
                    }
                    // (misma cota que el bloque de huesos: la salida corta no debe desbordar vals[])
                    { const size_t comps = (prop == AnimRotation) ? 4u : 3u;
                      const size_t groupsV = vals.size() / comps;
                      const size_t maxTc = (groupsV > (size_t)voff) ? ((groupsV - 1 - voff) / stepV + 1) : 0;
                      if ((size_t)tc > maxTc) tc = (int)maxTc; }
                    // PREFIJO: la curva del glTF es local a SU padre; el objeto cuelga de su padre en Whisk3D, que puede
                    // ser otro (el armature por el nodo del armature, la coleccion...). P = inv(mundo del padre en
                    // Whisk3D) * mundo del padre en el glTF; con escala uniforme se aplica por canal (como en los huesos)
                    Matrix4 gPadre; gPadre.Identity();
                    if (parentNode[nd] >= 0) gPadre = globalM[parentNode[nd]];
                    const Matrix4 P = mundoPadreDe[(size_t)nd].Inverse() * gPadre;
                    bool conP = false;
                    for (int k = 0; k < 16; k++) { const float id = (k % 5 == 0) ? 1.0f : 0.0f; if (fabsf(P.m[k] - id) > 1e-5f) { conP = true; break; } }
                    float pEsc = 1.0f; Quaternion qP(1.0f, 0.0f, 0.0f, 0.0f);
                    if (conP) {
                        pEsc = sqrtf(P.m[0]*P.m[0] + P.m[1]*P.m[1] + P.m[2]*P.m[2]); if (pEsc < 1e-6f) pEsc = 1.0f;
                        Matrix4 Pr = P; Pr.m[12] = Pr.m[13] = Pr.m[14] = 0.0f;
                        for (int k = 0; k < 3; k++) for (int r = 0; r < 3; r++) Pr.m[k*4 + r] /= pEsc;
                        qP = Quaternion::FromMatrix(Pr);
                    }
                    const bool sol = soles.count(nd) != 0;
                    const bool sinEscala = (obj->getType() == ObjectType::camera || obj->getType() == ObjectType::light);
                    AnimationObject* ao = NULL;
                    for (size_t i=0;i<curves.size();i++) if (curves[i].obj == obj){ ao=&curves[i]; break; }
                    if (!ao){ AnimationObject newValue; newValue.obj=obj; curves.push_back(newValue); ao=&curves.back(); }
                    std::vector<int> kfr((size_t)tc); std::vector<Vector3> kv((size_t)tc);
                    for (int k=0;k<tc;k++){
                        kfr[(size_t)k] = (int)(times[(size_t)k]*fps + 0.5f) + 1;
                        if (prop==AnimRotation){ const size_t o=((size_t)k*stepV+voff)*4;
                            Quaternion q(vals[o+3], vals[o], vals[o+1], vals[o+2]);   // (glTF: x y z w)
                            if (conP) q = qP * q;
                            if (sol) q = q * qSol;
                            kv[(size_t)k] = q.ToEulerXYZ(); }
                        else { const size_t o=((size_t)k*stepV+voff)*3; Vector3 v(vals[o],vals[o+1],vals[o+2]);
                            if (conP) { if (prop == AnimPosition) v = MatXform(P, v); else v = v * pEsc; }
                            if (prop == AnimScale && sinEscala) v = Vector3(1, 1, 1);
                            kv[(size_t)k] = v; }
                    }
                    // EULER CONTINUO: cada key salio del cuaternion por separado -> puede saltar 360 o caer en la otra
                    // representacion (x+180, 180-y, z+180: la MISMA rotacion en R = Rx*Ry*Rz); gana la mas cercana
                    if (prop==AnimRotation) for (size_t k=1;k<kv.size();k++){
                        const Vector3 pv = kv[k-1];
                        Vector3 va = kv[k], vb(kv[k].x + 180.0f, 180.0f - kv[k].y, kv[k].z + 180.0f);
                        float* ca[3] = { &va.x, &va.y, &va.z }; float* cb[3] = { &vb.x, &vb.y, &vb.z };
                        const float pr[3] = { pv.x, pv.y, pv.z };
                        for (int comp=0;comp<3;comp++){
                            while (*ca[comp]-pr[comp] >  180.0f) *ca[comp]-=360.0f;
                            while (*ca[comp]-pr[comp] < -180.0f) *ca[comp]+=360.0f;
                            while (*cb[comp]-pr[comp] >  180.0f) *cb[comp]-=360.0f;
                            while (*cb[comp]-pr[comp] < -180.0f) *cb[comp]+=360.0f; }
                        const float dA = fabsf(va.x-pv.x)+fabsf(va.y-pv.y)+fabsf(va.z-pv.z);
                        const float dB = fabsf(vb.x-pv.x)+fabsf(vb.y-pv.y)+fabsf(vb.z-pv.z);
                        kv[k] = (dB < dA) ? vb : va;
                    }
                    for (int axis=0;axis<3;++axis) {
                        AnimProperty& curve=ListProperty(ao->Properties,prop,axis);
                        ImportCurve(curve,kfr,kv,axis,interp);
                        if (interp=="CUBICSPLINE") {
                            Matrix4 basis=P; basis.m[12]=basis.m[13]=basis.m[14]=0;
                            if (prop==AnimScale) { basis.Identity(); basis.m[0]=basis.m[5]=basis.m[10]=sinEscala?0:pEsc; }
                            ImportHermiteHandles(curve,axis,fps,times,vals,basis);
                        }
                    }
                    ao->UpdateFirstLastFrame();
                    for (int k=0;k<tc;k++) if (kfr[(size_t)k] > maxFrame) maxFrame = kfr[(size_t)k];
                }
            }
            if (clip) {
                clip->start=1; clip->end=maxFrame; clip->fps=fpsEsc;
                for (size_t k=0;k<curves.size();++k) {
                    W3dHierTrack track;
                    track.path=W3dHierPath(clipOwner,curves[k].obj);
                    track.props.swap(curves[k].Properties);
                    clip->tracks.push_back(track);
                }
                continue;
            }
            // la TIRA del esqueleto: con UN solo clip es la animacion del personaje en esta misma linea de tiempo
            for (size_t si = 0; si < arms.size(); si++) {
                Armature* arm = arms[si];
                if (!(arm && arm->animations.size() == 1 && arm->animations[0] && ActiveSceneAnim >= 0 &&
                      ActiveSceneAnim < (int)SceneAnimations.size() && SceneAnimations[(size_t)ActiveSceneAnim])) continue;
                SceneAnimation::SkeletonTrack tira;
                tira.armature = arm->name; tira.clip = arm->animations[0]->name; tira.frame = 1;
                SceneAnimations[(size_t)ActiveSceneAnim]->skeletons.push_back(tira);
                if (arm->animations[0]->endFrame > maxFrame) maxFrame = arm->animations[0]->endFrame;
            }
            // rango + fps PROPIOS de esta escena (no 250 default): asi el timeline muestra justo la animacion importada
            AnimSetStart(1); AnimSetEnd(maxFrame > 1 ? maxFrame : 1); AnimSetFps(fpsEsc > 0 ? fpsEsc : 30);
        }
    }

    bool anyArm = false; for (size_t si = 0; si < arms.size(); si++) if (arms[si]) anyArm = true;
    if (imported == 0 && !anyArm && nodeToObj.empty()) { w3dLogfE("ImportGLTF: sin mallas ni esqueleto"); ProgressEnd(); Notify(T("glTF: nothing to import"), true); return false; }
    return true;
}

bool ReadGLTF(const std::string& filepath, bool forLibrary) {
    std::vector<unsigned char> file;
    if (!w3dFileSystem::ReadFileBytes(filepath, file) || file.size() < 12) {
        w3dLogfE("ImportGLTF: no pude leer %s", filepath.c_str());
        Notify(T("glTF: could not open the file"), true); return false;
    }
    GltfDoc doc; doc.dir = DirOf(filepath);

    // ---- GLB (binario) vs .gltf (texto) ----
    std::string jsonStr;
    std::vector<unsigned char> glbBin; bool isGlb = (file.size() >= 4 && file[0] == 'g' && file[1] == 'l' && file[2] == 'T' && file[3] == 'F');
    if (isGlb) {
        // header: magic(4) version(4) length(4); luego chunks: length(4) type(4) data
        size_t pos = 12;
        while (pos + 8 <= file.size()) {
            uint32_t clen, ctype; memcpy(&clen, &file[pos], 4); memcpy(&ctype, &file[pos + 4], 4); pos += 8;
            if (clen > file.size() - pos) break;   // (restando: pos + clen da la vuelta en 32 bits)
            if (ctype == 0x4E4F534A) jsonStr.assign((const char*)&file[pos], clen);           // "JSON"
            else if (ctype == 0x004E4942) glbBin.assign(file.begin() + pos, file.begin() + pos + clen); // "BIN\0"
            pos += clen;
            // Relleno a 4 bytes: la norma lo exige, pero hay exportadores (UniGLTF/VRM) que no lo ponen. Solo se salta
            // si despues del relleno hay realmente otro chunk.
            if (clen % 4) {
                const size_t q = pos + 4 - (clen % 4); uint32_t t2 = 0;
                if (q + 8 <= file.size()) memcpy(&t2, &file[q + 4], 4);
                if (t2 == 0x004E4942 || t2 == 0x4E4F534A) pos = q;
            }
        }
    } else {
        jsonStr.assign((const char*)&file[0], file.size());
    }
    JParser jp(jsonStr.c_str(), jsonStr.size());
    if (!jp.parse(doc.root) || !jp.ok || doc.root.t != JVal::OBJ) {
        w3dLogfE("ImportGLTF: JSON invalido en %s", filepath.c_str());
        Notify(T("glTF: invalid JSON"), true); return false;
    }

    const JVal* extensions = doc.root.find("extensions");
    std::string suffix = filepath.size() >= 4 ? filepath.substr(filepath.size()-4) : "";
    for (size_t k = 0; k < suffix.size(); ++k)
        if (suffix[k] >= 'A' && suffix[k] <= 'Z') suffix[k] += 'a' - 'A';
    doc.embeddedOnly = suffix == ".vrm" || (extensions && (extensions->find("VRM") || extensions->find("VRMC_vrm")));
    if (doc.embeddedOnly) {
        const char* resources[] = {"buffers", "images"};
        for (size_t k = 0; k < 2; ++k) {
            const JVal* items = doc.arr(resources[k]);
            if (!items) continue;
            for (size_t i = 0; i < items->size(); ++i) {
                const std::string uri = items->arr[i].getS("uri", "");
                if (!uri.empty() && uri.compare(0, 5, "data:") != 0) {
                    Notify(T("VRM resources must be embedded"), true);
                    return false;
                }
            }
        }
    }
    const JVal* required = doc.arr("extensionsRequired");
    if (required) for (size_t i=0; i<required->size(); ++i) {
        const std::string name=required->arr[i].sOr();
        static const char* const supported[] = {
            "EXT_meshopt_compression", "KHR_meshopt_compression", "KHR_mesh_quantization", "KHR_materials_unlit",
            "KHR_lights_punctual", "KHR_materials_emissive_strength", "KHR_materials_ior",
            "KHR_materials_transmission", "VRM", "VRMC_vrm", "VRMC_materials_mtoon",
            "VRMC_node_constraint", "VRMC_springBone",
#ifdef W3D_GLTF_CODECS
            "KHR_draco_mesh_compression", "KHR_texture_basisu",
#endif
        };
        if (std::find(supported,supported+sizeof(supported)/sizeof(*supported),name) ==
            supported+sizeof(supported)/sizeof(*supported)) {
            Notify(std::string(T("Unsupported required glTF extension"))+" ("+name+")", true);
            return false;
        }
    }
    ProgressStart(T("Importing glTF...")); // barra de progreso (no-op sin GUI; clave en el N95). Faltaba en glTF.
    ProgressUpdate(0.1f);

    // ---- buffers ----
    const JVal* bufs = doc.arr("buffers");
    if (bufs) for (size_t i = 0; i < bufs->size(); i++) {
        const JVal& b = bufs->arr[i]; std::vector<unsigned char> data;
        std::string uri = b.getS("uri", "");
        if (uri.empty()) { if (i == 0 && !glbBin.empty()) data = glbBin; }                  // GLB: buffer 0 = chunk BIN
        else if (uri.compare(0, 5, "data:") == 0) { size_t c = uri.find(','); if (c != std::string::npos) b64decode(uri.c_str() + c + 1, uri.size() - c - 1, data); }
        else { std::vector<unsigned char> fb; if (w3dFileSystem::ReadFileBytes(doc.dir + UrlDecode(uri), fb)) data.swap(fb); else w3dLogfW("ImportGLTF: no pude leer buffer %s", uri.c_str()); }
        doc.buffers.push_back(data);
    }

    if (!DecodeMeshoptViews(doc)) { ProgressEnd(); Notify(T("Invalid meshopt buffer"), true); return false; }
#ifdef W3D_GLTF_CODECS
    if (!DecodeDraco(doc)) { ProgressEnd(); Notify(T("Invalid Draco geometry"), true); return false; }
#endif
    MergeSharedSkins(doc);   // (VRM: cara/cuerpo/pelo comparten el esqueleto -> UN armature)

    const JVal* scenes=doc.arr("scenes");
    std::map<int,std::string> images;
    const int count=scenes ? (int)scenes->size() : 0;
    int primary=doc.root.getI("scene",0);
    if (primary<0 || primary>=count) primary=0;
    if (count<2 || forLibrary || doc.embeddedOnly || !W3dRootEs3D(W3dRootTypeOf(W3dActiveRoot()))) {
        bool ok=ImportScene(doc,filepath,forLibrary,count ? &scenes->arr[primary] : NULL,images);
        ProgressEnd(); return ok;
    }
    const int original=W3dActiveRoot();
    std::vector<std::string> added;
    bool ok=true;
    // Each native scene owns its hierarchy and animation context. Nodes shared by glTF
    // scenes therefore get an editable instance per scene, using the same asset cache.
    for (int s=0;s<count && ok;++s) if (s!=primary) {
        int idx=W3dNewRoot(W3D_ROOT_SCENE,scenes->arr[s].getS("name","Scene"));
        added.push_back(W3dRoots()[idx].name);
        ok=W3dRootUse(idx) && ImportScene(doc,filepath,false,&scenes->arr[s],images);
    }
    W3dRootUse(original);
    if (ok) ok=ImportScene(doc,filepath,false,&scenes->arr[primary],images);
    if (!ok) {
        for (const std::string& name:added) W3dRootDelete(W3dRootFind(W3D_ROOT_SCENE,name),NULL);
        ProgressEnd(); return false;
    }
    for (const std::string& name:added) W3dUndoCreatedGltfScene(name);
    const std::string primaryName=scenes->arr[primary].getS("name","");
    if (!primaryName.empty() && W3dRoots()[original].name=="Scene") W3dRenameGltfScene(original,primaryName);
    ProgressEnd();
    w3dLogf("ImportGLTF: %d escenas, %s",count,filepath.c_str());
    Notify(T("glTF imported successfully!"), false);
    return true;
}

} // namespace

bool ImportGLTF(const std::string& filepath) { return ImportGLTF(filepath, false); }

bool ImportGLTF(const std::string& filepath, bool forLibrary) {
    UndoGroupStart();
    ModelImportUndo* before=UndoBeginModelImport();
    const bool success=ReadGLTF(filepath,forLibrary);
    UndoFinishModelImport(before,success);
    UndoGroupSequentialEnd();
    return success;
}
