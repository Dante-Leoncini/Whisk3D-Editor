#ifndef W3D_PAINT_BAR_H
#define W3D_PAINT_BAR_H
// ============================================================================
//  PaintBar.h - LA BARRA DE PINTURA: en la barra de HERRAMIENTAS (abajo), en Texture Paint del 3D y en la pintura de
//  textura del editor UV (el tamaño del pincel Pixel va en la fila del radio, ToolbarBase.cpp)
//
//     [Miniatura del pincel] [Texel] | [Stencil v] [mover] [Mezcla v] | [Historial v] [c][c][c][c]... [+]
//  - STENCIL: la imagen que el pincel pinta a traves (edit/Stencil.h): una cuadricula con las texturas del proyecto;
//    el tilde de MOVERLO (gizmo / G R S / 1 2 3) y como MEZCLA su color (mezclar, multiplicar, oscurecer, aclarar...)
//  - los menus del pincel y del stencil son CUADRICULAS con su vista previa. Las de los pinceles viven en la memoria
//    solo mientras se pinta (la barra a la vista): al salir se sueltan
//
//  - PINCEL: el del motor de pinceles (edit/BrushEngine.h): los de Whisk3D (Basico, Pixel Art) y los de MyPaint por
//    grupo
//  - TEXEL: la vista del texel (el cuadrado exacto que se va a pintar, antes de apretar)
//  - los COLORES: el HISTORIAL (los que se usaron, sin repetir; click = elegirlo, click derecho = sacarlo) o una
//    PALETA del proyecto (W3dPalettes.h; click = elegir el color y su indice, click derecho = duplicar / copiar /
//    pegar / tomar el del pincel / borrar; "+" = un color nuevo, el del pincel). Lo de las paletas va con Ctrl+Z.
//    Con una textura INDEXADA a la vista, elegir otra paleta en el desplegable la RECOLOREA (las combinaciones);
//    el mismo desplegable indexa la textura con la paleta elegida (o la vuelve RGBA) y arma una PALETA NUEVA.
// ============================================================================
#include <vector>
class Button; class ViewportBase;

// (el STENCIL -edit/Stencil.h-: su selector, el tilde de moverlo y su mezcla; van antes de los colores)
enum { PB_Brush = 600, PB_Texel, PB_Source, PB_Swatch0, PB_SwatchLast = PB_Swatch0 + 31, PB_Add,
       PB_Stencil, PB_StencilEdit, PB_StencilMix, PB_Falloff, PB_Stamp, PB_BrushEditor, PB_CloneOrigin };
enum { PB_MaxSwatches = 32 };

void PaintBarCreate(std::vector<Button*>& bar);              // agrega sus botones (ocultos) a la barra de herramientas
void PaintBarSync(std::vector<Button*>& bar, bool visible);   // cada cuadro: visibles, textos y colores
void PaintBarDrawBrushPreview(const Button& button);
// la fila del radio muestra (y edita) el TAMAÑO del pincel Pixel en vez del radio: pintando la textura con ese pincel
bool PaintBarPixelSizeOn(const ViewportBase* vp);
bool PaintBarBlendOn(const ViewportBase* vp);
void PaintBarBlendMenuAt(int x, int y, int height);
// un click en las barras de 'vp' en (mx, my) (right = el derecho): true si era de la barra de pintura (y ya hizo lo suyo)
bool PaintBarClickAt(ViewportBase* vp, int mx, int my, bool right);
bool PaintBarActivate(ViewportBase* vp, int role);
bool PaintBarKeypadShortcut(ViewportBase* vp, int key);
void PaintBarResizeBrush(int steps);
bool PaintBarSwatchAt(ViewportBase* vp, int mx, int my);      // hay un color de la barra en (mx, my) (el dedo: tocar o mantener)
void PaintColorUsed(const float* rgba);                       // un trazo arranco con este color: al historial
// EL PORTAPAPELES DE COLORES (los colores de la barra y el selector de color): copiar guarda el color (con su alfa) y
// pone el #RRGGBB en el del sistema; pegar da el ultimo copiado, o el #RRGGBB que se copio en otro programa despues
void PaintColorClipSet(const float* rgba);
int  PaintBarChosen();   // el color de la barra marcado como el del pincel (-1 = ninguno)
// los menus del STENCIL (la imagen: cuadricula con las texturas; la mezcla) abiertos debajo de cualquier boton: los usa
// tambien la pestania Stencil de Propiedades
class Button;
void PaintBarStencilMenuAt(Button* b);
void PaintBarMixMenuAt(Button* b);
bool PaintColorClipGet(float rgba[4]);
void PaintBrushMenuAt(int x, int y);                          // el menu de los pinceles en (x, y) (el click derecho pintando)
// (las pruebas) abre el menu del boton 'role' de la barra de 'vp' (PB_Brush, PB_Stencil, PB_StencilMix, PB_Source) / cuantas
// vistas previas de pinceles hay en la memoria (se sueltan al salir de la pintura)
bool PaintBarOpenMenu(ViewportBase* vp, int role);
int  PaintPreviewsLoaded();

// ---- las acciones, sin la UI (las pruebas y los menus) ----
int  PaintHistoryCount();
const float* PaintHistoryColor(int i);
void PaintHistoryRemove(int i);
void PaintHistoryClear();
int  PaintBarSource();                     // -1 = historial, >= 0 = la paleta i
// elegir el historial o una paleta; 'tex' = la textura que se esta pintando: si es indexada, se ve con esa paleta
class Texture;
void PaintBarSetSource(int src, Texture* tex);
bool PaintBarPick(int i);                  // elegir la muestra i (del historial o de la paleta)
bool PaintPaletteAdd(const float* rgba);   // un color nuevo en las paletas (el de la elegida: rgba)
bool PaintPaletteDuplicate(int i);
bool PaintPaletteCopy(int i);
bool PaintPalettePaste(int i);
bool PaintPaletteFromBrush(int i);
bool PaintPaletteDelete(int i);
bool PaintBarMakeIndexed(Texture* tex);    // la textura, a indexada con la paleta elegida
bool PaintBarMakeRGBA(Texture* tex);
bool PaintPaletteNew();                    // una paleta nueva (copia de la elegida; la primera, con el historial) y la elige
#endif // W3D_PAINT_BAR_H
