// ============================================================================
//  EditedTexture.cpp - texturas editables en memoria (ver EditedTexture.h).
// ============================================================================
#include "io/W3dWeb.h"   // navegador: guardar = descargar
#include "io/EditedTexture.h"
#include "io/TextureModifiers.h"
#include "io/W3dContainer.h"      // contenedor montado / entradas / externas
#include "objects/Textures.h"
#include "edit/W3dFalloff.h"
#include "w3dTexture.h"            // UploadRGBA / UpdateRGBA / DecodeImage / EncodePNG(RGBA)
#include "w3dGraphics.h"           // TexHasMips
#include "w3dFilesystem.h"
#include "ui/ViewPorts/UVEditor.h" // el UV editor la sigue mostrando aunque cambie de ruta (override por ruta)
#include "edit/ModeMemory.h"     // sus pixeles se sueltan al dejar de pintar
#include "base/W3dInteractionState.h" // TexturePaint
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <limits.h>
#include <algorithm>   // swap_ranges (el deshacer por baldosas)
#include "edit/BrushEngine.h"      // los dabs del motor de pinceles
#include "W3dPalettes.h"           // las TEXTURAS INDEXADAS: las paletas del proyecto
#include "undo/Undo.h"             // indexar / cambiar de paleta: un paso de Ctrl+Z
#include "io/w3dCompress.h"

static std::vector<TextureEditable*> g_tex;

void TexEditDropRawPreview(TextureEditable* te) {
    if (!te || !te->rawPreview) return;
    w3dEngine::DrawPending();
    w3dEngine::DeleteTexture(te->rawPreview);
    te->rawPreview = 0;
}
TextureEditable::~TextureEditable() { TexEditDropRawPreview(this); }

unsigned TexEditRawPreview(Texture* t) {
    if (!t || !TexModsActive(t->path)) return t ? t->iID : 0;
    TextureEditable* te = TexEditGet(t);
    if (!te || te->rgba.empty()) return 0;
    if (!te->rawPreview)
        te->rawPreview = w3dEngine::UploadRGBA(&te->rgba[0], te->w, te->h, true, false);
    return te->rawPreview;
}

static bool TextureLive(const Texture* t) {
    for (size_t i = 0; i < Textures.size(); i++) if (Textures[i] == t) return true;
    return false;
}
TextureEditable* TexEditFind(Texture* t) {
    if (!t) return NULL;
    for (size_t i = 0; i < g_tex.size(); i++) {
        if (g_tex[i]->tex != t) continue;
        if (!TextureLive(t)) { delete g_tex[i]; g_tex.erase(g_tex.begin() + (long)i); return NULL; }   // la textura se libero
        return g_tex[i];
    }
    return NULL;
}
TextureEditable* TexEditGet(Texture* t) {
    TextureEditable* te = TexEditFind(t);
    if (te) return te;
    // (una textura que ya no esta: la pide un paso del Ctrl+Z de una que se pinto, solto sus pixeles y despues se libero)
    if (!t || !TextureLive(t) || !t->iID || t->path.empty()) return NULL;
    unsigned char* px = NULL; int w = 0, h = 0;
    if (!w3dEngine::DecodeImage(t->path.c_str(), &px, &w, &h) || !px || w <= 0 || h <= 0) return NULL;
    te = new TextureEditable();
    te->tex = t; te->w = w; te->h = h;
    // la que se PINTA no se descarga en la sesion (sus pixeles editados viven aca hasta guardar): una referencia mas,
    // aunque el streaming duerma el material que la usaba (Textures.h: las ranuras son las duenas). La suelta el
    // cierre del proyecto, que libera todas
    TextureRetain(t);
    te->rgba.assign(px, px + (size_t)w * h * 4);
    w3dEngine::FreeImage(px);
    te->alpha = false;
    for (size_t i = 3; i < te->rgba.size(); i += 4) if (te->rgba[i] != 255) { te->alpha = true; break; }
    { extern bool TexEditLoadIndexedPNG(TextureEditable* te); TexEditLoadIndexedPNG(te); }
    g_tex.push_back(te);
    return te;
}
TextureEditable* TexEditGetPinned(Texture* t) {
    TextureEditable* te = TexEditGet(t);
    if (te) te->pinnedRT = true;
    return te;
}
static bool PathInUse(const std::string& p) {
    if (W3dContainerExists(p)) return true;
    for (size_t i = 0; i < Textures.size(); i++) if (Textures[i] && Textures[i]->path == p) return true;
    return TextureFind(p) != NULL;
}
static std::string InternalFreeName(const std::string& name) {
    const std::string base = "textures/" + W3dSlugEntry(name);
    std::string path = base + ".png";
    for (int k = 2; PathInUse(path) && k < 10000; k++) { char b[16]; sprintf(b, "_%d", k); path = base + b + ".png"; }
    return path;
}
Texture* TexEditCreate(const std::string& name, const std::vector<unsigned char>& rgba, int w, int h, bool alpha) {
    if (w <= 0 || h <= 0 || rgba.size() < (size_t)w * h * 4) return NULL;
#ifdef W3D_SYMBIAN
    // Camera textures can have any aspect. Keep the saved dimensions even when the GPU needs POT storage.
    const unsigned int id = w3dEngine::UploadRGBA(&rgba[0], w, h, true, true, true);
#else
    const unsigned int id = w3dEngine::UploadRGBA(&rgba[0], w, h, true, true);
#endif
    if (!id) return NULL;
    Texture* t = new Texture(InternalFreeName(name));
    t->iID = id; t->width = w; t->height = h; t->withMipmaps = w3dEngine::TexHasMips(id);
    TextureRegister(t->path, t);
    TextureEditable* te = new TextureEditable();
    te->tex = t; te->w = w; te->h = h; te->alpha = alpha; te->rgba = rgba;
    te->modified = true; te->inMemory = true;
    g_tex.push_back(te);
    return t;
}
static void UploadEditRect(TextureEditable* te, unsigned id, int x0, int y0, int x1, int y1, bool mips) {
    const int rw = x1 - x0, rh = y1 - y0;
#ifdef W3D_SYMBIAN
    int gpuW, gpuH;
    if (w3dEngine::TextureSize(id, gpuW, gpuH) && (gpuW != te->w || gpuH != te->h)) {
        // Match UploadRGBA's nearest-neighbor mapping in the portion touched by the brush.
        const int left = (x0 * gpuW + te->w - 1) / te->w, right = (x1 * gpuW + te->w - 1) / te->w;
        const int top = (y0 * gpuH + te->h - 1) / te->h, bottom = (y1 * gpuH + te->h - 1) / te->h;
        if (left >= right || top >= bottom) return;
        const int width = right - left, height = bottom - top;
        std::vector<unsigned char> scaled((size_t)width * height * 4);
        for (int y = top; y < bottom; ++y) for (int x = left; x < right; ++x) {
            const size_t source = ((size_t)(y * te->h / gpuH) * te->w + x * te->w / gpuW) * 4;
            const size_t dest = ((size_t)(y - top) * width + x - left) * 4;
            memcpy(&scaled[dest], &te->rgba[source], 4);
        }
        w3dEngine::UpdateRGBA(id, left, top, width, height, &scaled[0], mips);
        return;
    }
#endif
    if (rw == te->w && rh == te->h) { w3dEngine::UpdateRGBA(id, 0, 0, te->w, te->h, &te->rgba[0], mips); return; }
    std::vector<unsigned char> tmp((size_t)rw * rh * 4);
    for (int y = 0; y < rh; y++) memcpy(&tmp[(size_t)y * rw * 4], &te->rgba[((size_t)(y0 + y) * te->w + x0) * 4], (size_t)rw * 4);
    w3dEngine::UpdateRGBA(id, x0, y0, rw, rh, &tmp[0], mips);
}
void TexEditUpload(TextureEditable* te, int x0, int y0, int x1, int y1, bool stroke) {
    if (!te || !te->tex || !te->tex->iID) return;
    te->tex->psxImageId = 0;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > te->w) x1 = te->w; if (y1 > te->h) y1 = te->h;
    if (x1 <= x0 || y1 <= y0) return;
    if (te->rawPreview) UploadEditRect(te, te->rawPreview, x0, y0, x1, y1, false);
    if (stroke) te->mipsPending = true;
    else TexModsSourceChanged(te->tex->path);
    if (!TexModsUpdatePaint(te->tex, &te->rgba[0], te->w, te->h, stroke))
        UploadEditRect(te, te->tex->iID, x0, y0, x1, y1, !stroke);
}
void TexEditEndStroke(TextureEditable* te) {
    if (!te || !te->mipsPending || !te->tex || !te->tex->iID || te->rgba.empty()) return;
    te->mipsPending = false;
    TexModsSourceChanged(te->tex->path);
    if (TexModsActive(te->tex->path)) {
        TexModsUpdatePaint(te->tex, &te->rgba[0], te->w, te->h, false);
        return;
    }
    w3dEngine::RegenerateMips(te->tex->iID, 0, 0, &te->rgba[0]);
}
bool TexEditIsExternal(const Texture* t) { return t && !t->path.empty() && !W3dIsEntryName(t->path); }

static bool EncodeIndexed(const TextureEditable* te, std::vector<unsigned char>& out);
static void Encode(TextureEditable* te, std::vector<unsigned char>& out) {
    if (TexEditIsIndexed(te) && EncodeIndexed(te, out)) return;
    int len = 0;
    unsigned char* png = te->alpha ? w3dEngine::EncodePNGRGBA(&te->rgba[0], te->w, te->h, false, &len)
                                   : w3dEngine::EncodePNG(&te->rgba[0], te->w, te->h, false, &len);
    out.clear();
    if (png && len > 0) out.assign(png, png + len);
    delete[] png;
}
static bool WriteDisk(const std::string& path, const std::vector<unsigned char>& bytes) {
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
    const size_t wr = bytes.empty() ? 0 : fwrite(&bytes[0], 1, bytes.size(), f);
    fclose(f);
    if (wr == bytes.size()) W3dDownloadIfWeb(path);   // navegador: la textura guardada afuera baja a la PC
    return wr == bytes.size();
}
bool TexEditSave(TextureEditable* te, std::string& msg) {
    if (!te || !te->tex) { msg = "Save Texture: no texture"; return false; }
    std::vector<unsigned char> png; Encode(te, png);
    if (png.empty()) { msg = "Save Texture: could not encode"; return false; }
    if (TexEditIsExternal(te->tex)) {
        if (!WriteDisk(te->tex->path, png)) { msg = "Save Texture: could not write"; return false; }
        te->inMemory = false;
    } else if (W3dContainerHasMounted()) {
        if (!W3dContainerWriteEntry(te->tex->path, &png[0], png.size())) { msg = "Save Texture: could not write"; return false; }
        te->inMemory = false; te->savedPng.clear();
    } else {
        te->savedPng = png; te->inMemory = true;   // sin proyecto guardado: viaja con el proximo guardado del .w3d
    }
    te->modified = false;
    msg.clear();
    return true;
}
bool TexEditMakeExternal(TextureEditable* te, const std::string& diskPath, std::string& msg) {
    if (!te || !te->tex || diskPath.empty()) { msg = "Save Texture: no texture"; return false; }
    std::vector<unsigned char> png; Encode(te, png);
    if (png.empty() || !WriteDisk(diskPath, png)) { msg = "Save Texture: could not write"; return false; }
    const std::string old = te->tex->path;
    TextureRename(te->tex, diskPath);
    TexModsRename(old, te->tex->path);
    if (UVTexProjectPath() == old) UVSetTexProject(te->tex->path);   // el UV editor la sigue mostrando
    W3dExternalRefMark(diskPath);
    te->inMemory = false; te->modified = false; te->savedPng.clear();
    msg.clear();
    return true;
}
bool TexEditMakeInternal(TextureEditable* te, std::string& msg) {
    if (!te || !te->tex) { msg = "Save Texture: no texture"; return false; }
    std::string name = te->tex->path;
    const size_t sl = name.find_last_of("/\\"); if (sl != std::string::npos) name = name.substr(sl + 1);
    const size_t pt = name.rfind('.'); if (pt != std::string::npos) name = name.substr(0, pt);
    const std::string old = te->tex->path;
    TextureRename(te->tex, InternalFreeName(name));
    TexModsRename(old, te->tex->path);
    if (UVTexProjectPath() == old) UVSetTexProject(te->tex->path);
    te->inMemory = true;
    return TexEditSave(te, msg);
}
// "Guardar como..." ADENTRO del .w3d con otro nombre: la textura pasa a ser textures/<nombre>.png (los materiales que
// la usan la siguen usando: es la misma textura renombrada). Si otra textura del proyecto ya usa ese nombre, no se
// pisa (msg); 'existe'/'forzar' quedan por la firma comun de los "Guardar como".
bool TexEditSaveAsInternal(TextureEditable* te, const std::string& name, bool force, bool* exists, std::string& msg) {
    if (exists) *exists = false;
    if (!te || !te->tex) { msg = "Save Texture: no texture"; return false; }
    std::string base = name;
    const size_t sl = base.find_last_of("/\\"); if (sl != std::string::npos) base = base.substr(sl + 1);
    const size_t pt = base.rfind('.'); if (pt != std::string::npos) base = base.substr(0, pt);
    if (base.empty()) { msg = "Name"; return false; }
    const std::string destination = "textures/" + W3dSlugEntry(base) + ".png";
    (void)force;
    if (destination != te->tex->path && PathInUse(destination)) {   // otra textura VIVA con ese nombre: no se pisa
        msg = "A texture with that name already exists";
        return false;
    }
    const std::string old = te->tex->path;
    if (destination != old) TextureRename(te->tex, destination);
    TexModsRename(old, te->tex->path);
    if (UVTexProjectPath() == old) UVSetTexProject(te->tex->path);
    te->inMemory = true;
    return TexEditSave(te, msg);
}
bool TexEditUnsaved(const Texture* t) {
    for (size_t i = 0; i < g_tex.size(); i++)
        if (g_tex[i]->tex == t) return g_tex[i]->modified || (g_tex[i]->inMemory && g_tex[i]->savedPng.empty());
    return false;
}
bool TexEditPNGCurrent(const Texture* t, std::vector<unsigned char>& png) {
    png.clear();
    for (size_t i = 0; i < g_tex.size(); i++) {
        if (g_tex[i]->tex != t) continue;
        Encode(g_tex[i], png);
        return !png.empty();
    }
    return false;
}
std::string TexEditLabel(const Texture* t) {
    if (!t) return std::string();
    std::string lbl = t->path;
    const size_t sl = lbl.find_last_of("/\\"); if (sl != std::string::npos) lbl = lbl.substr(sl + 1);
    if (TexEditUnsaved(t)) lbl += "*";
    return lbl;
}
// los bytes de una textura INTERNA para el guardado del proyecto: la que solo vive en memoria (nueva / generada) Y la que
// ya estaba adentro del .w3d y se PINTO (antes esta no entraba: el guardado copiaba los bytes VIEJOS de la entrada y lo
// pintado se perdia al cerrar y volver a abrir, aunque el cartel de cambios la nombrara)
bool TexEditBytesToSave(const std::string& path, std::string& png) {
    for (size_t i = 0; i < g_tex.size(); i++) {
        TextureEditable* te = g_tex[i];
        if (!te->tex || te->tex->path != path || TexEditIsExternal(te->tex)) continue;
        if (!te->inMemory && !te->modified) continue;   // (sin cambios: la entrada que ya esta sirve)
        if (!te->modified && !te->savedPng.empty()) { png.assign((const char*)&te->savedPng[0], te->savedPng.size()); te->inProjectSave = true; return true; }
        std::vector<unsigned char> b; Encode(te, b);
        if (b.empty()) return false;
        png.assign((const char*)&b[0], b.size());
        te->inProjectSave = true;   // (queda guardada cuando el .w3d termina de escribirse: TexEditSavedProject)
        return true;
    }
    return false;
}
void TexEditSavedProject() {
    for (size_t i = 0; i < g_tex.size(); i++) {
        TextureEditable* te = g_tex[i];
        te->inMemory = false; te->savedPng.clear();
        if (te->inProjectSave) { te->modified = false; te->inProjectSave = false; }
    }
}
bool TexEditSaveModifiedExternals(std::string& msg) {
    bool ok = true;
    for (size_t i = 0; i < g_tex.size(); i++) {
        TextureEditable* te = g_tex[i];
        if (!te->tex || !te->modified || !TexEditIsExternal(te->tex)) continue;
        std::vector<unsigned char> png; Encode(te, png);
        if (png.empty() || !WriteDisk(te->tex->path, png)) { ok = false; msg = "Save Texture: could not write " + te->tex->path; continue; }
        te->modified = false;
    }
    return ok;
}
void TexEditClearAll() {
    extern void PropsBakeForget(); PropsBakeForget();
    TexModsClear();
    for (size_t i = 0; i < g_tex.size(); i++) delete g_tex[i];
    g_tex.clear();
}
void TexEditRectJoin(int* rect, int x, int y) {
    if (rect[0] < 0) { rect[0] = x; rect[1] = y; rect[2] = x + 1; rect[3] = y + 1; return; }
    if (x < rect[0]) rect[0] = x; if (y < rect[1]) rect[1] = y;
    if (x + 1 > rect[2]) rect[2] = x + 1; if (y + 1 > rect[3]) rect[3] = y + 1;
}
// ---- el ANTES de un trazo, por baldosas (ver TexEditTiles) ----
static int TilesAcross(int n) { return (n + kTexEditTile - 1) / kTexEditTile; }
// la baldosa i de la textura: su rectangulo [x0,x1) x [y0,y1)
static void TileRect(const TextureEditable* te, int i, int& x0, int& y0, int& x1, int& y1) {
    const int cols = TilesAcross(te->w);
    x0 = (i % cols) * kTexEditTile; y0 = (i / cols) * kTexEditTile;
    x1 = x0 + kTexEditTile; if (x1 > te->w) x1 = te->w;
    y1 = y0 + kTexEditTile; if (y1 > te->h) y1 = te->h;
}
static void RecordTile(TextureEditable* te, int i) {
    if (te->recDone[(size_t)i]) return;
    te->recDone[(size_t)i] = 1;
    int x0, y0, x1, y1; TileRect(te, i, x0, y0, x1, y1);
    const size_t row = (size_t)(x1 - x0) * 4;
    TexEditTiles& t = *te->rec;
    t.index.push_back(i);
    for (int y = y0; y < y1; y++) {
        const unsigned char* s = &te->rgba[((size_t)y * te->w + x0) * 4];
        t.px.insert(t.px.end(), s, s + row);
    }
    if (te->index.size() == (size_t)te->w * te->h)
        for (int y = y0; y < y1; y++) {
            const unsigned char* s = &te->index[(size_t)y * te->w + x0];
            t.idx.insert(t.idx.end(), s, s + (x1 - x0));
        }
}
// el rectangulo [x0,x1] x [y0,y1] (inclusive, ya dentro de la textura) va a cambiar
static void RecordRect(TextureEditable* te, int x0, int y0, int x1, int y1) {
    if (!te->rec) return;
    const int cols = TilesAcross(te->w);
    for (int ty = y0 / kTexEditTile; ty <= y1 / kTexEditTile; ty++)
        for (int tx = x0 / kTexEditTile; tx <= x1 / kTexEditTile; tx++) RecordTile(te, ty * cols + tx);
}
void TexEditRecordStart(TextureEditable* te, TexEditTiles* into, bool whole) {
    if (!te || !into || te->w <= 0 || te->h <= 0 || te->rgba.size() < (size_t)te->w * te->h * 4) return;
    into->w = te->w; into->h = te->h; into->index.clear(); into->px.clear(); into->idx.clear();
    te->rec = into;
    te->recDone.assign((size_t)TilesAcross(te->w) * TilesAcross(te->h), 0);
    if (whole) RecordRect(te, 0, 0, te->w - 1, te->h - 1);
}
void TexEditRecordStop(TextureEditable* te) {
    if (!te) return;
    te->rec = NULL;
    std::vector<unsigned char>().swap(te->recDone);
}
bool TexEditSwapTiles(TextureEditable* te, TexEditTiles& t) {
    if (!te || t.index.empty() || t.w != te->w || t.h != te->h || te->rgba.size() < (size_t)te->w * te->h * 4) return false;
    size_t total = 0;   // (lo guardado tiene que ser justo esas baldosas: nada se intercambia a medias)
    for (size_t k = 0; k < t.index.size(); k++) {
        int x0, y0, x1, y1; TileRect(te, t.index[k], x0, y0, x1, y1);
        total += (size_t)(x1 - x0) * (size_t)(y1 - y0) * 4;
    }
    if (total != t.px.size()) return false;
    const bool withIdx = !t.idx.empty() && t.idx.size() * 4 == t.px.size() && te->index.size() == (size_t)te->w * te->h;
    size_t off = 0, offIdx = 0;
    int bx0 = te->w, by0 = te->h, bx1 = 0, by1 = 0;   // lo que cambio, para subirlo de una
    for (size_t k = 0; k < t.index.size(); k++) {
        int x0, y0, x1, y1; TileRect(te, t.index[k], x0, y0, x1, y1);
        const size_t row = (size_t)(x1 - x0) * 4;
        for (int y = y0; y < y1; y++, off += row) {
            unsigned char* d = &te->rgba[((size_t)y * te->w + x0) * 4];
            std::swap_ranges(d, d + row, &t.px[off]);
            if (withIdx) {
                unsigned char* di = &te->index[(size_t)y * te->w + x0];
                std::swap_ranges(di, di + (x1 - x0), &t.idx[offIdx]);
                offIdx += (size_t)(x1 - x0);
            }
        }
        if (x0 < bx0) bx0 = x0; if (y0 < by0) by0 = y0; if (x1 > bx1) bx1 = x1; if (y1 > by1) by1 = y1;
    }
    TexEditUpload(te, bx0, by0, bx1, by1);
    te->modified = true;
    return true;
}
TexPixels::~TexPixels() { if (own) w3dEngine::FreeImage(own); }
bool TexEditSourcePixels(Texture* t, TexPixels& out) {
    out.evaluated.clear();
    if (out.own) { w3dEngine::FreeImage(out.own); out.own = NULL; }
    out.px = NULL; out.w = out.h = 0;
    if (!t || !t->iID) return false;
    if (TextureEditable* te = TexEditFind(t)) {
        if (te->w <= 0 || te->h <= 0 || te->rgba.size() < (size_t)te->w * te->h * 4) return false;
        out.px = &te->rgba[0]; out.w = te->w; out.h = te->h;
        return true;
    }
    if (t->path.empty()) return false;
    unsigned char* px = NULL; int w = 0, h = 0;
    if (!w3dEngine::DecodeImage(t->path.c_str(), &px, &w, &h) || !px || w <= 0 || h <= 0) { if (px) w3dEngine::FreeImage(px); return false; }
    out.own = px; out.px = px; out.w = w; out.h = h;
    return true;
}
bool TexEditPixels(Texture* t, TexPixels& out) {
    if (!TexEditSourcePixels(t, out)) return false;
    if (TexModsEvaluate(t->path, out.px, out.w, out.h, out.evaluated)) out.px = &out.evaluated[0];
    return true;
}
// (al dejar de pintar texturas: edit/ModeMemory.h)
W3D_MODE_MEMORY(W3D_MODE_BIT(TexturePaint), TexEditReleaseIdle);
void TexEditReleaseIdle() {
    for (size_t i = g_tex.size(); i-- > 0; ) {
        TextureEditable* te = g_tex[i];
        if (te->modified || te->inMemory || !te->savedPng.empty() || te->pins > 0 || te->pinnedRT || te->rec || te->mipsPending) continue;
        Texture* t = te->tex;
        delete te;
        g_tex.erase(g_tex.begin() + (long)i);
        if (TextureLive(t)) TextureRelease(t);   // (la referencia que tomo TexEditGet)
    }
}
// "SOLO LO SELECCIONADO" (la mascara de la pintura, ver EditedTexture.h): los texels que no estan marcados no se escriben
static const std::vector<unsigned char>* gWriteMask = NULL;
void TexEditWriteMask(const std::vector<unsigned char>* mask) { gWriteMask = mask; }
static inline bool Blocked(const TextureEditable* te, int x, int y) {
    return gWriteMask && gWriteMask->size() == (size_t)te->w * te->h && !(*gWriteMask)[(size_t)y * te->w + x];
}
void TexEditMix(TextureEditable* te, int x, int y, const unsigned char* rgba, float a) {
    if (!te || x < 0 || y < 0 || x >= te->w || y >= te->h) return;
    if (Blocked(te, x, y)) return;
    if (a <= 0.0f) return; if (a > 1.0f) a = 1.0f;
    if (te->rec) RecordTile(te, (y / kTexEditTile) * TilesAcross(te->w) + x / kTexEditTile);
    if (TexEditIsIndexed(te)) { if (a >= 0.5f) { extern void TexEditPutIndex(TextureEditable*, int, int); TexEditPutIndex(te, x, y); } return; }
    unsigned char* p = &te->rgba[((size_t)y * te->w + x) * 4];
    const int blend = BrushActive().blend;
    if (blend != BrushBlendNormal) {
        BrushDab dab = { 0, 0, 1, 1, a * rgba[3]/255.0f, 1, 0, { rgba[0]/255.0f, rgba[1]/255.0f, rgba[2]/255.0f }, 1, 0 };
        BrushBlendTexel(p, dab, 1, blend);
        if (p[3] != 255) te->alpha = true;
        te->modified = true;
        return;
    }
    for (int c = 0; c < 3; c++) p[c] = (unsigned char)(p[c] + (rgba[c] - p[c]) * a + 0.5f);
    p[3] = (unsigned char)(p[3] + (255 - p[3]) * a * (rgba[3] / 255.0f) + 0.5f);   // pintar tambien opaca
    te->modified = true;
}
int TexEditWrapCoordinate(int value, int size) {
    const int index = value % size;
    return index < 0 ? index + size : index;
}

void TexEditBrushRange(float center, float radius, int size, bool repeat, int& first, int& last) {
    first = (int)floorf(center - radius);
    last = (int)ceilf(center + radius);
    if (repeat) {
        const int tileFirst = (int)ceilf(center - size * 0.5f - 0.5f);
        first = (std::max)(first, tileFirst);
        last = (std::min)(last, tileFirst + size - 1);
    } else {
        first = (std::max)(0, first);
        last = (std::min)(size - 1, last);
    }
}

// ---- EL CLONADO ----
static std::vector<unsigned char> gCloneRGBA, gCloneIdx;
static int gCloneW = 0, gCloneH = 0;
static const TextureEditable* gCloneOf = NULL;
void TexEditCloneBegin(TextureEditable* te) {
    if (!te) return;
    gCloneRGBA = te->rgba; gCloneIdx = te->index; gCloneW = te->w; gCloneH = te->h; gCloneOf = te;
}
void TexEditCloneEnd() {
    std::vector<unsigned char>().swap(gCloneRGBA); std::vector<unsigned char>().swap(gCloneIdx);   // (suelta la memoria)
    gCloneW = gCloneH = 0; gCloneOf = NULL;
}
bool TexEditCloneTexel(TextureEditable* te, int x, int y, int sx, int sy, float a) {
    if (!te || te != gCloneOf || gCloneW != te->w || gCloneH != te->h || gCloneRGBA.empty()) return false;
    if (x < 0 || y < 0 || x >= te->w || y >= te->h || a <= 0.0f) return false;
    if (Blocked(te, x, y)) return false;
    if (a > 1.0f) a = 1.0f;
    sx = TexEditWrapCoordinate(sx, te->w);
    sy = TexEditWrapCoordinate(sy, te->h);
    if (te->rec) RecordTile(te, (y / kTexEditTile) * TilesAcross(te->w) + x / kTexEditTile);
    const size_t d = (size_t)y * te->w + x, o = (size_t)sy * te->w + sx;
    if (TexEditIsIndexed(te)) {   // pixel art: el indice tal cual (nada de mezclas)
        if (a < 0.5f || gCloneIdx.size() != (size_t)te->w * te->h || te->index.size() != gCloneIdx.size()) return false;
        te->index[d] = gCloneIdx[o];
        memcpy(&te->rgba[d * 4], &gCloneRGBA[o * 4], 4);
        te->modified = true;
        return true;
    }
    unsigned char* p = &te->rgba[d * 4];
    const unsigned char* q = &gCloneRGBA[o * 4];
    if (BrushActive().blend != BrushBlendNormal) {
        TexEditMix(te, x, y, q, a);
        return true;
    }
    for (int c = 0; c < 4; c++) p[c] = (unsigned char)(p[c] + (q[c] - p[c]) * a + 0.5f);
    te->modified = true;
    return true;
}
bool TexEditCloneDab(TextureEditable* te, float cx, float cy, float r, float dx, float dy, float force, const W3dFalloff& fo, int* rect, bool repeat) {
    if (!te || r <= 0.0f || force <= 0.0f) return false;
    int x0, y0, x1, y1;
    TexEditBrushRange(cx, r, te->w, repeat, x0, x1);
    TexEditBrushRange(cy, r, te->h, repeat, y0, y1);
    if (x1 < x0 || y1 < y0) return false;
    if (!repeat) RecordRect(te, x0, y0, x1, y1);
    const int ox = (int)floorf(dx + 0.5f), oy = (int)floorf(dy + 0.5f);
    bool any = false;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        const float ddx = x + 0.5f - cx, ddy = y + 0.5f - cy, d = sqrtf(ddx * ddx + ddy * ddy);
        if (d > r) continue;
        const float a = force * fo.Eval(d / r);
        if (a <= 0.0f) continue;
        const int tx = repeat ? TexEditWrapCoordinate(x, te->w) : x;
        const int ty = repeat ? TexEditWrapCoordinate(y, te->h) : y;
        if (TexEditCloneTexel(te, tx, ty, tx + ox, ty + oy, a)) { if (rect) TexEditRectJoin(rect, tx, ty); any = true; }
    }
    return any;
}
bool TexEditDab(TextureEditable* te, float cx, float cy, float r, const unsigned char* rgba, float force, const W3dFalloff& fo, int* rect, bool repeat) {
    if (!te || r <= 0.0f || force <= 0.0f) return false;
    int x0, y0, x1, y1;
    TexEditBrushRange(cx, r, te->w, repeat, x0, x1);
    TexEditBrushRange(cy, r, te->h, repeat, y0, y1);
    if (x1 < x0 || y1 < y0) return false;
    const BrushStamp& stamp = BrushActive().stamp;
    if (!repeat) RecordRect(te, x0, y0, x1, y1);   // (de una, antes del recorrido: TexEditMix ya no tiene que guardar nada)
    bool any = false;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx*dx + dy*dy);
        if (d > r) continue;
        const float a = force * fo.Eval(d / r);
        if (a <= 0.0f) continue;
        const int tx = repeat ? TexEditWrapCoordinate(x, te->w) : x;
        const int ty = repeat ? TexEditWrapCoordinate(y, te->h) : y;
        TexEditMix(te, tx, ty, rgba, a * stamp.Sample(dx / r, dy / r));
        if (rect) TexEditRectJoin(rect, tx, ty);
        any = true;
    }
    return any;
}

// =====================================================================================================================
//  EL MOTOR DE PINCELES Y EL PIXEL ART: escriben texels sueltos (con su deshacer, como TexEditMix)
// =====================================================================================================================
static void RecordAt(TextureEditable* te, int x, int y) {
    if (te->rec) RecordTile(te, (y / kTexEditTile) * TilesAcross(te->w) + x / kTexEditTile);
}
static int g_paintIndex = 0;   // el indice que pinta el trazo en una indexada (TexEditPaintColor)
static const Palette* IndexedPalette(const TextureEditable* te) {
    if (!te || te->palette.empty()) return NULL;
    Palette* p = W3dPaletteByName(te->palette);
    return (p && !p->colors.empty()) ? p : NULL;
}
static void PalRGBA8(const Palette* p, int i, unsigned char* out) {
    if (!p || p->colors.empty()) { out[0] = out[1] = out[2] = 0; out[3] = 255; return; }
    if (i < 0 || i >= (int)p->colors.size()) i = 0;
    for (int c = 0; c < 4; c++) {
        float v = p->colors[(size_t)i].rgba[c]; if (v < 0) v = 0; if (v > 1) v = 1;
        out[c] = (unsigned char)(v * 255.0f + 0.5f);
    }
}
// el color de la paleta mas parecido (con el alfa: lo transparente va al transparente)
static int NearestIndex(const Palette* p, const unsigned char* rgba) {
    int best = 0; long bestD = 0x7fffffff;
    const int n = (int)p->colors.size() < 256 ? (int)p->colors.size() : 256;
    for (int i = 0; i < n; i++) {
        unsigned char c[4]; PalRGBA8(p, i, c);
        const long dr = (long)c[0] - rgba[0], dg = (long)c[1] - rgba[1], db = (long)c[2] - rgba[2], da = (long)c[3] - rgba[3];
        const long d = dr * dr * 3 + dg * dg * 4 + db * db * 2 + da * da * 8;
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}
static int TransparentIndex(const Palette* p) {
    if (!p) return -1;
    for (size_t i = 0; i < p->colors.size() && i < 256; i++) if (p->colors[i].rgba[3] < 0.5f) return (int)i;
    return -1;
}
bool TexEditIsIndexed(const TextureEditable* te) {
    return te && !te->palette.empty() && te->index.size() == (size_t)te->w * te->h && te->w > 0;
}
void TexEditPutIndex(TextureEditable* te, int x, int y) {   // (TexEditMix y los de abajo: ya grabo su baldosa)
    const Palette* p = IndexedPalette(te);
    if (!p) return;
    const size_t i = (size_t)y * te->w + x;
    te->index[i] = (unsigned char)g_paintIndex;
    PalRGBA8(p, g_paintIndex, &te->rgba[i * 4]);
    if (te->rgba[i * 4 + 3] != 255) te->alpha = true;
    te->modified = true;
}
static void PutIndexValue(TextureEditable* te, int x, int y, int idx) {
    const int keep = g_paintIndex; g_paintIndex = idx; TexEditPutIndex(te, x, y); g_paintIndex = keep;
}
void TexEditPaintColor(TextureEditable* te, const float* rgba, int palIdx) {
    const Palette* p = IndexedPalette(te);
    if (!p) return;
    if (palIdx >= 0 && palIdx < (int)p->colors.size() && palIdx < 256) { g_paintIndex = palIdx; return; }
    unsigned char c[4];
    for (int k = 0; k < 4; k++) { float v = rgba ? rgba[k] : 1.0f; if (v < 0) v = 0; if (v > 1) v = 1; c[k] = (unsigned char)(v * 255.0f + 0.5f); }
    g_paintIndex = NearestIndex(p, c);
}
void TexEditTexelColor(const TextureEditable* te, int x, int y, float rgba[4]) {
    if (!te || x < 0 || y < 0 || x >= te->w || y >= te->h) { rgba[0] = rgba[1] = rgba[2] = rgba[3] = 0.0f; return; }
    const unsigned char* p = &te->rgba[((size_t)y * te->w + x) * 4];
    for (int c = 0; c < 4; c++) rgba[c] = p[c] / 255.0f;
}
void TexEditBlendDab(TextureEditable* te, int x, int y, const BrushDab& d, float mask) {
    if (!te || x < 0 || y < 0 || x >= te->w || y >= te->h) return;
    if (Blocked(te, x, y)) return;
    const float a = mask * d.opaque;
    if (a <= 0.0f) return;
    RecordAt(te, x, y);
    if (TexEditIsIndexed(te)) {
        if (a < 0.5f) return;
        if (d.eraseAlpha < 0.5f) { const int ti = TransparentIndex(IndexedPalette(te)); if (ti >= 0) PutIndexValue(te, x, y, ti); }
        else TexEditPutIndex(te, x, y);
        return;
    }
    unsigned char* p = &te->rgba[((size_t)y * te->w + x) * 4];
    BrushBlendTexel(p, d, mask, BrushActive().blend);
    if (p[3] != 255) te->alpha = true;
    te->modified = true;
}
void TexEditSetTexel(TextureEditable* te, int x, int y, const unsigned char* rgba, float a, bool erase) {
    if (!te || x < 0 || y < 0 || x >= te->w || y >= te->h || a <= 0.0f) return;
    if (Blocked(te, x, y)) return;
    RecordAt(te, x, y);
    if (TexEditIsIndexed(te)) {
        if (a < 0.5f) return;
        if (erase) { const int ti = TransparentIndex(IndexedPalette(te)); if (ti >= 0) PutIndexValue(te, x, y, ti); }
        else TexEditPutIndex(te, x, y);
        return;
    }
    unsigned char* p = &te->rgba[((size_t)y * te->w + x) * 4];
    if (erase) p[3] = (a >= 0.999f) ? 0 : (unsigned char)(p[3] * (1.0f - a) + 0.5f);
    else if (BrushActive().blend != BrushBlendNormal) {
        TexEditMix(te, x, y, rgba, a);
        return;
    }
    else if (a >= 0.999f) { p[0] = rgba[0]; p[1] = rgba[1]; p[2] = rgba[2]; p[3] = rgba[3]; }
    else {
        for (int c = 0; c < 4; c++) p[c] = (unsigned char)(p[c] + (rgba[c] - p[c]) * a + 0.5f);
    }
    if (p[3] != 255) te->alpha = true;
    te->modified = true;
}

// =====================================================================================================================
//  TEXTURAS INDEXADAS
// =====================================================================================================================
// los colores de una indexada salen de su paleta (todos), y se suben
static void Recolor(TextureEditable* te) {
    const Palette* p = IndexedPalette(te);
    if (!p || !TexEditIsIndexed(te)) return;
    unsigned char lut[256][4];
    for (int i = 0; i < 256; i++) PalRGBA8(p, i < (int)p->colors.size() ? i : 0, lut[i]);
    bool alpha = false;
    for (size_t i = 0; i < te->index.size(); i++) {
        memcpy(&te->rgba[i * 4], lut[te->index[i]], 4);
        if (lut[te->index[i]][3] != 255) alpha = true;
    }
    te->alpha = alpha;
    TexEditUpload(te, 0, 0, te->w, te->h);
}
// el paso de Ctrl+Z de indexar / desindexar / cambiar de paleta: lo de antes entero (las indexadas son chicas)
struct IndexedUndo { Texture* tex; std::vector<unsigned char> rgba, index; std::string palette; bool alpha; };
static void IndexedUndoApply(void* data) {
    IndexedUndo* u = (IndexedUndo*)data;
    TextureEditable* te = TexEditGet(u->tex);
    if (!te || u->rgba.size() != te->rgba.size()) return;
    te->rgba.swap(u->rgba); te->index.swap(u->index); te->palette.swap(u->palette);
    std::swap(te->alpha, u->alpha);
    te->modified = true;
    TexEditUpload(te, 0, 0, te->w, te->h);
}
static void IndexedUndoFree(void* data) { delete (IndexedUndo*)data; }
static void PushIndexedUndo(TextureEditable* te) {
    IndexedUndo* u = new IndexedUndo();
    u->tex = te->tex; u->rgba = te->rgba; u->index = te->index; u->palette = te->palette; u->alpha = te->alpha;
    UndoExternal f; f.apply = IndexedUndoApply; f.free = IndexedUndoFree;
    UndoPushExternal(f, u);
}
bool TexEditMakeIndexed(TextureEditable* te, const std::string& palette) {
    Palette* p = W3dPaletteByName(palette);
    if (!te || !p || p->colors.empty() || te->w <= 0 || te->h <= 0) return false;
    PushIndexedUndo(te);
    te->index.assign((size_t)te->w * te->h, 0);
    for (size_t i = 0; i < te->index.size(); i++) te->index[i] = (unsigned char)NearestIndex(p, &te->rgba[i * 4]);
    te->palette = palette;
    te->modified = true;
    Recolor(te);
    return true;
}
bool TexEditMakeRGBA(TextureEditable* te) {
    if (!TexEditIsIndexed(te)) return false;
    PushIndexedUndo(te);
    std::vector<unsigned char>().swap(te->index);
    te->palette.clear();
    te->modified = true;
    return true;
}
bool TexEditSetIndexedPalette(TextureEditable* te, const std::string& palette) {
    if (!TexEditIsIndexed(te) || te->palette == palette || !W3dPaletteByName(palette)) return false;
    PushIndexedUndo(te);
    te->palette = palette;
    te->modified = true;
    Recolor(te);
    return true;
}
void TexEditRefreshIndexed() {
    for (size_t i = 0; i < g_tex.size(); i++) if (TexEditIsIndexed(g_tex[i])) Recolor(g_tex[i]);
}
void TexEditPaletteColorDeleted(int idx) {
    for (size_t k = 0; k < g_tex.size(); k++) {
        TextureEditable* te = g_tex[k];
        if (!TexEditIsIndexed(te)) continue;
        for (size_t i = 0; i < te->index.size(); i++) {
            const int v = te->index[i];
            if (v == idx) te->index[i] = 0; else if (v > idx) te->index[i] = (unsigned char)(v - 1);
        }
        te->modified = true;
        Recolor(te);
    }
}
void TexEditAllIndexed(std::vector<TextureEditable*>& out) {
    out.clear();
    for (size_t i = 0; i < g_tex.size(); i++) if (TexEditIsIndexed(g_tex[i])) out.push_back(g_tex[i]);
}

// ---- el PNG INDEXADO: IHDR (tipo 3, 8 bits) + PLTE + tRNS + tEXt "Whisk3D-palette" + IDAT ("stored") + IEND ----
static const char* kPalKey = "Whisk3D-palette";
static unsigned int Crc32(unsigned int crc, const unsigned char* d, size_t n) {
    static unsigned int table[256]; static bool init = false;
    if (!init) {
        for (unsigned int i = 0; i < 256; i++) { unsigned int c = i; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
        init = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}
static void Put32(std::vector<unsigned char>& o, unsigned int v) {
    o.push_back((unsigned char)(v >> 24)); o.push_back((unsigned char)(v >> 16)); o.push_back((unsigned char)(v >> 8)); o.push_back((unsigned char)v);
}
static void Chunk(std::vector<unsigned char>& o, const char* type, const std::vector<unsigned char>& data) {
    Put32(o, (unsigned int)data.size());
    const size_t at = o.size();
    o.insert(o.end(), type, type + 4);
    o.insert(o.end(), data.begin(), data.end());
    Put32(o, Crc32(0, &o[at], 4 + data.size()));
}
static bool EncodeIndexed(const TextureEditable* te, std::vector<unsigned char>& out) {
    const Palette* p = IndexedPalette(te);
    if (!p) return false;
    const int n = (int)p->colors.size() < 256 ? (int)p->colors.size() : 256;
    out.clear();
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    out.insert(out.end(), sig, sig + 8);
    std::vector<unsigned char> d;
    Put32(d, (unsigned int)te->w); Put32(d, (unsigned int)te->h);
    d.push_back(8); d.push_back(3); d.push_back(0); d.push_back(0); d.push_back(0);
    Chunk(out, "IHDR", d);
    d.clear();
    bool anyAlpha = false;
    for (int i = 0; i < n; i++) { unsigned char c[4]; PalRGBA8(p, i, c); d.push_back(c[0]); d.push_back(c[1]); d.push_back(c[2]); if (c[3] != 255) anyAlpha = true; }
    Chunk(out, "PLTE", d);
    if (anyAlpha) { d.clear(); for (int i = 0; i < n; i++) { unsigned char c[4]; PalRGBA8(p, i, c); d.push_back(c[3]); } Chunk(out, "tRNS", d); }
    d.assign(kPalKey, kPalKey + strlen(kPalKey)); d.push_back(0); d.insert(d.end(), te->palette.begin(), te->palette.end());
    Chunk(out, "tEXt", d);
    // los datos: cada fila con su filtro 0, en bloques "stored" de zlib
    std::vector<unsigned char> raw; raw.reserve((size_t)(te->w + 1) * te->h);
    for (int y = 0; y < te->h; y++) {
        raw.push_back(0);
        for (int x = 0; x < te->w; x++) { int v = te->index[(size_t)y * te->w + x]; if (v >= n) v = 0; raw.push_back((unsigned char)v); }
    }
    d.clear(); d.push_back(0x78); d.push_back(0x01);
    size_t pos = 0;
    do {
        const size_t len = (raw.size() - pos) > 65535 ? 65535 : raw.size() - pos;
        const bool last = pos + len >= raw.size();
        d.push_back(last ? 1 : 0);
        d.push_back((unsigned char)(len & 0xFF)); d.push_back((unsigned char)(len >> 8));
        d.push_back((unsigned char)(~len & 0xFF)); d.push_back((unsigned char)((~len >> 8) & 0xFF));
        if (len) d.insert(d.end(), raw.begin() + (long)pos, raw.begin() + (long)(pos + len));
        pos += len;
    } while (pos < raw.size());
    unsigned int a = 1, b = 0;
    for (size_t i = 0; i < raw.size(); i++) { a = (a + raw[i]) % 65521u; b = (b + a) % 65521u; }
    Put32(d, (b << 16) | a);
    Chunk(out, "IDAT", d);
    d.clear(); Chunk(out, "IEND", d);
    return true;
}
static unsigned int Get32(const unsigned char* p) { return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | p[3]; }
// al traer una textura a edicion: si es un PNG indexado de Whisk3D (con el nombre de su paleta) y esa paleta esta en el
// proyecto, queda indexada (y con los colores de la paleta de AHORA: si se edito despues de guardarla, se ve al dia)
bool TexEditLoadIndexedPNG(TextureEditable* te) {
    if (!te || !te->tex || te->tex->path.empty()) return false;
    std::vector<unsigned char> f;
    if (!w3dFileSystem::ReadFileBytes(te->tex->path, f) || f.size() < 45) return false;
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if (memcmp(&f[0], sig, 8) != 0) return false;
    int w = 0, h = 0; std::string pal; std::vector<unsigned char> idat;
    size_t p = 8;
    while (p + 12 <= f.size()) {
        const unsigned int len = Get32(&f[p]);
        if (p + 12 + (size_t)len > f.size()) return false;
        const unsigned char* type = &f[p + 4]; const unsigned char* data = &f[p + 8];
        if (!memcmp(type, "IHDR", 4) && len >= 13) {
            w = (int)Get32(data); h = (int)Get32(data + 4);
            if (data[8] != 8 || data[9] != 3 || data[12] != 0) return false;   // solo 8 bits, indexada, sin entrelazado
        } else if (!memcmp(type, "tEXt", 4)) {
            const size_t kl = strlen(kPalKey);
            if (len > kl && !memcmp(data, kPalKey, kl) && data[kl] == 0) pal.assign((const char*)data + kl + 1, len - kl - 1);
        } else if (!memcmp(type, "IDAT", 4)) idat.insert(idat.end(), data, data + len);
        else if (!memcmp(type, "IEND", 4)) break;
        p += 12 + (size_t)len;
    }
    if (pal.empty() || w != te->w || h != te->h || idat.empty() || !W3dPaletteByName(pal)) return false;
    if (w <= 0 || h <= 0 || w == INT_MAX || h > INT_MAX / (w + 1) || idat.size() > INT_MAX) return false;
    const int stride = w + 1;
    std::vector<unsigned char> raw((size_t)stride * h);
    if (!w3dEngine::Inflate(&idat[0], (int)idat.size(), &raw[0], (int)raw.size())) return false;
    std::vector<unsigned char> index((size_t)w * h);
    std::vector<unsigned char> prev((size_t)w, 0), cur((size_t)w, 0);
    for (int y = 0; y < h; y++) {
        const unsigned char* row = &raw[(size_t)y * stride];
        const int ft = row[0];
        if (ft > 4) return false;
        for (int x = 0; x < w; x++) {
            const int a = x > 0 ? cur[(size_t)x - 1] : 0, b = prev[(size_t)x], c = x > 0 ? prev[(size_t)x - 1] : 0;
            int v = row[1 + x], pred = 0;
            if (ft == 1) pred = a; else if (ft == 2) pred = b; else if (ft == 3) pred = (a + b) / 2;
            else if (ft == 4) { const int pp = a + b - c, pa = abs(pp - a), pb = abs(pp - b), pc = abs(pp - c); pred = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); }
            cur[(size_t)x] = (unsigned char)(v + pred);
        }
        memcpy(&index[(size_t)y * w], &cur[0], (size_t)w);
        prev.swap(cur);
    }
    te->index.swap(index);
    te->palette = pal;
    Recolor(te);
    return true;
}

// =====================================================================================================================
//  EL SANGRADO: lo de adentro de las islas se expande afuera, anillo por anillo (ver edit/TexBleed.h)
// =====================================================================================================================
void TexEditBleed(TextureEditable* te, const std::vector<unsigned char>& cover, int margin, int* rect) {
    if (!te || margin <= 0 || !rect || rect[0] < 0 || cover.size() != (size_t)te->w * te->h) return;
    int x0 = rect[0] - margin, y0 = rect[1] - margin, x1 = rect[2] + margin, y1 = rect[3] + margin;   // [x0,x1) x [y0,y1)
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > te->w) x1 = te->w; if (y1 > te->h) y1 = te->h;
    const int rw = x1 - x0, rh = y1 - y0;
    if (rw <= 0 || rh <= 0) return;
    // el estado de cada texel de la zona: 2 = de una isla (fuente), 1 = ya relleno, 0 = afuera sin color nuevo
    std::vector<unsigned char> st((size_t)rw * rh, 0);
    for (int y = 0; y < rh; y++) for (int x = 0; x < rw; x++)
        if (cover[(size_t)(y0 + y) * te->w + (x0 + x)]) st[(size_t)y * rw + x] = 2;
    const bool indexed = TexEditIsIndexed(te);
    const Palette* pal = indexed ? IndexedPalette(te) : NULL;
    std::vector<int> ring;
    int bx0 = te->w, by0 = te->h, bx1 = -1, by1 = -1;
    for (int pass = 0; pass < margin; pass++) {
        ring.clear();
        for (int y = 0; y < rh; y++) for (int x = 0; x < rw; x++) {
            if (st[(size_t)y * rw + x] != 0) continue;
            bool hasNeighbor = false;
            for (int dy = -1; dy <= 1 && !hasNeighbor; dy++) for (int dx = -1; dx <= 1 && !hasNeighbor; dx++) {
                const int xx = x + dx, yy = y + dy;
                if ((dx || dy) && xx >= 0 && yy >= 0 && xx < rw && yy < rh && st[(size_t)yy * rw + xx] != 0) hasNeighbor = true;
            }
            if (hasNeighbor) ring.push_back(y * rw + x);
        }
        if (ring.empty()) break;
        for (size_t k = 0; k < ring.size(); k++) {
            const int x = ring[k] % rw, y = ring[k] / rw;
            const int tx = x0 + x, ty = y0 + y;
            float sum[4] = { 0, 0, 0, 0 }; int n = 0; int idx = -1;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                const int xx = x + dx, yy = y + dy;
                if (!(dx || dy) || xx < 0 || yy < 0 || xx >= rw || yy >= rh) continue;
                const unsigned char s2 = st[(size_t)yy * rw + xx];
                if (s2 == 0 || s2 == 3) continue;   // (3 = relleno en ESTA pasada: todavia no es fuente)
                const unsigned char* p = &te->rgba[((size_t)(y0 + yy) * te->w + (x0 + xx)) * 4];
                for (int c = 0; c < 4; c++) sum[c] += p[c];
                if (indexed && idx < 0) idx = te->index[(size_t)(y0 + yy) * te->w + (x0 + xx)];
                n++;
            }
            if (n == 0) continue;
            RecordAt(te, tx, ty);
            unsigned char* d = &te->rgba[((size_t)ty * te->w + tx) * 4];
            if (indexed && idx >= 0) { te->index[(size_t)ty * te->w + tx] = (unsigned char)idx; PalRGBA8(pal, idx, d); }
            else for (int c = 0; c < 4; c++) d[c] = (unsigned char)(sum[c] / n + 0.5f);
            st[(size_t)y * rw + x] = 3;
            if (tx < bx0) bx0 = tx; if (ty < by0) by0 = ty; if (tx > bx1) bx1 = tx; if (ty > by1) by1 = ty;
        }
        for (size_t k = 0; k < ring.size(); k++) if (st[(size_t)ring[k]] == 3) st[(size_t)ring[k]] = 1;
    }
    if (bx1 >= 0) {
        te->modified = true;
        TexEditRectJoin(rect, bx0, by0); TexEditRectJoin(rect, bx1, by1);
    }
}
