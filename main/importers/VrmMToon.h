#ifndef VRM_MTOON_H
#define VRM_MTOON_H
// ============================================================================
//  MToon (VRM) <-> material de Whisk3D. El puente entre un VRM y el shader escrito 'vrm_mtoon.glsl'.
//  - El texto del shader va EMBEBIDO en el programa (VrmMToon.cpp); el importador lo deja como archivo al lado del
//    modelo la primera vez (igual que las texturas embebidas) y el guardado del proyecto lo mete en el .w3d.
//  - Un material MToon es un material normal con shaderOn y las entradas del shader llenas (Material::shaderValues).
//    Costo cero cuando no hay materiales MToon. Sin shaders en el backend (OpenGL de fabrica) se ve como un material comun.
//  - Todos los colores de W3dMToon estan en valores de PANTALLA (sRGB): los de VRM 1.0 son lineales y se convierten.
//  Este header solo incluye <string>: no recompila nada del Core.
// ============================================================================
#include <string>

class Material;
class Texture;

struct W3dMToon {
    float shadeColor[3];
    float shadingShift, shadingToony;        // valores de VRM 1.0
    float rimColor[3];
    float rimFresnelPower, rimLift, rimLightingMix;
    float matcapColor[3];                    // 0 = sin matcap
    float outlineColor[3];
    float outlineLightingMix;
    int   outlineMode;                       // 0 ninguno, 1 mundo (metros), 2 pantalla (fraccion del alto)
    float outlineWidth;                      // el del archivo (metros / fraccion del alto de la pantalla)
    bool  zWrite;                            // transparentWithZWrite
    std::string shadeTex, matcapTex, rimTex, emissiveTex;   // rutas de disco ("" = sin textura)
    W3dMToon();
};

// el texto del shader embebido y su nombre de archivo
const char* W3dMToonShaderText();
const char* W3dMToonShaderName();            // "vrm_mtoon.glsl"
// deja el archivo en 'dir' (con la barra final) si no esta, o si es una version vieja de ESTE shader (empieza con la marca
// "// W3D-MTOON"); uno del usuario con ese nombre no se pisa. Devuelve la ruta (aunque no se haya podido escribir)
std::string W3dMToonShaderFile(const std::string& dir);

// pasa los valores al material: lo deja con shaderOn, las entradas llenas y el grosor del contorno. Va DESPUES de leer
// transparent / alphaTest / depth_write del glTF (el recorte alfa se copia al shader)
void W3dMToonApply(Material* m, const W3dMToon& p, const std::string& shaderPath);
// EXPORTAR: false = el material no es MToon. 'tex' = shade, matcap, rim, emision (NULL si no tienen)
bool W3dMToonRead(Material* m, W3dMToon& out, Texture* tex[4]);

// VRM 0.x -> 1.0 (formulas de UniVRM, MToon10Migrator) y la inversa para exportar 0.x
float W3dMToonShadingToony(float toony0, float shift0);
float W3dMToonShadingShift(float toony0, float shift0);
void  W3dMToonTo0x(float toony1, float shift1, float* toony0, float* shift0);
float W3dMToonSrgbToLin(float c);

// el JSON de la exportacion: VRMC_materials_mtoon (1.0) y el elemento de materialProperties (0.x). 'texIdx' = el indice glTF
// de cada textura (shade, matcap, rim, emision; -1 = sin). 'cullBack' = el material no es de doble cara
std::string W3dMToonJson1(const Material* m, const W3dMToon& p, const int texIdx[4]);
std::string W3dMToonJson0(const Material* m, const W3dMToon& p, const int texIdx[4], int mainTexIdx, bool cullBack);

#endif
