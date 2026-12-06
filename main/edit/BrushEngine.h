#ifndef W3D_BRUSH_ENGINE_H
#define W3D_BRUSH_ENGINE_H
// ============================================================================
//  BrushEngine.h - EL MOTOR DE PINCELES de la pintura de textura (el 3D y el editor UV). Propio y liviano (C++03,
//  sin dependencias), pero con el MODELO de MyPaint: lee sus pinceles (.myb, version 3) tal cual y los pinta con la
//  misma cuenta, asi que los cientos de pinceles libres de MyPaint andan aca.
//
//  EL MODELO: cada AJUSTE del pincel (opacidad, radio, dureza, dispersion, smudge, borrador, forma del dab...) es un
//  valor BASE mas una CURVA por cada ENTRADA (presion del lapiz, velocidad, random, inclinacion, direccion, avance
//  del trazo...). En cada dab se miden las entradas, se suman las curvas y sale el dab: posicion, radio, dureza,
//  opacidad, color, forma eliptica. El trazo se reparte en dabs segun la distancia (dabs por radio) y el tiempo.
//
//  LOS TIPOS de pincel:
//   - Basico   el pincel de siempre del editor (el circulo con su curva de caida): no cambia nada para quien ya pinta
//   - MyPaint  un .myb (los de res/brushes, de MyPaint, CC0; o los del usuario)
//   - Pixel    PIXEL ART: pinta texels ENTEROS, sin suavizado, de N x N (N = brushPixel), siempre el texel que esta
//              debajo del cursor (en el 3D, el de la superficie)
//
//  Las coordenadas del trazo son las de la PANTALLA (px), como el circulo del pincel. Cada vista pone su SUPERFICIE
//  (BrushSurface): como cae un dab en los texels (el editor UV: escala y corrimiento; el 3D: la proyeccion de las
//  caras) y como se lee el color de lo que hay debajo (para el smudge).
// ============================================================================
#include <string>
#include <vector>
#include "edit/W3dFalloff.h"

// LAS ENTRADAS (los nombres de MyPaint)
enum BrushInputId {
    BI_Pressure, BI_Speed1, BI_Speed2, BI_Random, BI_Stroke, BI_Direction, BI_TiltDeclination, BI_TiltAscension,
    BI_Custom, BI_AttackAngle, BI_BrushRadius, BI_Direction360, BI_ViewZoom, BI_Count
};
// LOS AJUSTES (los nombres de MyPaint; los que no se usan aca se leen igual y se ignoran)
enum BrushSettingId {
    BS_Opaque, BS_OpaqueMultiply, BS_OpaqueLinearize, BS_RadiusLog, BS_Hardness, BS_AntiAliasing,
    BS_DabsPerBasicRadius, BS_DabsPerActualRadius, BS_DabsPerSecond, BS_RadiusByRandom,
    BS_Speed1Slowness, BS_Speed2Slowness, BS_Speed1Gamma, BS_Speed2Gamma,
    BS_OffsetByRandom, BS_OffsetBySpeed, BS_OffsetBySpeedSlowness, BS_SlowTracking, BS_SlowTrackingPerDab,
    BS_TrackingNoise, BS_ColorH, BS_ColorS, BS_ColorV, BS_RestoreColor,
    BS_ChangeColorH, BS_ChangeColorL, BS_ChangeColorHslS, BS_ChangeColorV, BS_ChangeColorHsvS,
    BS_Smudge, BS_SmudgeLength, BS_SmudgeRadiusLog, BS_Eraser, BS_StrokeThreshold, BS_StrokeDurationLog,
    BS_StrokeHoldtime, BS_CustomInput, BS_CustomInputSlowness, BS_EllipticalDabRatio, BS_EllipticalDabAngle,
    BS_DirectionFilter, BS_LockAlpha, BS_Colorize, BS_SnapToPixel, BS_PressureGainLog,
    BS_Count
};
// CLONAR: copia la textura desde otro lugar de ella misma (BrushCloneSetSource, abajo)
enum BrushKind { BrushKindBasic = 0, BrushKindMyPaint = 1, BrushKindPixel = 2, BrushKindClone = 3 };

enum BrushBlendMode { BrushBlendNormal, BrushBlendAdd, BrushBlendSubtract, BrushBlendMultiply,
                      BrushBlendScreen, BrushBlendDarken, BrushBlendLighten, BrushBlendCount };
const char* BrushBlendName(int mode);

struct BrushStamp {
    std::string name;
    std::vector<unsigned char> mask;
    int width, height;
    BrushStamp() : width(0), height(0) {}
    float Sample(float x, float y) const; // coordinates relative to the radius of the dab
};

// una curva de un ajuste: el ajuste suma y(entrada), lineal entre los puntos (x creciente)
struct BrushMap {
    short setting, input;
    std::vector<float> xy;   // x0,y0, x1,y1, ...
};

struct BrushPreset {
    std::string id;          // "classic/pencil" (la carpeta y el archivo, sin .myb) o "whisk3d/basic"
    std::string name;        // lo que se muestra ("Pencil")
    std::string group;       // el grupo del listado ("Classic", "Deevad", "Whisk3D"...)
    std::string preview;     // el _prev.png (ruta completa; "" = sin miniatura)
    int  kind;               // BrushKind
    float base[BS_Count];    // el valor base de cada ajuste
    std::vector<BrushMap> maps;
    bool  smudges;           // algun dab puede leer el color de abajo (smudge != 0 o con curvas): la vista lo pide
    std::string sourcePath;
    W3dFalloff falloff;
    BrushStamp stamp;
    int blend;
    float radius, strength;
    BrushPreset();
};

// UN DAB: lo que la superficie tiene que pintar (todo en px de pantalla)
struct BrushDab {
    float x, y, radius;
    float hardness;          // 0..1 (1 = borde duro)
    float opaque;            // 0..1 (ya con la fuerza de la barra)
    float ratio, angleDeg;   // elipse: ratio >= 1 (1 = circulo), angulo en grados
    float color[3];          // 0..1
    float eraseAlpha;        // el alfa al que lleva: 1 = pinta, 0 = borra (el borrador y el smudge sobre transparente)
    float lockAlpha;         // 0..1: pinta sin cambiar el alfa de lo que hay
};

class BrushSurface {
public:
    virtual ~BrushSurface() {}
    virtual void DrawDab(const BrushDab& d) = 0;
    // el color promedio (rgba 0..1, sin premultiplicar) de lo que hay en el circulo (x, y, r). false = nada debajo
    virtual bool SampleColor(float x, float y, float r, float rgba[4]) = 0;
};

// ---- los pinceles cargados ----
// la lista (los de Whisk3D primero, despues los de res/brushes en el orden de su order.conf, despues los del usuario).
// Se carga la primera vez que se pide.
const std::vector<BrushPreset>& BrushPresets();
int  BrushActiveIndex();                  // el elegido (0 = Basico)
void BrushSetActive(int i);
const BrushPreset& BrushActive();
BrushPreset& BrushEditActive();
bool BrushHasFalloff();
bool BrushHasStamp();
W3dFalloff& BrushPaintFalloff();
std::string BrushLibraryPath();
int BrushAddUserPreset(const std::string& path);
std::string BrushWriteMyb(const BrushPreset& p, const std::string& name, float radius, float strength);
void BrushPreviewPixels(std::vector<unsigned char>& pixels, int w, int h, bool stroke);
void BrushRefreshSettings(BrushPreset& p);
void BrushBlendRGB(float dest[3], const float source[3], int mode);
int  BrushFind(const std::string& id);    // -1 si no esta
// lee un .myb (el texto JSON) a 'out' (id, name y group los pone el que llama). false = no es un pincel valido
bool BrushParseMyb(const char* json, size_t len, BrushPreset& out);
// recarga la lista (las pruebas: otra carpeta de pinceles; "" = la de siempre)
void BrushReloadPresets(const std::string& dir);
void BrushSetPresetsDirectory(const std::string& dir);

// ---- EL LAPIZ (la tableta): lo pone la entrada de la plataforma (XInput2 en Linux) y lo lee el trazo ----
struct PenState {
    bool  active;            // hay un lapiz tocando / cerca (si no: mouse o dedo)
    float pressure;          // 0..1
    float tiltX, tiltY;      // -1..1 (1 = 60 grados, como MyPaint)
    bool  eraser;            // la punta de goma del lapiz
    PenState() : active(false), pressure(1.0f), tiltX(0.0f), tiltY(0.0f), eraser(false) {}
};
PenState& BrushPen();
// la presion que usa el pincel: la del lapiz; sin lapiz, la de MyPaint para el mouse (0.5) en sus pinceles y 1 en
// el Basico y el Pixel
float BrushPressureFor(const BrushPreset& p);

// ---- el pincel PIXEL y la VISTA DEL TEXEL ----
int&  BrushPixelSize();      // el pincel Pixel pinta bloques de N x N texels (1 = un texel)
bool& BrushTexelPreview();   // la VISTA DEL TEXEL: el cuadrado exacto que se va a pintar, antes de apretar (3D y UV)
// el bloque de N x N texels de un pincel Pixel con el texel (tx, ty) debajo del cursor: [x0, x0+N) x [y0, y0+N)
void BrushPixelBlock(int tx, int ty, int& x0, int& y0, int& n);

// ---- UN TRAZO ----
// radiusPx: el tamaño de la barra (el radio base del pincel); force: la fuerza de la barra (multiplica la opacidad);
// rgb: el color del pincel. t en segundos (SDL_GetTicks/1000; las pruebas lo fijan).
void BrushStrokeBegin(float x, float y, double t);
void BrushStrokeTo(BrushSurface& s, float x, float y, double t, float radiusPx, float force, const float rgb[3]);
void BrushStrokeEnd();
// la semilla del random del trazo (las pruebas la fijan para que el resultado sea siempre el mismo)
void BrushSeed(unsigned s);
// el tiempo de las pruebas: >= 0 = cada BrushStrokeTo avanza ese tiempo fijo (sin reloj); < 0 = el reloj real
void BrushFixedStep(double dt);
double BrushFixedStepValue();

// ---- la MEZCLA de un dab sobre un texel (la usan las dos superficies): rgba8 sin premultiplicar ----
// mask = cuanto del dab cae en el texel (0..1, la forma). La cuenta de MyPaint (normal + borrador + lock alpha).
void BrushBlendTexel(unsigned char* px, const BrushDab& d, float mask, int blend = BrushBlendNormal);
// la forma del dab en (px, py): 0..1 (el centro, la dureza, la elipse)
float BrushDabMask(const BrushDab& d, float px, float py, const BrushStamp* texture = 0);

// ---- EL CLONADO (el pincel "Clonar") ----
// Copia la textura desde OTRO lugar de la misma textura. El ORIGEN se elige con Ctrl + click (en el editor UV, o sobre la
// malla en el 3D: el lugar de la textura que esta debajo). El primer trazo despues de elegirlo fija la DISTANCIA entre el
// origen y el pincel y los siguientes la mantienen (alineado, como en GIMP o Photoshop). Todo en el espacio de la TEXTURA
// (u, v de 0 a 1): pintando en el 3D tambien se clona de la imagen, no de lo que se ve en la pantalla
void BrushCloneSetSource(float u, float v);
bool BrushCloneHasSource();
bool BrushCloneStroke(float u, float v);                          // empieza un trazo en (u, v): fija la distancia si hace falta
bool BrushCloneOffset(float& du, float& dv);                      // la distancia fijada (origen - pincel); false = todavia no
// donde va el circulo del ORIGEN (el de la cruz) con el cursor en (u, v): el origen elegido o, con la distancia fijada,
// el cursor mas ella. false = no hay origen
bool BrushCloneMarker(float u, float v, float& su, float& sv);

// ---- EL TAMANIO DEL PINCEL CON SHIFT + ARRASTRAR (en cualquier modo de pintura: 3D y editor UV) ----
// Arrastrar de costado cambia el radio (el pincel Pixel: su tamanio en texels); el circulo queda donde se apreto
bool BrushRadiusDragActive();
void BrushRadiusDragBegin(int mx, int my);   // (pantalla)
void BrushRadiusDragMove(int mx);
void BrushRadiusDragEnd();
void BrushRadiusDragCenter(int& mx, int& my);

#endif // W3D_BRUSH_ENGINE_H
