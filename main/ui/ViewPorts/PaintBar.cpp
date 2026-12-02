// ============================================================================
//  PaintBar.cpp - la barra de pintura (ver PaintBar.h)
// ============================================================================
#include "ui/ViewPorts/PaintBar.h"
#include "ViewPorts/ViewPorts.h"          // ViewportBase, BarRoleBtn
#include "ViewPorts/UVEditor.h"           // UVShownTexture (la textura del editor UV)
#include "WhiskUI/widgets/Button.h"
#include "WhiskUI/draw/icons.h"         // el reloj (historial) y el + (paleta nueva)
#include "WhiskUI/widgets/PopupMenu.h"
#include "WhiskUI/core/UI.h"              // GlobalScale
#include "WhiskUI/theme/colors.h"         // el acento (la muestra elegida)
#include "edit/BrushEngine.h"
#include "edit/WeightPaint.h"             // BrushGet: el color del pincel
#include "io/EditedTexture.h"
#include "objects/Objects.h"              // ActiveObj
#include "objects/Mesh.h"
#include "W3dPalettes.h"
#include "W3dLang.h"
#include "Undo.h"
#include "base/W3dInteractionState.h"   // TexturePaint
#include "render/RenderOptions.h"         // g_redraw
#include "input/W3dClipboard.h"
#include "w3dFilesystem.h"
#include "PopUp/ColorPicker.h"      // "Editar" un color: el selector de color sobre el
#include "edit/Stencil.h"           // el STENCIL: su selector, el tilde de moverlo y su mezcla
#include "io/Thumbnails.h"          // las miniaturas de las texturas (las de la biblioteca)
#include "io/ProjectResources.h"    // W3D_VIEW_TEXTURES / W3dTextureKey
#include "ViewPorts/Properties.h"   // DialogLoadTexture: "Cargar imagen..." del stencil
#include "objects/Materials.h"
#include "w3dTexture.h"             // las vistas previas de los pinceles (DecodeThumbnail / UploadRGBA)
#include <map>
#include <math.h>
#include "objects/Textures.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>

extern Texture* WP3DPaintedTexture();   // ViewPort3D.cpp: la textura que pinta el 3D

// ------------------------------------------------------------------------------------------ el historial ----
static float gHist[PB_MaxSwatches][4];
static int   gHistN = 0;
static bool  gHistLoaded = false;
static int   gSource = -1;              // -1 = historial, >= 0 = paleta

static std::string HistPath() {
    const std::string d = w3dFileSystem::GetUserDataDir();
    return d.empty() ? std::string() : d + "/paint_colors.txt";
}
static void HistSave() {
    const std::string p = HistPath(); if (p.empty()) return;
    FILE* f = fopen(p.c_str(), "w"); if (!f) return;
    for (int i = 0; i < gHistN; i++) fprintf(f, "%.4f %.4f %.4f %.4f\n", gHist[i][0], gHist[i][1], gHist[i][2], gHist[i][3]);
    fclose(f);
}
static void HistLoad() {
    if (gHistLoaded) return;
    gHistLoaded = true;
    const std::string p = HistPath(); if (p.empty()) return;
    FILE* f = fopen(p.c_str(), "r"); if (!f) return;
    float c[4];
    while (gHistN < PB_MaxSwatches && fscanf(f, "%f %f %f %f", &c[0], &c[1], &c[2], &c[3]) == 4) memcpy(gHist[gHistN++], c, sizeof(c));
    fclose(f);
}
static bool Same8(const float* a, const float* b) {
    for (int k = 0; k < 4; k++) if ((int)(a[k] * 255.0f + 0.5f) != (int)(b[k] * 255.0f + 0.5f)) return false;
    return true;
}
void PaintColorUsed(const float* rgba) {
    if (!rgba) return;
    HistLoad();
    int at = -1;
    for (int i = 0; i < gHistN; i++) if (Same8(gHist[i], rgba)) { at = i; break; }
    if (at == 0) return;                                   // ya es el ultimo usado
    if (at < 0) { at = gHistN < PB_MaxSwatches ? gHistN++ : PB_MaxSwatches - 1; }
    for (int i = at; i > 0; i--) memcpy(gHist[i], gHist[i - 1], sizeof(gHist[0]));   // el usado va primero
    for (int k = 0; k < 4; k++) gHist[0][k] = rgba[k];
    HistSave();
}
int PaintHistoryCount() { HistLoad(); return gHistN; }
const float* PaintHistoryColor(int i) { HistLoad(); return (i >= 0 && i < gHistN) ? gHist[i] : NULL; }
void PaintHistoryRemove(int i) {
    HistLoad();
    if (i < 0 || i >= gHistN) return;
    for (int k = i; k + 1 < gHistN; k++) memcpy(gHist[k], gHist[k + 1], sizeof(gHist[0]));
    gHistN--;
    HistSave();
}
void PaintHistoryClear() { HistLoad(); gHistN = 0; HistSave(); }

// --------------------------------------------------------------------------------------------- las paletas ----
static Palette* SourcePalette() {
    std::vector<Palette>& ps = W3dPalettes();
    if (gSource < 0 || gSource >= (int)ps.size()) return NULL;
    return &ps[(size_t)gSource];
}
int PaintBarSource() {
    if (gSource >= (int)W3dPalettes().size()) gSource = -1;   // (se borro la paleta o se cerro el proyecto)
    return gSource;
}
void PaintBarSetSource(int src, Texture* tex) {
    if (src >= (int)W3dPalettes().size()) src = -1;
    gSource = src;
    // una INDEXADA a la vista se ve con la paleta elegida (las combinaciones de colores, al instante)
    if (src >= 0 && tex) {
        TextureEditable* te = TexEditFind(tex);
        if (te && TexEditIsIndexed(te)) TexEditSetIndexedPalette(te, W3dPalettes()[(size_t)src].name);
    }
    g_redraw = true;
}
bool PaintBarPick(int i) {
    BrushState& br = BrushGet();
    if (PaintBarSource() < 0) {
        const float* c = PaintHistoryColor(i);
        if (!c) return false;
        for (int k = 0; k < 4; k++) br.color[k] = c[k];
        br.palIdx = -1;
    } else {
        Palette* p = SourcePalette();
        if (!p || i < 0 || i >= (int)p->colors.size()) return false;
        for (int k = 0; k < 4; k++) br.color[k] = p->colors[(size_t)i].rgba[k];
        br.palIdx = i;   // el indice: la pintura indexada y el vertex color por paleta lo usan
    }
    g_redraw = true;
    return true;
}

// EL CTRL+Z DE LAS PALETAS: todas (son chicas) y los indices de las texturas indexadas en memoria (borrar un color
// los corre), antes y despues: aplicar = intercambiar
struct PalUndo {
    std::vector<Palette> pals;
    std::vector<Texture*> texs;
    std::vector<std::vector<unsigned char> > idx;
};
static void PalUndoCapture(PalUndo* u) {
    u->pals = W3dPalettes();
    std::vector<TextureEditable*> ix; TexEditAllIndexed(ix);
    u->texs.clear(); u->idx.clear();
    for (size_t i = 0; i < ix.size(); i++) { u->texs.push_back(ix[i]->tex); u->idx.push_back(ix[i]->index); }
}
static void PalUndoApply(void* data) {
    PalUndo* u = (PalUndo*)data;
    std::vector<Palette>& live = W3dPalettes();
    std::vector<Palette> now = live;
    // (de a una y sin achicar el vector de colores: tienen punteros estables, W3dPalettes.h). Si cambio la CANTIDAD de
    // paletas (una nueva), se agregan / sacan las del final
    while (live.size() > u->pals.size()) live.pop_back();
    while (live.size() < u->pals.size()) { Palette p; live.push_back(p); live.back().colors.reserve(32); }
    for (size_t i = 0; i < u->pals.size() && i < live.size(); i++) { live[i].name = u->pals[i].name; live[i].colors = u->pals[i].colors; }
    if (gSource >= (int)live.size()) gSource = live.empty() ? -1 : (int)live.size() - 1;
    u->pals.swap(now);
    for (size_t i = 0; i < u->texs.size(); i++) {
        TextureEditable* te = TexEditFind(u->texs[i]);
        if (te && te->index.size() == u->idx[i].size()) te->index.swap(u->idx[i]);
    }
    TexEditRefreshIndexed();
    g_redraw = true;
}
static void PalUndoFree(void* data) { delete (PalUndo*)data; }
static PalUndo* gPalPending = NULL;
static void PalEditStart() { delete gPalPending; gPalPending = new PalUndo(); PalUndoCapture(gPalPending); }
static void PalEditCommit(bool changed) {
    if (!gPalPending) return;
    if (!changed) { delete gPalPending; gPalPending = NULL; return; }
    UndoExternal f; f.apply = PalUndoApply; f.free = PalUndoFree;
    UndoPushExternal(f, gPalPending);
    gPalPending = NULL;
    TexEditRefreshIndexed();
    g_redraw = true;
}

bool PaintPaletteAdd(const float* rgba) {
    if (!SourcePalette()) return false;
    PalEditStart();
    const int i = W3dPaletteAddColor("Color", rgba);
    PalEditCommit(i >= 0);
    if (i >= 0) PaintBarPick(i);
    return i >= 0;
}
bool PaintPaletteDuplicate(int i) {
    Palette* p = SourcePalette();
    if (!p || i < 0 || i >= (int)p->colors.size()) return false;
    PalEditStart();
    const int n = W3dPaletteAddColor(p->colors[(size_t)i].name, p->colors[(size_t)i].rgba);
    // (en las otras paletas, el duplicado es SU color i: cada paleta duplica el suyo)
    if (n >= 0) {
        std::vector<Palette>& ps = W3dPalettes();
        for (size_t k = 0; k < ps.size(); k++)
            if (i < (int)ps[k].colors.size() && n < (int)ps[k].colors.size()) memcpy(ps[k].colors[(size_t)n].rgba, ps[k].colors[(size_t)i].rgba, sizeof(float) * 4);
    }
    PalEditCommit(n >= 0);
    return n >= 0;
}
static float gClip[4]; static bool gClipHas = false; static char gClipHex[16] = "";
void PaintColorClipSet(const float* c) {
    if (!c) return;
    memcpy(gClip, c, sizeof(gClip)); gClipHas = true;
    snprintf(gClipHex, sizeof(gClipHex), "#%02X%02X%02X", (int)(c[0] * 255.0f + 0.5f), (int)(c[1] * 255.0f + 0.5f), (int)(c[2] * 255.0f + 0.5f));
    w3dEngine::W3dClipboardSet(gClipHex);   // (y como texto: se pega en el selector de color o en otro programa)
}
bool PaintPaletteCopy(int i) {
    const float* c = NULL;
    if (PaintBarSource() < 0) c = PaintHistoryColor(i);
    else { Palette* p = SourcePalette(); if (p && i >= 0 && i < (int)p->colors.size()) c = p->colors[(size_t)i].rgba; }
    if (!c) return false;
    PaintColorClipSet(c);
    return true;
}
static bool ClipColor(float out[4]) {
    const std::string s = w3dEngine::W3dClipboardGet();   // un "#RRGGBB" copiado de otro lado
    // lo ULTIMO copiado: el color de aca (con su alfa) si el portapapeles del sistema sigue con su hex (o no hay texto)
    if (gClipHas && (s.empty() || s == gClipHex)) { memcpy(out, gClip, sizeof(gClip)); return true; }
    unsigned r, g, b;
    if (s.size() >= 7 && s[0] == '#' && sscanf(s.c_str() + 1, "%2x%2x%2x", &r, &g, &b) == 3) {
        out[0] = r / 255.0f; out[1] = g / 255.0f; out[2] = b / 255.0f; out[3] = 1.0f; return true;
    }
    if (gClipHas) { memcpy(out, gClip, sizeof(gClip)); return true; }   // (el texto del sistema no es un color)
    return false;
}
static bool SetPaletteColor(int i, const float* c) {
    Palette* p = SourcePalette();
    if (!p || i < 0 || i >= (int)p->colors.size() || !c) return false;
    PalEditStart();
    memcpy(p->colors[(size_t)i].rgba, c, sizeof(float) * 4);
    PalEditCommit(true);
    return true;
}
bool PaintPalettePaste(int i) { float c[4]; return ClipColor(c) && SetPaletteColor(i, c); }
bool PaintColorClipGet(float rgba[4]) { return ClipColor(rgba); }
int PaintBarChosen() {   // (la misma cuenta que el borde de PaintBarSync)
    HistLoad();
    const BrushState& br = BrushGet();
    Palette* pal = SourcePalette();
    const int n = pal ? (int)pal->colors.size() : gHistN;
    for (int i = 0; i < n && i < PB_MaxSwatches; i++) {
        const float* c = pal ? pal->colors[(size_t)i].rgba : gHist[i];
        if (pal ? (br.palIdx == i) : (br.palIdx < 0 && Same8(c, br.color))) return i;
    }
    return -1;
}
bool PaintPaletteFromBrush(int i) { return SetPaletteColor(i, BrushGet().color); }
bool PaintPaletteDelete(int i) {
    Palette* p = SourcePalette();
    if (!p || i < 0 || i >= (int)p->colors.size()) return false;
    PalEditStart();
    W3dPaletteDeleteColor(i);
    TexEditPaletteColorDeleted(i);
    BrushState& br = BrushGet();
    if (br.palIdx == i) br.palIdx = -1; else if (br.palIdx > i) br.palIdx--;
    PalEditCommit(true);
    return true;
}
bool PaintPaletteNew() {
    std::vector<Palette>& ps = W3dPalettes();
    if (ps.size() >= 8) return false;   // (el tope del proyecto: 8 paletas)
    PalEditStart();
    int i;
    if (ps.empty()) {   // la PRIMERA paleta del proyecto: con los colores del historial (lo que se viene usando)
        ps.reserve(8);
        Palette p; p.name = "Palette"; ps.push_back(p); ps.back().colors.reserve(32);
        HistLoad();
        for (int k = 0; k < gHistN; k++) W3dPaletteAddColor("Color", gHist[k]);
        if (ps[0].colors.empty()) { const float* c = BrushGet().color; W3dPaletteAddColor("Color", c); }
        i = 0;
    } else {
        const int base = PaintBarSource() >= 0 ? PaintBarSource() : 0;
        i = W3dNewPalette(ps[(size_t)base].name, base);   // (copia de la elegida: el mismo largo, como todas)
    }
    PalEditCommit(i >= 0);
    if (i >= 0) gSource = i;
    g_redraw = true;
    return i >= 0;
}
bool PaintBarMakeIndexed(Texture* tex) {
    Palette* p = SourcePalette();
    TextureEditable* te = tex ? TexEditGet(tex) : NULL;
    if (!p || !te) return false;
    const bool ok = TexEditMakeIndexed(te, p->name);
    g_redraw = true;
    return ok;
}
bool PaintBarMakeRGBA(Texture* tex) {
    TextureEditable* te = tex ? TexEditFind(tex) : NULL;
    const bool ok = te && TexEditMakeRGBA(te);
    g_redraw = true;
    return ok;
}

// ------------------------------------------------------------------------------------------------ la barra ----
static const float* Accent() { return ColorList[static_cast<int>(ColorID::accent)]; }

void PaintBarCreate(std::vector<Button*>& bar) {
    Button* b = new Button(""); b->role = PB_Brush; b->dropdown = true; b->caretMenu = true; b->separator = true;
        b->help = "Brush"; b->visible = false; bar.push_back(b);
    b = new Button("Texel"); b->role = PB_Texel; b->visible = false;
        b->help = "Texel view: the exact texel the brush will paint"; bar.push_back(b);
    // EL STENCIL: el selector (una cuadricula con las texturas), el tilde de moverlo y su mezcla
    b = new Button(""); b->role = PB_Stencil; b->dropdown = true; b->caretMenu = true; b->icon = (int)IconType::texture;
        b->visible = false; b->help = "Stencil: an image the brush paints through"; bar.push_back(b);
    b = new Button(""); b->role = PB_StencilEdit; b->square = true; b->icon = (int)IconType::cross; b->visible = false;
        b->help = "Move, rotate and scale the stencil (G / R / S)"; bar.push_back(b);
    b = new Button(""); b->role = PB_StencilMix; b->dropdown = true; b->caretMenu = true; b->separator = true; b->visible = false;
        b->help = "Stencil blend"; bar.push_back(b);
    b = new Button(""); b->role = PB_Source; b->dropdown = true; b->caretMenu = true; b->separator = true; b->visible = false;
        b->help = "Colors: history or a palette"; bar.push_back(b);
    for (int i = 0; i < PB_MaxSwatches; i++) {
        b = new Button(""); b->role = PB_Swatch0 + i; b->square = true; b->visible = false; b->joinNext = (i + 1 < PB_MaxSwatches);
        bar.push_back(b);
    }
    b = new Button("+"); b->role = PB_Add; b->visible = false; b->help = "New color (the brush color)"; bar.push_back(b);
}

bool PaintBarPixelSizeOn(const ViewportBase* vp) {
    if (!vp || BrushActive().kind != BrushKindPixel) return false;
    if (vp->ViewportKind() == 4) return ((const UVEditor*)vp)->uvMode == UVModeTexture;
    return vp->ViewportKind() == 1 && InteractionMode == TexturePaint;
}
static Texture* VpTexture(ViewportBase* vp) {
    if (vp && vp->ViewportKind() == 4) {
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        return UVShownTexture(m);
    }
    return WP3DPaintedTexture();
}

static void PreviewsTick(bool visible);   // (las vistas previas: abajo)
static void MenusTick();
static void StencilBridgeTick();
static std::string BaseName(const std::string& p) { const size_t s = p.find_last_of("/\\"); return s == std::string::npos ? p : p.substr(s + 1); }
void PaintBarSync(std::vector<Button*>& bar, bool visible) {
    HistLoad();
    PreviewsTick(visible);
    StencilBridgeTick();
    if (visible) MenusTick();
    const BrushPreset& bp = BrushActive();
    const float* acc = Accent();
    static float green[3];
    for (int k = 0; k < 3; k++) green[k] = acc[k] * 0.4f;
    if (Button* b = BarRoleBtn(bar, PB_Brush)) { b->visible = visible; b->text = (bp.group == "Whisk3D") ? T(bp.name.c_str()) : bp.name; }
    if (Button* b = BarRoleBtn(bar, PB_Texel)) {
        b->visible = visible; b->text = T("Texel");
        b->tint = BrushTexelPreview() ? green : NULL; b->textColor = BrushTexelPreview() ? acc : NULL;
    }
    // EL STENCIL: el selector (el nombre de la imagen, o "Sin stencil"), el tilde de moverlo y su mezcla
    Texture* st = StencilTexture();
    if (Button* b = BarRoleBtn(bar, PB_Stencil)) {
        b->visible = visible; b->icon = (int)IconType::texture;
        b->text = st ? BaseName(st->path) : std::string(T("No stencil"));
        b->textColor = st ? acc : NULL;
    }
    if (Button* b = BarRoleBtn(bar, PB_StencilEdit)) {
        b->visible = visible && st != NULL;
        b->tint = StencilEditing() ? green : NULL; b->textColor = StencilEditing() ? acc : NULL;
    }
    if (Button* b = BarRoleBtn(bar, PB_StencilMix)) { b->visible = visible && st != NULL; b->text = T(StencilMixName(StencilMixMode())); }
    const int src = PaintBarSource();
    Palette* pal = SourcePalette();
    if (Button* b = BarRoleBtn(bar, PB_Source)) {
        b->visible = visible; b->text = pal ? pal->name : std::string(T("History"));
        b->icon = pal ? -1 : (int)IconType::clock;   // (el historial: el reloj)
    }
    const BrushState& br = BrushGet();
    const int n = pal ? (int)pal->colors.size() : gHistN;
    for (int i = 0; i < PB_MaxSwatches; i++) {
        Button* b = BarRoleBtn(bar, PB_Swatch0 + i);
        if (!b) continue;
        b->visible = visible && i < n;
        if (!b->visible) continue;
        const float* c = pal ? pal->colors[(size_t)i].rgba : gHist[i];
        b->fill = c; b->tint = NULL;   // (el cuadrado de adentro va OPACO: en el 3D la barra es translucida y el color se veria mal)
        const bool chosen = pal ? (br.palIdx == i) : (br.palIdx < 0 && Same8(c, br.color));
        b->borderColor = chosen ? acc : NULL;
        b->help = pal ? pal->colors[(size_t)i].name : std::string();
    }
    if (Button* b = BarRoleBtn(bar, PB_Add)) b->visible = visible && src >= 0 && pal && pal->colors.size() < 32;
}

// ---- los menus ----
static PopupMenu* gMenuBrush = NULL;
static std::vector<PopupMenu*> gMenuGroups;
static PopupMenu* gMenuSource = NULL;
static PopupMenu* gMenuSwatch = NULL;
static ViewportBase* gMenuVp = NULL;
static int gMenuSwatchIdx = -1;

enum { ID_Brush = 10000, ID_Pixel = 20000, ID_History = 30000, ID_Palette = 30100, ID_MakeIndexed = 30300,
       ID_MakeRGBA, ID_ClearHistory, ID_NewPalette, ID_Dup = 40000, ID_Copy, ID_Paste, ID_FromBrush, ID_Delete, ID_HistRemove,
       ID_Edit };

static void ActionBrush(int id) {
    if (id >= ID_Brush && id < ID_Pixel) {
        BrushSetActive(id - ID_Brush);
        if (BrushActive().kind == BrushKindPixel) BrushTexelPreview() = true;   // pixel art: el texel a la vista
    }
    g_redraw = true;
}
static void ActionSource(int id) {
    Texture* tex = VpTexture(gMenuVp);
    if (id == ID_History) PaintBarSetSource(-1, tex);
    else if (id >= ID_Palette && id < ID_Palette + 100) PaintBarSetSource(id - ID_Palette, tex);
    else if (id == ID_MakeIndexed) PaintBarMakeIndexed(tex);
    else if (id == ID_MakeRGBA) PaintBarMakeRGBA(tex);
    else if (id == ID_ClearHistory) PaintHistoryClear();
    else if (id == ID_NewPalette) PaintPaletteNew();
    g_redraw = true;
}
// EDITAR un color: el selector de color sobre el mismo color (el de la paleta -con Ctrl+Z, lo hace el selector al
// cerrarse- o el del historial). Las texturas indexadas con esa paleta se recolorean al cerrar
static Button* gEditBtn = NULL;
static void EditSwatch(int i) {
    float* c = NULL;
    if (PaintBarSource() < 0) { HistLoad(); if (i >= 0 && i < gHistN) c = gHist[i]; }
    else { Palette* p = SourcePalette(); if (p && i >= 0 && i < (int)p->colors.size()) c = p->colors[(size_t)i].rgba; }
    if (!c) return;
    if (!colorPicker) colorPicker = new ColorPicker();
    const int x = gEditBtn ? gEditBtn->sx : 0, y = gEditBtn ? gEditBtn->sy : 0;
    colorPicker->Open(c, x, y > MenuScreenH / 2 ? y - 260 * (int)GlobalScale / 2 : y + (gEditBtn ? gEditBtn->height : 0));
}
static void ActionSwatch(int id) {
    const int i = gMenuSwatchIdx;
    if (id == ID_Edit) { EditSwatch(i); g_redraw = true; return; }
    if (id == ID_Dup) PaintPaletteDuplicate(i);
    else if (id == ID_Copy) PaintPaletteCopy(i);
    else if (id == ID_Paste) PaintPalettePaste(i);
    else if (id == ID_FromBrush) PaintPaletteFromBrush(i);
    else if (id == ID_Delete) PaintPaletteDelete(i);
    else if (id == ID_HistRemove) PaintHistoryRemove(i);
    g_redraw = true;
}
// el menu abre DEBAJO del boton, o ARRIBA si el boton esta en la mitad de abajo de la pantalla (la barra de herramientas)
static void OpenAt(PopupMenu* m, Button* b) {
    m->Resize();
    int y = b->sy + b->height - GlobalScale;
    if (b->sy > MenuScreenH / 2) { y = b->sy - m->height + GlobalScale; if (y < 0) y = 0; }
    m->Open(b->sx, y, MenuScreenW, MenuScreenH);
    OpenMenu = m;
}
static void OpenBrushMenu(Button* b);
// EL MENU DE LOS PINCELES en el mouse: el click derecho en Pintura de Textura (3D) y en el editor UV pintando (como el
// de Blender: elegir el pincel sin ir a la barra)
void PaintBrushMenuAt(int x, int y) {
    static Button* at = NULL;
    if (!at) at = new Button("", -1, false);
    at->sx = x; at->sy = y; at->width = 1; at->height = 1;
    OpenBrushMenu(at);
}
// ---- LAS VISTAS PREVIAS DE LOS PINCELES (los menus en cuadricula): las de MyPaint vienen con el .myb ("<nombre>_prev.png");
//      las de los de Whisk3D se dibujan aca. Texturas GL que viven SOLO mientras se pinta: la barra de pintura sin verse
//      un rato (PreviewsTick) las suelta, y el stencil suelta sus pixeles (se vuelven a leer al volver) ----
struct BrushPrev { unsigned int tex; int w, h; };
static std::map<std::string, BrushPrev> gBrushPrev;   // por id del pincel
static unsigned int gPrevSeenMs = 0;
static unsigned int PrevNowMs() { extern unsigned int W3dUVTicksMs(); return W3dUVTicksMs(); }
static void PrevDot(std::vector<unsigned char>& px, int S, float cx, float cy, float r, float soft) {
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        const float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
        float a = d < r ? 1.0f : (soft > 0.0f ? 1.0f - (d - r) / soft : 0.0f);
        if (a <= 0.0f) continue;
        unsigned char* p = &px[((size_t)y * S + x) * 4];
        const int na = (int)(a * 255.0f); if (na > p[3]) { p[0] = p[1] = p[2] = 235; p[3] = (unsigned char)na; }
    }
}
static void PrevRing(std::vector<unsigned char>& px, int S, float cx, float cy, float r, float th) {
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        const float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
        if (d < r - th || d > r + th) continue;
        unsigned char* p = &px[((size_t)y * S + x) * 4]; p[0] = p[1] = p[2] = 235; p[3] = 255;
    }
}
static void PrevBox(std::vector<unsigned char>& px, int S, int x0, int y0, int w, int h) {
    for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) {
        if (x < 0 || y < 0 || x >= S || y >= S) continue;
        unsigned char* p = &px[((size_t)y * S + x) * 4]; p[0] = p[1] = p[2] = 235; p[3] = 255;
    }
}
// la de un pincel de Whisk3D: el Basico un punto suave; el Pixel Art una escalera de pixeles; Clonar el origen (con su
// cruz) y el pincel
static void BuiltinPreview(int kind, std::vector<unsigned char>& px, int S) {
    px.assign((size_t)S * S * 4, 0);
    if (kind == BrushKindPixel) { for (int k = 0; k < 5; k++) PrevBox(px, S, 8 + k * 10, 46 - k * 10, 10, 10 + k * 10); return; }
    if (kind == BrushKindClone) {
        PrevRing(px, S, 20.0f, 22.0f, 12.0f, 1.2f); PrevBox(px, S, 13, 21, 15, 2); PrevBox(px, S, 19, 15, 2, 15);
        PrevDot(px, S, 44.0f, 44.0f, 8.0f, 6.0f);
        for (int k = 0; k < 10; k++) PrevBox(px, S, 28 + k, 30 + k, 2, 2);   // (la flecha: de donde a donde)
        return;
    }
    PrevDot(px, S, S * 0.5f, S * 0.5f, S * 0.18f, S * 0.22f);
}
static unsigned int PaintPreviewBrush(int i, int* w, int* h) {
    const std::vector<BrushPreset>& ps = BrushPresets();
    if (i < 0 || i >= (int)ps.size()) return 0;
    std::map<std::string, BrushPrev>::iterator it = gBrushPrev.find(ps[(size_t)i].id);
    if (it == gBrushPrev.end()) {
        BrushPrev p; p.tex = 0; p.w = p.h = 0;
        if (ps[(size_t)i].group == "Whisk3D") {
            std::vector<unsigned char> px; const int S = 64;
            BuiltinPreview(ps[(size_t)i].kind, px, S);
            p.tex = w3dEngine::UploadRGBA(&px[0], S, S, true, false); p.w = p.h = S;
        } else if (!ps[(size_t)i].preview.empty()) {
            unsigned char* rgba = NULL; int pw = 0, ph = 0;
            if (w3dEngine::DecodeThumbnail(ps[(size_t)i].preview.c_str(), 64, &rgba, &pw, &ph) && rgba) {
                p.tex = w3dEngine::UploadRGBA(rgba, pw, ph, true, false); p.w = pw; p.h = ph;
                w3dEngine::FreeImage(rgba);
            }
        }
        if (!p.tex) {   // (un pincel sin su imagen -o que no se pudo leer-: un punto suave, no un cuadro negro)
            std::vector<unsigned char> px; const int S = 64;
            BuiltinPreview(BrushKindBasic, px, S);
            p.tex = w3dEngine::UploadRGBA(&px[0], S, S, true, false); p.w = p.h = S;
        }
        it = gBrushPrev.insert(std::make_pair(ps[(size_t)i].id, p)).first;   // (sin vista previa tambien: no se reintenta)
    }
    if (w) *w = it->second.w;
    if (h) *h = it->second.h;
    return it->second.tex;
}
static void PreviewsRelease() {
    for (std::map<std::string, BrushPrev>::iterator it = gBrushPrev.begin(); it != gBrushPrev.end(); ++it)
        if (it->second.tex) w3dEngine::DeleteTexture(it->second.tex);
    gBrushPrev.clear();
}
// SE SUELTAN SOLO CON POCA MEMORIA (pedido del duenio, 2026-11-29: "si el sistema tiene mas de 256 MB de RAM deja las
// vistas previas en memoria"): son unas decenas de miniaturas de 64x64. Con poca, se sueltan un rato despues de que la
// barra deja de verse, NUNCA con un menu de pinceles abierto, y los menus olvidan las que se soltaron (antes se quedaban
// apuntando a texturas borradas: al pasar el mouse se veian NEGRAS)
static bool PreviewsKeep() {
    extern long W3dTotalMemoryKB();
    const long kb = W3dTotalMemoryKB();
    return kb > 256L * 1024L;
}
static bool BrushMenuOpen() {
    if (gMenuBrush && gMenuBrush->open) return true;
    for (size_t g = 0; g < gMenuGroups.size(); g++) if (gMenuGroups[g] && gMenuGroups[g]->open) return true;
    return false;
}
static void PreviewsForgetInMenus() {
    std::vector<PopupMenu*> ms(gMenuGroups); ms.push_back(gMenuBrush);
    for (size_t k = 0; k < ms.size(); k++) {
        if (!ms[k]) continue;
        for (size_t i = 0; i < ms[k]->items.size(); i++) { MenuItem* it = ms[k]->items[i]; if (it->id >= ID_Brush && it->id < ID_Pixel) it->thumb = 0; }
        for (size_t i = 0; i < ms[k]->items.size(); i++) { MenuItem* it = ms[k]->items[i]; if (it->id < 0 && it->submenu) it->thumb = 0; }
    }
}
static void PreviewsTick(bool visible) {
    const unsigned int now = PrevNowMs();
    if (visible || BrushMenuOpen()) { gPrevSeenMs = now; return; }
    if (now - gPrevSeenMs < 3000u) return;   // (la barra se vio hace poco: en otro viewport, o se esta por volver)
    if (!gBrushPrev.empty() && !PreviewsKeep()) { PreviewsRelease(); PreviewsForgetInMenus(); }
    StencilRelease();
}

static void OpenBrushMenu(Button* b) {
    if (!gMenuBrush) gMenuBrush = new PopupMenu();
    gMenuBrush->Clear(); gMenuBrush->action = ActionBrush;
    // UNA CUADRICULA con la vista previa de cada pincel: los de Whisk3D sueltos; cada grupo de MyPaint, una celda que abre
    // la suya (la vista previa de su primer pincel). Las de cada grupo se cargan de a poco mientras se mira (MenusTick)
    gMenuBrush->title = T("Brush");
    gMenuBrush->gridCols = 4; gMenuBrush->gridCell = 40 * GlobalScale;
    // (los submenus de los grupos se REUSAN, nunca se borran: el menu de arriba puede seguir apuntando al que estaba
    //  abierto la ultima vez)
    size_t usedGroups = 0;
    const std::vector<BrushPreset>& ps = BrushPresets();
    const int active = BrushActiveIndex();
    std::vector<std::string> groups;
    for (size_t i = 0; i < ps.size(); i++) {
        if (ps[i].group == "Whisk3D") {
            MenuItem* it = gMenuBrush->Add(T(ps[i].name.c_str()), ID_Brush + (int)i);
            if (it) { it->thumb = PaintPreviewBrush((int)i, &it->thumbW, &it->thumbH); if ((int)i == active) it->green = true; }
            continue;
        }
        bool seen = false; for (size_t g = 0; g < groups.size(); g++) if (groups[g] == ps[i].group) { seen = true; break; }
        if (!seen) groups.push_back(ps[i].group);
    }
    for (size_t g = 0; g < groups.size(); g++) {
        if (usedGroups >= gMenuGroups.size()) gMenuGroups.push_back(new PopupMenu());
        PopupMenu* sub = gMenuGroups[usedGroups++];
        sub->Clear(); sub->action = ActionBrush; sub->title = groups[g];
        sub->gridCols = 6; sub->gridCell = 40 * GlobalScale;
        bool hasActive = false; int first = -1;
        for (size_t i = 0; i < ps.size(); i++) if (ps[i].group == groups[g]) {
            if (first < 0) first = (int)i;
            MenuItem* it = sub->Add(ps[i].name, ID_Brush + (int)i);
            if (it && (int)i == active) { it->green = true; hasActive = true; }
        }
        MenuItem* it = gMenuBrush->Add(groups[g], -1, -1, sub);
        if (it) { it->thumb = PaintPreviewBrush(first, &it->thumbW, &it->thumbH); if (hasActive) it->green = true; }
    }
    OpenAt(gMenuBrush, b);
}

// ---- EL STENCIL: su cuadricula (las texturas del proyecto con su miniatura), su mezcla y "Cargar imagen..." ----
static PopupMenu* gMenuStencil = NULL;
static PopupMenu* gMenuMix = NULL;
enum { ID_StencilNone = 50000, ID_StencilLoad, ID_StencilTex = 50100, ID_Mix = 59000 };
static Material* gStencilBridge = NULL;   // el selector de imagen carga a un material: este, que no esta en la lista
static void StencilLoadImage() {
    if (!DialogLoadTexture) return;
    if (!gStencilBridge) gStencilBridge = new Material("Stencil", true);   // (true = no entra a la lista de materiales)
    extern bool gLoadTextureAsNormal, gLoadTextureAsB; extern int gLoadTextureMap, gLoadTextureLayer;
    gLoadTextureAsNormal = false; gLoadTextureAsB = false; gLoadTextureMap = -1; gLoadTextureLayer = -1;
    DialogLoadTexture(gStencilBridge);
}
// la imagen que eligio el selector (llega despues: es asincronico) pasa a ser el stencil
static void StencilBridgeTick() {
    if (!gStencilBridge || !gStencilBridge->texture) return;
    Texture* t = gStencilBridge->texture;
    gStencilBridge->texture = NULL;
    StencilSet(t);       // (el stencil retiene la suya)
    TextureRelease(t);   // (la del selector)
}
static void ActionStencil(int id) {
    if (id == ID_StencilNone) StencilSet(NULL);
    else if (id == ID_StencilLoad) StencilLoadImage();
    else if (id >= ID_StencilTex) {
        const size_t k = (size_t)TexturesBase() + (size_t)(id - ID_StencilTex);
        if (k < Textures.size() && Textures[k]) StencilSet(Textures[k]);
    }
    g_redraw = true;
}
static void OpenStencilMenu(Button* b) {
    if (!gMenuStencil) gMenuStencil = new PopupMenu();
    PopupMenu* m = gMenuStencil;
    m->Clear(); m->action = ActionStencil; m->title = T("Stencil");
    m->gridCols = 4; m->gridCell = 40 * GlobalScale;
    Texture* cur = StencilTexture();
    MenuItem* it = m->Add(T("No stencil"), ID_StencilNone, (int)IconType::close);
    if (it && !cur) it->green = true;
    m->Add(T("Load Image..."), ID_StencilLoad, (int)IconType::archive);
    for (size_t i = (size_t)TexturesBase(); i < Textures.size(); i++) {
        Texture* t = Textures[i];
        if (!t || t->path.empty()) continue;
        it = m->Add(BaseName(t->path), ID_StencilTex + (int)(i - (size_t)TexturesBase()), (int)IconType::texture);
        if (it && t == cur) it->green = true;
    }
    OpenAt(m, b);
}
static void ActionMix(int id) {
    if (id >= ID_Mix && id < ID_Mix + StencilMixes) StencilMixMode() = id - ID_Mix;
    g_redraw = true;
}
static void OpenMixMenu(Button* b) {
    if (!gMenuMix) gMenuMix = new PopupMenu();
    gMenuMix->Clear(); gMenuMix->action = ActionMix; gMenuMix->title = T("Stencil blend");
    for (int i = 0; i < StencilMixes; i++) {
        MenuItem* it = gMenuMix->Add(T(StencilMixName(i)), ID_Mix + i);
        if (it && i == StencilMixMode()) it->green = true;
    }
    OpenAt(gMenuMix, b);
}
void PaintBarStencilMenuAt(Button* b) { if (b) OpenStencilMenu(b); }
void PaintBarMixMenuAt(Button* b) { if (b) OpenMixMenu(b); }
// cada cuadro con la barra a la vista: las miniaturas de las texturas del stencil (las genera la biblioteca de a poco) y
// las vistas previas de los pinceles del grupo abierto (de a 6 por cuadro: un grupo de 40 no frena el menu)
static void MenusTick() {
    if (gMenuStencil && gMenuStencil->open) {
        W3dThumbnailsFrame();
        bool pending = false;
        for (size_t i = 0; i < gMenuStencil->items.size(); i++) {
            MenuItem* it = gMenuStencil->items[i];
            if (it->id < ID_StencilTex) continue;
            const size_t k = (size_t)TexturesBase() + (size_t)(it->id - ID_StencilTex);
            if (k >= Textures.size() || !Textures[k]) continue;
            int w = 0, h = 0;
            it->thumb = W3dThumbnail(W3D_VIEW_TEXTURES, W3dTextureKey(Textures[k]->path), &w, &h);   // (cacheada: casi gratis)
            it->thumbW = w; it->thumbH = h;
            if (!it->thumb) pending = true;
        }
        if (pending) g_redraw = true;
    }
    int budget = 6;
    for (size_t g = 0; g < gMenuGroups.size() && budget > 0; g++) {
        PopupMenu* sub = gMenuGroups[g];
        if (!sub || !sub->open) continue;
        for (size_t i = 0; i < sub->items.size() && budget > 0; i++) {
            MenuItem* it = sub->items[i];
            if (it->thumb || it->id < ID_Brush || it->id >= ID_Pixel) continue;
            const bool loaded = gBrushPrev.count(BrushPresets()[(size_t)(it->id - ID_Brush)].id) != 0;
            it->thumb = PaintPreviewBrush(it->id - ID_Brush, &it->thumbW, &it->thumbH);
            if (!loaded) { budget--; g_redraw = true; }
        }
    }
}
static void OpenSourceMenu(ViewportBase* vp, Button* b) {
    if (!gMenuSource) gMenuSource = new PopupMenu();
    gMenuSource->Clear(); gMenuSource->action = ActionSource;
    const int src = PaintBarSource();
    MenuItem* it = gMenuSource->Add(T("History"), ID_History, (int)IconType::clock);
    if (it && src < 0) it->green = true;
    std::vector<Palette>& ps = W3dPalettes();
    for (size_t i = 0; i < ps.size(); i++) {
        it = gMenuSource->Add(ps[i].name, ID_Palette + (int)i);
        if (!it) continue;
        if ((int)i == src) it->green = true;
        if (i == 0) it->lineUp = true;
    }
    Texture* tex = VpTexture(vp);
    TextureEditable* te = tex ? TexEditFind(tex) : NULL;
    if (te && TexEditIsIndexed(te)) {
        it = gMenuSource->Add(T("Make the texture RGBA (not indexed)"), ID_MakeRGBA); if (it) it->lineUp = true;
    } else if (src >= 0 && tex) {
        it = gMenuSource->Add(T("Make the texture indexed (this palette)"), ID_MakeIndexed); if (it) it->lineUp = true;
    }
    it = gMenuSource->Add(T("New color palette"), ID_NewPalette, (int)IconType::plus); if (it) it->lineUp = true;
    if (src < 0) gMenuSource->Add(T("Clear history"), ID_ClearHistory);
    gMenuVp = vp;
    OpenAt(gMenuSource, b);
}
// EL MENU DE UN COLOR (click derecho, o el dedo apretado un rato): copiar, pegar, duplicar y EDITAR (el selector de
// color sobre el), con sus iconos. El del historial: copiar, editar y sacarlo
static void OpenSwatchMenu(Button* b, int i) {
    if (!gMenuSwatch) gMenuSwatch = new PopupMenu();
    gMenuSwatch->Clear(); gMenuSwatch->action = ActionSwatch;
    if (PaintBarSource() < 0) {
        gMenuSwatch->Add(T("Copy"), ID_Copy, (int)IconType::copy);
        gMenuSwatch->Add(T("Edit"), ID_Edit, (int)IconType::material);
        MenuItem* it = gMenuSwatch->Add(T("Remove"), ID_HistRemove, (int)IconType::trash); if (it) it->lineUp = true;
    } else {
        gMenuSwatch->Add(T("Copy"), ID_Copy, (int)IconType::copy);
        gMenuSwatch->Add(T("Paste"), ID_Paste, (int)IconType::paste);
        gMenuSwatch->Add(T("Duplicate"), ID_Dup, (int)IconType::plus);
        gMenuSwatch->Add(T("Edit"), ID_Edit, (int)IconType::material);
        gMenuSwatch->Add(T("Use the brush color"), ID_FromBrush);
        MenuItem* it = gMenuSwatch->Add(T("Delete"), ID_Delete, (int)IconType::trash); if (it) it->lineUp = true;
    }
    gMenuSwatchIdx = i;
    gEditBtn = b;
    OpenAt(gMenuSwatch, b);
}

bool PaintBarSwatchAt(ViewportBase* vp, int mx, int my) {
    if (!vp) return false;
    for (size_t i = 0; i < vp->ToolButtons.size(); i++) {
        Button* b = vp->ToolButtons[i];
        if (b && b->visible && b->role >= PB_Swatch0 && b->role <= PB_SwatchLast && b->Contains(mx, my)) return true;
    }
    return false;
}
bool PaintBarClickAt(ViewportBase* vp, int mx, int my, bool right) {
    if (!vp) return false;
    Button* hit = NULL;
    for (int which = 0; which < 2 && !hit; which++) {   // (la barra de herramientas de abajo; por las dudas, la de arriba)
        std::vector<Button*>& bar = which == 0 ? vp->ToolButtons : vp->BarButtons;
        for (size_t i = 0; i < bar.size(); i++) {
            Button* b = bar[i];
            if (b && b->visible && b->role >= PB_Brush && b->role <= PB_StencilMix && b->Contains(mx, my)) { hit = b; break; }
        }
    }
    if (!hit) return false;
    const int role = hit->role;
    if (role >= PB_Swatch0 && role <= PB_SwatchLast) {
        const int i = role - PB_Swatch0;
        if (!right) { PaintBarPick(i); return true; }
        OpenSwatchMenu(hit, i);   // copiar / pegar / duplicar / editar / borrar (el historial: copiar / editar / sacar)
        return true;
    }
    if (right) return true;   // (el derecho sobre los otros botones: nada)
    if (role == PB_Brush) OpenBrushMenu(hit);
    else if (role == PB_Stencil) OpenStencilMenu(hit);
    else if (role == PB_StencilEdit) { StencilEditing() = !StencilEditing(); if (!StencilEditing() && StencilKeyActive()) StencilKeyConfirm(); }
    else if (role == PB_StencilMix) OpenMixMenu(hit);
    else if (role == PB_Texel) BrushTexelPreview() = !BrushTexelPreview();
    else if (role == PB_Source) OpenSourceMenu(vp, hit);
    else if (role == PB_Add) PaintPaletteAdd(BrushGet().color);
    g_redraw = true;
    return true;
}

bool PaintBarOpenMenu(ViewportBase* vp, int role) {
    if (!vp) return false;
    Button* b = BarRoleBtn(vp->ToolButtons, role);
    if (!b || !b->visible) return false;
    if (role == PB_Brush) OpenBrushMenu(b);
    else if (role == PB_Stencil) OpenStencilMenu(b);
    else if (role == PB_StencilMix) OpenMixMenu(b);
    else if (role == PB_Source) OpenSourceMenu(vp, b);
    else return false;
    g_redraw = true;
    return OpenMenu != NULL;
}
int PaintPreviewsLoaded() {
    int n = 0;
    for (std::map<std::string, BrushPrev>::iterator it = gBrushPrev.begin(); it != gBrushPrev.end(); ++it) if (it->second.tex) n++;
    return n;
}
