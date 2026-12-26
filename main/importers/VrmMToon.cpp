// ============================================================================
//  MToon (VRM) <-> material de Whisk3D. Ver VrmMToon.h
// ============================================================================
#include "VrmMToon.h"
#include "objects/Materials.h"     // Material + W3dShaderValues (objects/WrittenShader.h)
#include "w3dFilesystem.h"
#include "w3dlog.h"
#include <cmath>
#include <cstdio>
#include <cstring>

// El shader embebido (se genera del .glsl; la primera linea es la marca de version que usa W3dMToonShaderFile)
static const char* const kMToonShader =
"// W3D-MTOON v2 -- MToon 1.0 (VRMC_materials_mtoon) para Whisk3D. Lo escribe el importador de VRM.\n"
"// Hace falta Graficos > OpenGL ES 2.0 (o Vulkan); con el OpenGL de fabrica el material se dibuja como siempre.\n"
"// Los colores van en valores de PANTALLA (sRGB), sin gestion de color, como el resto de Whisk3D.\n"
"// Una sola luz (la primera) + el ambiente. Sin normal map, sin animacion de UV.\n"
"// El contorno lo dibuja el motor (Material::outline); su color sale de mtOutline.\n"
"@input color mtShade 0.0 0.0 0.0 1.0    // rgb = shadeColorFactor\n"
"@input color mtToon 0.9 0.0 5.0 0.0     // x = shadingToony, y = shadingShift, z = rimFresnelPower, w = rimLift\n"
"@input color mtRim 0.0 0.0 0.0 1.0      // rgb = parametricRimColor, a = rimLightingMix\n"
"@input color mtMatcap 0.0 0.0 0.0 0.0   // rgb = matcapFactor (0 = sin matcap), a = recorte alfa (0 = sin recorte)\n"
"@input color mtOutline 0.0 0.0 0.0 1.0  // rgb = color del contorno, a = mezcla con la luz (no se usa)\n"
"@input color mtMeta 0.0 0.0 0.0 0.0     // x = modo del contorno (0 ninguno, 1 mundo, 2 pantalla): solo para exportar\n"
"@input texture mtShadeTex\n"
"@input texture mtMatcapTex\n"
"@input texture mtRimTex\n"
"@input texture mtEmissiveTex\n"
"\n"
"@fragment\n"
"float MtStep(float a, float b, float t) {\n"
"    return clamp((t - a) / max(b - a, 0.0001), 0.0, 1.0);\n"
"}\n"
"\n"
"vec4 Fragment() {\n"
"    vec4 base = w3d_color * w3d_Texture(w3d_uv);\n"
"    vec3 n = w3d_Normal();\n"
"    vec3 v = w3d_ToCamera();\n"
"\n"
"    // luz directa: el corte entre el color claro y el de sombra\n"
"    float ndl = dot(n, w3d_ToLight());\n"
"    float lit = MtStep(-1.0 + mtToon.x, 1.0 - mtToon.x, ndl + mtToon.y);\n"
"    vec3 shadeCol = mtShade.rgb * texture2D(mtShadeTex, w3d_uv).rgb;\n"
"    // la luz directa + el ambiente se suman: en la vista Material (luz de preview + ambiente) pasan de 1 y todo salia blanco.\n"
"    // Si la suma pasa de 1 se reparte, asi el lado iluminado nunca es mas claro que el color base\n"
"    vec3 lc = w3d_lightColor.rgb;\n"
"    vec3 ac = w3d_ambient.rgb;\n"
"    vec3 lsum = lc + ac;\n"
"    float lmax = max(1.0, max(lsum.r, max(lsum.g, lsum.b)));\n"
"    vec3 col = (mix(shadeCol, base.rgb, lit) * lc + base.rgb * ac) / lmax;\n"
"\n"
"    // emision\n"
"    col += w3d_emission.rgb * texture2D(mtEmissiveTex, w3d_uv).rgb;\n"
"\n"
"    // borde de luz (parametrico) + matcap\n"
"    vec3 rimCol = pow(clamp(1.0 - dot(n, v) + mtToon.w, 0.0, 1.0), max(mtToon.z, 0.0001)) * mtRim.rgb;\n"
"    if (mtMatcap.r + mtMatcap.g + mtMatcap.b > 0.0) {\n"
"        vec3 nw = w3d_ToWorld(n);\n"
"        vec3 vw = w3d_ToWorld(v);\n"
"        vec3 right = cross(vw, vec3(0.0, 1.0, 0.0));\n"
"        float rl = length(right);\n"
"        right = rl > 0.0001 ? right / rl : vec3(1.0, 0.0, 0.0);\n"
"        vec3 up = normalize(cross(right, vw));\n"
"        vec2 muv = vec2(dot(right, nw), dot(up, nw)) * 0.5 + 0.5;\n"
"        rimCol += mtMatcap.rgb * texture2D(mtMatcapTex, vec2(muv.x, 1.0 - muv.y)).rgb;   // (la v de glTF arranca arriba)\n"
"    }\n"
"    vec3 rimLight = mix(vec3(1.0), lsum / lmax, mtRim.a);\n"
"    col += rimCol * rimLight * texture2D(mtRimTex, w3d_uv).rgb;\n"
"\n"
"    // recorte alfa (alphaMode MASK): al final, con todas las lecturas de textura ya hechas\n"
"    float alpha = base.a;\n"
"    if (mtMatcap.a > 0.0) {\n"
"        if (alpha < mtMatcap.a) discard;\n"
"        alpha = 1.0;\n"
"    }\n"
"    return vec4(col, alpha);\n"
"}\n";

// el contorno de Whisk3D (Material::outline) es una fraccion de la DISTANCIA a la camara; MToon lo mide en metros
// (modo mundo) o en fraccion del alto de la pantalla (modo pantalla)
//  - pantalla: el alto visible a la distancia d es 2*d*tan(fov/2); con el fov 55 de Whisk3D da 1.0412*d
//  - mundo: no depende de la distancia; se supone una vista de cuerpo entero (1.5 m). Es una aproximacion
static const float kOutlineScreen = 1.0412f;
static const float kOutlineRefDist = 1.5f;

W3dMToon::W3dMToon() : shadingShift(0.0f), shadingToony(0.9f), rimFresnelPower(5.0f), rimLift(0.0f), rimLightingMix(1.0f),
    outlineLightingMix(1.0f), outlineMode(0), outlineWidth(0.0f), zWrite(false) {
    for (int k = 0; k < 3; k++) { shadeColor[k] = 0.0f; rimColor[k] = 0.0f; matcapColor[k] = 0.0f; outlineColor[k] = 0.0f; }
}

const char* W3dMToonShaderText() { return kMToonShader; }
const char* W3dMToonShaderName() { return "vrm_mtoon.glsl"; }

std::string W3dMToonShaderFile(const std::string& dir) {
    const std::string path = dir + W3dMToonShaderName();
    const std::string text = kMToonShader;
    bool ok = false;
    const std::string cur = w3dFileSystem::ReadTextFile(path, &ok);
    if (ok && cur == text) return path;
    if (ok && cur.compare(0, 13, "// W3D-MTOON ") != 0) return path;   // uno del usuario con ese nombre: no se pisa
    if (!w3dFileSystem::WriteTextFile(path, text)) w3dLogfW("MToon: no pude escribir el shader en %s", path.c_str());
    return path;
}

// ---- conversion de color / formulas ----
float W3dMToonSrgbToLin(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c >= 1.0f) return 1.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}
static float Clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
// UniVRM, MToon10Migrator: el rango de sombreado de 0.x es [shift, lerp(1, shift, toony)]
static void Range0x(float toony0, float shift0, float* rmin, float* rmax) {
    *rmin = shift0;
    *rmax = 1.0f + (shift0 - 1.0f) * toony0;   // lerp(1, shift, toony)
}
float W3dMToonShadingToony(float toony0, float shift0) {
    float a, b; Range0x(toony0, shift0, &a, &b);
    return Clampf((2.0f - (b - a)) * 0.5f, 0.0f, 1.0f);
}
float W3dMToonShadingShift(float toony0, float shift0) {
    float a, b; Range0x(toony0, shift0, &a, &b);
    return Clampf((b + a) * 0.5f * -1.0f, -1.0f, 1.0f);
}
void W3dMToonTo0x(float toony1, float shift1, float* toony0, float* shift0) {
    // inversa: ancho = 2*(1-toony1), centro = -shift1
    const float mn = -(1.0f - toony1) - shift1, mx = (1.0f - toony1) - shift1;
    float s = Clampf(mn, -1.0f, 1.0f);
    const float den = s - 1.0f;
    *shift0 = s;
    *toony0 = den < -0.00001f ? Clampf((mx - 1.0f) / den, 0.0f, 1.0f) : 0.0f;
}

// ---- las entradas del shader en el material ----
static void SetCol(Material* m, const char* name, float a, float b, float c, float d) {
    W3dShaderValue v; v.type = W3dShaderColor; v.explicitValue = true;
    v.value[0] = a; v.value[1] = b; v.value[2] = c; v.value[3] = d;
    m->shaderValues[name] = v;
}
static void SetTex(Material* m, const char* name, const std::string& path) {
    if (path.empty()) return;
    W3dShaderValue v; v.type = W3dShaderTexture; v.explicitValue = true; v.path = path;
    m->shaderValues[name] = v;
}
static void GetCol(Material* m, const char* name, float out[4], float a, float b, float c, float d) {
    out[0] = a; out[1] = b; out[2] = c; out[3] = d;
    W3dShaderValues::iterator it = m->shaderValues.find(name);
    if (it != m->shaderValues.end() && it->second.type == W3dShaderColor && it->second.explicitValue)
        for (int k = 0; k < 4; k++) out[k] = it->second.value[k];
}
static Texture* GetTex(Material* m, const char* name, std::string& path) {
    W3dShaderValues::iterator it = m->shaderValues.find(name);
    if (it == m->shaderValues.end() || it->second.type != W3dShaderTexture || !it->second.explicitValue) return NULL;
    path = it->second.TexturePath();
    return it->second.GetTexture();
}

void W3dMToonApply(Material* m, const W3dMToon& p, const std::string& shaderPath) {
    if (!m) return;
    m->shaderOn = true; m->shaderFile = shaderPath; m->shaderId = 0; m->shaderState = 0;
    m->shaderValues.clear();
    SetCol(m, "mtShade", p.shadeColor[0], p.shadeColor[1], p.shadeColor[2], 1.0f);
    SetCol(m, "mtToon", p.shadingToony, p.shadingShift, p.rimFresnelPower, p.rimLift);
    SetCol(m, "mtRim", p.rimColor[0], p.rimColor[1], p.rimColor[2], p.rimLightingMix);
    SetCol(m, "mtMatcap", p.matcapColor[0], p.matcapColor[1], p.matcapColor[2], m->alphaTest > 0.0f ? m->alphaTest : 0.0f);
    SetCol(m, "mtOutline", p.outlineColor[0], p.outlineColor[1], p.outlineColor[2], p.outlineLightingMix);
    SetCol(m, "mtMeta", (float)p.outlineMode, 0.0f, 0.0f, 0.0f);
    SetTex(m, "mtShadeTex", p.shadeTex);
    SetTex(m, "mtMatcapTex", p.matcapTex);
    SetTex(m, "mtRimTex", p.rimTex);
    SetTex(m, "mtEmissiveTex", p.emissiveTex);
    // el contorno (casco invertido del motor)
    if (p.outlineMode == 1 && p.outlineWidth > 0.0f) m->outline = p.outlineWidth / kOutlineRefDist;
    else if (p.outlineMode == 2 && p.outlineWidth > 0.0f) m->outline = p.outlineWidth * kOutlineScreen;
    else m->outline = 0.0f;
    // transparente: MToon no escribe el z salvo "transparentWithZWrite". Y va al pase de transparentes (Material::order_pass):
    // sin escribir z, si se dibujara en el orden de la malla un material opaco posterior (el blanco del ojo) taparia al
    // transparente anterior (el iris)
    if (m->transparent) { m->depth_write = p.zWrite; m->order_pass = 2; }
}

bool W3dMToonRead(Material* m, W3dMToon& p, Texture* tex[4]) {
    if (!m || !m->shaderOn || m->shaderFile.empty()) return false;
    const size_t cut = m->shaderFile.find_last_of("/\\");
    const std::string base = cut == std::string::npos ? m->shaderFile : m->shaderFile.substr(cut + 1);
    if (base != W3dMToonShaderName()) return false;
    float v[4];
    GetCol(m, "mtShade", v, 0, 0, 0, 1);       for (int k = 0; k < 3; k++) p.shadeColor[k] = v[k];
    GetCol(m, "mtToon", v, 0.9f, 0, 5.0f, 0);  p.shadingToony = v[0]; p.shadingShift = v[1]; p.rimFresnelPower = v[2]; p.rimLift = v[3];
    GetCol(m, "mtRim", v, 0, 0, 0, 1);         for (int k = 0; k < 3; k++) p.rimColor[k] = v[k]; p.rimLightingMix = v[3];
    GetCol(m, "mtMatcap", v, 0, 0, 0, 0);      for (int k = 0; k < 3; k++) p.matcapColor[k] = v[k];
    GetCol(m, "mtOutline", v, 0, 0, 0, 1);     for (int k = 0; k < 3; k++) p.outlineColor[k] = v[k]; p.outlineLightingMix = v[3];
    GetCol(m, "mtMeta", v, 0, 0, 0, 0);
    // el contorno sale de Material::outline (lo que el usuario ve y edita); el modo es el que traia el archivo
    int mode = (int)(v[0] + 0.5f);
    if (m->outline <= 0.0f) mode = 0;
    else if (mode != 1 && mode != 2) mode = 1;
    p.outlineMode = mode;
    p.outlineWidth = mode == 1 ? m->outline * kOutlineRefDist : (mode == 2 ? m->outline / kOutlineScreen : 0.0f);
    p.zWrite = m->transparent && m->depth_write;
    tex[0] = GetTex(m, "mtShadeTex", p.shadeTex);
    tex[1] = GetTex(m, "mtMatcapTex", p.matcapTex);
    tex[2] = GetTex(m, "mtRimTex", p.rimTex);
    tex[3] = GetTex(m, "mtEmissiveTex", p.emissiveTex);
    return true;
}

// ---- JSON de la exportacion ----
static std::string Num(float v) { char b[40]; snprintf(b, sizeof(b), "%.6g", (double)v); return b; }
static std::string Int(int v) { char b[24]; snprintf(b, sizeof(b), "%d", v); return b; }
static std::string Vec3(const float* c, bool lin) {
    std::string s = "[";
    for (int k = 0; k < 3; k++) { if (k) s += ","; s += Num(lin ? W3dMToonSrgbToLin(c[k]) : c[k]); }
    return s + "]";
}
static std::string Vec4(const float* c, bool lin, float a) {
    std::string s = Vec3(c, lin);
    s.insert(s.size() - 1, "," + Num(a));
    return s;
}
static std::string Esc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o;
}

std::string W3dMToonJson1(const Material* m, const W3dMToon& p, const int texIdx[4]) {
    (void)m;
    std::string j = "{\"specVersion\":\"1.0\",\"transparentWithZWrite\":";
    j += p.zWrite ? "true" : "false";
    j += ",\"renderQueueOffsetNumber\":0,\"shadeColorFactor\":" + Vec3(p.shadeColor, true);
    if (texIdx[0] >= 0) j += ",\"shadeMultiplyTexture\":{\"index\":" + Int(texIdx[0]) + "}";
    j += ",\"shadingShiftFactor\":" + Num(p.shadingShift) + ",\"shadingToonyFactor\":" + Num(p.shadingToony);
    j += ",\"matcapFactor\":" + Vec3(p.matcapColor, true);
    if (texIdx[1] >= 0) j += ",\"matcapTexture\":{\"index\":" + Int(texIdx[1]) + "}";
    j += ",\"parametricRimColorFactor\":" + Vec3(p.rimColor, true);
    if (texIdx[2] >= 0) j += ",\"rimMultiplyTexture\":{\"index\":" + Int(texIdx[2]) + "}";
    j += ",\"rimLightingMixFactor\":" + Num(p.rimLightingMix);
    j += ",\"parametricRimFresnelPowerFactor\":" + Num(p.rimFresnelPower) + ",\"parametricRimLiftFactor\":" + Num(p.rimLift);
    if (p.outlineMode == 1) j += ",\"outlineWidthMode\":\"worldCoordinates\",\"outlineWidthFactor\":" + Num(p.outlineWidth);
    else if (p.outlineMode == 2) j += ",\"outlineWidthMode\":\"screenCoordinates\",\"outlineWidthFactor\":" + Num(p.outlineWidth);
    else j += ",\"outlineWidthMode\":\"none\"";
    j += ",\"outlineColorFactor\":" + Vec3(p.outlineColor, true) + ",\"outlineLightingMixFactor\":" + Num(p.outlineLightingMix);
    return j + "}";
}

std::string W3dMToonJson0(const Material* m, const W3dMToon& p, const int texIdx[4], int mainTexIdx, bool cullBack) {
    float toony0, shift0; W3dMToonTo0x(p.shadingToony, p.shadingShift, &toony0, &shift0);
    // el modo de mezcla: 0 opaco, 1 recorte, 2 transparente, 3 transparente con z
    int blend = 0;
    if (m->transparent) blend = p.zWrite ? 3 : 2;
    else if (m->alphaTest > 0.0f) blend = 1;
    float width0 = 0.0f;   // 0.x: centimetros (mundo) o 2x el % del alto (pantalla), al reves de la migracion de UniVRM
    if (p.outlineMode == 1) width0 = p.outlineWidth / 0.01f;
    else if (p.outlineMode == 2) width0 = p.outlineWidth / (0.01f * 0.5f);
    const float mix = p.outlineLightingMix;
    std::string f = "{";
    f += "\"_Cutoff\":" + Num(m->alphaTest > 0.0f ? m->alphaTest : 0.5f);
    f += ",\"_BumpScale\":1,\"_ReceiveShadowRate\":1,\"_ShadingGradeRate\":1";
    f += ",\"_ShadeShift\":" + Num(shift0) + ",\"_ShadeToony\":" + Num(toony0);
    f += ",\"_LightColorAttenuation\":0,\"_IndirectLightIntensity\":0.1";
    f += ",\"_RimLightingMix\":" + Num(p.rimLightingMix) + ",\"_RimFresnelPower\":" + Num(p.rimFresnelPower) + ",\"_RimLift\":" + Num(p.rimLift);
    f += ",\"_OutlineWidth\":" + Num(width0) + ",\"_OutlineScaledMaxDistance\":1,\"_OutlineLightingMix\":" + Num(mix);
    f += ",\"_UvAnimScrollX\":0,\"_UvAnimScrollY\":0,\"_UvAnimRotation\":0,\"_DebugMode\":0";
    f += ",\"_BlendMode\":" + Int(blend) + ",\"_OutlineWidthMode\":" + Int(p.outlineMode) + ",\"_OutlineColorMode\":" + Int(mix > 0.0f ? 1 : 0);
    f += ",\"_CullMode\":" + Int(cullBack ? 2 : 0) + ",\"_OutlineCullMode\":1";
    f += std::string(",\"_SrcBlend\":") + (blend >= 2 ? "5" : "1") + ",\"_DstBlend\":" + (blend >= 2 ? "10" : "0") + ",\"_ZWrite\":" + (blend == 2 ? "0" : "1");
    f += "}";
    // colores: _Color/_ShadeColor/_RimColor/_OutlineColor en sRGB (como estan en memoria); la emision es lineal en 0.x
    std::string v = "{";
    v += "\"_Color\":[" + Num(m->diffuse[0]) + "," + Num(m->diffuse[1]) + "," + Num(m->diffuse[2]) + "," + Num(m->diffuse[3]) + "]";
    v += ",\"_ShadeColor\":" + Vec4(p.shadeColor, false, 1.0f);
    v += ",\"_EmissionColor\":[" + Num(W3dMToonSrgbToLin(m->emission[0])) + "," + Num(W3dMToonSrgbToLin(m->emission[1])) + "," + Num(W3dMToonSrgbToLin(m->emission[2])) + ",1]";
    v += ",\"_RimColor\":" + Vec4(p.rimColor, false, 1.0f);
    v += ",\"_OutlineColor\":" + Vec4(p.outlineColor, false, 1.0f);
    std::string t = "{";
    bool firstT = true;
    const char* tn[5] = { "_MainTex", "_ShadeTexture", "_SphereAdd", "_RimTexture", "_EmissionMap" };
    const int ti[5] = { mainTexIdx, texIdx[0], texIdx[1], texIdx[2], texIdx[3] };
    for (int k = 0; k < 5; k++) {
        if (ti[k] < 0) continue;
        t += std::string(firstT ? "" : ",") + "\"" + tn[k] + "\":" + Int(ti[k]);
        v += std::string(",\"") + tn[k] + "\":[0,0,1,1]";   // escala y desplazamiento de la textura
        firstT = false;
    }
    v += "}"; t += "}";
    std::string k = "{";
    k += std::string("\"_ALPHATEST_ON\":") + (blend == 1 ? "true" : "false") + ",\"_ALPHABLEND_ON\":" + (blend >= 2 ? "true" : "false");
    k += std::string(",\"MTOON_OUTLINE_WIDTH_WORLD\":") + (p.outlineMode == 1 ? "true" : "false") + ",\"MTOON_OUTLINE_WIDTH_SCREEN\":" + (p.outlineMode == 2 ? "true" : "false");
    k += std::string(",\"MTOON_OUTLINE_COLOR_FIXED\":") + (mix > 0.0f ? "false" : "true") + ",\"MTOON_OUTLINE_COLOR_MIXED\":" + (mix > 0.0f ? "true" : "false") + "}";
    const char* rt = blend == 0 ? "Opaque" : (blend == 1 ? "TransparentCutout" : "Transparent");
    return "{\"name\":\"" + Esc(m->name) + "\",\"renderQueue\":" + (blend >= 2 ? "3000" : (blend == 1 ? "2450" : "2000")) +
           ",\"shader\":\"VRM/MToon\",\"floatProperties\":" + f + ",\"vectorProperties\":" + v + ",\"textureProperties\":" + t +
           ",\"keywordMap\":" + k + ",\"tagMap\":{\"RenderType\":\"" + rt + "\"}}";
}
