#ifndef W3D_STENCIL_H
#define W3D_STENCIL_H
// ============================================================================
//  Stencil.h - EL STENCIL de la pintura de textura. Una IMAGEN encima de la vista,
//  semitransparente, que el PINCEL ACTIVO "revela": donde se pinta, el color sale de la imagen en ese lugar de la
//  pantalla (no del color del pincel) y su alfa recorta. La forma, la fuerza, la caida y la presion son las del pincel.
//    - en la VISTA 3D y en el EDITOR UV queda FIJO EN LA PANTALLA aunque se orbite o se mueva la imagen
//    - mirando DESDE LA CAMARA va pegado a su MARCO: el zoom y el paneo de la vista de camara lo llevan con el
//    - con el tilde de MOVER (la barra de pintura) se mueve / gira / escala: el gizmo 2D (tactil, como siempre),
//      G / R / S en la PC, 1 / 2 / 3 en el N95. Sin el tilde queda fijo y se pinta
//    - la MEZCLA dice como entra el color de la imagen: mezclar, multiplicar, oscurecer, aclarar, pantalla, sumar,
//      restar, superponer (un stencil para oscurecer, otro para aclarar...)
//  C++03 (compila en Symbian). Comentarios sin acentos.
// ============================================================================
class Texture; class ViewportBase; class Gizmo2DClient;

enum StencilMix { StencilMixNormal = 0, StencilMixMultiply, StencilMixDarken, StencilMixLighten, StencilMixScreen,
                  StencilMixAdd, StencilMixSubtract, StencilMixOverlay, StencilMixes };
const char* StencilMixName(int m);   // en ingles (T() al mostrarlo)

Texture* StencilTexture();           // NULL = sin stencil
void     StencilSet(Texture* t);     // retiene la nueva y suelta la anterior (NULL = sacarlo); vuelve al centro
bool     StencilOn();                // hay stencil (y sus pixeles se pueden leer)
int&     StencilMixMode();
bool&    StencilEditing();           // el tilde de mover: se mueve en vez de pintar
float&   StencilOpacity();           // cuanto se VE la imagen encima de la vista (0..1; no cambia lo que pinta)
void     StencilResetTransform();    // de nuevo en el centro, derecho y del tamanio de siempre
void     StencilRelease();           // suelta sus pixeles (fuera de la pintura): se vuelven a leer al pintar

// LA TRANSFORMACION, relativa al MARCO (el viewport, o el de la camara): el centro (0..1), el alto como fraccion del alto
// del marco, un factor de ancho sobre la proporcion original y el giro en radianes.
struct StencilXform { float cx, cy, height, rot, widthFactor; };
StencilXform& StencilTransform();
// el marco en px LOCALES de ese viewport: el de la camara mirando desde ella, si no el viewport entero
void StencilFrame(ViewportBase* vp, float& x0, float& y0, float& w, float& h);
// las 4 esquinas en px locales (arriba-izq, arriba-der, abajo-izq, abajo-der) y el centro
void StencilCorners(ViewportBase* vp, float* xy8, float& cx, float& cy);

// EL COLOR del stencil en (lx, ly) de ese viewport, 0..1: false = afuera de la imagen o transparente del todo
bool StencilSample(ViewportBase* vp, float lx, float ly, float rgba[4]);
// lo que queda en un texel 'dst' (rgba 8 bits) con el color del stencil 'src' (0..1) segun la MEZCLA: el color al que va
// el pincel (out, 8 bits; el alfa de dst se conserva: la cuenta de cuanto lo hace el pincel)
void StencilBlend(const unsigned char* dst, const float* src, unsigned char* out);
// EL TEXEL (x, y) de 'te' que se ve en (lx, ly) del viewport: el color al que lo lleva el pincel con el stencil (la mezcla
// con lo que tiene) y el alfa del stencil ahi (multiplica la fuerza). false = afuera de la imagen: el pincel no lo toca
struct TextureEditable;
bool StencilTexelTarget(ViewportBase* vp, const TextureEditable* te, int x, int y, float lx, float ly, unsigned char out[4], float& alpha);

// LA IMAGEN semitransparente y, moviendose, su marco: con el Ortho(0, ancho, alto, 0) LOCAL del viewport puesto
void StencilDraw(ViewportBase* vp);
// el stencil se ve y se pinta en ESE viewport ahora (la vista 3D en Pintura de Textura, el editor UV pintando)
bool StencilHere(ViewportBase* vp);

// EL GIZMO 2D del stencil (Gizmo.h): el que ofrece la vista 3D / el editor UV mientras se mueve. NULL = no
Gizmo2DClient* StencilGizmo(ViewportBase* vp);
// EL TECLADO / un ARRASTRE fuera de las manijas: 0 mover, 1 rotar, 2 escalar, desde (mx, my) de pantalla
bool StencilKeyStart(ViewportBase* vp, int mode, int mx, int my);
bool StencilKeyActive();
bool StencilKeyOwns(const ViewportBase* view);
void StencilKeyMotion(int mx, int my);
void StencilKeyConfirm();
void StencilKeyCancel();
#endif // W3D_STENCIL_H
