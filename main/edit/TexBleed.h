#ifndef W3D_TEX_BLEED_H
#define W3D_TEX_BLEED_H
// ============================================================================
//  TexBleed.h - EL SANGRADO de la pintura de textura: lo pintado se EXPANDE unos texels AFUERA de las islas UV.
//  Los texels de afuera no se ven en la malla, pero el filtrado y los mipmaps los mezclan con los del borde: si
//  quedan con el color viejo, en las costuras aparece una linea (lo que se veia al pintar). Al empezar el trazo se
//  arma la COBERTURA (los texels que cubre alguna cara de cualquier malla que use esa textura: una textura
//  compartida no se pisa) y despues de cada pasada los texels de afuera, hasta el margen, toman el color de los de
//  adentro que tienen al lado.
// ============================================================================
struct TextureEditable;
void TexBleedStrokeStart(TextureEditable* te);           // arma la cobertura (una vez por trazo)
void TexBleedAfterPass(TextureEditable* te, int* rect);   // expande lo de 'rect' afuera de las islas (agranda 'rect')
int  TexBleedMargin(const TextureEditable* te);           // el margen, en texels (crece con la textura)
int  TexBleedCovered();                                   // (pruebas) cuantos texels cubren las islas
const unsigned char* TexBleedCoverMask();                 // (pruebas) la cobertura del ultimo trazo (w*h) o NULL
// LA MASCARA "SOLO LO SELECCIONADO" (TexEditWriteMask): los texels de las CARAS SELECCIONADAS en Modo Edicion de 'm' (sus
// triangulos UV, con los texels del borde enteros). Devuelve cuantos quedaron marcados
class Mesh;
#include <vector>
int TexPaintSelectionMask(Mesh* m, const TextureEditable* te, std::vector<unsigned char>& mask);
#endif
