#ifndef EDITED_TEXTURE_H
#define EDITED_TEXTURE_H
// ============================================================================
//  EditedTexture.h - TEXTURAS EDITABLES: los pixeles en CPU de una textura (generada o cargada) para
//  pintarla, con su estado de guardado. La textura vive en MEMORIA hasta que se guarda: en el
//  desplegable se ve con "*". Interna = entra al .w3d ("textures/x.png"); externa = un PNG del
//  disco (en el archivo va "ext:" + la ruta, como siempre).
//    - "Save Texture": interna -> la entrada del contenedor montado (o queda pendiente para el proximo
//      guardado del proyecto si el proyecto nunca se guardo); externa -> el PNG del disco.
//    - "Make External..." / "Make Internal": cambia donde vive (y escribe ahi).
//    - El guardado del PROYECTO mete las internas que solo viven en memoria (nunca se dejaria un .w3d
//      con una referencia a algo que no existe).
// ============================================================================
#include <string>
#include <vector>
class Texture; struct W3dFalloff;

// EL DESHACER DE LA PINTURA, POR BALDOSAS de kTexEditTile x kTexEditTile: un trazo guarda los pixeles de ANTES solo de las
// baldosas que toca, la primera vez que las toca. Antes cada paso del Ctrl+Z era una copia de la textura entera: con los
// 100 pasos del historial, una de 1024x1024 podia llegar a 400 MB (en el Galaxy Ace o la Dreamcast no entraban ni diez)
enum { kTexEditTile = 64 };
struct TexEditTiles {
    int w, h;                             // el tamanio de la textura al grabarlas (si cambio, no se aplican)
    std::vector<int> index;               // que baldosa es cada una (fila * columnas + columna)
    std::vector<unsigned char> px;        // sus pixeles, una detras de otra (las del borde derecho y de abajo, recortadas)
    std::vector<unsigned char> idx;       // (texturas INDEXADAS) los indices de esas mismas baldosas, en el mismo orden
    TexEditTiles() : w(0), h(0) {}
};

struct TextureEditable {
    Texture* tex;                       // la textura registrada (Textures[])
    std::vector<unsigned char> rgba;    // pixeles (fila 0 = arriba), w*h*4
    int  w, h;
    bool alpha;                       // se guarda como PNG RGBA
    bool modified;                    // cambios sin guardar (el "*")
    bool inMemory;                    // interna que todavia no esta en ningun contenedor/disco
    std::vector<unsigned char> savedPng;   // "Save" sin contenedor montado: la version guardada, hasta guardar el proyecto
    bool mipsPending;                // se subio durante un trazo sin rehacer los mipmaps (TexEditEndStroke los rehace)
    unsigned rawPreview;             // copia en GPU de la imagen sin modificadores, cuando se pide en el UV
    int  pins;                       // cuantos guardan punteros a rgba ahora (un horneado en curso): no se suelta
    bool pinnedRT;                   // el trazado de rayos guardo punteros a rgba (su escena): no se suelta mas
    TexEditTiles* rec;               // grabando el antes de un trazo (TexEditRecordStart); NULL = no se graba
    std::vector<unsigned char> recDone;   // grabando: 1 = esa baldosa ya tiene su antes guardado
    // TEXTURA INDEXADA (pixel art): el INDICE de color de cada texel (w*h; vacio = RGBA comun) en una paleta del
    // proyecto ('palette', por nombre; W3dPalettes.h). Lo que se ve (rgba) sale de los colores de esa paleta, asi que
    // cambiarle la paleta la recolorea entera. El pincel escribe indices. Se guarda como PNG INDEXADO (PLTE + tRNS)
    // con el nombre de la paleta adentro: cualquier visor y el juego la ven con sus colores.
    std::vector<unsigned char> index;
    std::string palette;
    bool inProjectSave;               // sus pixeles entraron en el guardado del proyecto en curso (TexEditSavedProject: guardada)
    TextureEditable() : tex(0), w(0), h(0), alpha(false), modified(false), inMemory(false), mipsPending(false), rawPreview(0),
                        pins(0), pinnedRT(false), rec(0), inProjectSave(false) {}
    ~TextureEditable();
};

TextureEditable* TexEditFind(Texture* t);                      // NULL si no esta en edicion
TextureEditable* TexEditGet(Texture* t);                       // la trae a memoria (decodifica) si hace falta
// ...y queda FIJA (no se suelta al salir de pintar): el trazado de rayos guarda punteros a sus pixeles
TextureEditable* TexEditGetPinned(Texture* t);
Texture* TexEditCreate(const std::string& name, const std::vector<unsigned char>& rgba, int w, int h, bool alpha); // nueva, en memoria
// sube a la GPU el rect [x0,x1)x[y0,y1). trazo=true (pintura en vivo): sin rehacer los mipmaps en cada toque (en Android
// es la textura entera cada vez); TexEditEndStroke los rehace una sola vez al soltar.
void TexEditUpload(TextureEditable* te, int x0, int y0, int x1, int y1, bool stroke = false);
void TexEditEndStroke(TextureEditable* te);
unsigned TexEditRawPreview(Texture* t);
void TexEditDropRawPreview(TextureEditable* te);
bool TexEditIsExternal(const Texture* t);
bool TexEditSave(TextureEditable* te, std::string& msg);
bool TexEditMakeExternal(TextureEditable* te, const std::string& diskPath, std::string& msg);
bool TexEditMakeInternal(TextureEditable* te, std::string& msg);
bool TexEditSaveAsInternal(TextureEditable* te, const std::string& name, bool force, bool* exists, std::string& msg);
std::string TexEditLabel(const Texture* t);                   // nombre de archivo + "*" si esta sin guardar
bool TexEditUnsaved(const Texture* t);
// el PNG de lo que se VE ahora (con lo pintado sin guardar): "Guardar como..." de la biblioteca escribe ESO. false = la
// textura no esta en edicion (sus bytes son los de su archivo)
bool TexEditPNGCurrent(const Texture* t, std::vector<unsigned char>& png);
// guardado del proyecto: el PNG de una interna que solo vive en memoria (true = usar estos bytes)
bool TexEditBytesToSave(const std::string& path, std::string& png);
void TexEditSavedProject();                                  // el .w3d se escribio: lo que era memoria ya esta adentro
// el guardado del PROYECTO tambien guarda las texturas de AFUERA (un PNG del disco) que se pintaron: el "Guardar" del
// cartel de cambios al cerrar las lista y es este guardado. false = alguna no se pudo escribir (msg dice cual)
bool TexEditSaveModifiedExternals(std::string& msg);
void TexEditClearAll();                                      // cierre de proyecto
// PINCEL: un toque en (cx,cy) texels de radio r texels. rect[4] = {x0,y0,x1,y1} acumula lo tocado (-1 = nada).
bool TexEditDab(TextureEditable* te, float cx, float cy, float r, const unsigned char* rgba, float force, const W3dFalloff& fo, int* rect, bool repeat = false);
int TexEditWrapCoordinate(int value, int size);
// Limit each dab to one copy of each texel, even when the brush spans several tiles.
void TexEditBrushRange(float center, float radius, int size, bool repeat, int& first, int& last);
void TexEditMix(TextureEditable* te, int x, int y, const unsigned char* rgba, float a);
void TexEditRectJoin(int* rect, int x, int y);
// ---- el MOTOR DE PINCELES (edit/BrushEngine.h) y el PIXEL ART ----
struct BrushDab;
// un dab sobre un texel (mask = cuanto lo cubre); con su deshacer. En las indexadas: el indice del trazo si lo cubre
// la mitad (pixel art: nada de mezclas)
void TexEditBlendDab(TextureEditable* te, int x, int y, const BrushDab& d, float mask);
// un texel ENTERO (el pincel Pixel): el color tal cual (a < 1: mezclado), erase = transparente. Con su deshacer.
void TexEditSetTexel(TextureEditable* te, int x, int y, const unsigned char* rgba, float a, bool erase);
// el color de un texel, 0..1 (lo lee el smudge)
void TexEditTexelColor(const TextureEditable* te, int x, int y, float rgba[4]);
// "SOLO LO SELECCIONADO" de la pintura de textura (el boton del rectangulo punteado): mientras esta puesta, los pinceles
// solo escriben los texels marcados (w*h, 1 = se puede; los de las caras seleccionadas: TexPaintSelectionMask en
// edit/TexBleed.h). NULL = sin mascara. La ponen el 3D y el editor UV al empezar el trazo y la sacan al terminarlo
void TexEditWriteMask(const std::vector<unsigned char>* mask);
// EL CLONADO (BrushEngine.h, BrushCloneSetSource): la COPIA de la textura al empezar el trazo (de ahi se lee: lo que el
// trazo pinta no se vuelve a clonar), el texel (x, y) mezclado con el (sx, sy) de esa copia (repetida afuera de la imagen;
// en una indexada se copia el indice si lo cubre la mitad) y un dab redondo con la distancia (dx, dy) en texels
void TexEditCloneBegin(TextureEditable* te);
void TexEditCloneEnd();
bool TexEditCloneTexel(TextureEditable* te, int x, int y, int sx, int sy, float a);
bool TexEditCloneDab(TextureEditable* te, float cx, float cy, float r, float dx, float dy, float force, const W3dFalloff& fo, int* rect, bool repeat = false);
// ---- TEXTURAS INDEXADAS (ver 'index' arriba) ----
bool TexEditIsIndexed(const TextureEditable* te);
bool TexEditMakeIndexed(TextureEditable* te, const std::string& palette);       // cada texel al color mas cercano (Ctrl+Z)
bool TexEditMakeRGBA(TextureEditable* te);                                       // vuelve a RGBA comun, como se ve (Ctrl+Z)
bool TexEditSetIndexedPalette(TextureEditable* te, const std::string& palette); // la ve con OTRA paleta (Ctrl+Z)
void TexEditRefreshIndexed();     // se edito una paleta: las indexadas en memoria rehacen sus colores
// se borro el color 'idx' de las paletas (W3dPaletteDeleteColor): los indices de las indexadas se corren
void TexEditPaletteColorDeleted(int idx);
// el INDICE que pinta el trazo en una indexada: el de la paleta (palIdx >= 0) o el color mas cercano al del pincel
void TexEditPaintColor(TextureEditable* te, const float* rgba, int palIdx);
void TexEditAllIndexed(std::vector<TextureEditable*>& out);   // las indexadas en memoria
// EL SANGRADO (edit/TexBleed.h): los texels de AFUERA de las islas (cover[i] == 0) a menos de 'margin' de lo que hay en
// 'rect' toman el color de los de adentro que tienen al lado, anillo por anillo. Con su deshacer; agranda 'rect'.
void TexEditBleed(TextureEditable* te, const std::vector<unsigned char>& cover, int margin, int* rect);
// EL ANTES de un trazo (el paso del Ctrl+Z): desde Start, cada pixel que escriben TexEditMix / TexEditDab guarda antes su
// baldosa en 'into'. 'whole' guarda todas ya (el horneado escribe la textura entera sin pasar por el pincel). Stop deja
// de grabar; Swap intercambia lo guardado con lo de ahora (deshacer y rehacer son el mismo intercambio)
void TexEditRecordStart(TextureEditable* te, TexEditTiles* into, bool whole);
void TexEditRecordStop(TextureEditable* te);
bool TexEditSwapTiles(TextureEditable* te, TexEditTiles& t);
// LOS PIXELES PARA LEERLOS UNA VEZ (la copia borrosa del fondo, el cubo del entorno, la de una sonda): los de su edicion si
// se esta pintando (con lo pintado), o decodificados aca y soltados al destruirse. TexEditGet dejaba la copia entera en
// la RAM hasta cerrar el proyecto (un fondo 360 de 4096x2048 son 32 MB) para hacer una copia de 64x32
struct TexPixels {
    const unsigned char* px; int w, h;
    unsigned char* own;
    std::vector<unsigned char> evaluated;
    TexPixels() : px(0), w(0), h(0), own(0) {}
    ~TexPixels();
private:
    TexPixels(const TexPixels&); TexPixels& operator=(const TexPixels&);
};
bool TexEditPixels(Texture* t, TexPixels& out);
bool TexEditSourcePixels(Texture* t, TexPixels& out);
// AL SALIR DE PINTAR: las texturas en edicion sin nada propio (sin cambios sin guardar, ya en su archivo, sin un trazo a
// medias ni punteros afuera) sueltan sus pixeles; la proxima vez que se pinten se vuelven a leer de su archivo
void TexEditReleaseIdle();
#endif // EDITED_TEXTURE_H
