#include "GltfTransform.h"
#include "../../thirdparty/meshoptimizer/meshoptimizer.h"
#include "W3dLang.h"   // T(): los avisos salen en el idioma del editor
#include "io/W3dMeshBin.h"   // la edicion pendiente de una malla de un recurso (se materializa al exportar)
#include "objects/MeshResource.h" // W3dMeshReleaseEdit: vuelve a quedar pendiente al terminar
#include "export_gltf.h"
#include "VrmMToon.h"          // materiales MToon (VRMC_materials_mtoon / materialProperties)
#include "VrmConstraint.h"      // VRMC_node_constraint (se copia tal cual)
#include "edit/MeshEdit.h"   // W3dTriangulateFace
#include "importers/import_obj.h"        // ExtractBaseName
#include "objects/Mesh.h"
#include "edit/Modifier.h"      // tipo de cada modificador (aviso del VRM)
#include "objects/Armature.h"
#include "objects/Materials.h"
#include "objects/Textures.h"
#include "objects/Camera.h"
#include "objects/Light.h"
#include "W3dRoots.h"
#include "objects/Objects.h"             // SceneCollection / ObjectType
#include "objects/ObjectMode.h"          // RotGlobalOf (normales a mundo en mallas estaticas)
#include "animation/SkeletalAnimation.h" // SkelMatRotEuler + BoneTrack/SkeletalAnimation
#include "animation/W3dAnimSet.h"
#include "animation/VertexAnimation.h"
#include "animation/Animation.h"         // AnimProperty / keyFrame + AnimPosition/Rotation/Scale
#include "ViewPorts/PopUp/ProgressPopup.h" // ProgressStart/Actualizar
#include "ViewPorts/LayoutInput.h"       // Notificar
#include "math/Quaternion.h"
#include "math/Matrix4.h"
#include "math/Vector3.h"
#include "w3dFilesystem.h"
#include "w3dTexture.h"
#include "io/EditedTexture.h"
#include "io/TextureModifiers.h"
#include "io/W3dWeb.h"   // W3dDownloadIfWeb: en el navegador baja el archivo autocontenido
#include "w3dlog.h"
#include "animation/W3dSpring.h"   // springs/colliders -> VRM secondaryAnimation
#include "animation/W3dVrm.h"      // humanoide/expresiones/meta originales del VRM
#include <cstring>
#include <set>
#include <vector>
#include <string>
#include <map>
#include <utility>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <stdint.h>
#include <algorithm>


// ============================================================================
//  Exportador glTF 2.0 (.gltf embebido / .glb). Inverso de import_gltf.cpp: la
//  malla va en BIND pose con JOINTS/WEIGHTS por vertice, los huesos como nodos
//  con TRS (rest), inverseBindMatrices = skinInvBind, y cada clip como un
//  animation con samplers TRS por hueso (euler -> quaternion). No hornea nada.
// ============================================================================

namespace {

// ---- serializacion binaria (little-endian; x86/ARM Symbian lo son) ----
void putF(std::vector<unsigned char>& b, float f) { unsigned char* p = (unsigned char*)&f; b.push_back(p[0]); b.push_back(p[1]); b.push_back(p[2]); b.push_back(p[3]); }
void putU32(std::vector<unsigned char>& b, uint32_t v) { b.push_back((unsigned char)(v & 0xFF)); b.push_back((unsigned char)((v >> 8) & 0xFF)); b.push_back((unsigned char)((v >> 16) & 0xFF)); b.push_back((unsigned char)((v >> 24) & 0xFF)); }
void putU16(std::vector<unsigned char>& b, uint16_t v) { b.push_back((unsigned char)(v & 0xFF)); b.push_back((unsigned char)((v >> 8) & 0xFF)); }

// ---- base64 (buffer embebido del .gltf) ----
bool IsNonWhiteColor(float value) { return value != 1.0f; }
void b64encode(const std::vector<unsigned char>& in, std::string& out) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t n = ((uint32_t)in[i] << 16) | ((uint32_t)in[i+1] << 8) | in[i+2];
        out += T[(n >> 18) & 63]; out += T[(n >> 12) & 63]; out += T[(n >> 6) & 63]; out += T[n & 63];
    }
    size_t rem = in.size() - i;
    if (rem == 1) { uint32_t n = (uint32_t)in[i] << 16; out += T[(n >> 18) & 63]; out += T[(n >> 12) & 63]; out += "=="; }
    else if (rem == 2) { uint32_t n = ((uint32_t)in[i] << 16) | ((uint32_t)in[i+1] << 8); out += T[(n >> 18) & 63]; out += T[(n >> 12) & 63]; out += T[(n >> 6) & 63]; out += "="; }
}

// ---- helpers de texto JSON ----
std::string Itos(long v) { char b[32]; snprintf(b, sizeof(b), "%ld", v); return b; }
std::string Ftos(double v) { char b[40]; snprintf(b, sizeof(b), "%.9g", v); return b; }
std::string Jesc(const std::string& s) {
    std::string o; for (size_t i = 0; i < s.size(); i++) { char c = s[i];
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n"; else if (c == '\t') o += "\\t"; else if (c == '\r') o += "\\r";
        else if ((unsigned char)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", (unsigned char)c); o += b; }
        else o += c; }
    return o;
}
std::string BaseName(const std::string& p) { size_t s = p.find_last_of("/\\"); return (s == std::string::npos) ? p : p.substr(s + 1); }

void CollectMeshes(Object* o, bool selectedOnly, std::vector<Mesh*>& out) {
    if (o) for (size_t i = 0; i < o->Childrens.size(); i++) {
        Object* c = o->Childrens[i];
        if (c->getType() == ObjectType::mesh && (!selectedOnly || c->select)) out.push_back((Mesh*)c);
        CollectMeshes(c, selectedOnly, out);
    }
}

static void CollectSceneNodes(Object* parent,bool selected,std::vector<Object*>& nodes) {
    if (!parent) return;
    for (size_t i=0;i<parent->Childrens.size();++i) {
        Object* o=parent->Childrens[i];
        const ObjectType type=o->getType();
        if ((!selected || o->select) && (type==ObjectType::camera || type==ObjectType::light ||
              type==ObjectType::empty || type==ObjectType::armature)) nodes.push_back(o);
        CollectSceneNodes(o,selected,nodes);
    }
}

// euler (grados, orden del hueso) -> quaternion (x,y,z,w), para node.rotation y los samplers de rotacion
void EulerAQuat(const Vector3& e, int order, float& x, float& y, float& z, float& w) {
    Matrix4 R = SkelMatRotEuler(e, order);
    Quaternion q = Quaternion::FromMatrix(R);
    x = q.x; y = q.y; z = q.z; w = q.w;
}

// descompone una matriz LOCAL (column-major) en T / quat(x,y,z,w) / S, SIN pasar por euler (evita gimbal). Es
// la conversion que necesita glTF (node.translation/rotation/scale). La usamos con el LOCAL derivado del bind y
// de la skinMatrix animada -> el FK estandar de glTF reproduce el bind/animacion de CUALQUIER rig (incluido biped).
void DecomposeTRSQuat(const Matrix4& M, Vector3& T, float& qx, float& qy, float& qz, float& qw, Vector3& S) {
    T = Vector3(M.m[12], M.m[13], M.m[14]);
    const Quaternion q=GltfRotationScale(M,S);
    qx = q.x; qy = q.y; qz = q.z; qw = q.w;
}

// LOCAL de un hueso (relativo al padre) desde matrices de MUNDO por hueso (bind o animado). root: mundo tal cual.
Matrix4 WorldLocal(const std::vector<Matrix4>& world, const std::vector<int>& parent, int b) {
    return (parent[b] >= 0) ? (world[parent[b]].Inverse() * world[b]) : world[b];
}

// acumulador de buffer + bufferViews + accessors. Cada accessor se guarda en su propio bufferView 4-alineado.
struct Bufb {
    std::vector<unsigned char> bin;
    std::vector<std::string> BVs, ACCs;
    bool compress;
    size_t fallbackBytes;
    explicit Bufb(bool useCompression) : compress(useCompression),fallbackBytes(0) {}
    void NumericView(size_t offset,size_t count,size_t stride,int target,const uint32_t* indices=NULL) {
        const size_t raw=count*stride;
        const std::string usage=target?",\"target\":"+Itos(target):"";
        if (compress && raw) {
            const size_t bound=indices?meshopt_encodeIndexSequenceBound(count,(size_t)*std::max_element(indices,indices+count)+1):
                                       meshopt_encodeVertexBufferBound(count,stride);
            std::vector<unsigned char> encoded(bound);
            const size_t size=indices?meshopt_encodeIndexSequence(&encoded[0],bound,indices,count):
                                      meshopt_encodeVertexBufferLevel(&encoded[0],bound,&bin[offset],count,stride,2,0);
            if (size && size<raw) {
                bin.resize(offset); bin.insert(bin.end(),encoded.begin(),encoded.begin()+size);
                const std::string codec="{\"buffer\":0,\"byteOffset\":"+Itos(offset)+",\"byteLength\":"+Itos(size)+
                    ",\"byteStride\":"+Itos(stride)+",\"count\":"+Itos(count)+",\"mode\":\""+(indices?"INDICES":"ATTRIBUTES")+"\"}";
                BVs.push_back("{\"buffer\":1,\"byteOffset\":"+Itos(fallbackBytes)+",\"byteLength\":"+Itos(raw)+usage+
                              ",\"extensions\":{\"EXT_meshopt_compression\":"+codec+"}}");
                fallbackBytes+=raw;
                return;
            }
        }
        BVs.push_back("{\"buffer\":0,\"byteOffset\":"+Itos(offset)+",\"byteLength\":"+Itos(raw)+usage+"}");
    }
    void align4() { while (bin.size() % 4) bin.push_back(0); }
    int addImage(const unsigned char* data, size_t length) {
        align4();
        const size_t off = bin.size();
        bin.insert(bin.end(), data, data + length);
        BVs.push_back("{\"buffer\":0,\"byteOffset\":" + Itos((long)off) +
                      ",\"byteLength\":" + Itos((long)length) + "}");
        return (int)BVs.size() - 1;
    }
    // accessor de floats (POSITION/NORMAL/UV/MAT4/animacion). target=34962 ARRAY, 0 = sin target (MAT4/anim).
    int addFloats(const std::vector<float>& data, int ncomp, const char* type, int target, bool minmax) {
        align4(); size_t off = bin.size();
        for (size_t i = 0; i < data.size(); i++) putF(bin, data[i]);
        int count = ncomp ? (int)(data.size() / ncomp) : 0;
        NumericView(off,count,ncomp*4,target);
        std::string a = "{\"bufferView\":" + Itos((long)BVs.size() - 1) + ",\"componentType\":5126,\"count\":" + Itos(count) + ",\"type\":\"" + type + "\"";
        if (minmax && count > 0) {
            std::string mn, mx; // solo las listas de valores; los "min"/"max":[ los pone el concat de abajo
            for (int c = 0; c < ncomp; c++) { float lo = data[c], hi = data[c];
                for (int i = 1; i < count; i++) { float v = data[(size_t)i * ncomp + c]; if (v < lo) lo = v; if (v > hi) hi = v; }
                if (c) { mn += ","; mx += ","; }
                mn += Ftos(lo); mx += Ftos(hi); }
            a += ",\"min\":[" + mn + "],\"max\":[" + mx + "]";
        }
        a += "}"; ACCs.push_back(a); return (int)ACCs.size() - 1;
    }
    // JOINTS_0: VEC4 de ushort (5123). indices por vertice al array de huesos del skin.
    int addU16Vec4(const std::vector<uint16_t>& data) {
        align4(); size_t off = bin.size();
        for (size_t i = 0; i < data.size(); i++) putU16(bin, data[i]);
        NumericView(off,data.size()/4,8,34962);
        std::string a = "{\"bufferView\":" + Itos((long)BVs.size() - 1) + ",\"componentType\":5123,\"count\":" + Itos((long)(data.size() / 4)) + ",\"type\":\"VEC4\"}"; ACCs.push_back(a);
        return (int)ACCs.size() - 1;
    }
    // indices: SCALAR de uint (5125), target ELEMENT_ARRAY
    int addIndices(const std::vector<uint32_t>& data) {
        align4(); size_t off = bin.size();
        for (size_t i = 0; i < data.size(); i++) putU32(bin, data[i]);
        NumericView(off,data.size(),4,34963,data.empty()?NULL:&data[0]);
        std::string a = "{\"bufferView\":" + Itos((long)BVs.size() - 1) + ",\"componentType\":5125,\"count\":" + Itos((long)data.size()) + ",\"type\":\"SCALAR\"}"; ACCs.push_back(a);
        return (int)ACCs.size() - 1;
    }
};

struct GltfTextureTable {
    std::vector<std::string> samplers, textures;
    std::map<int,int> samplerId;
    std::map<std::pair<int,int>,int> textureId;
    int Bind(int image,const Material* mat,int slot) {
        int code=mat?mat->Sampling(slot):0;
        if (!code) {
            bool linear=!mat || mat->filtered,repeat=!mat || mat->repeat;
            code=W3dSampling::Pack(linear?9729:9728,linear?9729:9728,repeat?10497:33071,repeat?10497:33071);
        }
        const std::pair<int,int> key(image,code);
        std::map<std::pair<int,int>,int>::const_iterator found=textureId.find(key);
        if (found!=textureId.end()) return found->second;
        if (!samplerId.count(code)) {
            samplerId[code]=(int)samplers.size();
            samplers.push_back("{\"magFilter\":"+Itos(W3dSampling::Mag(code))+",\"minFilter\":"+Itos(W3dSampling::Min(code))+
                               ",\"wrapS\":"+Itos(W3dSampling::S(code))+",\"wrapT\":"+Itos(W3dSampling::T(code))+"}");
        }
        int id=(int)textures.size();
        textures.push_back("{\"sampler\":"+Itos(samplerId[code])+",\"source\":"+Itos(image)+"}");
        textureId[key]=id;
        return id;
    }
};

// GLB y glTF comparten el mismo buffer. Conservar la imagen original cuando
// es PNG/JPEG sin cambios; para las texturas pintadas, generadas o modificadas,
// exportar los píxeles evaluados que está usando el editor.
int EmbedImage(Bufb& buf, Texture* texture, std::string& mime) {
    std::vector<unsigned char> bytes;
    if (!TexEditFind(texture) && !TexModsActive(texture->path) &&
        w3dFileSystem::ReadFileBytes(texture->path, bytes)) {
        static const unsigned char pngSignature[] = {137, 80, 78, 71, 13, 10, 26, 10};
        if (bytes.size() >= sizeof(pngSignature) && std::equal(pngSignature, pngSignature + sizeof(pngSignature), bytes.begin()))
            mime = "image/png";
        else if (bytes.size() >= 3 && bytes[0] == 0xff && bytes[1] == 0xd8 && bytes[2] == 0xff)
            mime = "image/jpeg";
        if (!mime.empty()) return buf.addImage(&bytes[0], bytes.size());
    }
    std::vector<unsigned char>().swap(bytes);
    TexPixels pixels;
    if (!TexEditPixels(texture, pixels)) return -1;
    int len = 0;
    unsigned char* png = w3dEngine::EncodePNGRGBA(pixels.px, pixels.w, pixels.h, false, &len);
    const int view = png && len > 0 ? buf.addImage(png, (size_t)len) : -1;
    delete[] png;
    mime = "image/png";
    return view;
}

void CollectExportTexture(Texture* texture, std::vector<Texture*>& textures, std::map<Texture*, int>& indices) {
    if (!texture || indices.count(texture)) return;
    indices[texture] = (int)textures.size();
    textures.push_back(texture);
}

std::string TextureInfo(int index, int uv = 0, const char* factor = NULL, float value = 1.f) {
    std::string json = "{\"index\":" + Itos(index);
    if (uv > 0) json += ",\"texCoord\":" + Itos(uv);
    if (factor && value != 1.f) json += ",\"" + std::string(factor) + "\":" + Ftos(value);
    return json + "}";
}

float UnitFactor(float value) {
    return std::max(0.0f, std::min(1.0f, value));
}

// glTF lee rugosidad de G y metalicidad de B de una sola imagen.
// Cada mapa de Whisk3D lee R de su propia textura.
int EmbedMetallicRoughness(Bufb& buf, Texture* roughness, Texture* metallic) {
    TexPixels rough, metal;
    if ((roughness && !TexEditPixels(roughness, rough)) ||
        (metallic && !TexEditPixels(metallic, metal))) return -1;
    const TexPixels& size = (size_t)rough.w * rough.h >= (size_t)metal.w * metal.h ? rough : metal;
    const int w = size.w, h = size.h;
    if (w <= 0 || h <= 0) return -1;
    std::vector<unsigned char> rgba((size_t)w * h * 4, 255);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        unsigned char* pixel = &rgba[((size_t)y * w + x) * 4];
        if (rough.px)
            pixel[1] = rough.px[(((size_t)y * rough.h / h) * rough.w + (size_t)x * rough.w / w) * 4];
        if (metal.px)
            pixel[2] = metal.px[(((size_t)y * metal.h / h) * metal.w + (size_t)x * metal.w / w) * 4];
    }
    int len = 0;
    unsigned char* png = w3dEngine::EncodePNGRGBA(&rgba[0], w, h, false, &len);
    const int view = png && len > 0 ? buf.addImage(png, (size_t)len) : -1;
    delete[] png;
    return view;
}

std::string JoinArr(const std::vector<std::string>& v) {
    std::string o; for (size_t i = 0; i < v.size(); i++) { if (i) o += ","; o += v[i]; } return o;
}

} // namespace

// ============================================================================
//  OrderFacesGLB (ver export_gltf.h): el orden EXACTO de emision de triangulos.
//  Fuente UNICA de verdad; el lector del bloque "topologia" de los .w3d VIEJOS
//  camina en lockstep con esto para migrarlos (ver import_w3d.cpp).
// ============================================================================
void OrderFacesGLB(const Mesh* m, std::vector<int>& order) {
    order.clear();
    if (!m) return;
    int nGroups = (int)m->materialsGroup.size(); if (nGroups == 0) nGroups = 1;
    for (int g = 0; g < nGroups; g++) {
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const MeshFace& F = m->faces3d[f];
            int fm = (F.mat < 0 || F.mat >= (int)m->materialsGroup.size()) ? 0 : F.mat;
            if (fm != g) continue;
            if (F.idx.size() < 3) continue;   // cara degenerada: no emite ningun triangulo
            order.push_back((int)f);
        }
    }
}

// ============================================================================
//  ExportGLTF
// ============================================================================
// ===================================================================================================
//  VRM 0.x (formato de VSeeFace, VTube Studio, Warudo, VMagicMirror, etc.). Es el GLB de siempre + la extension
//  "VRM": humanoid (por NOMBRE de hueso), expresiones (shape keys -> blendShapeGroups), springs y colliders
//  (secondaryAnimation) y materiales glTF estandar (VRM_USE_GLTFSHADER). Los huesos son los nodos 0..nBones-1.
//  Supuestos: el modelo mira a -Z como en un VRM 0.x importado; no se exporta MToon (los materiales salen PBR).
// ===================================================================================================
bool g_w3dExportVrm = false;
static bool g_w3dVrm1 = false;   // true = VRM 1.0 (VRMC_vrm + VRMC_springBone), false = VRM 0.x
bool ExportGLTF(const std::string& filepath, bool selectedOnly, bool binary);
namespace {
std::string VrmNorm(const std::string& s) { std::string o; for (size_t i = 0; i < s.size(); i++) if (isalnum((unsigned char)s[i])) o += (char)tolower((unsigned char)s[i]); return o; }
void VrmTokens(const std::string& raw, std::vector<std::string>& t) {   // "J_Bip_L_UpperArm" -> j bip l upper arm
    std::string cur;
    for (size_t i = 0; i < raw.size(); i++) {
        unsigned char c = (unsigned char)raw[i];
        if (!isalnum(c)) { if (!cur.empty()) { t.push_back(cur); cur.clear(); } continue; }
        if (isupper(c) && !cur.empty() && islower((unsigned char)cur[cur.size()-1])) { t.push_back(cur); cur.clear(); }
        cur += (char)tolower(c);
    }
    if (!cur.empty()) t.push_back(cur);
}
bool VrmHas(const std::string& s, const char* a) { return s.find(a) != std::string::npos; }
// nombre de hueso -> ranura humanoide de VRM 0.x ("" = no es un hueso del cuerpo)
std::string VrmSlot(const std::string& raw) {
    static const char* ban[] = { "hair","skirt","tail","ear","ears","cloth","sleeve","bust","breast","twin","end","tip","nub","ribbon","cape",
        "thumb","index","middle","ring","little","pinky","finger","twist","roll","helper","ik","pole","sec","bangs","hat","top", NULL };
    std::vector<std::string> tk; VrmTokens(raw, tk); int side = 0;
    for (size_t i = 0; i < tk.size(); i++) {
        for (int b = 0; ban[b]; b++) if (tk[i] == ban[b]) return "";
        if (tk[i] == "l" || tk[i] == "left") side = 1; else if (tk[i] == "r" || tk[i] == "right") side = 2;
    }
    const std::string n = VrmNorm(raw);
    if (VrmHas(n, "brow") || VrmHas(n, "lash") || VrmHas(n, "highlight")) return "";
    std::string part; bool sided = true;
    if      (VrmHas(n, "hand")) part = "Hand";
    else if (VrmHas(n, "toe")) part = "Toes";
    else if (VrmHas(n, "foot")) part = "Foot";
    else if (VrmHas(n, "lowerarm") || VrmHas(n, "forearm") || VrmHas(n, "lowarm")) part = "LowerArm";
    else if (VrmHas(n, "shoulder") || VrmHas(n, "clavicle") || VrmHas(n, "collar")) part = "Shoulder";
    else if (VrmHas(n, "upperarm") || VrmHas(n, "uparm") || VrmHas(n, "arm")) part = "UpperArm";
    else if (VrmHas(n, "lowerleg") || VrmHas(n, "calf") || VrmHas(n, "shin") || VrmHas(n, "knee") || VrmHas(n, "lowleg")) part = "LowerLeg";
    else if (VrmHas(n, "upperleg") || VrmHas(n, "thigh") || VrmHas(n, "upleg") || VrmHas(n, "leg")) part = "UpperLeg";
    else if (VrmHas(n, "eye")) part = "Eye";
    else { sided = false;
        if (VrmHas(n, "hips") || VrmHas(n, "pelvis")) return "hips";
        if (VrmHas(n, "upperchest") || VrmHas(n, "spine2") || VrmHas(n, "spine02")) return "upperChest";
        if (VrmHas(n, "chest") || VrmHas(n, "spine1") || VrmHas(n, "spine01")) return "chest";
        if (VrmHas(n, "spine")) return "spine";
        if (VrmHas(n, "neck")) return "neck";
        if (VrmHas(n, "head")) return "head";
        if (VrmHas(n, "jaw")) return "jaw";
        return "";
    }
    if (!sided || side == 0) return "";
    return std::string(side == 1 ? "left" : "right") + part;
}
const char* VrmPreset(const std::string& name) {   // shape key -> expresion estandar de VRM 0.x ("unknown" = propia)
    const std::string n = VrmNorm(name);
    #define ENDS(s) (n.size() >= strlen(s) && n.compare(n.size() - strlen(s), strlen(s), s) == 0)
    if (n == "neutral") return "neutral";
    if (VrmHas(n, "blink")) { if (VrmHas(n, "left") || ENDS("l")) return "blink_l"; if (VrmHas(n, "right") || ENDS("r")) return "blink_r"; return "blink"; }
    if (n == "a" || ENDS("phonemea") || ENDS("visaa") || n == "aa") return "a";
    if (n == "i" || ENDS("phonemei") || ENDS("visih") || n == "ih") return "i";
    if (n == "u" || ENDS("phonemeu") || ENDS("visou") || n == "ou") return "u";
    if (n == "e" || ENDS("phonemee") || ENDS("visee")) return "e";
    if (n == "o" || ENDS("phonemeo") || ENDS("visoh") || n == "oh") return "o";
    if (VrmHas(n, "happy") || VrmHas(n, "joy")) return "joy";
    if (VrmHas(n, "angry")) return "angry";
    if (VrmHas(n, "sad") || VrmHas(n, "sorrow")) return "sorrow";
    if (n == "fun" || VrmHas(n, "relax")) return "fun";
    if (n == "lookup") return "lookup"; if (n == "lookdown") return "lookdown"; if (n == "lookleft") return "lookleft"; if (n == "lookright") return "lookright";
    #undef ENDS
    return "unknown";
}
std::string VrmV3(float x, float y, float z) { return "{\"x\":" + Ftos(x) + ",\"y\":" + Ftos(y) + ",\"z\":" + Ftos(z) + "}"; }

void VrmCheckMissing(const std::map<std::string, int>& human, std::vector<std::string>& missing) {
    static const char* req[] = { "hips","spine","head","leftUpperLeg","leftLowerLeg","leftFoot","rightUpperLeg","rightLowerLeg","rightFoot",
        "leftUpperArm","leftLowerArm","leftHand","rightUpperArm","rightLowerArm","rightHand", NULL };
    for (int i = 0; req[i]; i++) if (!human.count(req[i])) missing.push_back(req[i]);
    if (!g_w3dVrm1) {
        if (!human.count("chest")) missing.push_back("chest");
        if (!human.count("neck")) missing.push_back("neck");
    }
}

void VrmHumanMap(Armature* arm, int nBones, std::map<std::string, int>& human, std::vector<std::string>& missing) {
    for (int j = 0; j < nBones; j++) { const std::string s = VrmSlot(arm->bones[j].name); if (!s.empty() && !human.count(s)) human[s] = j; }
    if (!human.count("hips")) for (int j = 0; j < nBones; j++) if (arm->bones[j].parent < 0) { human["hips"] = j; break; }
    // ranuras que faltan pero se deducen por la ESTRUCTURA: el hueso entre el muslo y el pie (o el brazo y la mano) es el tramo medio
    { static const char* sd[2] = { "left", "right" }; static const char* up[2] = { "UpperLeg", "UpperArm" }; static const char* lo[2] = { "LowerLeg", "LowerArm" }; static const char* en[2] = { "Foot", "Hand" };
      for (int q = 0; q < 2; q++) for (int s2 = 0; s2 < 2; s2++) {
        const std::string U = std::string(sd[s2]) + up[q], Lw = std::string(sd[s2]) + lo[q], E = std::string(sd[s2]) + en[q];
        if (human.count(Lw) || !human.count(U) || !human.count(E)) continue;
        const int mid = arm->bones[human[E]].parent;
        if (mid >= 0 && mid != human[U]) { int p = arm->bones[mid].parent; if (p == human[U]) human[Lw] = mid; }
      } }
    VrmCheckMissing(human, missing);
    if (!missing.empty()) { std::set<int> used; for (std::map<std::string, int>::const_iterator it = human.begin(); it != human.end(); ++it) used.insert(it->second);
        std::string l; int n = 0; for (int j = 0; j < nBones && n < 60; j++) if (!used.count(j)) { l += (n ? ", " : "") + arm->bones[j].name; n++; }
        w3dLogf("ExportVRM: huesos SIN asignar a una ranura humanoide: %s", l.c_str()); }

}
// ---------------------------------------------------------------------------
//  DATOS VRM ORIGINALES: cuando el armature trae la tabla
//  animation/W3dVrm.h se usan SUS ranuras humanoides, SUS expresiones con los binds
//  originales y SUS metadatos. La heuristica VrmSlot/VrmPreset queda solo como
//  respaldo para modelos sin datos (creados en Whisk3D o importados antes de v13).
// ---------------------------------------------------------------------------
// los pulgares cambian de nombre: 0.x Proximal/Intermediate = 1.0 Metacarpal/Proximal. spec = origen de los datos
std::string VrmSlotFor(const std::string& slot, int spec) {
    const size_t at = slot.find("Thumb");
    if (at == std::string::npos) return slot;
    const std::string head = slot.substr(0, at + 5), part = slot.substr(at + 5);
    if (g_w3dVrm1 && spec == 1) { if (part == "Proximal") return head + "Metacarpal"; if (part == "Intermediate") return head + "Proximal"; }
    if (!g_w3dVrm1 && spec == 2) { if (part == "Metacarpal") return head + "Proximal"; if (part == "Proximal") return head + "Intermediate"; }
    return slot;
}
void VrmHumanMapSaved(const W3dVrmData* vd, Armature* arm, int nBones, std::map<std::string, int>& human, std::vector<std::string>& missing) {
    if (!vd || vd->human.empty()) { VrmHumanMap(arm, nBones, human, missing); return; }
    std::map<std::string, int> byName;
    for (int j = 0; j < nBones; j++) if (!byName.count(arm->bones[j].name)) byName[arm->bones[j].name] = j;
    for (size_t i = 0; i < vd->human.size(); i++) {
        std::map<std::string, int>::const_iterator it = byName.find(vd->human[i].bone);
        if (it != byName.end()) human[VrmSlotFor(vd->human[i].slot, vd->spec)] = it->second;
    }
    VrmCheckMissing(human, missing);
}
std::string VrmMetaJson(const std::vector<W3dVrmMetaField>& f) {
    std::string s = "{";
    bool first = true;
    for (size_t i = 0; i < f.size(); i++) {
        if (f[i].key.empty()) continue;
        if (!first) s += ",";
        first = false;
        s += "\"" + Jesc(f[i].key) + "\":";
        if (f[i].type == W3dVrmMetaField::Num) s += Ftos(f[i].num);
        else if (f[i].type == W3dVrmMetaField::Bool) s += f[i].b ? "true" : "false";
        else if (f[i].type == W3dVrmMetaField::List) {
            s += "[";
            for (size_t k = 0; k < f[i].list.size(); k++) { if (k) s += ","; s += "\"" + Jesc(f[i].list[k]) + "\""; }
            s += "]";
        } else s += "\"" + Jesc(f[i].s) + "\"";
    }
    return s + "}";
}
std::string VrmMeta0Json(const W3dVrmData* vd, const std::string& title, int thumbTexture) {
    std::vector<W3dVrmMetaField> f = vd ? vd->meta.fields0 : std::vector<W3dVrmMetaField>();
    if (!W3dVrmMetaFind(f, "title")) W3dVrmMetaAddStr(f, "title", title);
    if (!W3dVrmMetaFind(f, "version")) W3dVrmMetaAddStr(f, "version", "1.0");
    if (!W3dVrmMetaFind(f, "author")) W3dVrmMetaAddStr(f, "author", "");
    if (!W3dVrmMetaFind(f, "contactInformation")) W3dVrmMetaAddStr(f, "contactInformation", "");
    if (!W3dVrmMetaFind(f, "reference")) W3dVrmMetaAddStr(f, "reference", "");
    if (!W3dVrmMetaFind(f, "allowedUserName")) W3dVrmMetaAddStr(f, "allowedUserName", "OnlyAuthor");
    if (!W3dVrmMetaFind(f, "violentUssageName")) W3dVrmMetaAddStr(f, "violentUssageName", "Disallow");
    if (!W3dVrmMetaFind(f, "sexualUssageName")) W3dVrmMetaAddStr(f, "sexualUssageName", "Disallow");
    if (!W3dVrmMetaFind(f, "commercialUssageName")) W3dVrmMetaAddStr(f, "commercialUssageName", "Disallow");
    if (!W3dVrmMetaFind(f, "otherPermissionUrl")) W3dVrmMetaAddStr(f, "otherPermissionUrl", "");
    if (!W3dVrmMetaFind(f, "licenseName")) W3dVrmMetaAddStr(f, "licenseName", "Redistribution_Prohibited");
    if (!W3dVrmMetaFind(f, "otherLicenseUrl")) W3dVrmMetaAddStr(f, "otherLicenseUrl", "");
    if (thumbTexture >= 0) W3dVrmMetaAddNum(f, "texture", thumbTexture);
    return VrmMetaJson(f);
}
std::string VrmMeta1Json(const W3dVrmData* vd, const std::string& title, int thumbImage) {
    std::vector<W3dVrmMetaField> f = vd ? vd->meta.fields1 : std::vector<W3dVrmMetaField>();
    if (!W3dVrmMetaFind(f, "name")) W3dVrmMetaAddStr(f, "name", title);
    if (!W3dVrmMetaFind(f, "version")) W3dVrmMetaAddStr(f, "version", "1.0");
    if (!W3dVrmMetaFind(f, "authors")) {
        W3dVrmMetaField a; a.key = "authors"; a.type = W3dVrmMetaField::List; a.list.push_back("Whisk3D"); f.push_back(a);
    }
    if (!W3dVrmMetaFind(f, "licenseUrl")) W3dVrmMetaAddStr(f, "licenseUrl", "https://vrm.dev/licenses/1.0/");
    if (!W3dVrmMetaFind(f, "avatarPermission")) W3dVrmMetaAddStr(f, "avatarPermission", "onlyAuthor");
    if (!W3dVrmMetaFind(f, "commercialUsage")) W3dVrmMetaAddStr(f, "commercialUsage", "personalNonProfit");
    if (!W3dVrmMetaFind(f, "creditNotation")) W3dVrmMetaAddStr(f, "creditNotation", "required");
    if (!W3dVrmMetaFind(f, "allowRedistribution")) W3dVrmMetaAddBool(f, "allowRedistribution", false);
    if (!W3dVrmMetaFind(f, "modification")) W3dVrmMetaAddStr(f, "modification", "prohibited");
    if (thumbImage >= 0) W3dVrmMetaAddNum(f, "thumbnailImage", thumbImage);
    return VrmMetaJson(f);
}
// (malla, indice de shape key) de un bind, buscando por nombre y cayendo al indice guardado
int VrmBindShape(const Mesh* m, const W3dVrmBind& b) {
    for (size_t k = 0; k < m->shapeKeys.size(); k++) if (m->shapeKeys[k].name == b.shape) return (int)k;
    if (b.shapeIndex >= 0 && b.shapeIndex < (int)m->shapeKeys.size()) return b.shapeIndex;
    return -1;
}
const char* Vrm1Preset(const std::string& p0);   // (definida mas abajo: 0.x -> 1.0)
const char* Vrm0PresetFrom1(const std::string& p1) {   // 1.0 -> presetName de 0.x
    if (p1 == "happy") return "joy"; if (p1 == "angry") return "angry"; if (p1 == "sad") return "sorrow"; if (p1 == "relaxed") return "fun";
    if (p1 == "aa") return "a"; if (p1 == "ih") return "i"; if (p1 == "ou") return "u"; if (p1 == "ee") return "e"; if (p1 == "oh") return "o";
    if (p1 == "blink") return "blink"; if (p1 == "blinkLeft") return "blink_l"; if (p1 == "blinkRight") return "blink_r";
    if (p1 == "lookUp") return "lookup"; if (p1 == "lookDown") return "lookdown"; if (p1 == "lookLeft") return "lookleft"; if (p1 == "lookRight") return "lookright";
    if (p1 == "neutral") return "neutral";
    return "unknown";
}
int VrmFindMat(const std::string& name, int fallback, const std::vector<Material*>& mats) {
    if (!name.empty()) {
        for (size_t i = 0; i < mats.size(); i++)
            if (mats[i] && mats[i]->name == name) return (int)i;
    }
    if (fallback >= 0 && fallback < (int)mats.size() && mats[fallback]) return fallback;
    return -1;
}
std::string VrmFloatList(const std::vector<float>& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); i++) { if (i) s += ","; s += Ftos(v[i]); }
    s += "]";
    return s;
}
std::string VrmMatValues0(const W3dVrmExpr& e, const std::vector<Material*>& mats) {
    std::string out;
    for (size_t k = 0; k < e.colorBinds.size(); k++) {
        const W3dVrmColorBind& b = e.colorBinds[k];
        const int mi = VrmFindMat(b.material, b.materialIndex, mats);
        if (mi < 0) continue;
        std::string prop = b.prop;
        if (prop.empty()) prop = W3dVrmColorTypeToProp(b.type);
        if (prop.empty()) continue;
        if (!out.empty()) out += ",";
        out += "{\"materialName\":\"" + Jesc(mats[mi]->name) + "\",\"propertyName\":\"" + Jesc(prop) +
               "\",\"targetValue\":" + VrmFloatList(b.target) + "}";
    }
    for (size_t k = 0; k < e.texBinds.size(); k++) {
        const W3dVrmTexBind& b = e.texBinds[k];
        const int mi = VrmFindMat(b.material, b.materialIndex, mats);
        if (mi < 0) continue;
        const std::string prop = b.prop.empty() ? std::string("_MainTex_ST") : b.prop;
        if (!out.empty()) out += ",";
        out += "{\"materialName\":\"" + Jesc(mats[mi]->name) + "\",\"propertyName\":\"" + Jesc(prop) +
               "\",\"targetValue\":" + VrmFloatList(b.target) + "}";
    }
    return out;
}
std::string VrmColorBinds1(const W3dVrmExpr& e, const std::vector<Material*>& mats) {
    std::string out;
    for (size_t k = 0; k < e.colorBinds.size(); k++) {
        const W3dVrmColorBind& b = e.colorBinds[k];
        const int mi = VrmFindMat(b.material, b.materialIndex, mats);
        if (mi < 0) continue;
        std::string type = b.type;
        if (type.empty()) type = W3dVrmColorPropToType(b.prop);
        if (type.empty()) continue;
        float tv[4] = { 0, 0, 0, 1 };
        for (int q = 0; q < 4 && q < (int)b.target.size(); q++) tv[q] = b.target[(size_t)q];
        if (!out.empty()) out += ",";
        out += "{\"material\":" + Itos((long)mi) + ",\"type\":\"" + Jesc(type) + "\",\"targetValue\":[" +
               Ftos(tv[0]) + "," + Ftos(tv[1]) + "," + Ftos(tv[2]) + "," + Ftos(tv[3]) + "]}";
    }
    return out;
}
std::string VrmTexBinds1(const W3dVrmExpr& e, const std::vector<Material*>& mats) {
    std::string out;
    std::set<int> used;
    // el bind de textura principal de 0.x es _MainTex_ST; el resto solo si el material no tiene uno mejor
    for (int pass = 0; pass < 2; pass++) {
        for (size_t k = 0; k < e.texBinds.size(); k++) {
            const W3dVrmTexBind& b = e.texBinds[k];
            const bool preferred = b.prop.empty() || b.prop == "_MainTex_ST";
            if ((pass == 0) != preferred) continue;
            const int mi = VrmFindMat(b.material, b.materialIndex, mats);
            if (mi < 0 || used.count(mi)) continue;
            float sx = 1.0f, sy = 1.0f, ox = 0.0f, oy = 0.0f;
            if (b.target.size() > 0) sx = b.target[0];
            if (b.target.size() > 1) sy = b.target[1];
            if (b.target.size() > 2) ox = b.target[2];
            if (b.target.size() > 3) oy = b.target[3];
            used.insert(mi);
            if (!out.empty()) out += ",";
            out += "{\"material\":" + Itos((long)mi) + ",\"scale\":[" + Ftos(sx) + "," + Ftos(sy) +
                   "],\"offset\":[" + Ftos(ox) + "," + Ftos(oy) + "]}";
        }
    }
    return out;
}
std::string VrmExprs0Json(const W3dVrmData* vd, const std::vector< std::pair<int, Mesh*> >& meshIds,
                          const std::vector<Material*>& mats) {
    std::map<std::string, size_t> pos;
    for (size_t i = 0; i < meshIds.size(); i++) if (!pos.count(meshIds[i].second->name)) pos[meshIds[i].second->name] = i;
    std::string groups;
    for (size_t i = 0; i < vd->exprs.size(); i++) {
        const W3dVrmExpr& e = vd->exprs[i];
        std::string bs;
        for (size_t k = 0; k < e.binds.size(); k++) {
            const W3dVrmBind& b = e.binds[k];
            std::map<std::string, size_t>::const_iterator it = pos.find(b.mesh);
            if (it == pos.end()) continue;
            Mesh* m = meshIds[it->second].second;
            const int sk = VrmBindShape(m, b);
            if (sk < 0) continue;
            if (!bs.empty()) bs += ",";
            bs += "{\"mesh\":" + Itos(meshIds[it->second].first) + ",\"index\":" + Itos(sk) + ",\"weight\":" + Ftos(b.weight * 100.0f) + "}";
        }
        if (i) groups += ",";
        std::string preset;
        if (vd->spec == 2) preset = e.isPreset ? Vrm0PresetFrom1(e.preset.empty() ? e.name : e.preset) : std::string("unknown");
        else preset = e.preset.empty() ? std::string("unknown") : e.preset;
        groups += "{\"name\":\"" + Jesc(e.name.empty() ? preset : e.name) + "\",\"presetName\":\"" + Jesc(preset) +
                  "\",\"binds\":[" + bs + "],\"materialValues\":[" + VrmMatValues0(e, mats) + "]";
        if (e.isBinary) groups += ",\"isBinary\":true";
        groups += "}";
    }
    return groups;
}
void VrmExprs1Json(const W3dVrmData* vd, const std::vector< std::pair<int, Mesh*> >& meshIds, const std::vector<int>& meshNodes,
                   const std::vector<Material*>& mats, std::string& pre, std::string& cus) {
    std::map<std::string, size_t> pos;
    for (size_t i = 0; i < meshIds.size(); i++) if (!pos.count(meshIds[i].second->name)) pos[meshIds[i].second->name] = i;
    std::set<std::string> usedPre, usedCus;
    for (size_t i = 0; i < vd->exprs.size(); i++) {
        const W3dVrmExpr& e = vd->exprs[i];
        std::string bs;
        for (size_t k = 0; k < e.binds.size(); k++) {
            const W3dVrmBind& b = e.binds[k];
            std::map<std::string, size_t>::const_iterator it = pos.find(b.mesh);
            if (it == pos.end() || it->second >= meshNodes.size()) continue;
            Mesh* m = meshIds[it->second].second;
            const int sk = VrmBindShape(m, b);
            if (sk < 0) continue;
            if (!bs.empty()) bs += ",";
            bs += "{\"node\":" + Itos(meshNodes[it->second]) + ",\"index\":" + Itos(sk) + ",\"weight\":" + Ftos(b.weight) + "}";
        }
        std::string key = e.isPreset ? (e.preset.empty() ? e.name : e.preset) : e.name;
        bool asPreset = e.isPreset;
        if (vd->spec == 1) {   // venia de 0.x: su presetName se traduce al nombre de 1.0
            const char* p1 = Vrm1Preset(e.preset);
            if (p1 && *p1) { asPreset = true; key = p1; }
            else { asPreset = false; key = e.name.empty() ? std::string("Expression") : e.name; }
        }
        if (key.empty()) key = "Expression";
        std::set<std::string>& used = asPreset ? usedPre : usedCus;
        std::string uniq = key; int n = 2;
        while (used.count(uniq)) { char b[32]; snprintf(b, sizeof(b), "_%d", n++); uniq = key + b; }
        used.insert(uniq);
        std::string obj = "{\"morphTargetBinds\":[" + bs + "]";
        const std::string cb = VrmColorBinds1(e, mats);
        const std::string tb = VrmTexBinds1(e, mats);
        if (!cb.empty()) obj += ",\"materialColorBinds\":[" + cb + "]";
        if (!tb.empty()) obj += ",\"textureTransformBinds\":[" + tb + "]";
        if (e.isBinary) obj += ",\"isBinary\":true";
        if (!e.overrideBlink.empty()) obj += ",\"overrideBlink\":\"" + Jesc(e.overrideBlink) + "\"";
        if (!e.overrideLookAt.empty()) obj += ",\"overrideLookAt\":\"" + Jesc(e.overrideLookAt) + "\"";
        if (!e.overrideMouth.empty()) obj += ",\"overrideMouth\":\"" + Jesc(e.overrideMouth) + "\"";
        obj += "}";
        std::string& out = asPreset ? pre : cus;
        if (!out.empty()) out += ",";
        out += "\"" + Jesc(uniq) + "\":" + obj;
    }
}

// ---- mirada y primera persona (sin datos del archivo salen los valores de siempre) ----
static std::string VrmRange0Json(const W3dVrmRange& r) {
    std::string c;
    for (size_t i = 0; i < r.curve.size(); i++) { if (i) c += ","; c += Ftos(r.curve[i]); }
    if (c.empty()) c = "0,0,0,1,1,1,1,0";   // la curva lineal de UniVRM
    return "{\"curve\":[" + c + "],\"xRange\":" + Ftos(r.inputMax) + ",\"yRange\":" + Ftos(r.outputScale) + "}";
}
static std::string VrmRange1Json(const W3dVrmRange& r) {
    return "{\"inputMaxValue\":" + Ftos(r.inputMax) + ",\"outputScale\":" + Ftos(r.outputScale) + "}";
}
// meshIds[i] y meshNodes[i] son la misma malla. nodes: true = VRM 1.0 (por nodo), false = 0.x (por malla)
static std::string VrmMeshAnnoJson(const W3dVrmData* vd, const std::vector< std::pair<int, Mesh*> >& meshIds,
                                   const std::vector<int>* nodes) {
    std::string out;
    if (!vd) return out;
    for (size_t i = 0; i < meshIds.size(); i++) {
        if (nodes && i >= nodes->size()) break;
        for (size_t k = 0; k < vd->fpMeshes.size(); k++) {
            if (vd->fpMeshes[k].mesh != meshIds[i].second->name) continue;
            const std::string& t = vd->fpMeshes[k].type;
            if (!out.empty()) out += ",";
            if (nodes) out += "{\"node\":" + Itos((*nodes)[i]) + ",\"type\":\"" + Jesc(t) + "\"}";
            else {
                const char* f = (t == "both") ? "Both" : (t == "thirdPersonOnly") ? "ThirdPersonOnly" : (t == "firstPersonOnly") ? "FirstPersonOnly" : "Auto";
                out += "{\"mesh\":" + Itos(meshIds[i].first) + ",\"firstPersonFlag\":\"" + f + "\"}";
            }
            break;
        }
    }
    return out;
}

// devuelve el objeto JSON de la extension VRM; 'missing' lista los huesos humanoides obligatorios que no se encontraron
std::string BuildVrmJson(Armature* arm, int nBones, const std::vector< std::pair<int, Mesh*> >& meshIds, size_t nMats,
                         const std::vector<Material*>& mats, const std::string& title, std::vector<std::string>& missing,
                         const std::vector<std::string>* matProps = NULL, int thumbTexture = -1) {
    std::map<std::string, int> human;
    const W3dVrmData* vd = W3dVrmOf(arm);
    VrmHumanMapSaved(vd, arm, nBones, human, missing);
    std::string hb;
    for (std::map<std::string, int>::const_iterator it = human.begin(); it != human.end(); ++it) {
        if (!hb.empty()) hb += ",";
        hb += "{\"bone\":\"" + it->first + "\",\"node\":" + Itos(it->second) + ",\"useDefaultValues\":true}";
    }
    std::string v = "{\"exporterVersion\":\"Whisk3D\",\"specVersion\":\"0.0\"";
    v += ",\"meta\":" + VrmMeta0Json(vd, title, thumbTexture);
    const W3dVrmHumanParams hp = (vd && !vd->human.empty()) ? vd->hp : W3dVrmHumanParams();
    v += ",\"humanoid\":{\"humanBones\":[" + hb + "],\"armStretch\":" + Ftos(hp.armStretch) + ",\"legStretch\":" + Ftos(hp.legStretch) +
         ",\"upperArmTwist\":" + Ftos(hp.upperArmTwist) + ",\"lowerArmTwist\":" + Ftos(hp.lowerArmTwist) +
         ",\"upperLegTwist\":" + Ftos(hp.upperLegTwist) + ",\"lowerLegTwist\":" + Ftos(hp.lowerLegTwist) +
         ",\"feetSpacing\":" + Ftos(hp.feetSpacing) + ",\"hasTranslationDoF\":" + (hp.hasTranslationDoF ? "true" : "false") + "}";
    int fpNode = human.count("head") ? human["head"] : -1;
    if (vd && !vd->fpBone.empty())
        for (int j = 0; j < nBones; j++) if (arm->bones[j].name == vd->fpBone) { fpNode = j; break; }
    const bool hasLook = vd && vd->lookAt.present;
    const float* lo = hasLook ? vd->lookAt.offset : NULL;
    v += ",\"firstPerson\":{\"firstPersonBone\":" + Itos(fpNode) + ",\"firstPersonBoneOffset\":" + (lo ? VrmV3(lo[0], lo[1], -lo[2]) : VrmV3(0, 0.06f, 0)) +
         ",\"meshAnnotations\":[" + VrmMeshAnnoJson(vd, meshIds, NULL) + "],\"lookAtTypeName\":\"" + (hasLook && vd->lookAt.expression ? "BlendShape" : "Bone") + "\"";
    if (hasLook)
        v += ",\"lookAtHorizontalInner\":" + VrmRange0Json(vd->lookAt.hIn) + ",\"lookAtHorizontalOuter\":" + VrmRange0Json(vd->lookAt.hOut) +
             ",\"lookAtVerticalDown\":" + VrmRange0Json(vd->lookAt.vDown) + ",\"lookAtVerticalUp\":" + VrmRange0Json(vd->lookAt.vUp);
    v += "}";

    // expresiones: las ORIGINALES del VRM (binds incluidos) o, si el modelo no trae datos, una por NOMBRE de shape key
    std::string groups;
    if (vd && (vd->fromVrm || !vd->exprs.empty())) {   // (tambien las creadas en el panel)
        groups = VrmExprs0Json(vd, meshIds, mats);
    } else {
    std::vector<std::string> names; std::map<std::string, std::vector< std::pair<int, int> > > binds;
    for (size_t mi = 0; mi < meshIds.size(); mi++) for (size_t k = 0; k < meshIds[mi].second->shapeKeys.size(); k++) {
        const std::string& nm = meshIds[mi].second->shapeKeys[k].name;
        if (!binds.count(nm)) names.push_back(nm);
        binds[nm].push_back(std::make_pair(meshIds[mi].first, (int)k));
    }
    std::map<std::string, bool> used;
    for (size_t i = 0; i < names.size(); i++) {
        std::string preset = VrmPreset(names[i]);
        if (preset != "unknown" && used[preset]) preset = "unknown";   // un preset solo puede aparecer una vez
        used[preset] = true;
        std::string bs; const std::vector< std::pair<int, int> >& b = binds[names[i]];
        for (size_t q = 0; q < b.size(); q++) { if (q) bs += ","; bs += "{\"mesh\":" + Itos(b[q].first) + ",\"index\":" + Itos(b[q].second) + ",\"weight\":100}"; }
        if (i) groups += ",";
        groups += "{\"name\":\"" + Jesc(names[i]) + "\",\"presetName\":\"" + preset + "\",\"binds\":[" + bs + "],\"materialValues\":[]}";
    }
    }
    v += ",\"blendShapeMaster\":{\"blendShapeGroups\":[" + groups + "]}";

    // springs y colliders (VRM 0.x: colliderGroups por NODO + boneGroups por raiz)
    std::string cgs, bgs;
    const W3dSpringList* L = W3dSpringListOf(arm); const W3dSpringColList* C = W3dSpringColsOf(arm);
    std::map<std::string, int> idxOf; for (int j = 0; j < nBones; j++) idxOf[arm->bones[j].name] = j;
    std::map<int, std::string> colJson; std::map<int, unsigned> colBits; std::map<int, int> cgIndex;
    if (C) for (size_t c = 0; c < C->size(); c++) {
        std::map<std::string, int>::const_iterator it = idxOf.find((*C)[c].bone); if (it == idxOf.end()) continue;
        const W3dSpringCol& sc = (*C)[c]; std::string& js = colJson[it->second]; colBits[it->second] |= sc.groups;
        const int pts = sc.capsule ? 3 : 1;   // VRM 0.x solo tiene esferas: la capsula se aproxima con 3
        for (int q = 0; q < pts; q++) {
            const float t = (pts == 1) ? 0.0f : q * 0.5f;
            Vector3 o(sc.offset.x + (sc.tail.x - sc.offset.x) * t, sc.offset.y + (sc.tail.y - sc.offset.y) * t, sc.offset.z + (sc.tail.z - sc.offset.z) * t);
            if (!js.empty()) js += ",";
            js += "{\"offset\":" + VrmV3(o.x, o.y, o.z) + ",\"radius\":" + Ftos(sc.radius) + "}";
        }
    }
    for (std::map<int, std::string>::const_iterator it = colJson.begin(); it != colJson.end(); ++it) {
        if (!cgs.empty()) cgs += ",";
        cgIndex[it->first] = (int)cgIndex.size();
        cgs += "{\"node\":" + Itos(it->first) + ",\"colliders\":[" + it->second + "]}";
    }
    if (L) {
        std::map<int, const W3dSpringParams*> on;
        for (size_t k = 0; k < L->size(); k++) { std::map<std::string, int>::const_iterator it = idxOf.find((*L)[k].first); if (it != idxOf.end() && (*L)[k].second.enabled) on[it->second] = &(*L)[k].second; }
        struct K { static std::string Of(const W3dSpringParams& p) { char b[256]; snprintf(b, sizeof(b), "%.5g|%.5g|%.5g|%.5g|%.5g|%.5g|%.5g|%u", p.stiffness, p.drag, p.gravityPower, p.gravityDir.x, p.gravityDir.y, p.gravityDir.z, p.hitRadius, p.colMask); return b; } };
        std::vector<std::string> keys; std::map<std::string, std::vector<int> > roots; std::map<std::string, const W3dSpringParams*> sample;
        for (std::map<int, const W3dSpringParams*>::const_iterator it = on.begin(); it != on.end(); ++it) {
            const std::string key = K::Of(*it->second); const int par = arm->bones[it->first].parent;
            if (par >= 0 && on.count(par) && K::Of(*on[par]) == key) continue;   // el padre ya simula este tramo (VRM 0.x simula todo el subarbol)
            if (!roots.count(key)) { keys.push_back(key); sample[key] = it->second; }
            roots[key].push_back(it->first);
        }
        for (size_t g = 0; g < keys.size(); g++) {
            const W3dSpringParams& p = *sample[keys[g]]; std::string bl, cl;
            for (size_t q = 0; q < roots[keys[g]].size(); q++) { if (q) bl += ","; bl += Itos(roots[keys[g]][q]); }
            for (std::map<int, unsigned>::const_iterator it = colBits.begin(); it != colBits.end(); ++it)
                if (it->second & p.colMask) { if (!cl.empty()) cl += ","; cl += Itos(cgIndex[it->first]); }
            if (g) bgs += ",";
            bgs += "{\"comment\":\"\",\"stiffiness\":" + Ftos(p.stiffness) + ",\"gravityPower\":" + Ftos(p.gravityPower) + ",\"gravityDir\":" +
                   VrmV3(p.gravityDir.x, p.gravityDir.y, p.gravityDir.z) + ",\"dragForce\":" + Ftos(p.drag) + ",\"center\":-1,\"hitRadius\":" + Ftos(p.hitRadius) +
                   ",\"bones\":[" + bl + "],\"colliderGroups\":[" + cl + "]}";
        }
    }
    v += ",\"secondaryAnimation\":{\"boneGroups\":[" + bgs + "],\"colliderGroups\":[" + cgs + "]}";
    std::string mp;
    for (size_t i = 0; i < nMats; i++) {
        if (i) mp += ",";
        if (matProps && i < matProps->size() && !(*matProps)[i].empty()) { mp += (*matProps)[i]; continue; }   // un material MToon
        mp += "{\"name\":\"Material" + Itos((long)i) + "\",\"renderQueue\":2000,\"shader\":\"VRM_USE_GLTFSHADER\",\"floatProperties\":{},\"vectorProperties\":{},\"textureProperties\":{},\"keywordMap\":{},\"tagMap\":{}}";
    }
    v += ",\"materialProperties\":[" + mp + "]}";
    return v;
}

// ---------------------------------------------------------------------------------------------------
//  VRM 1.0: VRMC_vrm (humanoid con nodos, expresiones con morphTargetBinds por NODO) + VRMC_springBone
//  (colliders esfera/capsula, colliderGroups y springs = cadenas de joints con parametros por joint).
//  El modelo se envuelve en un nodo raiz girado 180 grados en Y: VRM 1.0 mira a +Z, VRM 0.x (y lo importado) a -Z.
// ---------------------------------------------------------------------------------------------------
std::string VrmV3a(float x, float y, float z) { return "[" + Ftos(x) + "," + Ftos(y) + "," + Ftos(z) + "]"; }
const char* Vrm1Preset(const std::string& p0) {   // preset de 0.x -> nombre de expresion de 1.0 ("" = custom)
    if (p0 == "joy") return "happy"; if (p0 == "angry") return "angry"; if (p0 == "sorrow") return "sad"; if (p0 == "fun") return "relaxed";
    if (p0 == "a") return "aa"; if (p0 == "i") return "ih"; if (p0 == "u") return "ou"; if (p0 == "e") return "ee"; if (p0 == "o") return "oh";
    if (p0 == "blink") return "blink"; if (p0 == "blink_l") return "blinkLeft"; if (p0 == "blink_r") return "blinkRight";
    if (p0 == "lookup") return "lookUp"; if (p0 == "lookdown") return "lookDown"; if (p0 == "lookleft") return "lookLeft"; if (p0 == "lookright") return "lookRight";
    if (p0 == "neutral") return "neutral";
    return "";
}
// devuelve las dos extensiones ("VRMC_vrm" y, si hay springs/colliders, "VRMC_springBone") como texto JSON "\"k\":{...},\"k2\":{...}"
std::string BuildVrm1Json(Armature* arm, int nBones, const std::vector< std::pair<int, Mesh*> >& meshIds, const std::vector<int>& meshNodes,
                          const std::vector<Material*>& mats, const std::string& title, std::vector<std::string>& missing,
                          std::string& usedList, int thumbImage = -1) {
    std::map<std::string, int> human; const W3dVrmData* vd = W3dVrmOf(arm); VrmHumanMapSaved(vd, arm, nBones, human, missing);
    std::string hb;
    for (std::map<std::string, int>::const_iterator it = human.begin(); it != human.end(); ++it) { if (!hb.empty()) hb += ","; hb += "\"" + it->first + "\":{\"node\":" + Itos(it->second) + "}"; }
    std::string v = "\"VRMC_vrm\":{\"specVersion\":\"1.0\",\"meta\":" + VrmMeta1Json(vd, title, thumbImage);
    v += ",\"humanoid\":{\"humanBones\":{" + hb + "}}";
    { const std::string an = VrmMeshAnnoJson(vd, meshIds, &meshNodes);
      v += an.empty() ? std::string(",\"firstPerson\":{}") : ",\"firstPerson\":{\"meshAnnotations\":[" + an + "]}"; }
    if (vd && vd->lookAt.present) {
        const W3dVrmLookAt& l = vd->lookAt;
        // el offset interno ya esta en el marco local del hueso (ver ImportVrmData): en 1.0 va tal cual, sin mirar el origen
        const float z = l.offset[2];
        v += ",\"lookAt\":{\"type\":\"" + std::string(l.expression ? "expression" : "bone") + "\",\"offsetFromHeadBone\":" + VrmV3a(l.offset[0], l.offset[1], z) +
             ",\"rangeMapHorizontalInner\":" + VrmRange1Json(l.hIn) + ",\"rangeMapHorizontalOuter\":" + VrmRange1Json(l.hOut) +
             ",\"rangeMapVerticalDown\":" + VrmRange1Json(l.vDown) + ",\"rangeMapVerticalUp\":" + VrmRange1Json(l.vUp) + "}";
    }
    else if (human.count("head")) v += ",\"lookAt\":{\"type\":\"bone\",\"offsetFromHeadBone\":[0,0.06,0],\"rangeMapHorizontalInner\":{\"inputMaxValue\":90,\"outputScale\":10},"
        "\"rangeMapHorizontalOuter\":{\"inputMaxValue\":90,\"outputScale\":10},\"rangeMapVerticalDown\":{\"inputMaxValue\":90,\"outputScale\":10},\"rangeMapVerticalUp\":{\"inputMaxValue\":90,\"outputScale\":10}}";
    // expresiones: las ORIGINALES del VRM o, sin datos, una por NOMBRE de shape key
    std::string pre, cus;
    if (vd && (vd->fromVrm || !vd->exprs.empty())) {
        VrmExprs1Json(vd, meshIds, meshNodes, mats, pre, cus);
    } else {
    std::vector<std::string> names; std::map<std::string, std::vector< std::pair<int, int> > > binds;
    for (size_t mi = 0; mi < meshIds.size(); mi++) for (size_t k = 0; k < meshIds[mi].second->shapeKeys.size(); k++) {
        const std::string& nm = meshIds[mi].second->shapeKeys[k].name;
        if (!binds.count(nm)) names.push_back(nm);
        binds[nm].push_back(std::make_pair((int)mi, (int)k));
    }
    std::map<std::string, bool> used;
    for (size_t i = 0; i < names.size(); i++) {
        std::string pn = Vrm1Preset(VrmPreset(names[i])); if (!pn.empty() && used[pn]) pn.clear();
        std::string bs; const std::vector< std::pair<int, int> >& b = binds[names[i]];
        for (size_t q = 0; q < b.size(); q++) { if (q) bs += ","; bs += "{\"node\":" + Itos(meshNodes[b[q].first]) + ",\"index\":" + Itos(b[q].second) + ",\"weight\":1}"; }
        if (!pn.empty()) { used[pn] = true; if (!pre.empty()) pre += ","; pre += "\"" + pn + "\":{\"morphTargetBinds\":[" + bs + "]}"; }
        else { std::string cn = Jesc(names[i]); if (!cus.empty()) cus += ","; cus += "\"" + cn + "\":{\"morphTargetBinds\":[" + bs + "]}"; }
    }
    }
    v += ",\"expressions\":{\"preset\":{" + pre + "}" + (cus.empty() ? std::string() : ",\"custom\":{" + cus + "}") + "}}";
    usedList = "\"VRMC_vrm\"";

    // springs + colliders
    const W3dSpringList* L = W3dSpringListOf(arm); const W3dSpringColList* C = W3dSpringColsOf(arm);
    std::map<std::string, int> idxOf; for (int j = 0; j < nBones; j++) idxOf[arm->bones[j].name] = j;
    std::string cols, cgs, sps; int nCol = 0; std::map<int, std::vector<int> > colsOfNode; std::map<int, unsigned> colBits; std::map<int, int> cgIndex;
    if (C) for (size_t c = 0; c < C->size(); c++) {
        std::map<std::string, int>::const_iterator it = idxOf.find((*C)[c].bone); if (it == idxOf.end()) continue;
        const W3dSpringCol& sc = (*C)[c];
        if (nCol) cols += ",";
        cols += "{\"node\":" + Itos(it->second) + ",\"shape\":{";
        if (sc.capsule) cols += "\"capsule\":{\"offset\":" + VrmV3a(sc.offset.x, sc.offset.y, sc.offset.z) + ",\"radius\":" + Ftos(sc.radius) + ",\"tail\":" + VrmV3a(sc.tail.x, sc.tail.y, sc.tail.z) + "}";
        else cols += "\"sphere\":{\"offset\":" + VrmV3a(sc.offset.x, sc.offset.y, sc.offset.z) + ",\"radius\":" + Ftos(sc.radius) + "}";
        cols += "}}";
        colsOfNode[it->second].push_back(nCol++); colBits[it->second] |= sc.groups;
    }
    for (std::map<int, std::vector<int> >::const_iterator it = colsOfNode.begin(); it != colsOfNode.end(); ++it) {
        std::string l; for (size_t q = 0; q < it->second.size(); q++) { if (q) l += ","; l += Itos(it->second[q]); }
        if (!cgs.empty()) cgs += ",";
        cgIndex[it->first] = (int)cgIndex.size();
        cgs += "{\"name\":\"" + Jesc(arm->bones[it->first].name) + "\",\"colliders\":[" + l + "]}";
    }
    if (L) {
        std::map<int, const W3dSpringParams*> on;
        for (size_t k = 0; k < L->size(); k++) { std::map<std::string, int>::const_iterator it = idxOf.find((*L)[k].first); if (it != idxOf.end() && (*L)[k].second.enabled) on[it->second] = &(*L)[k].second; }
        std::map<int, std::vector<int> > kids; for (int j = 0; j < nBones; j++) if (arm->bones[j].parent >= 0) kids[arm->bones[j].parent].push_back(j);
        int nSp = 0;
        for (std::map<int, const W3dSpringParams*>::const_iterator it = on.begin(); it != on.end(); ++it) {
            const int par = arm->bones[it->first].parent;
            // inicio de cadena: el padre no simula, o el padre se ramifica (esta rama es otra spring)
            if (par >= 0 && on.count(par)) { int cnt = 0; const std::vector<int>& ks = kids[par]; for (size_t q = 0; q < ks.size(); q++) if (on.count(ks[q])) cnt++; if (cnt == 1) continue; }
            std::vector<int> chain; int cur = it->first; unsigned mask = 0;
            for (int guard = 0; guard < nBones; guard++) {
                chain.push_back(cur); mask |= on[cur]->colMask;
                const std::vector<int>& ks = kids[cur]; int nx = -1, cnt = 0;
                for (size_t q = 0; q < ks.size(); q++) if (on.count(ks[q])) { nx = ks[q]; cnt++; }
                if (cnt != 1) break;
                cur = nx;
            }
            // joint final: el primer hijo del ultimo (la punta de la cadena); sin hijos, el ultimo queda como esta
            { const std::vector<int>& ks = kids[chain.back()]; if (!ks.empty() && !on.count(ks[0])) chain.push_back(ks[0]); }
            std::string js;
            for (size_t q = 0; q < chain.size(); q++) {
                const W3dSpringParams* p = on.count(chain[q]) ? on[chain[q]] : on[chain[q > 0 ? q - 1 : 0]];
                if (q) js += ",";
                js += "{\"node\":" + Itos(chain[q]) + ",\"hitRadius\":" + Ftos(p->hitRadius) + ",\"stiffness\":" + Ftos(p->stiffness) + ",\"gravityPower\":" + Ftos(p->gravityPower) +
                      ",\"gravityDir\":" + VrmV3a(p->gravityDir.x, p->gravityDir.y, p->gravityDir.z) + ",\"dragForce\":" + Ftos(p->drag) + "}";
            }
            std::string cl; for (std::map<int, unsigned>::const_iterator ci = colBits.begin(); ci != colBits.end(); ++ci)
                if (ci->second & mask) { if (!cl.empty()) cl += ","; cl += Itos(cgIndex[ci->first]); }
            if (nSp++) sps += ",";
            sps += "{\"name\":\"" + Jesc(arm->bones[chain[0]].name) + "\",\"joints\":[" + js + "]" + (cl.empty() ? std::string() : ",\"colliderGroups\":[" + cl + "]") + "}";
        }
    }
    if (!sps.empty() || !cols.empty()) {
        v += ",\"VRMC_springBone\":{\"specVersion\":\"1.0\"";
        if (!cols.empty()) v += ",\"colliders\":[" + cols + "],\"colliderGroups\":[" + cgs + "]";
        v += ",\"springs\":[" + sps + "]}";
        usedList += ",\"VRMC_springBone\"";
    }
    return v;
}
} // namespace

// la misma autodeteccion del exportador, para el boton "Assign automatically" del panel (PropsVrm.cpp)
void W3dVrmGuessHuman(Armature* arm, std::vector<W3dVrmHumanBone>& out) {
    std::map<std::string, int> human; std::vector<std::string> missing;
    VrmHumanMap(arm, (int)arm->bones.size(), human, missing);
    for (std::map<std::string, int>::const_iterator it = human.begin(); it != human.end(); ++it) {
        W3dVrmHumanBone h; h.slot = it->first; h.bone = arm->bones[(size_t)it->second].name; out.push_back(h);
    }
}

bool ExportVRM1(const std::string& filepath, bool selectedOnly) {
    g_w3dExportVrm = true; g_w3dVrm1 = true; bool ok = ExportGLTF(filepath, selectedOnly, true); g_w3dExportVrm = false; g_w3dVrm1 = false; return ok;
}
bool ExportVRM(const std::string& filepath, bool selectedOnly) {
    g_w3dExportVrm = true; bool ok = ExportGLTF(filepath, selectedOnly, true); g_w3dExportVrm = false; return ok;
}

static void ExportShapeChannel(Bufb& buf,const Mesh& mesh,const std::vector<AnimProperty>& props,int node,float fps,
                               std::vector<std::string>& channels,std::vector<std::string>& samplers) {
    const size_t width=mesh.shapeKeys.size();
    std::vector<const AnimProperty*> tracks(width,NULL);
    std::set<int> frames;
    bool linear=true,step=true,cubic=true;
    for (size_t i=0;i<props.size();++i) {
        const AnimProperty& p=props[i];
        if (p.Property!=AnimShape || p.component<0 || (size_t)p.component>=width || p.keyframes.empty()) continue;
        tracks[p.component]=&p;
        for (size_t j=0;j<p.keyframes.size();++j) {
            const keyFrame key=p.keyframes.Key(j);
            frames.insert(key.frame);
            if (j+1<p.keyframes.size()) {
                linear=linear && key.Interpolation==KfLinear;
                step=step && key.Interpolation==KfConstant;
                cubic=cubic && key.Interpolation==KfBezier;
            }
        }
        if (!p.mods.empty()) linear=step=cubic=false;
    }
    if (frames.empty()) return;
    // glTF has one sampler for all weights. Preserve cubic handles if their time
    // coordinates match Hermite, otherwise sample the authored result on its frame grid.
    if (cubic && !linear && !step) for (size_t k=0;k<width && cubic;++k) if (tracks[k]) {
        const AnimProperty& p=*tracks[k];
        if (p.keyframes.size()!=frames.size()) { cubic=false; break; }
        for (size_t j=0;j+1<p.keyframes.size();++j) {
            const float third=(p.keyframes.Frame(j+1)-p.keyframes.Frame(j))/3.f;
            float x,y; p.EffectiveHandle(j,true,x,y); if (fabsf(x-third)>0.001f) cubic=false;
            p.EffectiveHandle(j+1,false,x,y); if (fabsf(x+third)>0.001f) cubic=false;
        }
    }
    if (!linear && !step && !cubic) {
        int last=*frames.rbegin();
        for (int f=*frames.begin();f<last;++f) frames.insert(f);
        linear=true;
    }
    const bool spline=cubic && !linear && !step;
    std::vector<float> times,values;
    size_t j=0;
    const int origin=std::min(1,*frames.begin());
    for (std::set<int>::const_iterator it=frames.begin();it!=frames.end();++it,++j) {
        times.push_back((*it-origin)/fps);
        for (int part=spline?0:1;part<=(spline?2:1);++part) for (size_t k=0;k<width;++k) {
            const AnimProperty* p=tracks[k];
            float v=k<mesh.shapeWeights.size()?mesh.shapeWeights[k]:0;
            if (part!=1) {
                float x=0,y=0; if (p) p->EffectiveHandle(j,part==2,x,y);
                v=x!=0 ? y*fps/x : 0;
            } else if (p) v=p->Eval(*it,v);
            values.push_back(mesh.shapeKeys[k].visible?v:0);
        }
    }
    const int in=buf.addFloats(times,1,"SCALAR",0,true),out=buf.addFloats(values,1,"SCALAR",0,false);
    const int sampler=(int)samplers.size();
    const char* interpolation=spline?"CUBICSPLINE":step&&!linear?"STEP":"LINEAR";
    samplers.push_back("{\"input\":"+Itos(in)+",\"output\":"+Itos(out)+",\"interpolation\":\""+interpolation+"\"}");
    channels.push_back("{\"sampler\":"+Itos(sampler)+",\"target\":{\"node\":"+Itos(node)+",\"path\":\"weights\"}}");
}
// A glTF TRS sampler has one timing/interpolation for its three axes.
static const char* TransformInterpolation(const std::vector<AnimProperty>& curves,int property,std::vector<int>& frames) {
    bool linear=true,step=true,cubic=property!=AnimRotation;
    for (size_t i=0; i<curves.size(); ++i) {
        const AnimProperty& curve=curves[i];
        if (curve.Property!=property || curve.keyframes.empty()) continue;
        if (!curve.mods.empty()) linear=step=cubic=false;
        if (curve.keyframes.size()!=frames.size()) cubic=false;
        for (size_t k=1; k<curve.keyframes.size(); ++k) {
            const int mode=curve.keyframes.Key(k-1).Interpolation;
            linear=linear && mode==KfLinear;
            step=step && mode==KfConstant;
            if (cubic && mode==KfBezier) {
                const float third=(frames[k]-frames[k-1])/3.f;
                float x,y;
                curve.EffectiveHandle(k-1,true,x,y);
                if (fabsf(x-third)>.001f) cubic=false;
                curve.EffectiveHandle(k,false,x,y);
                if (fabsf(x+third)>.001f) cubic=false;
            } else cubic=false;
        }
    }
    if (linear) return "LINEAR";
    if (step) return "STEP";
    if (cubic) return "CUBICSPLINE";
    // Mixed modes and horizontal Bezier handles need a sample on each playback frame.
    const int first=frames.front(),last=frames.back();
    frames.clear();
    for (int f=first; f<last; ++f) frames.push_back(f);
    frames.push_back(last);
    return "LINEAR";
}

static void AddCubicTangents(const std::vector<AnimProperty>& curves,int property,float fps,std::vector<float>& values) {
    std::vector<float> output(values.size()*3,0);
    for (size_t k=0;k<values.size()/3;++k)
        std::copy(values.begin()+k*3,values.begin()+k*3+3,output.begin()+k*9+3);
    for (size_t i=0;i<curves.size();++i) {
        const AnimProperty& curve=curves[i];
        if (curve.Property!=property || curve.component<0 || curve.component>2) continue;
        for (size_t k=0;k<curve.keyframes.size();++k)
            for (int side=0;side<2;++side) {
                float x,y; curve.EffectiveHandle(k,side==1,x,y);
                if (x!=0) output[9*k+6*side+curve.component]=fps*y/x;
            }
    }
    values.swap(output);
}
static void ExportObjectChannels(Bufb& buf,Object& mesh,const std::vector<AnimProperty>& props,int node,float fps,
                               std::vector<std::string>& channels,std::vector<std::string>& samplers) {
    if (mesh.getType()==ObjectType::mesh) ExportShapeChannel(buf,(Mesh&)mesh,props,node,fps,channels,samplers);
    const int propsExp[3] = { AnimPosition, AnimRotation, AnimScale };
    for (int pe = 0; pe < 3; pe++) {
        int prop = propsExp[pe];
        const char* path = (prop==AnimPosition)?"translation":(prop==AnimRotation)?"rotation":"scale";
        std::vector<int> frames;
        for (size_t pi = 0; pi < props.size(); pi++){
            if (props[pi].Property != prop) continue;
            for (size_t k = 0; k < props[pi].keyframes.size(); k++) frames.push_back(props[pi].keyframes[k].frame);
        }
        if (frames.empty()) continue;
        std::sort(frames.begin(), frames.end());
        frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
        Vector3 def = (prop==AnimPosition)?mesh.pos : (prop==AnimRotation)?mesh.rotEuler : mesh.scale;
        const std::string interpolation=TransformInterpolation(props,prop,frames);
        std::vector<float> times(frames.size()), vals;
        for (size_t k = 0; k < frames.size(); k++) {
            times[k] = (float)(frames[k]-1)/fps;
            Vector3 v = EvalPropVec(props, prop, frames[k], def);
            if (prop==AnimRotation){ Quaternion q = Quaternion::FromEulerXYZ(v.x, v.y, v.z);
                vals.push_back(q.x); vals.push_back(q.y); vals.push_back(q.z); vals.push_back(q.w); }
            else { vals.push_back(v.x); vals.push_back(v.y); vals.push_back(v.z); }
        }
        if (prop==AnimRotation) for (size_t k=1;k<frames.size();k++){ float* c=&vals[k*4]; float* p=&vals[(k-1)*4];
            if (c[0]*p[0]+c[1]*p[1]+c[2]*p[2]+c[3]*p[3]<0){ c[0]=-c[0];c[1]=-c[1];c[2]=-c[2];c[3]=-c[3]; } } // hemisferio
        if (interpolation=="CUBICSPLINE") AddCubicTangents(props,prop,fps,vals);
        int inAcc = buf.addFloats(times, 1, "SCALAR", 0, true);
        int outAcc = buf.addFloats(vals, prop==AnimRotation?4:3, prop==AnimRotation?"VEC4":"VEC3", 0, false);
        int sIdx = (int)samplers.size();
        samplers.push_back("{\"input\":"+Itos(inAcc)+",\"output\":"+Itos(outAcc)+",\"interpolation\":\""+interpolation+"\"}");
        channels.push_back("{\"sampler\":"+Itos(sIdx)+",\"target\":{\"node\":"+Itos(node)+",\"path\":\""+std::string(path)+"\"}}");
    }
}

bool ExportGLTF(const std::string& filepath, bool selectedOnly, bool binary) {
    return ExportGLTF(filepath,selectedOnly,binary,false);
}
bool ExportGLTF(const std::string& filepath, bool selectedOnly, bool binary, bool compress) {
    struct ExportScenes {
        std::vector<int> roots, loaded;
        std::vector<std::vector<std::string> > nodes;
        int previous;
        explicit ExportScenes(bool all) : previous(W3dActiveRoot()) {
            if (all && W3dRootEs3D(W3dRootTypeOf(previous))) {
                const auto& registry=W3dRoots();
                for (size_t i=0;i<registry.size();++i) if (W3dRootEs3D(registry[i].type)) roots.push_back((int)i);
            } else roots.push_back(previous);
            nodes.resize(roots.size());
        }
        ~ExportScenes() { W3dRootUse(previous); W3dRootsUnload(loaded); }
        size_t Owner(Object* o) const {
            for (;o;o=o->Parent) for (size_t i=0;i<roots.size();++i)
                if (W3dRoots()[roots[i]].root==o) return i;
            return 0;
        }
    } scenes(!selectedOnly && !g_w3dExportVrm);
    for (int id:scenes.roots) if (!W3dRoots()[id].root) {
        if (!W3dRootLoad(id)) return false;
        scenes.loaded.push_back(id);
    }
    std::vector<Mesh*> meshes;
    Armature* arm = NULL;
    if (g_w3dExportVrm) {
        std::vector<Mesh*> sceneMeshes;
        CollectMeshes(SceneCollection, false, sceneMeshes);
        for (size_t i = 0; i < sceneMeshes.size(); ++i) {
            Mesh* mesh = sceneMeshes[i];
            Armature* rig = mesh->skinArmature;
            if (!rig || (selectedOnly && !mesh->select && !rig->select)) continue;
            if (arm && rig != arm) {
                Notify(T("Select a single avatar to export VRM"), true);
                return false;
            }
            arm = rig;
            meshes.push_back(mesh);
        }
        if (!arm || arm->bones.empty()) {
            Notify(selectedOnly ? T("Select a rigged mesh or its armature to export VRM") :
                                  T("VRM export requires a rigged mesh"), true);
            return false;
        }
    } else {
        for (int id:scenes.roots) CollectMeshes(W3dRoots()[id].root,selectedOnly,meshes);
        for (size_t i = 0; i < meshes.size() && !arm; ++i) arm = meshes[i]->skinArmature;
    }
    const int nBones = arm ? (int)arm->bones.size() : 0;
    std::vector<Object*> sceneObjects;
    if (!g_w3dExportVrm) for (int id:scenes.roots) CollectSceneNodes(W3dRoots()[id].root,selectedOnly,sceneObjects);
    std::vector<Armature*> rigs;
    std::map<Armature*,int> rigId;
    if (arm) { rigs.push_back(arm); rigId[arm]=0; }
    for (size_t i=0;i<meshes.size();++i) {
        Armature* rig=meshes[i]->skinArmature;
        if (rig && !rig->bones.empty() && !rigId.count(rig)) { rigId[rig]=(int)rigs.size(); rigs.push_back(rig); }
    }
    for (size_t i=0;i<sceneObjects.size();++i) if (sceneObjects[i]->getType()==ObjectType::armature) {
        Armature* rig=(Armature*)sceneObjects[i];
        if (!rig->bones.empty() && !rigId.count(rig)) { rigId[rig]=(int)rigs.size(); rigs.push_back(rig); }
    }
    if (meshes.empty() && sceneObjects.empty() && (selectedOnly || scenes.roots.empty())) { w3dLogfE("ExportGLTF: no hay meshes"); Notify(T("glTF: nothing to export"), true); return false; }
    // las mallas de un RECURSO compartido tienen la edicion (las caras) PENDIENTE: el export
    // emite por caras, asi que se leen antes (objects/MeshResource.h) y, al terminar, las que se
    // leyeron solo para esto vuelven a quedar pendientes (no queda la memoria de todas cargada)
    struct Borrowed {
        std::vector<Mesh*> v;
        ~Borrowed() { for (size_t i = 0; i < v.size(); i++) W3dMeshReleaseEdit(v[i]); }
    } borrowed;
    for (size_t i = 0; i < meshes.size(); i++) {
        if (meshes[i]->pendingEdit.empty()) continue;
        const bool ofResource = meshes[i]->mesh != NULL;
        if (W3dMeshBinMaterializeEdit(meshes[i]) && ofResource) borrowed.v.push_back(meshes[i]);
    }

    // FORZAR la carga de las texturas pendientes: el import las encola (EnqueueTexture) y se cargan diferidas 1/frame.
    // Si exportas apenas importaste (antes de que corran esos frames) mat->texture sigue NULL -> se exportaba sin
    // textura. Aca se vacia la cola de una para que el material tenga su textura al momento de exportar.
    { extern void LoadAllPendingTextures(); LoadAllPendingTextures(); }

    ProgressStart(T("Exporting glTF..."));

    Bufb buf(compress);
    std::vector<std::string> nodesJson, meshesJson, animsJson, matsJson, imgsJson;
    GltfTextureTable textureTable;
    std::vector<int> vrmMeshNodes;   // nodo glTF de cada malla de vrmMeshIds (VRM 1.0 enlaza expresiones por nodo)
    std::vector< std::pair<int, Mesh*> > vrmMeshIds;   // (indice glTF de la malla, malla): para las expresiones VRM
    const bool mtOut = g_w3dExportVrm && binary;   // MToon solo en un VRM: en un glTF comun los materiales salen como siempre
    bool mtAny = false;                             // hubo algun material MToon (VRM 1.0: va a extensionsUsed)
    bool ncAny = false;                             // hubo algun VRMC_node_constraint (VRM 1.0: va a extensionsUsed)

    // ---- materiales + texturas (unicos, en el orden que aparecen) ----
    std::vector<Material*> mats; std::map<Material*, int> matIdx;
    std::vector<Texture*> texs;  std::map<Texture*, int> texIdx;
    for (size_t mi = 0; mi < meshes.size(); mi++) {
        Mesh* m = meshes[mi];
        for (size_t g = 0; g < m->materialsGroup.size(); g++) {
            Material* mat = m->materialsGroup[g].material; if (!mat || matIdx.count(mat)) continue;
            matIdx[mat] = (int)mats.size(); mats.push_back(mat);
            CollectExportTexture(mat->texture, texs, texIdx);
            CollectExportTexture(mat->normalTexture, texs, texIdx);
            for (size_t c = 0; c < mat->layers.size(); c++) {   // las texturas de las capas extra tambien salen
                CollectExportTexture(mat->layers[c].tex, texs, texIdx);
            }
            CollectExportTexture(mat->textureB, texs, texIdx);
            for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++)
                CollectExportTexture(mat->mapTex[k], texs, texIdx);
            // las texturas del shader MToon (sombra, matcap, borde de luz, emision)
            if (mtOut) { W3dMToon mtp; Texture* mtex[4] = { NULL, NULL, NULL, NULL };
                if (W3dMToonRead(mat, mtp, mtex)) for (int q = 0; q < 4; q++)
                    if (mtex[q] && !texIdx.count(mtex[q])) { texIdx[mtex[q]] = (int)texs.size(); texs.push_back(mtex[q]); } }
        }
    }
    // Cada imagen forma parte del buffer del modelo, incluso en glTF de texto.
    // No quedan rutas externas ni colisiones de archivos con el mismo nombre.
    for (size_t i = 0; i < texs.size(); i++) {
        std::string mime;
        const int view = EmbedImage(buf, texs[i], mime);
        if (view < 0) {
            ProgressEnd();
            w3dLogfE("ExportGLTF: no pude leer la textura %s", texs[i]->path.c_str());
            Notify(std::string(T("Could not open the texture")) + " " + texs[i]->path, true);
            return false;
        }
        std::string name = BaseName(texs[i]->path);
        const size_t dot = name.rfind('.');
        if (dot != std::string::npos && dot > 0) name.resize(dot);
        if (name.empty()) name = "Texture";
        // El importador extrae las imágenes por su nombre. Hacerlo único
        // conserva también texturas de distintas carpetas con igual basename.
        name += "_" + Itos((long)i);
        imgsJson.push_back("{\"name\":\"" + Jesc(name) + "\",\"bufferView\":" +
                           Itos(view) + ",\"mimeType\":\"" + mime + "\"}");
    }
    std::map<std::pair<Texture*,Texture*>,int> packedMaps;
    bool usesUnlit=false;
    bool usesEmissiveStrength = false, usesTransmission=false, usesIor=false;
    std::vector<std::string> mtoonProps0;   // VRM 0.x: materialProperties de los materiales MToon ("" = uno comun)
    for (size_t i = 0; i < mats.size(); i++) {
        Material* mat = mats[i];
        std::vector<std::string> matExt;   // extensiones del material (emissive strength / MToon)
        // MToon: el glTF lleva colores LINEALES (el estandar); el resto de los materiales, los de pantalla de siempre
        W3dMToon mtp; Texture* mtex[4] = { NULL, NULL, NULL, NULL };
        const bool isMT = mtOut && W3dMToonRead(mat, mtp, mtex);
        float dc[4];
        for (int k = 0; k < 4; k++) dc[k] = (k < 3) ? W3dMToonSrgbToLin(mat->diffuse[k]) : mat->diffuse[k];
        std::string j = "{\"name\":\"" + Jesc(mat->name) + "\",\"pbrMetallicRoughness\":{\"baseColorFactor\":["
            + Ftos(dc[0]) + "," + Ftos(dc[1]) + "," + Ftos(dc[2]) + "," + Ftos(dc[3]) + "]";
        if (mat->textureOn && mat->texture && texIdx.count(mat->texture))
            j += ",\"baseColorTexture\":" + TextureInfo(textureTable.Bind(texIdx[mat->texture],mat,W3D_MAP_BASE), mat->uvMap[W3D_MAP_BASE]);

        float roughFactor = UnitFactor(mat->rtRoughness), metalFactor = UnitFactor(mat->rtMetallic);
        Texture* rough = mat->mapWithTexture[W3D_MAP_ROUGHNESS] ? mat->mapTex[W3D_MAP_ROUGHNESS] : NULL;
        Texture* metal = mat->mapWithTexture[W3D_MAP_METALLIC] ? mat->mapTex[W3D_MAP_METALLIC] : NULL;
        // Si usan UV distintas, glTF solo puede representar una de ellas en
        // metallicRoughnessTexture. Los dos mapas originales viajan en extras.
        if (rough && metal && mat->uvMap[W3D_MAP_ROUGHNESS] != mat->uvMap[W3D_MAP_METALLIC]) metal = NULL;
        if (rough || metal) {
            const std::pair<Texture*,Texture*> key(rough,metal);
            if (!packedMaps.count(key)) {
                const int view = EmbedMetallicRoughness(buf, rough, metal);
                if (view < 0) {
                    ProgressEnd();
                    Notify(T("Could not open the texture"), true);
                    return false;
                }
                const int imageIndex = (int)imgsJson.size();
                imgsJson.push_back("{\"name\":\"MetallicRoughness_" + Itos(imageIndex) +
                                   "\",\"bufferView\":" + Itos(view) + ",\"mimeType\":\"image/png\"}");
                packedMaps[key] = imageIndex;
            }
            j += ",\"metallicRoughnessTexture\":" + TextureInfo(textureTable.Bind(packedMaps[key],mat,rough?W3D_MAP_ROUGHNESS:W3D_MAP_METALLIC),
                    mat->uvMap[rough ? W3D_MAP_ROUGHNESS : W3D_MAP_METALLIC]);
            if (rough) roughFactor = 1.0f;
            if (metal) metalFactor = 1.0f;
        }
        j += ",\"metallicFactor\":" + Ftos(metalFactor) + ",\"roughnessFactor\":" + Ftos(roughFactor) + "}";
        if (mat->normalMap && mat->normalTexture)
            j += ",\"normalTexture\":" + TextureInfo(textureTable.Bind(texIdx[mat->normalTexture],mat,W3D_MAP_NORMAL), mat->uvMap[W3D_MAP_NORMAL], "scale", mat->normalScale);
        if (mat->mapWithTexture[W3D_MAP_OCCLUSION] && mat->mapTex[W3D_MAP_OCCLUSION])
            j += ",\"occlusionTexture\":" + TextureInfo(textureTable.Bind(texIdx[mat->mapTex[W3D_MAP_OCCLUSION]],mat,W3D_MAP_OCCLUSION),mat->uvMap[W3D_MAP_OCCLUSION],"strength",mat->occlusionStrength);
        Texture* emission = mat->mapWithTexture[W3D_MAP_EMISSION] ? mat->mapTex[W3D_MAP_EMISSION] : NULL;
        const float energy = std::max(0.0f, mat->emissionStrength);
        const float factor = std::min(1.0f, energy);
        if (isMT) {   // la emision del MToon: factor lineal + su textura (la del shader)
            j += ",\"emissiveFactor\":[" + Ftos(W3dMToonSrgbToLin(mat->emission[0])) + "," +
                 Ftos(W3dMToonSrgbToLin(mat->emission[1])) + "," + Ftos(W3dMToonSrgbToLin(mat->emission[2])) + "]";
            if (mtex[3] && texIdx.count(mtex[3])) j += ",\"emissiveTexture\":" + TextureInfo(textureTable.Bind(texIdx[mtex[3]],mat,W3D_MAP_EMISSION), 0);
        } else if (emission || mat->emission[0] > 0 || mat->emission[1] > 0 || mat->emission[2] > 0) {
            j += ",\"emissiveFactor\":[" + Ftos(factor * (emission ? 1.0f : W3dMToonSrgbToLin(mat->emission[0]))) +
                 "," + Ftos(factor * (emission ? 1.0f : W3dMToonSrgbToLin(mat->emission[1]))) +
                 "," + Ftos(factor * (emission ? 1.0f : W3dMToonSrgbToLin(mat->emission[2]))) + "]";
            if (emission) j += ",\"emissiveTexture\":" + TextureInfo(textureTable.Bind(texIdx[emission],mat,W3D_MAP_EMISSION), mat->uvMap[W3D_MAP_EMISSION]);
            if (energy > 1.0f) {
                usesEmissiveStrength = true;
                matExt.push_back("\"KHR_materials_emissive_strength\":{\"emissiveStrength\":" + Ftos(energy) + "}");
            }
        }
        Texture* transmission=mat->mapWithTexture[W3D_MAP_TRANSMISSION] ? mat->mapTex[W3D_MAP_TRANSMISSION] : NULL;
        if (mat->lighting && !isMT && (transmission || mat->transmission>0)) {
            std::string tr="\"KHR_materials_transmission\":{\"transmissionFactor\":"+Ftos(transmission ? 1.f : UnitFactor(mat->transmission));
            if (transmission) tr+=",\"transmissionTexture\":"+TextureInfo(textureTable.Bind(texIdx[transmission],mat,W3D_MAP_TRANSMISSION),mat->uvMap[W3D_MAP_TRANSMISSION]);
            matExt.push_back(tr+"}"); usesTransmission=true;
        }
        if (mat->lighting && !isMT && mat->ior>=1 && mat->ior!=1.5f && (mat->ior!=1 || transmission || mat->transmission>0)) {
            matExt.push_back("\"KHR_materials_ior\":{\"ior\":"+Ftos(mat->ior)+"}"); usesIor=true;
        }
        // doubleSided: propiedad ESTANDAR de glTF -> culling off = doubleSided true (lo entienden otros viewers).
        j += std::string(",\"doubleSided\":") + (mat->culling ? "false" : "true");
        if (mat->transparent)            j += ",\"alphaMode\":\"BLEND\"";
        else if (mat->alphaTest > 0.0f)  j += ",\"alphaMode\":\"MASK\",\"alphaCutoff\":" + Ftos(mat->alphaTest);
        // el RESTO de los flags de Whisk3D (lighting/reflejo/etc) van en "extras": el mecanismo ESTANDAR de glTF
        // para datos de aplicacion (otros viewers los ignoran; nuestro importer los lee de vuelta -> round-trip exacto).
        j += std::string(",\"extras\":{\"w3d_linearFactors\":true,\"w3d_lighting\":") + (mat->lighting?"true":"false")
           + ",\"w3d_culling\":"     + (mat->culling?"true":"false")
           + ",\"w3d_textureOn\":"   + (mat->textureOn?"true":"false")
           + ",\"w3d_filtered\":"    + (mat->filtered?"true":"false")
           + ",\"w3d_repeat\":"      + (mat->repeat?"true":"false")
           + ",\"w3d_transparent\":" + (mat->transparent?"true":"false")
           + ",\"w3d_alphaCut\":"   + Ftos(mat->alphaTest)
           + ",\"w3d_depthTest\":"   + (mat->depth_test?"true":"false")
           + ",\"w3d_vertexColor\":" + (mat->vertexColor?"true":"false")
           + ",\"w3d_chrome\":"      + (mat->chrome?"true":"false")
           + ",\"w3d_normalMap\":"   + (mat->normalMap?"true":"false")
           + ",\"w3d_reflectMode\":" + Itos((long)mat->reflectMode)
           + ",\"w3d_shininess\":"   + Ftos(mat->shininess)
           + ",\"w3d_roughness\":"   + Ftos(mat->rtRoughness)
           + ",\"w3d_metallic\":"    + Ftos(mat->rtMetallic)
           + ",\"w3d_emission\":["   + Ftos(mat->emission[0]) + "," + Ftos(mat->emission[1]) + "," + Ftos(mat->emission[2]) + "]"
           + ",\"w3d_emissionStrength\":" + Ftos(mat->emissionStrength);
        if (mat->texture && !mat->textureOn)
            j += ",\"w3d_baseTexture\":" + TextureInfo(textureTable.Bind(texIdx[mat->texture],mat,W3D_MAP_BASE), mat->uvMap[W3D_MAP_BASE]);
        if (mat->normalTexture && !mat->normalMap)
            j += ",\"w3d_normalTexture\":" + TextureInfo(textureTable.Bind(texIdx[mat->normalTexture],mat,W3D_MAP_NORMAL), mat->uvMap[W3D_MAP_NORMAL]);
        if (mat->textureB && texIdx.count(mat->textureB))
            j += ",\"w3d_textureB\":" + TextureInfo(textureTable.Bind(texIdx[mat->textureB],mat,W3D_MAP_BASE)) + ",\"w3d_mixB\":" + Ftos(mat->mixB);
        if (mat->toon && mat->textureB && texIdx.count(mat->textureB))   // sombreado toon: la rampa y como se aplica
            j += ",\"w3d_toon\":" + TextureInfo(textureTable.Bind(texIdx[mat->textureB],mat,W3D_MAP_BASE)) + ",\"w3d_toonMix\":\""
               + (mat->toon == 2 ? "multiply" : "subtract") + "\"";
        if (mat->outline > 0.0f) j += ",\"w3d_outline\":" + Ftos(mat->outline);
        if (!mat->layers.empty()) {   // capas de textura extra, con índices de texturas embebidas
            std::vector<std::string> cj;
            for (size_t c = 0; c < mat->layers.size(); c++) {
                Texture* t = mat->layers[c].tex; if (!t || !texIdx.count(t)) continue;
                cj.push_back("{\"texture\":" + TextureInfo(textureTable.Bind(texIdx[t],mat,W3D_MAP_BASE)) + ",\"mix\":" + Itos((long)mat->layers[c].blend)
                             + ",\"uv\":" + Itos((long)mat->layers[c].uvMap) + ",\"on\":" + (mat->layers[c].on ? "true" : "false") + "}");
            }
            j += ",\"w3d_layers\":[" + JoinArr(cj) + "]";
        }
        std::vector<std::string> mapJson;
        for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) {
            Texture* t = mat->mapTex[k];
            if (!t) continue;
            mapJson.push_back("{\"map\":\"" + std::string(W3dMatMapKey(k)) +
                              "\",\"texture\":" + TextureInfo(textureTable.Bind(texIdx[t],mat,k), mat->uvMap[k]) +
                              ",\"on\":" + (mat->mapWithTexture[k] ? "true" : "false") + "}");
        }
        if (!mapJson.empty()) j += ",\"w3d_mapTextures\":[" + JoinArr(mapJson) + "]";
        j += "}";
        if (isMT) {   // MToon: VRM 1.0 = extension del material; VRM 0.x = su elemento de materialProperties
            int ti[4]; for (int q = 0; q < 4; q++) ti[q] = (mtex[q] && texIdx.count(mtex[q])) ? textureTable.Bind(texIdx[mtex[q]],mat,W3D_MAP_BASE) : -1;
            if (g_w3dVrm1) {
                matExt.push_back("\"KHR_materials_unlit\":{}");
                matExt.push_back("\"VRMC_materials_mtoon\":" + W3dMToonJson1(mat, mtp, ti));
                mtAny = true;
            } else {
                const int mainIdx = (mat->textureOn && mat->texture && texIdx.count(mat->texture)) ? textureTable.Bind(texIdx[mat->texture],mat,W3D_MAP_BASE) : -1;
                if (mtoonProps0.size() < mats.size()) mtoonProps0.resize(mats.size());
                mtoonProps0[i] = W3dMToonJson0(mat, mtp, ti, mainIdx, mat->culling);
            }
        }
        if (!mat->lighting && !isMT) { matExt.push_back("\"KHR_materials_unlit\":{}"); usesUnlit=true; }
        if (!matExt.empty()) j += ",\"extensions\":{" + JoinArr(matExt) + "}";
        j += "}";
        matsJson.push_back(j);
    }

    // ---- huesos -> nodos (node i = bone i) + inverseBindMatrices ----
    std::vector<std::string> skinsJson, camerasJson, lightsJson;
    std::vector<std::vector<int> > rigRoots(rigs.size());
    std::vector<int> rigOffset(rigs.size());
    std::vector<std::map<std::string,int> > jointIndices(rigs.size());
    for (size_t ri=0;ri<rigs.size();++ri) {
        Armature* arm=rigs[ri]; const int nBones=(int)arm->bones.size();
        int offset=rigOffset[ri]=(int)nodesJson.size();
        std::map<std::string,int>& jointByName=jointIndices[ri];
        for (int j = 0; j < nBones; j++) jointByName[arm->bones[j].name] = j;
        // inverseBindMatrix = la MISMA matriz que el motor multiplica en skinMatrix = world * X. Con g_skinFormula==1
        // (default) X = skinA (para el biped incluye clusterTransform + la correccion D; en rig limpio skinA==skinInvBind).
        // Exportar skinInvBind cuando el motor usa skinA desalineaba el bind del biped (rest ~0.967). Con skinA: exacto.
        std::vector<float> ibm((size_t)nBones * 16);
        for (int j = 0; j < nBones; j++) { const Matrix4& X = (g_skinFormula == 1) ? arm->bones[j].skinA : arm->bones[j].skinInvBind;
            for (int k = 0; k < 16; k++) ibm[(size_t)j * 16 + k] = X.m[k]; }
        int ibmAcc = buf.addFloats(ibm, 16, "MAT4", 0, false);
        // REST: el LOCAL de cada nodo se saca del BIND (parentBind^-1 * bind), NO del Lcl-rest. En un biped el FK del
        // Lcl-rest esta DEGENERADO (no reproduce el bind) -> exportar restT/R/S rompia la pose. El bind (TransformLink)
        // es siempre valido; asi el FK estandar de glTF reproduce el bind exacto. En rigs limpios bind == FK-world -> igual.
        std::vector<int> parent(nBones); for (int j = 0; j < nBones; j++) parent[j] = arm->bones[j].parent;
        // "bind efectivo" = inversa de la matriz de skin que el motor usa (X = skinA con formula 1). node_world*X = skinMatrix.
        // En rig limpio X == skinInvBind; en el biped X = skinA (bind real de la malla) -> reproduce la pose EXACTA.
        std::vector<Matrix4> bindW(nBones); for (int j = 0; j < nBones; j++) bindW[j] = ((g_skinFormula == 1) ? arm->bones[j].skinA : arm->bones[j].skinInvBind).Inverse();
        // skinGltf: el Lcl-rest (restT/R/S) del glTF es VALIDO y hay que preservarlo TAL CUAL. Ojo: en muchos rigs el
        // bind (inverseBindMatrices) NO coincide con el node-rest -> derivar el rest del bind cambiaba la ORIENTACION
        // de los huesos (brazos/clavicula rotados mal). Solo el biped FBX (Lcl degenerado) usa el bind-derived.
        for (int j = 0; j < nBones; j++) {
            const W3dBone& b = arm->bones[j];
            Vector3 T, S; float qx, qy, qz, qw;
            if (!arm->skinGltf && b.hasSkin) { Matrix4 local = WorldLocal(bindW, parent, j); DecomposeTRSQuat(local, T, qx, qy, qz, qw, S); } // FBX biped
            else { T = b.restT; S = b.restS; EulerAQuat(b.restR, b.rotOrder, qx, qy, qz, qw); } // glTF (o manual): Lcl-rest directo
            std::string n = "{\"name\":\"" + Jesc(b.name) + "\",\"translation\":[" + Ftos(T.x) + "," + Ftos(T.y) + "," + Ftos(T.z)
                + "],\"rotation\":[" + Ftos(qx) + "," + Ftos(qy) + "," + Ftos(qz) + "," + Ftos(qw)
                + "],\"scale\":[" + Ftos(S.x) + "," + Ftos(S.y) + "," + Ftos(S.z) + "]";
            std::string kids; for (int c = 0; c < nBones; c++) if (arm->bones[c].parent == j) { if (!kids.empty()) kids += ","; kids += Itos(offset+c); }
            if (!kids.empty()) n += ",\"children\":[" + kids + "]";
            // VRMC_node_constraint (solo VRM 1.0): los que trajo el archivo, con el nodo fuente por NOMBRE de hueso
            if (g_w3dExportVrm && g_w3dVrm1 && binary) {
                const W3dVrmData* vdc = W3dVrmOf(arm);
                if (vdc) for (size_t q = 0; q < vdc->constraints.size(); q++) {
                    if (vdc->constraints[q].bone != b.name) continue;
                    int srcIdx = -1; for (int c2 = 0; c2 < nBones; c2++) if (arm->bones[c2].name == vdc->constraints[q].source) { srcIdx = c2; break; }
                    if (srcIdx < 0) break;
                    n += ",\"extensions\":{\"VRMC_node_constraint\":" + W3dVrmConstraintJson(vdc->constraints[q], srcIdx) + "}";
                    ncAny = true; break;
                }
            }
            n += "}"; nodesJson.push_back(n);
            if (b.parent<0) rigRoots[ri].push_back(offset+j);
        }
        std::vector<std::string> joints;
        for (int b=0;b<nBones;++b) joints.push_back(Itos(offset+b));
        std::string skin="{\"joints\":["+JoinArr(joints)+"],\"inverseBindMatrices\":"+Itos(ibmAcc);
        if (rigRoots[ri].size()==1) skin+=",\"skeleton\":"+Itos(rigRoots[ri][0]);
        skinsJson.push_back(skin+"}");
    }
    // ---- mallas -> nodos + meshes (una primitiva por mesh-part/material) ----
    std::map<Object*, int> objNode; // Object* de cada malla exportada -> su indice de nodo (para animaciones de objeto)
    for (size_t mi = 0; mi < meshes.size(); mi++) {
        ProgressUpdate((float)mi / (float)meshes.size());
        Mesh* m = meshes[mi];
        if (!m->vertex || m->vertexSize <= 0) continue;
        int nV = m->vertexSize;
        bool skinned = m->skinArmature && rigId.count(m->skinArmature);

        // POSITION (bind pose). Skinned: espacio escena crudo (matchea skinInvBind). Estatica: a mundo.
        std::vector<float> POS((size_t)nV * 3);
        for (int i = 0; i < nV; i++) {
            // POSITION en LOCAL (estatica y skinned): la estatica lleva su transform en el NODO (abajo) -> se
            // respeta el origen/posicion de cada objeto. Antes la estatica se horneaba a mundo con nodo identidad.
            Vector3 p(m->vertex[i*3], m->vertex[i*3+1], m->vertex[i*3+2]);
            POS[(size_t)i*3] = p.x; POS[(size_t)i*3+1] = p.y; POS[(size_t)i*3+2] = p.z;
        }
        int posAcc = buf.addFloats(POS, 3, "VEC3", 34962, true);

        int nrmAcc = -1;
        if (m->normals) { std::vector<float> NRM((size_t)nV * 3);
            for (int i = 0; i < nV; i++) { Vector3 n(m->normals[i*3]/127.0f, m->normals[i*3+1]/127.0f, m->normals[i*3+2]/127.0f);
                // normales en LOCAL (el nodo lleva la rotacion del objeto); antes la estatica las rotaba a mundo.
                float L = sqrtf(n.x*n.x+n.y*n.y+n.z*n.z); if (L > 1e-6f) n = n * (1.0f/L);
                NRM[(size_t)i*3] = n.x; NRM[(size_t)i*3+1] = n.y; NRM[(size_t)i*3+2] = n.z; }
            nrmAcc = buf.addFloats(NRM, 3, "VEC3", 34962, false); }

        int uvAcc = -1;
        if (m->uv) { std::vector<float> UV((size_t)nV * 2);
            for (int i = 0; i < nV; i++) { UV[(size_t)i*2] = m->uv[i*2]; UV[(size_t)i*2+1] = m->uv[i*2+1]; }
            uvAcc = buf.addFloats(UV, 2, "VEC2", 34962, false); }
        // capas UV extra (Mesh::uvExtra) -> TEXCOORD_1..: el unwrap propio de las capas de textura del material
        std::string uvExtraAttrs;
        for (size_t k = 1; k < m->uvExtra.size(); k++) {
            if ((int)m->uvExtra[k].size() != nV * 2) continue;
            uvExtraAttrs += ",\"TEXCOORD_" + Itos((long)k) + "\":" + Itos(buf.addFloats(m->uvExtra[k], 2, "VEC2", 34962, false));
        }

        std::string skinAttrs;
        if (skinned && !m->vertCtrlPoint.empty()) {
            std::map<std::string,int>& jointByName=jointIndices[rigId[m->skinArmature]];
            typedef std::vector<std::pair<int,float> > Influences;
            std::map<int,Influences> points;
            size_t sets = 1;
            for (size_t g=0; g<m->vertexGroups.size(); ++g) {
                const VertexGroup* group=m->vertexGroups[g];
                if (!group || !jointByName.count(group->name)) continue;
                for (size_t v=0; v<group->verts.size() && v<group->weights.size(); ++v) {
                    if (!(group->weights[v]>0)) continue;
                    Influences& list=points[group->verts[v]];
                    list.push_back(std::make_pair(jointByName[group->name],group->weights[v]));
                    sets=std::max(sets,(list.size()+3)/4);
                }
            }
            for (std::map<int,Influences>::iterator it=points.begin(); it!=points.end(); ++it) {
                float sum=0;
                for (size_t j=0; j<it->second.size(); ++j) sum+=it->second[j].second;
                for (size_t j=0; j<it->second.size(); ++j) it->second[j].second/=sum;
            }
            for (size_t set=0; set<sets; ++set) {
                std::vector<uint16_t> joints((size_t)nV*4,0);
                std::vector<float> weights((size_t)nV*4,0);
                for (int i=0; i<nV; ++i) {
                    const int cp=i<(int)m->vertCtrlPoint.size()?m->vertCtrlPoint[i]:-1;
                    std::map<int,Influences>::const_iterator it=points.find(cp);
                    if (it==points.end()) { if (!set) weights[i*4]=1; continue; }
                    for (size_t k=0; k<4 && 4*set+k<it->second.size(); ++k) {
                        joints[4*i+k]=(uint16_t)it->second[4*set+k].first;
                        weights[4*i+k]=it->second[4*set+k].second;
                    }
                }
                skinAttrs+=",\"JOINTS_"+Itos(set)+"\":"+Itos(buf.addU16Vec4(joints));
                skinAttrs+=",\"WEIGHTS_"+Itos(set)+"\":"+Itos(buf.addFloats(weights,4,"VEC4",34962,false));
            }
        }
        // primitivas: una por mesh-part. Comparten los accessors de vertice; cambia indices + material.
        std::string attrs = "\"POSITION\":" + Itos(posAcc);
        if (nrmAcc >= 0) attrs += ",\"NORMAL\":" + Itos(nrmAcc);
        if (uvAcc >= 0)  attrs += ",\"TEXCOORD_0\":" + Itos(uvAcc);
        attrs += uvExtraAttrs;
        attrs += skinAttrs;
        if (m->vertexColor) {
            std::vector<float> colors((size_t)nV*4);
            for (size_t i=0; i<colors.size(); ++i) colors[i]=m->vertexColor[i]/255.0f;
            if (std::find_if(colors.begin(), colors.end(), IsNonWhiteColor) != colors.end())
                attrs+=",\"COLOR_0\":"+Itos(buf.addFloats(colors,4,"VEC4",34962,false));
        }

        if (m->authoredTangents.size()==(size_t)nV*4)
            attrs+=",\"TANGENT\":"+Itos(buf.addFloats(m->authoredTangents,4,"VEC4",34962,false));

        // SHAPE KEYS -> morph targets (densos, por vertice de render); los nombres van en mesh.extras.targetNames
        std::string targets, targetNames;
        for (size_t k = 0; k < m->shapeKeys.size(); k++) {
            const W3dShapeKey& sk = m->shapeKeys[k];
            int points=nV;
            for (size_t i=0;i<m->vertCtrlPoint.size();++i) points=std::max(points,m->vertCtrlPoint[i]+1);
            std::vector<float> delta((size_t)points*3,0);
            m->AddShapeDelta(delta,(int)k,1);
            std::vector<float> D((size_t)nV*3,0);
            for (int i=0;i<nV;++i) {
                int cp=i<(int)m->vertCtrlPoint.size()?m->vertCtrlPoint[i]:i;
                if (cp>=0 && cp<points) std::copy(delta.begin()+3*cp,delta.begin()+3*cp+3,D.begin()+3*i);
            }
            if (k) { targets += ","; targetNames += ","; }
            targets += "{\"POSITION\":" + Itos(buf.addFloats(D, 3, "VEC3", 34962, true));
            for (int d=0;d<2;++d) {
                if (d && m->authoredTangents.size()!=(size_t)nV*4) continue;
                std::vector<float> values;
                m->AddShapeDirections(values,(int)k,1,d!=0);
                if (!values.empty()) targets+=std::string(d?",\"TANGENT\":" : ",\"NORMAL\":")+Itos(buf.addFloats(values,3,"VEC3",34962,false));
            }
            targets+="}";
            targetNames += "\"" + Jesc(sk.name) + "\"";
        }

        std::vector<std::string> prims;
        int nGroups = (int)m->materialsGroup.size(); if (nGroups == 0) nGroups = 1;
        // el ORDEN de emision sale de OrderFacesGLB (ya agrupado por mesh part): el .w3d guarda sus
        // poligonos con esa misma lista, asi que al reabrir se camina en lockstep triangulo a triangulo.
        std::vector<int> orderF; OrderFacesGLB(m, orderF);
        size_t oi = 0;
        for (int g = 0; g < nGroups; g++) {
            std::vector<uint32_t> idx;
            std::vector<int> polyRle;   // extras.w3d_polygons: [lados, cuantos, ...] -> el import rearma los quads/ngons
            while (oi < orderF.size()) { const MeshFace& F = m->faces3d[orderF[oi]];
                int fm = (F.mat < 0 || F.mat >= (int)m->materialsGroup.size()) ? 0 : F.mat;
                if (fm != g) break;   // orderF esta agrupado: en cuanto cambia el grupo, se corta
                std::vector<MeshIndex> tri; W3dTriangulateFace(m->vertex, F.idx, tri);   // misma triangulacion que el render
                for (size_t t = 0; t < tri.size(); t++) idx.push_back((uint32_t)tri[t]);
                if (tri.size() >= 3) {   // (lados = triangulos + 2: lo que el import consume de seguido)
                    const int n = (int)(tri.size() / 3) + 2;
                    if (!polyRle.empty() && polyRle[polyRle.size() - 2] == n) polyRle.back()++;
                    else { polyRle.push_back(n); polyRle.push_back(1); }
                }
                oi++;
            }
            if (idx.empty()) continue;
            int iAcc = buf.addIndices(idx);
            std::string pr = "{\"attributes\":{" + attrs + "},\"indices\":" + Itos(iAcc);
            Material* mat = (g < (int)m->materialsGroup.size()) ? m->materialsGroup[g].material : NULL;
            if (mat && matIdx.count(mat)) pr += ",\"material\":" + Itos((long)matIdx[mat]);
            // NOMBRE DE LA MESH PART: el glTF no tiene donde ponerlo (la primitiva no lleva "name"),
            // asi que va en "extras" (clave estandar, ignorada por Blender/viewers). Sin esto el
            // reimport lo rearmaba del material y una malla con DOS partes del mismo material volvia
            // con dos partes homonimas (y encima perdia los nombres que puso el usuario).
            std::string ex;
            if (g < (int)m->materialsGroup.size() && !m->materialsGroup[g].name.empty())
                ex = "\"w3d_part\":\"" + Jesc(m->materialsGroup[g].name) + "\"";
            // LOS POLIGONOS: el glTF solo lleva triangulos; con esto el import de Whisk3D vuelve a armar los quads y
            // ngons (ver PushPrimitiveFaces en import_gltf.cpp). Solo si hay alguno: todo triangulos no lo necesita.
            bool anyPoly = false;
            for (size_t r = 0; r < polyRle.size(); r += 2) if (polyRle[r] > 3) anyPoly = true;
            if (anyPoly) {
                if (!ex.empty()) ex += ",";
                ex += "\"w3d_polygons\":[";
                for (size_t r = 0; r < polyRle.size(); r++) { if (r) ex += ","; ex += Itos(polyRle[r]); }
                ex += "]";
            }
            if (!ex.empty()) pr += ",\"extras\":{" + ex + "}";
            if (!targets.empty()) pr += ",\"targets\":[" + targets + "]";
            pr += "}"; prims.push_back(pr);
        }
        std::vector<uint32_t> lines, points;
        std::vector<bool> used(nV,false);
        for (size_t f=0; f<m->faces3d.size(); ++f) for (size_t k=0;k<m->faces3d[f].idx.size();++k) {
            int v=m->faces3d[f].idx[k]; if (v>=0 && v<nV) used[v]=true;
        }
        for (size_t k=1;k<m->looseEdges.size();k+=2) {
            int a=m->looseEdges[k-1], b=m->looseEdges[k];
            if (a<0 || b<0 || a>=nV || b>=nV) continue;
            used[a]=used[b]=true; lines.push_back(a); lines.push_back(b);
        }
        for (int v=0;v<nV;++v) if (!used[v]) points.push_back(v);
        for (int mode=0;mode<=1;++mode) {
            const std::vector<uint32_t>& indices=mode?lines:points;
            if (indices.empty()) continue;
            std::string pr="{\"mode\":"+Itos(mode)+",\"attributes\":{"+attrs+"},\"indices\":"+Itos(buf.addIndices(indices));
            if (!targets.empty()) pr+=",\"targets\":["+targets+"]";
            prims.push_back(pr+"}");
        }
        if (prims.empty()) continue;

        int meshId = (int)meshesJson.size();
        vrmMeshIds.push_back(std::make_pair(meshId, m));
        std::string defaultWeights;
        for (size_t k=0;k<m->shapeKeys.size();++k) {
            if (k) defaultWeights+=",";
            defaultWeights+=Ftos(m->shapeKeys[k].visible && k<m->shapeWeights.size()?m->shapeWeights[k]:0);
        }
        meshesJson.push_back("{\"name\":\"" + Jesc(m->name.empty() ? std::string("Mesh") : m->name) + "\",\"primitives\":[" + JoinArr(prims) + "]" + (targetNames.empty() ? std::string() : ",\"weights\":["+defaultWeights+"],\"extras\":{\"targetNames\":[" + targetNames + "]}") + "}");

        // nodo de la malla. Skinned: identidad + skin 0 (el armature deforma). Estatica: lleva el transform del
        // objeto (translation/rotation/scale del MUNDO) para respetar su origen/posicion; la POSITION va en LOCAL.
        std::string node = "{\"name\":\"" + Jesc(m->name.empty() ? std::string("Mesh") : m->name) + "\",\"mesh\":" + Itos(meshId);
        if (skinned && !skinAttrs.empty()) { node += ",\"skin\":"+Itos(rigId[m->skinArmature]); }
        node += "}";
        int nodeIdx = (int)nodesJson.size();
        objNode[(Object*)m] = nodeIdx; // para exportar las animaciones de OBJETO (curvas TRS -> este nodo)
        vrmMeshNodes.push_back(nodeIdx);
        nodesJson.push_back(node);
    }

    for (size_t i=0;i<sceneObjects.size();++i) {
        Object* o=sceneObjects[i];
        std::string node="{\"name\":\""+Jesc(o->name)+"\"";
        if (o->getType()==ObjectType::camera) {
            Camera* c=(Camera*)o;
            const float near=std::max(.00001f,c->nearClip), far=std::max(near+.001f,c->farClip);
            std::string lens;
            if (c->orthographic) {
                float aspect=c->aspect>0?c->aspect:1;
                float y=std::max(.001f,c->OrthoExtent(tanf(c->fov*0.00872664626f)*10));
                lens="{\"type\":\"orthographic\",\"orthographic\":{\"xmag\":"+Ftos(y*aspect)+",\"ymag\":"+Ftos(y);
            } else {
                lens="{\"type\":\"perspective\",\"perspective\":{\"yfov\":"+Ftos(std::max(.001f,c->fov)*.01745329252f);
                if (c->aspect>0) lens+=",\"aspectRatio\":"+Ftos(c->aspect);
            }
            node+=",\"camera\":"+Itos(camerasJson.size());
            camerasJson.push_back(lens+",\"znear\":"+Ftos(near)+",\"zfar\":"+Ftos(far)+"}}");
        } else if (o->getType()==ObjectType::light) {
            Light* l=(Light*)o;
            const bool spot=!l->directional && l->spotCutoff<90.01f;
            std::string light="{\"name\":\""+Jesc(o->name)+"\",\"type\":\""+(l->directional?"directional":spot?"spot":"point")+"\",\"color\":[";
            for (int k=0;k<3;++k) light+=(k?",":"")+Ftos(W3dMToonSrgbToLin(l->diffuse[k]));
            light+="],\"intensity\":"+Ftos(l->intensity*683*(l->directional?1:3.14159265f));
            if (!l->directional && l->distance>0) light+=",\"range\":"+Ftos(l->distance);
            if (spot) {
                float outer=std::max(.0001f,std::min(1.5707963f,l->spotCutoff*.01745329252f));
                float inner=outer*std::max(0.f,std::min(.99999f,1-l->spotExponent/8));
                light+=",\"spot\":{\"innerConeAngle\":"+Ftos(inner)+",\"outerConeAngle\":"+Ftos(outer)+"}";
            }
            node+=",\"extensions\":{\"KHR_lights_punctual\":{\"light\":"+Itos(lightsJson.size())+"}}";
            lightsJson.push_back(light+"}");
        }
        objNode[o]=(int)nodesJson.size();
        nodesJson.push_back(node+"}");
    }
    // Store local transforms when the parent was exported, and world transforms at selection roots.
    std::map<int,std::vector<std::string> > children;
    std::vector<std::string>& sceneNodes=scenes.nodes[0];
    for (std::map<Object*,int>::iterator it=objNode.begin();it!=objNode.end();++it) {
        Object* o=it->first; int id=it->second;
        bool skin=o->getType()==ObjectType::mesh && rigId.count(((Mesh*)o)->skinArmature);
        Object* parent=o->Parent;
        while (parent && !objNode.count(parent)) parent=parent->Parent;
        if (!skin && parent) children[objNode[parent]].push_back(Itos(id));
        else scenes.nodes[scenes.Owner(o)].push_back(Itos(id));
        if (skin) continue;
        Matrix4 local; o->GetWorldMatrixBase(local);
        if (parent) {
            Matrix4 pw; parent->GetWorldMatrixBase(pw);
            if (parent->getType()==ObjectType::light && ((Light*)parent)->directional)
                pw=pw*Quaternion(.70710678f,-.70710678f,0,0).ToMatrix();
            if (parent==o->Parent && !(parent->getType()==ObjectType::light && ((Light*)parent)->directional)) o->GetMatrixBase(local);
            else local=pw.Inverse()*local;
        }
        if (o->getType()==ObjectType::light && ((Light*)o)->directional)
            local=local*Quaternion(.70710678f,-.70710678f,0,0).ToMatrix();
        Vector3 t,scale; float x,y,z,w; DecomposeTRSQuat(local,t,x,y,z,w,scale);
        std::string& node=nodesJson[id]; node.resize(node.size()-1);
        node+=",\"translation\":["+Ftos(t.x)+","+Ftos(t.y)+","+Ftos(t.z)+"],\"rotation\":["+Ftos(x)+","+Ftos(y)+","+Ftos(z)+","+Ftos(w)+"],\"scale\":["+Ftos(scale.x)+","+Ftos(scale.y)+","+Ftos(scale.z)+"]}";
    }
    for (size_t ri=0;ri<rigs.size();++ri) {
        std::vector<std::string>& roots=objNode.count(rigs[ri])?children[objNode[rigs[ri]]]:scenes.nodes[scenes.Owner(rigs[ri])];
        for (size_t j=0;j<rigRoots[ri].size();++j) roots.push_back(Itos(rigRoots[ri][j]));
    }
    for (std::map<int,std::vector<std::string> >::iterator it=children.begin();it!=children.end();++it) {
        std::string& node=nodesJson[it->first]; node.resize(node.size()-1);
        node+=",\"children\":["+JoinArr(it->second)+"]}";
    }
    // ---- animaciones (glTF rig): export DIRECTO de las curvas guardadas (euler -> quaternion), sin hornear. El rig
    //      glTF tiene un FK estandar valido, asi que las keyframes euler mapean 1:1. Preserva rest + animacion EXACTOS
    //      (hornear del skinMatrix cambiaba la orientacion de brazos/clavicula cuando el bind != node-rest). Sparse.
    for (size_t ri=0;ri<rigs.size();++ri) {
    Armature* arm=rigs[ri]; const int nBones=(int)arm->bones.size(),offset=rigOffset[ri];
    if (arm && nBones > 0 && !arm->animations.empty() && arm->skinGltf) {
        for (size_t ci = 0; ci < arm->animations.size(); ci++) {
            SkeletalAnimation* clip = arm->animations[ci]; if (!clip) continue;
            float fps = (float)(clip->FrameRate > 0 ? clip->FrameRate : 24);
            std::vector<std::string> channels, samplers;
            for (size_t ti = 0; ti < clip->tracks.size(); ti++) {
                BoneTrack& tr = clip->tracks[ti];
                int bone = tr.bone; if (bone < 0 || bone >= nBones) continue;
                int rotOrder = arm->bones[bone].rotOrder;
                // Un sampler de glTF necesita los 3 componentes en los MISMOS tiempos, pero en el modelo cada
                // componente (X/Y/Z) es una CURVA con sus propios keyframes. Por eso: por propiedad se UNEN los
                // frames de sus 3 curvas y se EVALUA cada componente en cada frame de la union (EvalPropVec).
                const int propsExp[3] = { AnimPosition, AnimRotation, AnimScale };
                for (int pe = 0; pe < 3; pe++) {
                    int prop = propsExp[pe];
                    const char* path = (prop == AnimPosition) ? "translation" : (prop == AnimRotation) ? "rotation" : "scale";
                    std::vector<int> frames; // union de los frames de las curvas X/Y/Z de esta propiedad
                    for (size_t pi = 0; pi < tr.Properties.size(); pi++){
                        if (tr.Properties[pi].Property != prop) continue;
                        for (size_t k = 0; k < tr.Properties[pi].keyframes.size(); k++) frames.push_back(tr.Properties[pi].keyframes[k].frame);
                    }
                    if (frames.empty()) continue;
                    std::sort(frames.begin(), frames.end());
                    frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
                    // valor de reposo del hueso para los componentes que no tengan curva propia
                    Vector3 def = (prop == AnimPosition) ? arm->bones[bone].restT : (prop == AnimRotation) ? arm->bones[bone].restR : arm->bones[bone].restS;
                    const std::string interpolation=TransformInterpolation(tr.Properties,prop,frames);
                    std::vector<float> times(frames.size()), vals;
                    for (size_t k = 0; k < frames.size(); k++) {
                        times[k] = (float)(frames[k] - 1) / fps;
                        Vector3 v = EvalPropVec(tr.Properties, prop, frames[k], def);
                        if (prop == AnimRotation) { float qx, qy, qz, qw; EulerAQuat(v, rotOrder, qx, qy, qz, qw); vals.push_back(qx); vals.push_back(qy); vals.push_back(qz); vals.push_back(qw); }
                        else { vals.push_back(v.x); vals.push_back(v.y); vals.push_back(v.z); }
                    }
                    if (prop == AnimRotation) for (size_t k = 1; k < frames.size(); k++) { float* c = &vals[k*4]; float* p = &vals[(k-1)*4];
                        if (c[0]*p[0]+c[1]*p[1]+c[2]*p[2]+c[3]*p[3] < 0) { c[0]=-c[0]; c[1]=-c[1]; c[2]=-c[2]; c[3]=-c[3]; } } // hemisferio para LINEAR
                    if (interpolation=="CUBICSPLINE") AddCubicTangents(tr.Properties,prop,fps,vals);
                    int inAcc = buf.addFloats(times, 1, "SCALAR", 0, true);
                    int outAcc = buf.addFloats(vals, prop == AnimRotation ? 4 : 3, prop == AnimRotation ? "VEC4" : "VEC3", 0, false);
                    int sIdx = (int)samplers.size();
                    samplers.push_back("{\"input\":" + Itos(inAcc) + ",\"output\":" + Itos(outAcc) + ",\"interpolation\":\""+interpolation+"\"}");
                    channels.push_back("{\"sampler\":" + Itos(sIdx) + ",\"target\":{\"node\":" + Itos(offset+bone) + ",\"path\":\"" + path + "\"}}");
                }
            }
            if (channels.empty()) continue;
            // extras.frameRate: guardar el fps del clip. glTF NO tiene metadato de fps y el importer lo ADIVINA del
            // espaciado de tiempos -> con keyframes sparse (ej frame 1 y 20) adivina fps=1 y colapsa el rango a 1..2.
            // Con extras el round-trip es exacto (glTF estandar; otros viewers lo ignoran).
            animsJson.push_back("{\"name\":\"" + Jesc(clip->name) + "\",\"extras\":{\"frameRate\":" + Itos((long)fps) + "},\"channels\":[" + JoinArr(channels) + "],\"samplers\":[" + JoinArr(samplers) + "]}");
        }
    }
    // ---- animaciones (FBX biped): se HORNEA la pose por-frame (el Lcl-FK del biped es degenerado). En cada frame se
    //      evalua el esqueleto y el LOCAL de cada nodo se saca del skinMatrix animado (skinMatrix*bind = world FK).
    //      Es denso (un sample por frame) pero correcto; se saltean los huesos que quedan en rest todo el clip.
    else if (arm && nBones > 0 && !arm->animations.empty() && arm->bones[0].hasRest) {
        std::vector<int> parent(nBones); for (int j = 0; j < nBones; j++) parent[j] = arm->bones[j].parent;
        // "bind efectivo" = inv(X) con X = la matriz de skin del motor (skinA en formula 1): node_world = skinMatrix * bindW
        std::vector<Matrix4> bindW(nBones); for (int j = 0; j < nBones; j++) bindW[j] = ((g_skinFormula == 1) ? arm->bones[j].skinA : arm->bones[j].skinInvBind).Inverse();
        // rest local por hueso (bind-derivado) -> para saltear huesos estaticos (que quedan == rest en todo el clip)
        std::vector<float> rT(nBones*3), rR(nBones*4), rS(nBones*3);
        for (int j = 0; j < nBones; j++) { Vector3 T,S; float qx,qy,qz,qw; DecomposeTRSQuat(WorldLocal(bindW,parent,j), T,qx,qy,qz,qw,S);
            rT[j*3]=T.x;rT[j*3+1]=T.y;rT[j*3+2]=T.z; rR[j*4]=qx;rR[j*4+1]=qy;rR[j*4+2]=qz;rR[j*4+3]=qw; rS[j*3]=S.x;rS[j*3+1]=S.y;rS[j*3+2]=S.z; }
        // guardar el estado de animacion del editor (lo tocamos para forzar la evaluacion del clip) y restaurarlo al final
        int activeSav = arm->activeAnim, savKind = ActiveAnimKind, savFrame = CurrentFrame; Armature* savArm = ActiveAnimArm; bool savPrev = g_skelAnimPreview;
        ActiveAnimKind = 1; ActiveAnimArm = arm; g_skelAnimPreview = true; // EvaluatePoseSkeleton solo anima el clip ACTIVO
        for (size_t ci = 0; ci < arm->animations.size(); ci++) {
            SkeletalAnimation* clip = arm->animations[ci]; if (!clip) continue;
            float fps = (float)(clip->FrameRate > 0 ? clip->FrameRate : 24);
            int f0 = clip->startFrame, f1 = clip->endFrame; if (f1 < f0) f1 = f0;
            int nF = f1 - f0 + 1; if (nF < 1) nF = 1; if (nF > 4096) nF = 4096; // tope de seguridad
            arm->activeAnim = (int)ci;
            std::vector<float> times(nF);
            std::vector<std::vector<float> > Tv(nBones), Rv(nBones), Sv(nBones);
            for (int fi = 0; fi < nF; fi++) {
                int f = f0 + fi; times[fi] = (float)fi / fps;
                arm->poseDirty = false; arm->lastPoseFrame = -999999; // forzar re-FK de ESTE frame (evita el cache)
                EvaluatePoseSkeleton(arm, f);
                std::vector<Matrix4> world(nBones);
                for (int j = 0; j < nBones; j++) world[j] = arm->bones[j].skinMatrix * bindW[j]; // node_world: world*skinInvBind=skinMatrix
                for (int j = 0; j < nBones; j++) {
                    Vector3 T, S; float qx, qy, qz, qw; DecomposeTRSQuat(WorldLocal(world, parent, j), T, qx, qy, qz, qw, S);
                    Tv[j].push_back(T.x); Tv[j].push_back(T.y); Tv[j].push_back(T.z);
                    Rv[j].push_back(qx); Rv[j].push_back(qy); Rv[j].push_back(qz); Rv[j].push_back(qw);
                    Sv[j].push_back(S.x); Sv[j].push_back(S.y); Sv[j].push_back(S.z);
                }
            }
            // continuidad de quats: LINEAR interpola por el lado corto -> forzar el MISMO hemisferio que el frame previo
            for (int j = 0; j < nBones; j++) for (int fi = 1; fi < nF; fi++) {
                float* c = &Rv[j][(size_t)fi*4]; float* p = &Rv[j][(size_t)(fi-1)*4];
                if (c[0]*p[0]+c[1]*p[1]+c[2]*p[2]+c[3]*p[3] < 0) { c[0]=-c[0]; c[1]=-c[1]; c[2]=-c[2]; c[3]=-c[3]; }
            }
            int inAcc = buf.addFloats(times, 1, "SCALAR", 0, true); // input (tiempos) compartido por todos los samplers del clip
            std::vector<std::string> channels, samplers;
            for (int j = 0; j < nBones; j++) {
                bool moves = false; // hueso que queda en rest TODO el clip -> el node rest ya lo cubre (se saltea)
                for (int fi = 0; fi < nF && !moves; fi++) {
                    for (int c = 0; c < 3; c++) if (fabsf(Tv[j][(size_t)fi*3+c]-rT[j*3+c]) > 1e-5f || fabsf(Sv[j][(size_t)fi*3+c]-rS[j*3+c]) > 1e-5f) moves = true;
                    for (int c = 0; c < 4; c++) if (fabsf(Rv[j][(size_t)fi*4+c]-rR[j*4+c]) > 1e-5f) moves = true;
                }
                if (!moves) continue;
                int tAcc = buf.addFloats(Tv[j], 3, "VEC3", 0, false);
                int rAcc = buf.addFloats(Rv[j], 4, "VEC4", 0, false);
                int sAcc = buf.addFloats(Sv[j], 3, "VEC3", 0, false);
                int base = (int)samplers.size();
                samplers.push_back("{\"input\":"+Itos(inAcc)+",\"output\":"+Itos(tAcc)+",\"interpolation\":\"LINEAR\"}");
                samplers.push_back("{\"input\":"+Itos(inAcc)+",\"output\":"+Itos(rAcc)+",\"interpolation\":\"LINEAR\"}");
                samplers.push_back("{\"input\":"+Itos(inAcc)+",\"output\":"+Itos(sAcc)+",\"interpolation\":\"LINEAR\"}");
                channels.push_back("{\"sampler\":"+Itos(base+0)+",\"target\":{\"node\":"+Itos(offset+j)+",\"path\":\"translation\"}}");
                channels.push_back("{\"sampler\":"+Itos(base+1)+",\"target\":{\"node\":"+Itos(offset+j)+",\"path\":\"rotation\"}}");
                channels.push_back("{\"sampler\":"+Itos(base+2)+",\"target\":{\"node\":"+Itos(offset+j)+",\"path\":\"scale\"}}");
            }
            if (channels.empty()) continue;
            // extras.frameRate: mismo motivo que el path clean (preservar el fps para el round-trip exacto)
            animsJson.push_back("{\"name\":\""+Jesc(clip->name)+"\",\"extras\":{\"frameRate\":"+Itos((long)fps)+"},\"channels\":["+JoinArr(channels)+"],\"samplers\":["+JoinArr(samplers)+"]}");
        }
        // restaurar el estado de animacion del editor
        arm->activeAnim = activeSav; ActiveAnimKind = savKind; ActiveAnimArm = savArm; g_skelAnimPreview = savPrev;
        arm->poseDirty = false; arm->lastPoseFrame = -999999; EvaluatePoseSkeleton(arm, savFrame);
    }

    }
    // ---- animaciones de OBJETO (transform pos/rot/escala de mallas): cada SceneAnimation = una animacion glTF.
    //      Mismo patron que el rig: por objeto y propiedad se UNEN los frames de las curvas X/Y/Z, se evalua cada
    //      componente (rot euler->quat via FromEulerXYZ, IGUAL que SetRotEuler -> round-trip exacto) y se escribe
    //      sampler+channel apuntando al NODO de la malla. El fps de la escena va en extras (glTF estandar).
    for (int sceneId:scenes.roots) {
    W3dRootUse(sceneId);
    InitSceneAnimations(); // garantiza que exista la escena "Scene" (idempotente) -> sus curvas viven en AnimationObjects
    for (size_t yes = 0; yes < SceneAnimations.size(); yes++) {
        SceneAnimation* esc = SceneAnimations[yes]; if (!esc || esc->clipHier) continue;
        // las curvas de la escena ACTIVA viven en el global AnimationObjects; las de las demas en esc->objects
        std::vector<AnimationObject>& objs = ((int)yes == ActiveSceneAnim) ? AnimationObjects : esc->objects;
        float fps = (float)(esc->fps > 0 ? esc->fps : 30);
        std::vector<std::string> channels, samplers;
        for (size_t oi = 0; oi < objs.size(); oi++) {
            AnimationObject& ao = objs[oi]; if (!ao.obj) continue;
            std::map<Object*, int>::iterator it = objNode.find(ao.obj);
            if (it == objNode.end()) continue; // el objeto no se exporto (no seleccionado / no es malla) -> no hay nodo
            int node = it->second;
            ExportObjectChannels(buf,*ao.obj,ao.Properties,node,fps,channels,samplers);
        }
        if (channels.empty()) continue;
        animsJson.push_back("{\"name\":\""+Jesc(esc->name)+"\",\"extras\":{\"frameRate\":"+Itos((long)fps)+"},\"channels\":["+JoinArr(channels)+"],\"samplers\":["+JoinArr(samplers)+"]}");
    }

    }
    W3dRootUse(scenes.previous);
    for (size_t i=0; i<meshes.size(); ++i) {
        Mesh* m=meshes[i];
        if (!objNode.count(m)) continue;
        for (size_t j=0; j<m->animations.size(); ++j) {
            const VertexAnimation* clip=m->animations[j];
            if (!clip) continue;
            std::vector<std::string> channels,samplers;
            ExportShapeChannel(buf,*m,clip->curves,objNode[m],(float)std::max(1,clip->fps),channels,samplers);
            if (!channels.empty()) animsJson.push_back("{\"name\":\""+Jesc(clip->name)+"\",\"extras\":{\"frameRate\":"+Itos(clip->fps)+"},\"channels\":["+JoinArr(channels)+"],\"samplers\":["+JoinArr(samplers)+"]}");
        }
    }
    // Morph channels may also belong to a reusable hierarchy clip (e.g. an
    // imported node that has a transform track as well as animated weights).
    std::set<Object*> roots;
    for (size_t i=0;i<meshes.size();++i)
        for (Object* o=meshes[i];o;o=o->Parent) if (W3dHierAnimSet(o)) roots.insert(o);
    for (std::set<Object*>::iterator it=roots.begin();it!=roots.end();++it) {
        const W3dAnimSet* set=W3dHierAnimSet(*it);
        for (size_t i=0;i<set->data.hierarchies.size();++i) {
            const W3dClipHier* clip=set->data.hierarchies[i];
            if (!clip) continue;
            std::vector<std::string> channels,samplers;
            for (size_t t=0;t<clip->tracks.size();++t) {
                const W3dHierTrack& track=clip->tracks[t];
                Object* target=W3dHierNode(*it,track.path);
                if (!target || !objNode.count(target)) continue;
                ExportObjectChannels(buf,*target,track.props,objNode[target],(float)std::max(1,clip->fps),channels,samplers);
            }
            if (!channels.empty()) animsJson.push_back("{\"name\":\""+Jesc(clip->name)+"\",\"extras\":{\"frameRate\":"+Itos(clip->fps)+"},\"channels\":["+JoinArr(channels)+"],\"samplers\":["+JoinArr(samplers)+"]}");
        }
    }

    // VRM 1.0 mira a +Z: todo cuelga de un nodo raiz girado 180 grados en Y (cuaternion 0,1,0,0)
    if (g_w3dExportVrm && g_w3dVrm1 && binary && arm && nBones > 0) {
        std::string ch = JoinArr(sceneNodes);
        nodesJson.push_back("{\"name\":\"VRM_Root\",\"rotation\":[0,1,0,0],\"children\":[" + ch + "]}");
        sceneNodes.clear(); sceneNodes.push_back(Itos((long)nodesJson.size() - 1));
    }

    // ---- miniatura del VRM: los bytes originales van al buffer como una imagen mas ----
    int vrmThumbImg = -1, vrmThumbTex = -1;
    if (g_w3dExportVrm && binary && arm && nBones > 0) {
        const W3dVrmData* vdt = W3dVrmOf(arm);
        if (vdt && !vdt->thumbnail.empty()) {
            std::string mime = vdt->thumbnailMime;
            if (vdt->thumbnail.size() >= 8 && vdt->thumbnail[0] == 0x89 && vdt->thumbnail[1] == 'P' &&
                vdt->thumbnail[2] == 'N' && vdt->thumbnail[3] == 'G') mime = "image/png";
            else if (vdt->thumbnail.size() >= 3 && vdt->thumbnail[0] == 0xff &&
                     vdt->thumbnail[1] == 0xd8 && vdt->thumbnail[2] == 0xff) mime = "image/jpeg";
            if (mime != "image/png" && mime != "image/jpeg") mime = "image/png";
            const int view = buf.addImage(&vdt->thumbnail[0], vdt->thumbnail.size());
            if (view >= 0) {
                vrmThumbImg = (int)imgsJson.size();
                imgsJson.push_back("{\"name\":\"VRM_Thumbnail\",\"bufferView\":" + Itos(view) + ",\"mimeType\":\"" + Jesc(mime) + "\"}");
                if (!g_w3dVrm1) {   // VRM 0.x: meta.texture es indice del array textures
                    vrmThumbTex=textureTable.Bind(vrmThumbImg,NULL,W3D_MAP_BASE);
                }
            }
        }
    }

    // ---- ensamblar el JSON ----
    std::vector<std::string> sceneJson;
    int initial=0;
    for (size_t i=0;i<scenes.roots.size();++i) {
        int idx=scenes.roots[i];
        if (idx==W3dInitialRootIdx()) initial=(int)i;
        std::string entry="{\"name\":\""+Jesc(W3dRoots()[idx].name)+"\"";
        if (!scenes.nodes[i].empty()) entry+=",\"nodes\":["+JoinArr(scenes.nodes[i])+"]";
        sceneJson.push_back(entry+"}");
    }
    std::string json="{\"asset\":{\"version\":\"2.0\",\"generator\":\"Whisk3D\"},\"scene\":"+Itos(initial)+",\"scenes\":["+JoinArr(sceneJson)+"]";
    if (!nodesJson.empty()) json += ",\"nodes\":[" + JoinArr(nodesJson) + "]";
    if (!meshesJson.empty()) json += ",\"meshes\":[" + JoinArr(meshesJson) + "]";
    if (!skinsJson.empty()) json+=",\"skins\":["+JoinArr(skinsJson)+"]";
    if (!camerasJson.empty()) json+=",\"cameras\":["+JoinArr(camerasJson)+"]";
    if (!animsJson.empty()) json += ",\"animations\":[" + JoinArr(animsJson) + "]";
    if (!matsJson.empty()) json += ",\"materials\":[" + JoinArr(matsJson) + "]";
    if (!textureTable.textures.empty()) { json += ",\"textures\":[" + JoinArr(textureTable.textures) + "]";
        json += ",\"images\":[" + JoinArr(imgsJson) + "]";
        json += ",\"samplers\":["+JoinArr(textureTable.samplers)+"]"; }
    else if (!imgsJson.empty()) json += ",\"images\":[" + JoinArr(imgsJson) + "]";
    if (!buf.ACCs.empty()) json += ",\"accessors\":[" + JoinArr(buf.ACCs) + "]";
    if (!buf.BVs.empty()) json += ",\"bufferViews\":[" + JoinArr(buf.BVs) + "]";
    std::vector<std::string> usedExt, rootExt;
    if (!lightsJson.empty()) {
        usedExt.push_back("\"KHR_lights_punctual\"");
        rootExt.push_back("\"KHR_lights_punctual\":{\"lights\":["+JoinArr(lightsJson)+"]}");
    }
    if (usesUnlit || mtAny) usedExt.push_back("\"KHR_materials_unlit\"");
    if (usesTransmission) usedExt.push_back("\"KHR_materials_transmission\"");
    if (usesIor) usedExt.push_back("\"KHR_materials_ior\"");
    if (usesEmissiveStrength) usedExt.push_back("\"KHR_materials_emissive_strength\"");
    std::vector<std::string> vrmMissing;
    if (g_w3dExportVrm && binary && arm && nBones > 0) {
        std::string title = BaseName(filepath); size_t dot = title.find_last_of('.'); if (dot != std::string::npos) title = title.substr(0, dot);
        if (g_w3dVrm1) { std::string used; std::string ex = BuildVrm1Json(arm, nBones, vrmMeshIds, vrmMeshNodes, mats, title, vrmMissing, used, vrmThumbImg);
            usedExt.push_back(used); rootExt.push_back(ex);
            if (mtAny) { usedExt.push_back("\"VRMC_materials_mtoon\""); }
            if (ncAny) usedExt.push_back("\"VRMC_node_constraint\"");
        } else {
            usedExt.push_back("\"VRM\"");
            rootExt.push_back("\"VRM\":" + BuildVrmJson(arm, nBones, vrmMeshIds, matsJson.size(), mats, title, vrmMissing, &mtoonProps0, vrmThumbTex));
        }
        if (!vrmMissing.empty()) {
            std::string names;
            for (size_t i = 0; i < vrmMissing.size(); ++i) names += (i ? ", " : "") + vrmMissing[i];
            ProgressEnd();
            Notify(std::string(T("Missing required humanoid bones")) + ": " + names, true);
            return false;
        }
    }
    std::string fallback;
    if (buf.fallbackBytes) {
        usedExt.push_back("\"EXT_meshopt_compression\"");
        json+=",\"extensionsRequired\":[\"EXT_meshopt_compression\"]";
        fallback=",{\"byteLength\":"+Itos(buf.fallbackBytes)+",\"extensions\":{\"EXT_meshopt_compression\":{\"fallback\":true}}}";
    }
    if (!usedExt.empty()) json += ",\"extensionsUsed\":[" + JoinArr(usedExt) + "]";
    if (!rootExt.empty()) json += ",\"extensions\":{" + JoinArr(rootExt) + "}";

    // ---- buffer + escritura (.gltf base64 embebido / .glb chunkeado) ----
    bool ok = false;
    if (binary) {
        if (buf.bin.empty()) json+="}";
        else json += ",\"buffers\":[{\"byteLength\":" + Itos((long)buf.bin.size()) + "}"+fallback+"]}";
        while (json.size() % 4) json += ' ';
        buf.align4();
        const uint64_t total = (buf.bin.empty()?20:28) + (uint64_t)json.size() + (uint64_t)buf.bin.size();
        if (total <= 0xffffffffULL) {
            // Escribir los chunks directamente, sin duplicar en RAM todo el
            // modelo y las imágenes embebidas para armar un segundo buffer.
            std::vector<unsigned char> header;
            header.push_back('g'); header.push_back('l'); header.push_back('T'); header.push_back('F');
            putU32(header, 2); putU32(header, (uint32_t)total);
            putU32(header, (uint32_t)json.size()); putU32(header, 0x4E4F534A);
            std::ofstream f(filepath.c_str(), std::ios::binary);
            if (f.is_open()) {
                f.write((const char*)&header[0], (std::streamsize)header.size());
                f.write(json.data(), (std::streamsize)json.size());
                header.clear();
                putU32(header, (uint32_t)buf.bin.size()); putU32(header, 0x004E4942);
                if (!buf.bin.empty()) f.write((const char*)&header[0], (std::streamsize)header.size());
                if (!buf.bin.empty()) f.write((const char*)&buf.bin[0], (std::streamsize)buf.bin.size());
                f.close();
                ok = !f.fail();
            }
        }
    } else {
        std::string b64;
        b64encode(buf.bin, b64);
        if (buf.bin.empty()) json+="}";
        else json += ",\"buffers\":[{\"byteLength\":" + Itos((long)buf.bin.size()) + ",\"uri\":\"data:application/octet-stream;base64,";
        std::ofstream f(filepath.c_str(), std::ios::binary);
        if (f.is_open()) {
            f.write(json.data(), (std::streamsize)json.size());
            f.write(b64.data(), (std::streamsize)b64.size());
            if (!buf.bin.empty()) f << "\"}" << fallback << "]}";
            f.close();
            ok = !f.fail();
        }
    }

    // cerrar la barra de progreso EN LOS DOS caminos (faltaba: quedaba "activa" para siempre,
    // y con eso la barra del icono del dock se quedaba prendida a medias)
    if (!ok) { ProgressEnd(); w3dLogfE("ExportGLTF: no pude escribir %s", filepath.c_str()); Notify(T("glTF: could not write the file"), true); return false; }
    ProgressEnd();
    w3dLogf("ExportGLTF: %s (%d malla(s), %d hueso(s), %d clip(s), buffer=%d bytes)", filepath.c_str(), (int)meshesJson.size(), nBones, (int)animsJson.size(), (int)buf.bin.size());
    W3dDownloadIfWeb(filepath);   // navegador: bajar el archivo a la PC (el disco de emscripten es virtual)
    Notify(T(g_w3dExportVrm ? (g_w3dVrm1 ? "VRM 1.0 saved successfully!" : "VRM saved successfully!") : (binary ? "GLB saved successfully!" : "glTF saved successfully!")), false);
    // lo que el archivo NO lleva: se exporta la malla BASE, y una skinneada sin su transform de objeto
    // (va despues del "guardado" para que los avisos queden a la vista)
    if (g_w3dExportVrm) for (size_t i = 0; i < meshes.size(); i++) {
        Mesh* m = meshes[i];
        for (size_t k = 0; k < m->modifiers.size(); k++)
            if (m->modifiers[k]->type != ModifierType::Armature && m->modifiers[k]->type != ModifierType::CullingTri) {
                Notify(m->name + ": " + T("apply the modifiers, they are not exported"), true);
                break;
            }
        if (!arm || m->skinArmature != arm) continue;
        Matrix4 Wm, Wa; m->GetWorldMatrixBase(Wm); arm->GetWorldMatrixBase(Wa);
        for (int k = 0; k < 16; k++)
            if (Wm.m[k] - Wa.m[k] > 0.0001f || Wa.m[k] - Wm.m[k] > 0.0001f) {
                Notify(m->name + ": " + T("apply its transforms, or it will be exported out of place"), true);
                break;
            }
    }
    return true;
}
