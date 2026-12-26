// ============================================================================
//  PaintBar.cpp - la barra de pintura (ver PaintBar.h)
// ============================================================================
#include "ViewPorts/TextureSourceMenu.h"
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
#include "io/W3dWeb.h"
#include "PopUp/FalloffEditor.h"
#include "PopUp/FileBrowser.h"
#include "PopUp/NamePopup.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Notifications.h"
#include <algorithm>
#include <map>
#if defined(W3D_SYMBIAN)
extern bool W3dSymbianEnsureDirectory(const char*);
#elif defined(_WIN32)
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include <math.h>
#include "objects/Textures.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>

bool PaintBarKeypadShortcut(ViewportBase* vp, int key) {
    int role;
    switch (key) {
        case '7': role = PB_Brush; break;
        case '8': role = TBR_ColorBrush; break;
        case '9': role = PB_Stencil; break;
        default: return false;
    }
    vp->ToolbarUpdate();
    vp->ToolbarActionRole(role);
    return true;
}

void PaintBarResizeBrush(int steps) {
    if (BrushActive().kind == BrushKindPixel) {
        BrushPixelSize() = (std::max)(1, (std::min)(64, BrushPixelSize() + steps));
    } else {
        float radius = BrushGet().radiusPx + steps * 2.0f * GlobalScale;
        BrushGet().radiusPx = (std::max)(0.0f, (std::min)(4000.0f, radius));
    }
    g_redraw = true;
}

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
    Button* b = new Button(""); b->role = PB_Brush; b->dropdown = true; b->square = true; b->separator = true;
        b->help = "Brush"; b->visible = false; bar.push_back(b);
    b = new Button("", (int)IconType::pivotCursor); b->role = PB_CloneOrigin; b->square = true;
        b->visible = false; b->help = "Set clone origin"; bar.push_back(b);
    b = new Button(""); b->role = PB_Falloff; b->dropdown = true; b->caretMenu = true;
        b->visible = false; b->help = "Falloff"; bar.push_back(b);
    b = new Button("", (int)IconType::modifier); b->role = PB_BrushEditor; b->square = true;
        b->visible = false; b->help = "Edit brush"; bar.push_back(b);
    b = new Button("Texel"); b->role = PB_Texel; b->visible = false;
        b->help = "Texel view: the exact texel the brush will paint"; bar.push_back(b);
    // EL STENCIL: el selector (una cuadricula con las texturas), el tilde de moverlo y su mezcla
    b = new Button(""); b->role = PB_Stencil; b->dropdown = true; b->caretMenu = true; b->icon = (int)IconType::texture;
        b->visible = false; b->help = "Stencil: an image the brush paints through"; bar.push_back(b);
    b = new Button("", (int)IconType::texture); b->role = PB_Stamp; b->dropdown = true; b->caretMenu = true;
        b->visible = false; b->help = "Brush texture"; bar.push_back(b);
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
    return PaintBarBlendOn(vp) && BrushActive().kind == BrushKindPixel;
}

bool PaintBarBlendOn(const ViewportBase* vp) {
    if (!vp) return false;
    if (vp->ViewportKind() == 4) return ((const UVEditor*)vp)->uvMode == UVModeTexture;
    return vp->ViewportKind() == 1 && InteractionMode == TexturePaint;
}
static Texture* VpTexture(ViewportBase* vp) {
    if (vp && vp->ViewportKind() == 4) {
        Mesh* m = (ActiveObj && ActiveObj->getType() == ObjectType::mesh) ? (Mesh*)ActiveObj : NULL;
        return static_cast<UVEditor*>(vp)->EditTexture(m);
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
    if (Button* b = BarRoleBtn(bar, PB_Brush)) { b->visible = visible; b->help = bp.name; }
    if (Button* b = BarRoleBtn(bar, PB_Falloff)) {
        b->visible = visible && BrushHasFalloff();
        if (b->visible) {
            const int type = BrushPaintFalloff().type;
            b->icon = IconIndex(W3dFalloffIcon(type));
            b->text = T(W3dFalloffName(type));
        }
    }
    if (Button* b = BarRoleBtn(bar, PB_BrushEditor)) b->visible = visible;
    if (Button* b = BarRoleBtn(bar, PB_Stamp)) {
        b->visible = visible && BrushHasStamp();
        b->text = bp.stamp.mask.empty() ? std::string(T("No texture")) : bp.stamp.name;
    }
    if (Button* b = BarRoleBtn(bar, PB_CloneOrigin)) {
        b->visible = visible && bp.kind == BrushKindClone;
        const bool active = BrushCloneSourceMode();
        b->tint = active ? green : NULL; b->textColor = active ? acc : NULL;
    }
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
// EL MENU DE LOS PINCELES en el mouse: el click derecho en Pintura de Textura (3D) y en el editor UV pintando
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
void PaintBarDrawBrushPreview(const Button& button) {
    int width = 0, height = 0;
    const unsigned int tex = PaintPreviewBrush(BrushActiveIndex(), &width, &height);
    if (!tex || width <= 0 || height <= 0) return;
    const int size = (std::min)(button.width, button.height) - gapGS;
    if (size <= 0) return;
    const int longest = (std::max)(width, height);
    const int w = (std::max)(1, width * size / longest);
    const int h = (std::max)(1, height * size / longest);
    const GLshort x0 = (GLshort)((button.width - w) / 2), y0 = (GLshort)((button.height - h) / 2);
    const GLshort x1 = (GLshort)(x0 + w), y1 = (GLshort)(y0 + h);
    const GLshort vertices[8] = { x0, y0, x1, y0, x0, y1, x1, y1 };
    const GLfloat uv[8] = { 0, 0, 1, 0, 0, 1, 1, 1 };
    w3dEngine::BindTexture(tex);
    w3dEngine::Color4f(1, 1, 1, 1);
    W3dDrawStrip4(vertices, uv);
    w3dEngine::BindTexture(Textures[0]->iID);
}
static void PreviewsRelease() {
    for (std::map<std::string, BrushPrev>::iterator it = gBrushPrev.begin(); it != gBrushPrev.end(); ++it)
        if (it->second.tex) w3dEngine::DeleteTexture(it->second.tex);
    gBrushPrev.clear();
}
// SE SUELTAN SOLO CON POCA MEMORIA: son unas decenas de miniaturas de 64x64. Con poca, se sueltan un rato despues de que la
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
        sub->Clear(); sub->action = ActionBrush; sub->title = groups[g] == "My brushes" ? std::string(T("My brushes")) : groups[g];
        sub->gridCols = 6; sub->gridCell = 40 * GlobalScale;
        bool hasActive = false; int first = -1;
        for (size_t i = 0; i < ps.size(); i++) if (ps[i].group == groups[g]) {
            if (first < 0) first = (int)i;
            MenuItem* it = sub->Add(ps[i].name, ID_Brush + (int)i);
            if (it && (int)i == active) { it->green = true; hasActive = true; }
        }
        MenuItem* it = gMenuBrush->Add(sub->title, -1, -1, sub);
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
static void PickStencilTexture(const std::string& path) { StencilSet(TextureFind(path)); }
static void ActionStencil(int id) {
    if (OpenTextureSource(id, PickStencilTexture)) return;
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
    AddTextureSources(m, ID_StencilLoad, "Load Image...");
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
        gMenuSwatch->Add(T("Duplicate"), ID_Dup, (int)IconType::copy);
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

static PopupMenu* gBrushBlendMenu = NULL;
static PopupMenu* gBrushStampMenu = NULL;
static PopupMenu* gBrushSettingsMenu = NULL;

static void SetBrushBlend(int id) {
    if (id >= 0 && id < BrushBlendCount) BrushEditActive().blend = id;
    g_redraw = true;
}

void PaintBarBlendMenuAt(int x, int y, int height) {
    if (!gBrushBlendMenu) gBrushBlendMenu = new PopupMenu();
    gBrushBlendMenu->Clear();
    gBrushBlendMenu->title = T("Blend");
    gBrushBlendMenu->action = SetBrushBlend;
    for (int i = 0; i < BrushBlendCount; ++i) {
        MenuItem* item = gBrushBlendMenu->Add(T(BrushBlendName(i)), i);
        if (item) item->green = i == BrushActive().blend;
    }
    Button anchor("");
    anchor.sx = x; anchor.sy = y; anchor.height = height;
    OpenAt(gBrushBlendMenu, &anchor);
}

static void OpenBrushStampMenu(Button* anchor);
static void OpenBrushSettings(Button* anchor);
static void ImportBrush(const std::string& path);
static void SaveBrush(const std::string& name);
static void ExportBrush(const std::string& path);
static void LoadBrushStamp(const std::string& path);

class BrushEditorPopup : public PopUpBase {
public:
    enum Control { Dab, Stroke, Settings, Curve, Stamp, Blend, Save, Import, Export, Done, Count };
    BrushEditorPopup() : PopUpBase(T("Edit brush")), focus(0), preview(0), stroke(false), dirty(true) {
        const char* labels[] = { "Single dab", "Pressure stroke", "Brush settings", "Falloff", "Brush texture",
                                  "Blend", "Save brush", "Import brush...", "Export brush...", "Done" };
        for (int i = 0; i < Count; ++i) buttons.push_back(new Button(T(labels[i]), -1, false));
    }
    ~BrushEditorPopup() {
        if (preview) w3dEngine::DeleteTexture(preview);
        for (int i = 0; i < Count; ++i) delete buttons[i];
    }
    bool MenuOnTop() const W3D_OVERRIDE { return true; }
    void Open() {
        if (OpenMenu && OpenMenu->open) OpenMenu->Close();
        if (PopUpActive && PopUpActive != this) PopUpActive->Close();
        PopUpActive = this;
        if (!Available(focus)) focus = Dab;
        Changed();
    }
    void Close() W3D_OVERRIDE {
        if (preview) w3dEngine::DeleteTexture(preview);
        preview = 0;
        PopUpBase::Close();
        g_redraw = true;
    }
    void Changed() { dirty = true; g_redraw = true; }
    bool Serializable() const { return BrushHasStamp(); }
    bool StrokePreview() const { return stroke; }

    void Render() W3D_OVERRIDE {
        const int width = (std::min)(MenuScreenW, 228 * GlobalScale);
        const int row = UIButtonHeight();
        const int previewH = (std::max)(16, (std::min)(width / 2, MenuScreenH - row * 6 - gapGS * 8));
        const int height = row * 6 + gapGS * 8 + previewH;
        x = (MenuScreenW - width) / 2;
        y = (std::max)(0, (MenuScreenH - height) / 2);
        popUpWindow->Resize(width, height);

        if (dirty) {
            std::vector<unsigned char> pixels;
            BrushPreviewPixels(pixels, 128, 64, stroke);
            if (preview) w3dEngine::DeleteTexture(preview);
            preview = w3dEngine::UploadRGBA(&pixels[0], 128, 64, true, false);
            dirty = false;
        }
        initView();
        w3dEngine::BindTexture(Textures[0]->iID);
        SetColorID(ColorID::gray, 1);
        popUpWindow->Render(false);
        SetColorID(ColorID::accent, 1);
        popUpWindow->RenderBorder(false);
        w3dEngine::PushMatrix();
        w3dEngine::Translatef((GLfloat)gapGS, (GLfloat)gapGS, 0);
        SetColorID(ColorID::white, 1);
        const BrushPreset& brush = BrushActive();
        const std::string title = brush.group == "Whisk3D" ? std::string(T(brush.name.c_str())) : brush.name;
        RenderBitmapText(title, textAlign::center, width - 2 * gapGS);
        w3dEngine::PopMatrix();

        const short top = (short)(row + gapGS);
        const short bottom = (short)(top + previewH);
        GLshort vertices[] = { (short)gapGS, top, (short)(width-gapGS), top,
                               (short)gapGS, bottom, (short)(width-gapGS), bottom };
        const GLfloat uv[] = { 0, 0, 1, 0, 0, 1, 1, 1 };
        if (preview) {
            w3dEngine::BindTexture(preview);
            w3dEngine::Color4f(1, 1, 1, 1);
            W3dDrawStrip4(vertices, uv);
            w3dEngine::BindTexture(Textures[0]->iID);
        }
        const int cell = (width - 3 * gapGS) / 2;
        int visibleIndex = 0;
        for (int i = 0; i < Count; ++i) {
            Button* button = buttons[i];
            button->visible = Available(i);
            if (!button->visible) continue;
            button->focusMenu = focus == i;
            const int bx = gapGS + (visibleIndex % 2) * (cell + gapGS);
            const int by = bottom + gapGS + (visibleIndex / 2) * (row + gapGS);
            button->Resize(cell);
            button->sx = x + bx; button->sy = y + by;
            button->textColor = (i == Stroke && stroke) || (i == Dab && !stroke) ? Accent() : NULL;
            button->caretMenu = i == Stamp || i == Blend || i == Settings;
            w3dEngine::PushMatrix();
            w3dEngine::Translatef((GLfloat)bx, (GLfloat)by, 0);
            button->Render();
            w3dEngine::PopMatrix();
            ++visibleIndex;
        }
        endView();
    }

    bool Click(int mx, int my) W3D_OVERRIDE {
        if (!Contains(mx, my)) return false;
        for (int i = 0; i < Count; ++i) {
            if (Available(i) && buttons[i]->Contains(mx, my)) { focus = i; Activate(); break; }
        }
        return true;
    }
    bool Key(int key) W3D_OVERRIDE {
        if (key == LayoutKey::Cancel) Close();
        else if (key == LayoutKey::Enter) Activate();
        else if (key == LayoutKey::Up || key == LayoutKey::Left ||
                 key == LayoutKey::Down || key == LayoutKey::Right) {
            const int step = key == LayoutKey::Up || key == LayoutKey::Left ? -1 : 1;
            do { focus = (focus + Count + step) % Count; } while (!Available(focus));
            g_redraw = true;
        }
        return true;
    }

private:
    std::vector<Button*> buttons;
    int focus;
    unsigned preview;
    bool stroke, dirty;

    bool Available(int i) const {
        if (i == Curve) return BrushHasFalloff();
        if (i == Stamp || i == Save || i == Export) return Serializable();
        return true;
    }
    void Activate() {
        Button* button = buttons[focus];
        if (focus == Dab || focus == Stroke) { stroke = focus == Stroke; Changed(); }
        else if (focus == Settings) OpenBrushSettings(button);
        else if (focus == Curve) {
            Changed();
            FalloffEditorOpen(&BrushPaintFalloff(), x, y, this);
        } else if (focus == Stamp) OpenBrushStampMenu(button);
        else if (focus == Blend) PaintBarBlendMenuAt(button->sx, button->sy, button->height);
        else if (focus == Save) OpenNamePopup(T("Save brush"), T("Save"), BrushActive().name, SaveBrush);
        else if (focus == Import) OpenFileBrowser(T("Import brush..."), T("Import"), ".myb", ImportBrush);
        else if (focus == Export) OpenFileBrowserSaveAs(T("Export brush..."), T("Export"), ".myb",
                                                       BrushActive().name, "", ExportBrush);
        else if (focus == Done) Close();
    }
};

static BrushEditorPopup* gBrushEditor = NULL;
static void OpenBrushEditor() {
    if (!gBrushEditor) gBrushEditor = new BrushEditorPopup();
    gBrushEditor->Open();
}

static float gBrushPixelSize = 1;

static void BrushSettingsChanged(int id) {
    if (id == 2) BrushPixelSize() = (int)(gBrushPixelSize + 0.5f);
    BrushRefreshSettings(BrushEditActive());
    if (gBrushEditor) gBrushEditor->Changed();
}

static void OpenBrushSettings(Button* anchor) {
    if (!gBrushSettingsMenu) gBrushSettingsMenu = new PopupMenu();
    PopupMenu* menu = gBrushSettingsMenu;
    menu->Clear();
    menu->title = T("Brush settings");
    menu->action = BrushSettingsChanged;
    BrushPreset& preset = BrushEditActive();
    menu->AddFloat(T("Radius"), 0, &BrushGet().radiusPx, 0, 256);
    menu->AddFloat(T("Value"), 1, &BrushGet().force, 0, 1);
    if (preset.kind == BrushKindMyPaint) {
        struct Setting { int id; const char* label; float min, max; };
        const Setting editable[] = {
            { BS_Opaque, "Opacity", 0, 2 }, { BS_Hardness, "Hardness", 0, 1 },
            { BS_AntiAliasing, "Anti-aliasing", 0, 5 }, { BS_DabsPerActualRadius, "Dab density", 0, 12 },
            { BS_DabsPerSecond, "Dabs per second", 0, 80 }, { BS_OffsetByRandom, "Scatter", 0, 3 },
            { BS_RadiusByRandom, "Radius variation", 0, 1 }, { BS_SlowTracking, "Slow tracking", 0, 10 },
            { BS_EllipticalDabRatio, "Aspect ratio", 1, 10 }, { BS_EllipticalDabAngle, "Angle", 0, 180 },
            { BS_Smudge, "Smudge", 0, 1 }, { BS_SmudgeLength, "Smudge length", 0, 1 },
            { BS_Eraser, "Eraser", 0, 1 }, { BS_LockAlpha, "Lock alpha", 0, 1 },
            { BS_PressureGainLog, "Pressure gain", -1.8f, 1.8f }
        };
        for (size_t i = 0; i < sizeof(editable) / sizeof(editable[0]); ++i) {
            const Setting& set = editable[i];
            menu->AddFloat(T(set.label), 10 + set.id, &preset.base[set.id], set.min, set.max);
        }
    }
    OpenAt(menu, anchor);
}

static void SetBrushStamp(const std::string& name, const unsigned char* rgba, int w, int h) {
    BrushStamp stamp;
    stamp.name = name;
    stamp.width = (std::min)(w, 64);
    stamp.height = (std::min)(h, 64);
    bool hasAlpha = false;
    for (int y = 0; y < stamp.height && !hasAlpha; ++y) for (int x = 0; x < stamp.width; ++x) {
        const size_t i = ((size_t)(y*h/stamp.height)*w+x*w/stamp.width)*4;
        if (rgba[i+3] != 255) { hasAlpha = true; break; }
    }
    for (int y = 0; y < stamp.height; ++y) for (int x = 0; x < stamp.width; ++x) {
        const size_t i = ((size_t)(y*h/stamp.height)*w+x*w/stamp.width)*4;
        stamp.mask.push_back(hasAlpha ? rgba[i+3] : (unsigned char)(255 - (rgba[i]*54 + rgba[i+1]*183 + rgba[i+2]*19)/256));
    }
    BrushEditActive().stamp = stamp;
    if (gBrushEditor) gBrushEditor->Changed();
    g_redraw = true;
}

static bool gBrushStampFromEditor = false;
static void LoadBrushStamp(const std::string& path) {
    unsigned char* rgba = NULL;
    int w = 0, h = 0;
    if (w3dEngine::DecodeThumbnail(path.c_str(), 64, &rgba, &w, &h) && rgba && w > 0 && h > 0)
        SetBrushStamp(BaseName(path), rgba, w, h);
    else Notify(T("Could not read brush texture"), true);
    if (rgba) w3dEngine::FreeImage(rgba);
    if (gBrushStampFromEditor) OpenBrushEditor();
}

static void BrushTextureCreated(const std::string& path) {
    Texture* texture = TextureFind(path);
    TexPixels pixels;
    if (texture && TexEditPixels(texture, pixels))
        SetBrushStamp(BaseName(path), pixels.px, pixels.w, pixels.h);
    if (gBrushStampFromEditor) OpenBrushEditor();
}
static void ChooseBrushStamp(int id) {
    if (OpenTextureSource(id, BrushTextureCreated)) return;
    if (id == 0) BrushEditActive().stamp = BrushStamp();
    else if (id == 1) {
        OpenFileBrowser(T("Brush texture"), T("Open"), ".png .jpg .jpeg .bmp .tga", LoadBrushStamp);
    } else {
        const size_t i = (size_t)TexturesBase() + (size_t)(id - 2);
        if (i < Textures.size() && Textures[i]) {
            Texture* texture = Textures[i];
            TexPixels pixels;
            if (TexEditPixels(texture, pixels)) SetBrushStamp(BaseName(texture->path), pixels.px, pixels.w, pixels.h);
            else Notify(T("Could not read brush texture"), true);
        }
    }
    if (gBrushEditor) gBrushEditor->Changed();
    g_redraw = true;
}

static void OpenBrushStampMenu(Button* anchor) {
    if (!gBrushStampMenu) gBrushStampMenu = new PopupMenu();
    gBrushStampFromEditor = gBrushEditor && PopUpActive == gBrushEditor;
    PopupMenu* menu = gBrushStampMenu;
    menu->Clear();
    menu->title = T("Brush texture");
    menu->action = ChooseBrushStamp;
    MenuItem* empty = menu->Add(T("No texture"), 0, (int)IconType::close);
    if (empty) empty->green = BrushActive().stamp.mask.empty();
    AddTextureSources(menu, 1, "Load Image...");
    for (size_t i = (size_t)TexturesBase(); i < Textures.size(); ++i) {
        Texture* t = Textures[i];
        if (!t || t->path.empty()) continue;
        menu->Add(BaseName(t->path), 2 + (int)(i - (size_t)TexturesBase()), (int)IconType::texture);
    }
    OpenAt(menu, anchor);
}

static std::string UserBrushPath(const std::string& name) {
    const std::string dir = BrushLibraryPath();
#if defined(W3D_SYMBIAN)
    W3dSymbianEnsureDirectory(dir.c_str());
#elif defined(_WIN32)
    _mkdir(dir.c_str());
#else
    mkdir(dir.c_str(), 0755);
#endif
    if (!w3dFileSystem::IsDir(dir)) return "";
    std::string safe = name;
    for (size_t i = 0; i < safe.size(); ++i) {
        if ((unsigned char)safe[i] < 32 || (unsigned char)safe[i] >= 127 || strchr("<>:\"/\\|?*", safe[i])) safe[i] = '_';
    }
    // A collision creates another preset and leaves the library copy intact.
    std::string path = w3dFileSystem::JoinPath(dir, safe + ".myb");
    for (int i = 2; w3dFileSystem::FileExists(path); ++i) {
        char suffix[24];
        snprintf(suffix, sizeof(suffix), " (%d).myb", i);
        path = w3dFileSystem::JoinPath(dir, safe + suffix);
    }
    return path;
}

static std::string BrushPreviewPath(const std::string& path) {
    return path.substr(0, path.size()-4) + "_prev.png";
}

static bool WriteBrushPreview(const std::string& path) {
    std::vector<unsigned char> preview, square(128*128*4, 255);
    BrushPreviewPixels(preview, 128, 64, gBrushEditor && gBrushEditor->StrokePreview());
    std::copy(preview.begin(), preview.end(), square.begin() + 128*32*4);
    return w3dEngine::SavePNG(path.c_str(), &square[0], 128, 128, false);
}

static bool WriteBrushFile(const std::string& path, const std::string& json) {
    if (path.empty()) return false;
    const std::string tmp = path + ".tmp";
    const std::string preview = BrushPreviewPath(path);
    const std::string previewTmp = preview + ".tmp";
    const std::string oldPreview = preview + ".w3d-backup";
    const bool hadPreview = w3dFileSystem::FileExists(preview);
    bool movedPreview = false, installedPreview = false, ok = false;
    if (w3dFileSystem::WriteTextFile(tmp, json) && WriteBrushPreview(previewTmp)) {
        if (hadPreview && !w3dFileSystem::FileExists(oldPreview))
            movedPreview = rename(preview.c_str(), oldPreview.c_str()) == 0;
        if (!hadPreview || movedPreview) {
            installedPreview = rename(previewTmp.c_str(), preview.c_str()) == 0;
            if (installedPreview) ok = w3dFileSystem::ReplaceFile(tmp, path);
        }
    }
    if (ok) {
        if (movedPreview) remove(oldPreview.c_str());
    } else {
        if (installedPreview) remove(preview.c_str());
        if (movedPreview) rename(oldPreview.c_str(), preview.c_str());
        remove(tmp.c_str());
        remove(previewTmp.c_str());
    }
    return ok;
}

static void SaveBrush(const std::string& name) {
    const std::string path = UserBrushPath(name);
    const std::string json = BrushWriteMyb(BrushActive(), name, BrushGet().radiusPx, BrushGet().force);
    const int index = WriteBrushFile(path, json) ? BrushAddUserPreset(path) : -1;
    if (index < 0) Notify(T("Could not save brush"), true);
    else {
        BrushSetActive(index);
        Notify(T("Brush saved"), false);
    }
    OpenBrushEditor();
}

static void ExportBrush(const std::string& path) {
    const std::string leaf = BaseName(path);
    const std::string json = BrushWriteMyb(BrushActive(), leaf.substr(0, leaf.size()-4),
                                          BrushGet().radiusPx, BrushGet().force);
    const bool ok = WriteBrushFile(path, json);
    if (ok) {
        W3dDownloadIfWeb(path);
        W3dDownloadIfWeb(BrushPreviewPath(path));
    }
    Notify(T(ok ? "Brush exported" : "Could not save brush"), !ok);
    OpenBrushEditor();
}

static void ImportBrush(const std::string& path) {
    bool read = false;
    const std::string json = w3dFileSystem::ReadTextFile(path, &read);
    BrushPreset preset;
    if (!read || !BrushParseMyb(json.c_str(), json.size(), preset)) {
        Notify(T("Could not read MyPaint brush"), true);
        OpenBrushEditor();
        return;
    }
    const std::string leaf = BaseName(path);
    const std::string dest = UserBrushPath(leaf.substr(0, leaf.size()-4));
    if (dest.empty() || !w3dFileSystem::WriteTextFile(dest, json)) Notify(T("Could not save brush"), true);
    else {
        unsigned char* rgba = NULL;
        int w = 0, h = 0;
        const bool hasPreview = w3dEngine::DecodeThumbnail(BrushPreviewPath(path).c_str(), 128, &rgba, &w, &h) && rgba;
        if (hasPreview) w3dEngine::SavePNG(BrushPreviewPath(dest).c_str(), rgba, w, h, false);
        if (rgba) w3dEngine::FreeImage(rgba);
        const int index = BrushAddUserPreset(dest);
        if (index >= 0) {
            BrushSetActive(index);
            if (!hasPreview && WriteBrushPreview(BrushPreviewPath(dest))) BrushAddUserPreset(dest);
            Notify(T("Brush imported"), false);
        } else Notify(T("Could not read MyPaint brush"), true);
    }
    OpenBrushEditor();
}

static void PaintBarActivateButton(ViewportBase* vp, Button* b) {
    const int role = b->role;
    if (role >= PB_Swatch0 && role <= PB_SwatchLast) PaintBarPick(role - PB_Swatch0);
    else if (role == PB_Brush) OpenBrushMenu(b);
    else if (role == PB_Falloff) FalloffEditorOpen(&BrushPaintFalloff(), b->sx, b->sy);
    else if (role == PB_Stamp) OpenBrushStampMenu(b);
    else if (role == PB_BrushEditor) OpenBrushEditor();
    else if (role == PB_Stencil) OpenStencilMenu(b);
    else if (role == PB_StencilEdit) { StencilEditing() = !StencilEditing(); if (!StencilEditing() && StencilKeyActive()) StencilKeyConfirm(); }
    else if (role == PB_StencilMix) OpenMixMenu(b);
    else if (role == PB_Texel) BrushTexelPreview() = !BrushTexelPreview();
    else if (role == PB_CloneOrigin) {
        const bool enabled = !BrushCloneSourceMode();
        BrushCloneSetSourceMode(enabled);
        if (enabled) {
            if (vp->ViewportKind() == 4) static_cast<UVEditor*>(vp)->uvTextureNavigation = false;
            else if (vp->ViewportKind() == 1) {
                extern bool g_viewEditMode;
                g_viewEditMode = false;
            }
        }
    }
    else if (role == PB_Source) OpenSourceMenu(vp, b);
    else if (role == PB_Add) PaintPaletteAdd(BrushGet().color);
    g_redraw = true;
}

bool PaintBarActivate(ViewportBase* vp, int role) {
    if (role < PB_Brush || role > PB_CloneOrigin) return false;
    Button* b = BarRoleBtn(vp->ToolButtons, role);
    if (!b || !b->visible) return false;
    PaintBarActivateButton(vp, b);
    return true;
}

bool PaintBarClickAt(ViewportBase* vp, int mx, int my, bool right) {
    if (!vp) return false;
    Button* hit = NULL;
    for (int which = 0; which < 2 && !hit; which++) {   // (la barra de herramientas de abajo; por las dudas, la de arriba)
        std::vector<Button*>& bar = which == 0 ? vp->ToolButtons : vp->BarButtons;
        for (size_t i = 0; i < bar.size(); i++) {
            Button* b = bar[i];
            if (b && b->visible && b->role >= PB_Brush && b->role <= PB_CloneOrigin && b->Contains(mx, my)) { hit = b; break; }
        }
    }
    if (!hit) return false;
    if (!right) PaintBarActivateButton(vp, hit);
    else if (hit->role >= PB_Swatch0 && hit->role <= PB_SwatchLast)
        OpenSwatchMenu(hit, hit->role - PB_Swatch0);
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
    else if (role == PB_Stamp) OpenBrushStampMenu(b);
    else return false;
    g_redraw = true;
    return OpenMenu != NULL;
}
int PaintPreviewsLoaded() {
    int n = 0;
    for (std::map<std::string, BrushPrev>::iterator it = gBrushPrev.begin(); it != gBrushPrev.end(); ++it) if (it->second.tex) n++;
    return n;
}
