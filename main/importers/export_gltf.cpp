#include "W3dLang.h"   // T(): los avisos salen en el idioma del editor
#include "io/W3dMeshBin.h"   // la edicion pendiente de una malla de un recurso (se materializa al exportar)
#include "objects/MeshResource.h" // W3dMeshReleaseEdit: vuelve a quedar pendiente al terminar
#include "export_gltf.h"
#include "edit/MeshEdit.h"   // W3dTriangulateFace
#include "importers/import_obj.h"        // ExtractBaseName
#include "objects/Mesh.h"
#include "objects/Armature.h"
#include "objects/Materials.h"
#include "objects/Textures.h"
#include "objects/Objects.h"             // SceneCollection / ObjectType
#include "objects/ObjectMode.h"          // RotGlobalOf (normales a mundo en mallas estaticas)
#include "animation/SkeletalAnimation.h" // SkelMatRotEuler + BoneTrack/SkeletalAnimation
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
std::string Ftos(double v) { char b[40]; snprintf(b, sizeof(b), "%.7g", v); return b; }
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
    float sx = sqrtf(M.m[0]*M.m[0] + M.m[1]*M.m[1] + M.m[2]*M.m[2]);
    float sy = sqrtf(M.m[4]*M.m[4] + M.m[5]*M.m[5] + M.m[6]*M.m[6]);
    float sz = sqrtf(M.m[8]*M.m[8] + M.m[9]*M.m[9] + M.m[10]*M.m[10]);
    S = Vector3(sx ? sx : 1.0f, sy ? sy : 1.0f, sz ? sz : 1.0f);
    Matrix4 R; R.Identity();
    if (sx > 1e-8f) { R.m[0] = M.m[0]/sx; R.m[1] = M.m[1]/sx; R.m[2] = M.m[2]/sx; }
    if (sy > 1e-8f) { R.m[4] = M.m[4]/sy; R.m[5] = M.m[5]/sy; R.m[6] = M.m[6]/sy; }
    if (sz > 1e-8f) { R.m[8] = M.m[8]/sz; R.m[9] = M.m[9]/sz; R.m[10] = M.m[10]/sz; }
    Quaternion q = Quaternion::FromMatrix(R);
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
        std::string bv = "{\"buffer\":0,\"byteOffset\":" + Itos((long)off) + ",\"byteLength\":" + Itos((long)(bin.size() - off));
        if (target) bv += ",\"target\":" + Itos(target);
        bv += "}"; BVs.push_back(bv);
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
        std::string bv = "{\"buffer\":0,\"byteOffset\":" + Itos((long)off) + ",\"byteLength\":" + Itos((long)(bin.size() - off)) + ",\"target\":34962}"; BVs.push_back(bv);
        std::string a = "{\"bufferView\":" + Itos((long)BVs.size() - 1) + ",\"componentType\":5123,\"count\":" + Itos((long)(data.size() / 4)) + ",\"type\":\"VEC4\"}"; ACCs.push_back(a);
        return (int)ACCs.size() - 1;
    }
    // indices: SCALAR de uint (5125), target ELEMENT_ARRAY
    int addIndices(const std::vector<uint32_t>& data) {
        align4(); size_t off = bin.size();
        for (size_t i = 0; i < data.size(); i++) putU32(bin, data[i]);
        std::string bv = "{\"buffer\":0,\"byteOffset\":" + Itos((long)off) + ",\"byteLength\":" + Itos((long)(bin.size() - off)) + ",\"target\":34963}"; BVs.push_back(bv);
        std::string a = "{\"bufferView\":" + Itos((long)BVs.size() - 1) + ",\"componentType\":5125,\"count\":" + Itos((long)data.size()) + ",\"type\":\"SCALAR\"}"; ACCs.push_back(a);
        return (int)ACCs.size() - 1;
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

std::string TextureInfo(int index, int uv = 0) {
    std::string json = "{\"index\":" + Itos(index);
    if (uv > 0) json += ",\"texCoord\":" + Itos(uv);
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
bool ExportGLTF(const std::string& filepath, bool selectedOnly, bool binary) {
    std::vector<Mesh*> meshes; CollectMeshes(SceneCollection, selectedOnly, meshes);
    if (meshes.empty()) { w3dLogfE("ExportGLTF: no hay meshes"); Notify(T("glTF: nothing to export"), true); return false; }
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

    // ARMATURE: el rig de la primera malla skinneada (todas las skinneadas comparten esqueleto en nuestros imports)
    Armature* arm = NULL;
    for (size_t i = 0; i < meshes.size() && !arm; i++) if (meshes[i]->skinArmature) arm = meshes[i]->skinArmature;
    int nBones = arm ? (int)arm->bones.size() : 0;

    ProgressStart(T("Exporting glTF..."));

    Bufb buf;
    std::vector<std::string> nodesJson, meshesJson, animsJson, matsJson, texsJson, imgsJson;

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
        texsJson.push_back("{\"sampler\":0,\"source\":" + Itos((long)i) + "}");
    }
    std::map<std::pair<Texture*, Texture*>, int> packedMaps;
    bool usesEmissiveStrength = false;
    for (size_t i = 0; i < mats.size(); i++) {
        Material* mat = mats[i];
        std::string j = "{\"name\":\"" + Jesc(mat->name) + "\",\"pbrMetallicRoughness\":{\"baseColorFactor\":["
            + Ftos(mat->diffuse[0]) + "," + Ftos(mat->diffuse[1]) + "," + Ftos(mat->diffuse[2]) + "," + Ftos(mat->diffuse[3]) + "]";
        if (mat->textureOn && mat->texture && texIdx.count(mat->texture))
            j += ",\"baseColorTexture\":" + TextureInfo(texIdx[mat->texture], mat->uvMap[W3D_MAP_BASE]);

        float roughFactor = UnitFactor(mat->rtRoughness), metalFactor = UnitFactor(mat->rtMetallic);
        Texture* rough = mat->mapWithTexture[W3D_MAP_ROUGHNESS] ? mat->mapTex[W3D_MAP_ROUGHNESS] : NULL;
        Texture* metal = mat->mapWithTexture[W3D_MAP_METALLIC] ? mat->mapTex[W3D_MAP_METALLIC] : NULL;
        // Si usan UV distintas, glTF solo puede representar una de ellas en
        // metallicRoughnessTexture. Los dos mapas originales viajan en extras.
        if (rough && metal && mat->uvMap[W3D_MAP_ROUGHNESS] != mat->uvMap[W3D_MAP_METALLIC]) metal = NULL;
        if (rough || metal) {
            const std::pair<Texture*, Texture*> key(rough, metal);
            if (!packedMaps.count(key)) {
                const int view = EmbedMetallicRoughness(buf, rough, metal);
                if (view < 0) {
                    ProgressEnd();
                    Notify(T("Could not open the texture"), true);
                    return false;
                }
                const int imageIndex = (int)imgsJson.size();
                const int textureIndex = (int)texsJson.size();
                imgsJson.push_back("{\"name\":\"MetallicRoughness_" + Itos(imageIndex) +
                                   "\",\"bufferView\":" + Itos(view) + ",\"mimeType\":\"image/png\"}");
                texsJson.push_back("{\"sampler\":0,\"source\":" + Itos(imageIndex) + "}");
                packedMaps[key] = textureIndex;
            }
            j += ",\"metallicRoughnessTexture\":" + TextureInfo(packedMaps[key],
                    mat->uvMap[rough ? W3D_MAP_ROUGHNESS : W3D_MAP_METALLIC]);
            if (rough) roughFactor = 1.0f;
            if (metal) metalFactor = 1.0f;
        }
        j += ",\"metallicFactor\":" + Ftos(metalFactor) + ",\"roughnessFactor\":" + Ftos(roughFactor) + "}";
        if (mat->normalMap && mat->normalTexture)
            j += ",\"normalTexture\":" + TextureInfo(texIdx[mat->normalTexture], mat->uvMap[W3D_MAP_NORMAL]);
        Texture* emission = mat->mapWithTexture[W3D_MAP_EMISSION] ? mat->mapTex[W3D_MAP_EMISSION] : NULL;
        const float energy = std::max(0.0f, mat->emissionStrength);
        const float factor = std::min(1.0f, energy);
        if (emission || mat->emission[0] > 0 || mat->emission[1] > 0 || mat->emission[2] > 0) {
            j += ",\"emissiveFactor\":[" + Ftos(factor * (emission ? 1.0f : UnitFactor(mat->emission[0]))) +
                 "," + Ftos(factor * (emission ? 1.0f : UnitFactor(mat->emission[1]))) +
                 "," + Ftos(factor * (emission ? 1.0f : UnitFactor(mat->emission[2]))) + "]";
            if (emission) j += ",\"emissiveTexture\":" + TextureInfo(texIdx[emission], mat->uvMap[W3D_MAP_EMISSION]);
            if (energy > 1.0f) {
                usesEmissiveStrength = true;
                j += ",\"extensions\":{\"KHR_materials_emissive_strength\":{\"emissiveStrength\":" + Ftos(energy) + "}}";
            }
        }
        // doubleSided: propiedad ESTANDAR de glTF -> culling off = doubleSided true (lo entienden otros viewers).
        j += std::string(",\"doubleSided\":") + (mat->culling ? "false" : "true");
        if (mat->transparent)            j += ",\"alphaMode\":\"BLEND\"";
        else if (mat->alphaTest > 0.0f)  j += ",\"alphaMode\":\"MASK\",\"alphaCutoff\":" + Ftos(mat->alphaTest);
        // el RESTO de los flags de Whisk3D (lighting/reflejo/etc) van en "extras": el mecanismo ESTANDAR de glTF
        // para datos de aplicacion (otros viewers los ignoran; nuestro importer los lee de vuelta -> round-trip exacto).
        j += std::string(",\"extras\":{\"w3d_lighting\":") + (mat->lighting?"true":"false")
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
            j += ",\"w3d_baseTexture\":" + TextureInfo(texIdx[mat->texture], mat->uvMap[W3D_MAP_BASE]);
        if (mat->normalTexture && !mat->normalMap)
            j += ",\"w3d_normalTexture\":" + TextureInfo(texIdx[mat->normalTexture], mat->uvMap[W3D_MAP_NORMAL]);
        if (mat->textureB && texIdx.count(mat->textureB))
            j += ",\"w3d_textureB\":" + TextureInfo(texIdx[mat->textureB]) + ",\"w3d_mixB\":" + Ftos(mat->mixB);
        if (mat->toon && mat->textureB && texIdx.count(mat->textureB))   // sombreado toon: la rampa y como se aplica
            j += ",\"w3d_toon\":" + TextureInfo(texIdx[mat->textureB]) + ",\"w3d_toonMix\":\""
               + (mat->toon == 2 ? "multiply" : "subtract") + "\"";
        if (mat->outline > 0.0f) j += ",\"w3d_outline\":" + Ftos(mat->outline);
        if (!mat->layers.empty()) {   // capas de textura extra, con índices de texturas embebidas
            std::vector<std::string> cj;
            for (size_t c = 0; c < mat->layers.size(); c++) {
                Texture* t = mat->layers[c].tex; if (!t || !texIdx.count(t)) continue;
                cj.push_back("{\"texture\":" + TextureInfo(texIdx[t]) + ",\"mix\":" + Itos((long)mat->layers[c].blend)
                             + ",\"uv\":" + Itos((long)mat->layers[c].uvMap) + ",\"on\":" + (mat->layers[c].on ? "true" : "false") + "}");
            }
            j += ",\"w3d_layers\":[" + JoinArr(cj) + "]";
        }
        std::vector<std::string> mapJson;
        for (int k = W3D_MAP_EMISSION; k < W3D_MAPS; k++) {
            Texture* t = mat->mapTex[k];
            if (!t) continue;
            mapJson.push_back("{\"map\":\"" + std::string(W3dMatMapKey(k)) +
                              "\",\"texture\":" + TextureInfo(texIdx[t], mat->uvMap[k]) +
                              ",\"on\":" + (mat->mapWithTexture[k] ? "true" : "false") + "}");
        }
        if (!mapJson.empty()) j += ",\"w3d_mapTextures\":[" + JoinArr(mapJson) + "]";
        j += "}";
        j += "}";
        matsJson.push_back(j);
    }

    // ---- huesos -> nodos (node i = bone i) + inverseBindMatrices ----
    std::map<std::string, int> jointByName;
    int ibmAcc = -1, skinRootNode = -1;
    if (arm && nBones > 0) {
        for (int j = 0; j < nBones; j++) jointByName[arm->bones[j].name] = j;
        // inverseBindMatrix = la MISMA matriz que el motor multiplica en skinMatrix = world * X. Con g_skinFormula==1
        // (default) X = skinA (para el biped incluye clusterTransform + la correccion D; en rig limpio skinA==skinInvBind).
        // Exportar skinInvBind cuando el motor usa skinA desalineaba el bind del biped (rest ~0.967). Con skinA: exacto.
        std::vector<float> ibm((size_t)nBones * 16);
        for (int j = 0; j < nBones; j++) { const Matrix4& X = (g_skinFormula == 1) ? arm->bones[j].skinA : arm->bones[j].skinInvBind;
            for (int k = 0; k < 16; k++) ibm[(size_t)j * 16 + k] = X.m[k]; }
        ibmAcc = buf.addFloats(ibm, 16, "MAT4", 0, false);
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
            std::string kids; for (int c = 0; c < nBones; c++) if (arm->bones[c].parent == j) { if (!kids.empty()) kids += ","; kids += Itos(c); }
            if (!kids.empty()) n += ",\"children\":[" + kids + "]";
            n += "}"; nodesJson.push_back(n);
            if (b.parent < 0 && skinRootNode < 0) skinRootNode = j; // primer hueso raiz = skeleton del skin
        }
    }

    // ---- mallas -> nodos + meshes (una primitiva por mesh-part/material) ----
    std::vector<int> sceneMeshNodes;
    std::map<Object*, int> objNode; // Object* de cada malla exportada -> su indice de nodo (para animaciones de objeto)
    for (size_t mi = 0; mi < meshes.size(); mi++) {
        ProgressUpdate((float)mi / (float)meshes.size());
        Mesh* m = meshes[mi];
        if (!m->vertex || m->vertexSize <= 0) continue;
        int nV = m->vertexSize;
        bool skinned = (m->skinArmature == arm) && arm && nBones > 0;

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
        for (size_t k = 1; k < m->uvExtra.size() && k < 8; k++) {
            if ((int)m->uvExtra[k].size() != nV * 2) continue;
            uvExtraAttrs += ",\"TEXCOORD_" + Itos((long)k) + "\":" + Itos(buf.addFloats(m->uvExtra[k], 2, "VEC2", 34962, false));
        }

        // JOINTS_0 / WEIGHTS_0 desde los vertex groups (por control-point): top-4 pesos por vertice, normalizados.
        int jntAcc = -1, wgtAcc = -1;
        if (skinned && !m->vertexGroups.empty() && !m->vertCtrlPoint.empty()) {
            std::map<int, std::vector<std::pair<int, float> > > wOf; // control-point -> [(joint, peso)]
            for (size_t g = 0; g < m->vertexGroups.size(); g++) {
                VertexGroup* vg = m->vertexGroups[g]; if (!vg) continue;
                std::map<std::string, int>::iterator it = jointByName.find(vg->name); if (it == jointByName.end()) continue;
                int j = it->second;
                for (size_t v = 0; v < vg->verts.size() && v < vg->weights.size(); v++) wOf[vg->verts[v]].push_back(std::make_pair(j, vg->weights[v]));
            }
            { size_t maxInf = 0, over4 = 0; for (std::map<int, std::vector<std::pair<int, float> > >::iterator it = wOf.begin(); it != wOf.end(); ++it) { if (it->second.size() > maxInf) maxInf = it->second.size(); if (it->second.size() > 4) over4++; }
              if (over4) w3dLogfW("ExportGLTF: '%s' %d control-points con >4 influencias (max %d) -> glTF JOINTS_0 topea en 4, deform aproximada", m->name.c_str(), (int)over4, (int)maxInf); }
            std::vector<uint16_t> JNT((size_t)nV * 4, 0);
            std::vector<float> WGT((size_t)nV * 4, 0.0f);
            for (int i = 0; i < nV; i++) {
                int cp = (i < (int)m->vertCtrlPoint.size()) ? m->vertCtrlPoint[i] : -1;
                std::map<int, std::vector<std::pair<int, float> > >::iterator it = wOf.find(cp);
                if (it == wOf.end()) { WGT[(size_t)i*4] = 1.0f; continue; } // sin peso: 100% al hueso 0 (evita vertices sueltos)
                std::vector<std::pair<int, float> >& lst = it->second;
                int best[4] = {0,0,0,0}; float bw[4] = {0,0,0,0};
                for (size_t e = 0; e < lst.size(); e++) { float w = lst[e].second;
                    for (int s = 0; s < 4; s++) if (w > bw[s]) { for (int t = 3; t > s; t--) { bw[t] = bw[t-1]; best[t] = best[t-1]; } bw[s] = w; best[s] = lst[e].first; break; } }
                float sum = bw[0] + bw[1] + bw[2] + bw[3]; if (sum <= 1e-8f) { WGT[(size_t)i*4] = 1.0f; continue; }
                for (int s = 0; s < 4; s++) { JNT[(size_t)i*4+s] = (uint16_t)best[s]; WGT[(size_t)i*4+s] = bw[s] / sum; }
            }
            jntAcc = buf.addU16Vec4(JNT);
            wgtAcc = buf.addFloats(WGT, 4, "VEC4", 34962, false);
        }

        // primitivas: una por mesh-part. Comparten los accessors de vertice; cambia indices + material.
        std::string attrs = "\"POSITION\":" + Itos(posAcc);
        if (nrmAcc >= 0) attrs += ",\"NORMAL\":" + Itos(nrmAcc);
        if (uvAcc >= 0)  attrs += ",\"TEXCOORD_0\":" + Itos(uvAcc);
        attrs += uvExtraAttrs;
        if (jntAcc >= 0) attrs += ",\"JOINTS_0\":" + Itos(jntAcc) + ",\"WEIGHTS_0\":" + Itos(wgtAcc);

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
            pr += "}"; prims.push_back(pr);
        }
        if (prims.empty()) continue;

        int meshId = (int)meshesJson.size();
        meshesJson.push_back("{\"name\":\"" + Jesc(m->name.empty() ? std::string("Mesh") : m->name) + "\",\"primitives\":[" + JoinArr(prims) + "]}");

        // nodo de la malla. Skinned: identidad + skin 0 (el armature deforma). Estatica: lleva el transform del
        // objeto (translation/rotation/scale del MUNDO) para respetar su origen/posicion; la POSITION va en LOCAL.
        std::string node = "{\"name\":\"" + Jesc(m->name.empty() ? std::string("Mesh") : m->name) + "\",\"mesh\":" + Itos(meshId);
        if (skinned && jntAcc >= 0) { node += ",\"skin\":0"; }
        else {
            // BASE, no efectiva: lo que se escribe al archivo es la transform del objeto, no la
            // de la ultima vista que se dibujo. Con la efectiva, un billboard exportaba la
            // orientacion de la CAMARA horneada en el nodo del .gltf (ver Objects.h).
            Matrix4 W; m->GetWorldMatrixBase(W);
            Vector3 T, S; float qx, qy, qz, qw; DecomposeTRSQuat(W, T, qx, qy, qz, qw, S);
            node += ",\"translation\":[" + Ftos(T.x) + "," + Ftos(T.y) + "," + Ftos(T.z) + "]";
            node += ",\"rotation\":["    + Ftos(qx)  + "," + Ftos(qy)  + "," + Ftos(qz) + "," + Ftos(qw) + "]";
            node += ",\"scale\":["       + Ftos(S.x) + "," + Ftos(S.y) + "," + Ftos(S.z) + "]";
        }
        node += "}";
        int nodeIdx = (int)nodesJson.size();
        objNode[(Object*)m] = nodeIdx; // para exportar las animaciones de OBJETO (curvas TRS -> este nodo)
        sceneMeshNodes.push_back(nodeIdx);
        nodesJson.push_back(node);
    }

    // ---- animaciones (glTF rig): export DIRECTO de las curvas guardadas (euler -> quaternion), sin hornear. El rig
    //      glTF tiene un FK estandar valido, asi que las keyframes euler mapean 1:1. Preserva rest + animacion EXACTOS
    //      (hornear del skinMatrix cambiaba la orientacion de brazos/clavicula cuando el bind != node-rest). Sparse.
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
                    std::vector<float> times(frames.size()), vals;
                    for (size_t k = 0; k < frames.size(); k++) {
                        times[k] = (float)(frames[k] - 1) / fps;
                        Vector3 v = EvalPropVec(tr.Properties, prop, frames[k], def);
                        if (prop == AnimRotation) { float qx, qy, qz, qw; EulerAQuat(v, rotOrder, qx, qy, qz, qw); vals.push_back(qx); vals.push_back(qy); vals.push_back(qz); vals.push_back(qw); }
                        else { vals.push_back(v.x); vals.push_back(v.y); vals.push_back(v.z); }
                    }
                    if (prop == AnimRotation) for (size_t k = 1; k < frames.size(); k++) { float* c = &vals[k*4]; float* p = &vals[(k-1)*4];
                        if (c[0]*p[0]+c[1]*p[1]+c[2]*p[2]+c[3]*p[3] < 0) { c[0]=-c[0]; c[1]=-c[1]; c[2]=-c[2]; c[3]=-c[3]; } } // hemisferio para LINEAR
                    int inAcc = buf.addFloats(times, 1, "SCALAR", 0, true);
                    int outAcc = buf.addFloats(vals, prop == AnimRotation ? 4 : 3, prop == AnimRotation ? "VEC4" : "VEC3", 0, false);
                    int sIdx = (int)samplers.size();
                    samplers.push_back("{\"input\":" + Itos(inAcc) + ",\"output\":" + Itos(outAcc) + ",\"interpolation\":\"LINEAR\"}");
                    channels.push_back("{\"sampler\":" + Itos(sIdx) + ",\"target\":{\"node\":" + Itos(bone) + ",\"path\":\"" + path + "\"}}");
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
                channels.push_back("{\"sampler\":"+Itos(base+0)+",\"target\":{\"node\":"+Itos(j)+",\"path\":\"translation\"}}");
                channels.push_back("{\"sampler\":"+Itos(base+1)+",\"target\":{\"node\":"+Itos(j)+",\"path\":\"rotation\"}}");
                channels.push_back("{\"sampler\":"+Itos(base+2)+",\"target\":{\"node\":"+Itos(j)+",\"path\":\"scale\"}}");
            }
            if (channels.empty()) continue;
            // extras.frameRate: mismo motivo que el path clean (preservar el fps para el round-trip exacto)
            animsJson.push_back("{\"name\":\""+Jesc(clip->name)+"\",\"extras\":{\"frameRate\":"+Itos((long)fps)+"},\"channels\":["+JoinArr(channels)+"],\"samplers\":["+JoinArr(samplers)+"]}");
        }
        // restaurar el estado de animacion del editor
        arm->activeAnim = activeSav; ActiveAnimKind = savKind; ActiveAnimArm = savArm; g_skelAnimPreview = savPrev;
        arm->poseDirty = false; arm->lastPoseFrame = -999999; EvaluatePoseSkeleton(arm, savFrame);
    }

    // ---- animaciones de OBJETO (transform pos/rot/escala de mallas): cada SceneAnimation = una animacion glTF.
    //      Mismo patron que el rig: por objeto y propiedad se UNEN los frames de las curvas X/Y/Z, se evalua cada
    //      componente (rot euler->quat via FromEulerXYZ, IGUAL que SetRotEuler -> round-trip exacto) y se escribe
    //      sampler+channel apuntando al NODO de la malla. El fps de la escena va en extras (glTF estandar).
    InitSceneAnimations(); // garantiza que exista la escena "Scene" (idempotente) -> sus curvas viven en AnimationObjects
    for (size_t yes = 0; yes < SceneAnimations.size(); yes++) {
        SceneAnimation* esc = SceneAnimations[yes]; if (!esc) continue;
        // las curvas de la escena ACTIVA viven en el global AnimationObjects; las de las demas en esc->objects
        std::vector<AnimationObject>& objs = ((int)yes == ActiveSceneAnim) ? AnimationObjects : esc->objects;
        float fps = (float)(esc->fps > 0 ? esc->fps : 30);
        std::vector<std::string> channels, samplers;
        for (size_t oi = 0; oi < objs.size(); oi++) {
            AnimationObject& ao = objs[oi]; if (!ao.obj) continue;
            std::map<Object*, int>::iterator it = objNode.find(ao.obj);
            if (it == objNode.end()) continue; // el objeto no se exporto (no seleccionado / no es malla) -> no hay nodo
            int node = it->second;
            const int propsExp[3] = { AnimPosition, AnimRotation, AnimScale };
            for (int pe = 0; pe < 3; pe++) {
                int prop = propsExp[pe];
                const char* path = (prop==AnimPosition)?"translation":(prop==AnimRotation)?"rotation":"scale";
                std::vector<int> frames;
                for (size_t pi = 0; pi < ao.Properties.size(); pi++){
                    if (ao.Properties[pi].Property != prop) continue;
                    for (size_t k = 0; k < ao.Properties[pi].keyframes.size(); k++) frames.push_back(ao.Properties[pi].keyframes[k].frame);
                }
                if (frames.empty()) continue;
                std::sort(frames.begin(), frames.end());
                frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
                Vector3 def = (prop==AnimPosition)?ao.obj->pos : (prop==AnimRotation)?ao.obj->rotEuler : ao.obj->scale;
                std::vector<float> times(frames.size()), vals;
                for (size_t k = 0; k < frames.size(); k++) {
                    times[k] = (float)(frames[k]-1)/fps;
                    Vector3 v = EvalPropVec(ao.Properties, prop, frames[k], def);
                    if (prop==AnimRotation){ Quaternion q = Quaternion::FromEulerXYZ(v.x, v.y, v.z);
                        vals.push_back(q.x); vals.push_back(q.y); vals.push_back(q.z); vals.push_back(q.w); }
                    else { vals.push_back(v.x); vals.push_back(v.y); vals.push_back(v.z); }
                }
                if (prop==AnimRotation) for (size_t k=1;k<frames.size();k++){ float* c=&vals[k*4]; float* p=&vals[(k-1)*4];
                    if (c[0]*p[0]+c[1]*p[1]+c[2]*p[2]+c[3]*p[3]<0){ c[0]=-c[0];c[1]=-c[1];c[2]=-c[2];c[3]=-c[3]; } } // hemisferio
                int inAcc = buf.addFloats(times, 1, "SCALAR", 0, true);
                int outAcc = buf.addFloats(vals, prop==AnimRotation?4:3, prop==AnimRotation?"VEC4":"VEC3", 0, false);
                int sIdx = (int)samplers.size();
                samplers.push_back("{\"input\":"+Itos(inAcc)+",\"output\":"+Itos(outAcc)+",\"interpolation\":\"LINEAR\"}");
                channels.push_back("{\"sampler\":"+Itos(sIdx)+",\"target\":{\"node\":"+Itos(node)+",\"path\":\""+std::string(path)+"\"}}");
            }
        }
        if (channels.empty()) continue;
        animsJson.push_back("{\"name\":\""+Jesc(esc->name)+"\",\"extras\":{\"frameRate\":"+Itos((long)fps)+"},\"channels\":["+JoinArr(channels)+"],\"samplers\":["+JoinArr(samplers)+"]}");
    }

    // ---- nodos raiz de la escena: el hueso raiz del skin + los nodos de malla ----
    std::vector<std::string> sceneNodes;
    if (skinRootNode >= 0) sceneNodes.push_back(Itos(skinRootNode));
    for (size_t i = 0; i < sceneMeshNodes.size(); i++) sceneNodes.push_back(Itos(sceneMeshNodes[i]));
    if (sceneNodes.empty()) for (size_t i = 0; i < nodesJson.size(); i++) sceneNodes.push_back(Itos((long)i));

    // ---- ensamblar el JSON ----
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Whisk3D\"},\"scene\":0,\"scenes\":[{\"nodes\":[" + JoinArr(sceneNodes) + "]}]";
    if (usesEmissiveStrength) json += ",\"extensionsUsed\":[\"KHR_materials_emissive_strength\"]";
    json += ",\"nodes\":[" + JoinArr(nodesJson) + "]";
    if (!meshesJson.empty()) json += ",\"meshes\":[" + JoinArr(meshesJson) + "]";
    if (arm && nBones > 0 && ibmAcc >= 0) {
        std::string joints; for (int j = 0; j < nBones; j++) { if (j) joints += ","; joints += Itos(j); }
        json += ",\"skins\":[{\"joints\":[" + joints + "],\"inverseBindMatrices\":" + Itos(ibmAcc);
        if (skinRootNode >= 0) json += ",\"skeleton\":" + Itos(skinRootNode);
        json += "}]";
    }
    if (!animsJson.empty()) json += ",\"animations\":[" + JoinArr(animsJson) + "]";
    if (!matsJson.empty()) json += ",\"materials\":[" + JoinArr(matsJson) + "]";
    if (!texsJson.empty()) { json += ",\"textures\":[" + JoinArr(texsJson) + "]";
        json += ",\"images\":[" + JoinArr(imgsJson) + "]";
        json += ",\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}]"; }
    json += ",\"accessors\":[" + JoinArr(buf.ACCs) + "]";
    json += ",\"bufferViews\":[" + JoinArr(buf.BVs) + "]";

    // ---- buffer + escritura (.gltf base64 embebido / .glb chunkeado) ----
    bool ok = false;
    if (binary) {
        json += ",\"buffers\":[{\"byteLength\":" + Itos((long)buf.bin.size()) + "}]}";
        while (json.size() % 4) json += ' ';
        buf.align4();
        const uint64_t total = 28 + (uint64_t)json.size() + (uint64_t)buf.bin.size();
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
                f.write((const char*)&header[0], (std::streamsize)header.size());
                if (!buf.bin.empty()) f.write((const char*)&buf.bin[0], (std::streamsize)buf.bin.size());
                f.close();
                ok = !f.fail();
            }
        }
    } else {
        std::string b64;
        b64encode(buf.bin, b64);
        json += ",\"buffers\":[{\"byteLength\":" + Itos((long)buf.bin.size()) + ",\"uri\":\"data:application/octet-stream;base64,";
        std::ofstream f(filepath.c_str(), std::ios::binary);
        if (f.is_open()) {
            f.write(json.data(), (std::streamsize)json.size());
            f.write(b64.data(), (std::streamsize)b64.size());
            f << "\"}]}";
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
    Notify(T(binary ? "GLB saved successfully!" : "glTF saved successfully!"), false);
    return true;
}
