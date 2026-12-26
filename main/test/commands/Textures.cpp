#include "Helpers.h"
#include "edit/Stencil.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "io/GeneratedTexture.h"
#include "render/RayTracer.h"
#include "io/UVExport.h"
#include "ViewPorts/PopUp/ExportUVPopup.h"
#include "io/EditedTexture.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/Eyedropper.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "ViewPorts/PopUp/FileBrowser.h"
#include "WhiskUI/objects/UI.h"
#include "base/W3dConfig.h"
#include "W3dPalettes.h"
#include "edit/BrushEngine.h"
#include "ui/ViewPorts/PaintBar.h"
#include "edit/TexBleed.h"
#include "ViewPorts/PopUp/ColorPicker.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "io/ProjectResources.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptTexturesCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- texgentest : genera los 3 tipos de textura de prueba y revisa los pixeles (damero, cruces, rotulos, alpha) ----
    if (cmd == "texgentest") {
        bool ok = true;
        std::vector<unsigned char> px;
        const float gray[4] = { 0.2f, 0.4f, 0.6f, 0.5f };
        struct TG { static const unsigned char* P(const std::vector<unsigned char>& v, int w, int x, int y) { return &v[((size_t)y * w + x) * 4]; }
                    static bool Equal(const unsigned char* a, const unsigned char* b) { return a[0]==b[0] && a[1]==b[1] && a[2]==b[2]; } };
        // (1) liso con alpha: todos los pixeles = el color, alpha 128; sin alpha: 255
        W3dGenerateTexture(TexGenBlank, 32, 16, gray, true, px);
        { const unsigned char* p = TG::P(px, 32, 5, 7); const bool good = px.size() == 32*16*4 && p[0]==51 && p[1]==102 && p[2]==153 && p[3]==128;
          printf("      [texgentest] liso con alpha: (%d,%d,%d,%d) -> %s\n", p[0], p[1], p[2], p[3], good ? "OK" : "MAL"); if (!good) ok = false; }
        W3dGenerateTexture(TexGenBlank, 32, 16, gray, false, px);
        { const unsigned char* p = TG::P(px, 32, 31, 15); const bool good = p[3] == 255;
          printf("      [texgentest] liso sin alpha: a=%d -> %s\n", p[3], good ? "OK" : "MAL"); if (!good) ok = false; }
        // (2) grilla UV 256x256: celdas de 64 (cuadradas, fijas); centros de celdas vecinas distintos, de la misma
        //     paridad iguales, cruz de color en el centro (no gris), linea de borde mas clara
        W3dGenerateTexture(TexGenUVGrid, 256, 256, gray, false, px);
        { const unsigned char* a = TG::P(px, 256, 8, 8); const unsigned char* b = TG::P(px, 256, 72, 8); const unsigned char* c = TG::P(px, 256, 136, 8);
          const unsigned char* cross = TG::P(px, 256, 32, 32); const unsigned char* borderPx = TG::P(px, 256, 64, 8);
          const bool checker = !TG::Equal(a, b) && TG::Equal(a, c) && a[0] == a[1] && a[1] == a[2];
          const bool withCross = !(cross[0] == cross[1] && cross[1] == cross[2]);
          const bool withBorder = borderPx[0] > b[0];
          const bool good = checker && withCross && withBorder;
          printf("      [texgentest] grilla UV: damero=%s cruz de color=%s borde claro=%s -> %s\n", checker ? "si" : "no", withCross ? "si" : "no", withBorder ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (3) grilla de colores 256x256: columnas de distinto tono, filas mas claras arriba, rotulo blanco en la celda
        W3dGenerateTexture(TexGenColorGrid, 256, 256, gray, false, px);
        { const unsigned char* c0 = TG::P(px, 256, 4, 250); const unsigned char* c1 = TG::P(px, 256, 68, 250);
          const unsigned char* up = TG::P(px, 256, 4, 4);
          const bool tones = !TG::Equal(c0, c1);
          const bool moreLight = (up[0] + up[1] + up[2]) > (c0[0] + c0[1] + c0[2]);
          int white = 0; for (int y = 192; y < 256; y++) for (int x = 0; x < 64; x++) { const unsigned char* p = TG::P(px, 256, x, y); if (p[0] > 240 && p[1] > 240 && p[2] > 240) white++; }
          const bool caption = white > 10;
          const bool good = tones && moreLight && caption;
          printf("      [texgentest] grilla de colores: tonos por columna=%s, fila H mas clara=%s, rotulo A1 (%d px blancos)=%s -> %s\n", tones ? "si" : "no", moreLight ? "si" : "no", white, caption ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (3b) la grilla de colores NO se repite: 1024x64 (celdas de 16, 64 columnas): la columna 0, la 12 y la 32 difieren
        W3dGenerateTexture(TexGenColorGrid, 1024, 64, gray, false, px);
        { const unsigned char* a = TG::P(px, 1024, 8, 8); const unsigned char* b = TG::P(px, 1024, 200, 8); const unsigned char* c = TG::P(px, 1024, 520, 8);
          const unsigned char* line = TG::P(px, 1024, 16, 8);
          const bool good = !TG::Equal(a, b) && !TG::Equal(a, c) && !TG::Equal(b, c) && line[0] < 40 && line[1] < 40 && line[2] < 40;
          printf("      [texgentest] arcoiris sin repetir (col 0/12/32 distintas, linea negra)=%s -> %s\n", good ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (4) rectangular 512x256: celdas de 64 CUADRADAS -> 8 x 4 celdas (el damero cambia cada 64 px en las dos direcciones)
        W3dGenerateTexture(TexGenUVGrid, 512, 256, gray, false, px);
        { const unsigned char* a = TG::P(px, 512, 8, 8); const unsigned char* bx = TG::P(px, 512, 72, 8); const unsigned char* by = TG::P(px, 512, 8, 72);
          const bool good = !TG::Equal(a, bx) && !TG::Equal(a, by) && W3dTexGenCell(512, 256) == 64 && W3dTexGenCell(4096, 4096) == 64 && W3dTexGenCell(64, 64) == 16;
          printf("      [texgentest] rectangular 512x256: celdas cuadradas de 64=%s -> %s\n", good ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        // (5) tamanos raros: no revienta
        W3dGenerateTexture(TexGenColorGrid, 64, 20, gray, true, px); W3dGenerateTexture(TexGenUVGrid, 5, 3, gray, false, px);
        { const bool good = px.size() == 5*3*4; printf("      [texgentest] tamanos chicos: %s\n", good ? "OK" : "MAL"); if (!good) ok = false; }
        if (!ok) { err = "texgentest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- newtex <nombre> <w> <h> <blank|uvgrid|colorgrid> [alpha] : crea la textura en el proyecto y la asigna
    //      al material de la parte activa (revisa tamano y asignacion) ----
    // ---- texorphan <png> : (el EDITOR) cargar una textura, ponersela al material de la malla activa y SACARSELA:
    //      tiene que seguir cargada (huerfana, en la biblioteca). Despues Purge Orphans de texturas si la libera ----
    if (cmd == "texorphan") {
        std::string path; ss >> path;
        Mesh* m = ScriptActiveMesh();
        Material* mt = (m && !m->materialsGroup.empty()) ? m->materialsGroup[0].material : NULL;
        if (!mt || mt == MaterialDefault) { err = "texorphan: la malla activa necesita un material propio"; return false; }
        Texture* t = TextureTake(path);
        if (!t) { err = "texorphan: no se pudo cargar " + path; return false; }
        const std::string key = t->path;
        TextureSetIn(mt->texture, t);
        TextureRelease(t);               // (la de TextureTake: ahora el unico usuario es el material)
        TextureSetIn(mt->texture, NULL); // "No Texture"
        if (!TextureFind(key)) { err = "texorphan: sacarla del material la BORRO (tiene que quedar huerfana)"; return false; }
        std::vector<std::string> purged;
        W3dViewRecPurge(-1, &purged);
        if (TextureFind(key)) { err = "texorphan: Purge Orphans no la libero"; return false; }
        printf("      [texhuerfana] '%s' quedo huerfana al sacarla y Purge Orphans la libero OK\n", key.c_str());
        return true;
    }
    if (cmd == "newtex") {
        std::string name, typeS, alphaS; int w = 0, h = 0; ss >> name >> w >> h >> typeS >> alphaS;
        const int type = (typeS == "blank") ? TexGenBlank : (typeS == "uvgrid") ? TexGenUVGrid : (typeS == "colorgrid") ? TexGenColorGrid : -1;
        if (type < 0) { err = "newtex: blank|uvgrid|colorgrid"; return false; }
        const float col[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
        std::string msg;
        const std::string path = W3dCreateTextureProject(name, type, w, h, col, alphaS == "alpha", msg);
        if (path.empty()) { err = "newtex: " + msg; return false; }
        UVSetTexProject(path);
        Texture* t = TextureFind(path);
        if (!t || !t->iID) { err = "newtex: la textura no quedo cargada: " + path; return false; }
        if (t->width != w || t->height != h) { char b[160]; sprintf(b, "newtex: tamano %dx%d, se esperaba %dx%d", t->width, t->height, w, h); err = b; return false; }
        // NO se asigna a ningun material (menos al de defecto): solo se muestra en el UV editor, en memoria ("*")
        if (ActiveObj && ActiveObj->getType() == ObjectType::mesh) {
            Mesh* m = (Mesh*)ActiveObj;
            for (size_t i = 0; i < m->materialsGroup.size(); i++) if (m->materialsGroup[i].material && m->materialsGroup[i].material->texture == t) { err = "newtex: quedo asignada a un material (no debe)"; return false; }
        }
        if (UVTexProjectPath() != path) { err = "newtex: el UV editor no la muestra: " + UVTexProjectPath(); return false; }
        if (!TexEditUnsaved(t)) { err = "newtex: tendria que estar SIN guardar (*)"; return false; }
        printf("      [newtex] '%s' -> %s (%dx%d, en memoria, etiqueta '%s')\n", name.c_str(), path.c_str(), t->width, t->height, TexEditLabel(t).c_str());
        return true;
    }
    // ---- newtexpopup : abre el formulario de "Nueva textura" (para verlo con uishot) ----
    if (cmd == "newtexpopup") { extern void OpenNewTexturePopup(); OpenNewTexturePopup(); return true; }
    // ---- popupclick lx ly : click en el popup ACTIVO, en coordenadas locales a el (uishot despues para verlo) ----
    if (cmd == "popupclick") {
        int lx = 0, ly = 0; ss >> lx >> ly;
        if (!PopUpActive) { err = "popupclick: no hay popup activo"; return false; }
        PopUpBase* p = PopUpActive;
        const bool inside = p->Click(p->x + lx, p->y + ly);
        if (!inside) p->Close();
        p->Release();
        printf("      [popupclick] (%d,%d) -> %s; popup activo=%s\n", lx, ly, inside ? "inside" : "afuera (cerrado)", PopUpActive ? "si" : "no");
        return true;
    }
    // ---- popupinfo [activo|ninguno] : estado del popup activo; con argumento, falla si no coincide ----
    if (cmd == "popupinfo") {
        std::string esp; ss >> esp;
        if (PopUpActive) printf("      [popupinfo] activo en (%d,%d) %dx%d\n", PopUpActive->x, PopUpActive->y, PopUpActive->popUpWindow->width, PopUpActive->popUpWindow->height);
        else printf("      [popupinfo] ninguno\n");
        if (esp == "active" && !PopUpActive) { err = "popupinfo: no hay popup activo"; return false; }
        if (esp == "none" && PopUpActive) { err = "popupinfo: hay un popup activo"; return false; }
        return true;
    }
    // ---- tapxy <x> <y> [mouse] [menu|nomenu] : un TOQUE (o un click de mouse) en ese punto de la ventana, con los eventos
    //      en el orden de SDL (el mouse sintetizado y despues el dedo) y su tiempo (el toque se suelta un rato despues).
    //      Con menu/nomenu falla si al soltar no quedo (o quedo) un menu desplegable abierto ----
    if (cmd == "tapxy") {
        int x = -1, y = -1; std::string a, b; ss >> x >> y >> a >> b;
        if (x < 0 || y < 0) { err = "tapxy: uso: tapxy <x> <y> [mouse] [menu|nomenu]"; return false; }
        const bool mouse = (a == "mouse" || b == "mouse");
        const std::string expect = (a == "menu" || a == "nomenu") ? a : b;
        extern void InputUserSDL3(SDL_Event&);
        struct T {
            static void Button(Uint32 type, int x, int y, bool mouse) {
                SDL_Event e; memset(&e, 0, sizeof(e)); e.type = type; e.button.which = mouse ? 0 : SDL_TOUCH_MOUSEID;
                e.button.button = SDL_BUTTON_LEFT; e.button.clicks = 1; e.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
                e.button.x = x; e.button.y = y; InputUserSDL3(e); }
            static void Finger(Uint32 type, int x, int y) {
                int ww = 0, hh = 0; if (window) SDL_GetWindowSize(window, &ww, &hh);
                if (ww <= 0 || hh <= 0) { ww = MenuScreenW; hh = MenuScreenH; }
                SDL_Event e; memset(&e, 0, sizeof(e)); e.type = type; e.tfinger.fingerId = 1;
                e.tfinger.x = ((float)x + 0.5f) / (float)ww; e.tfinger.y = ((float)y + 0.5f) / (float)hh;
                e.tfinger.pressure = (type == SDL_FINGERUP) ? 0.0f : 1.0f; InputUserSDL3(e); }
        };
        if (window) SDL_WarpMouseInWindow(window, (float)x, (float)y);
        T::Button(SDL_MOUSEBUTTONDOWN, x, y, mouse);
        if (!mouse) T::Finger(SDL_FINGERDOWN, x, y);
        SDL_Delay(90);
        if (!mouse) T::Finger(SDL_FINGERUP, x, y);
        T::Button(SDL_MOUSEBUTTONUP, x, y, mouse);
        extern bool LayoutMenuOpen();
        const bool open = LayoutMenuOpen();
        printf("      [tapxy] %s en (%d,%d): menu %s\n", mouse ? "click" : "toque", x, y, open ? "ABIERTO" : "cerrado");
        if (expect == "menu" && !open) { err = "tapxy: no quedo ningun menu abierto"; return false; }
        if (expect == "nomenu" && open) { err = "tapxy: quedo un menu abierto"; return false; }
        return true;
    }
    // ---- touch 1|0 : simula que hubo (o no) pantalla tactil (ToolbarUsesTouch) para probar la UI tactil ----
    if (cmd == "touch") {
        int v = 1; ss >> v; extern Uint32 g_lastFingerTicks; g_lastFingerTicks = v ? SDL_GetTicks() : 0;
        return true;
    }
    // ---- texassign : le asigna la textura MOSTRADA en el UV editor al material de la parte activa de la malla activa ----
    if (cmd == "texassign") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        Texture* t = UVShownTexture(m); if (!t) { err = "texassign: el UV editor no muestra ninguna textura"; return false; }
        const int p = UVShownPart(m);
        if (p < 0 || p >= (int)m->materialsGroup.size() || !m->materialsGroup[(size_t)p].material) { err = "texassign: sin parte/material"; return false; }
        m->materialsGroup[(size_t)p].material->texture = t; m->materialsGroup[(size_t)p].material->textureOn = true;
        UVSetTexProject(std::string());   // el editor sigue a la parte (que ya la tiene)
        return true;
    }
    // ---- brushradius px : radio del pincel en pixeles de pantalla ----
    // ---- wait ms : pausa real (animaciones por tiempo: el desvanecido de la vista previa del radio) ----
    if (cmd == "wait") { int ms = 0; ss >> ms; if (ms > 0) SDL_Delay((Uint32)ms); return true; }
    // ---- texcount <r> <g> <b> <tol> <min> [max] : ASSERT de cuantos texels de ese color (0..255, +- tol) tiene la textura
    //      que se esta pintando (la del editor UV / la del 3D) ----
    if (cmd == "texcount") {
        int r = 0, g = 0, b = 0, tol = 8, mn = 0, mx = -1; ss >> r >> g >> b >> tol >> mn; if (!(ss >> mx)) mx = -1;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        extern Texture* WP3DPaintedTexture(); if (!t) t = WP3DPaintedTexture();
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texcount: no hay textura"; return false; }
        int n = 0;
        for (int i = 0; i < te->w * te->h; i++) {
            const unsigned char* p = &te->rgba[(size_t)i * 4];
            if (abs(p[0] - r) <= tol && abs(p[1] - g) <= tol && abs(p[2] - b) <= tol) n++;
        }
        printf("      [texcount] %d texels de %d %d %d (min %d%s)\n", n, r, g, b, mn, mx >= 0 ? ", con tope" : "");
        if (n < mn || (mx >= 0 && n > mx)) { err = "texcount: no es la cantidad esperada"; return false; }
        return true;
    }
    // ---- stencil <sub> : EL STENCIL de la pintura (edit/Stencil.h)
    //      stencil set <ruta|none>            la imagen (una textura; none = sacarlo)
    //      stencil xf <cx> <cy> <alto> [giro] su lugar en el marco (0..1), su alto (fraccion del marco) y el giro (grados)
    //      stencil mix <n>                    la mezcla (0 mezclar, 1 multiplicar, 2 oscurecer, 3 aclarar, 4 pantalla,
    //                                         5 sumar, 6 restar, 7 superponer)
    //      stencil edit <0|1>                 el tilde de moverlo
    //      stencil is <on|off>                ASSERT: hay stencil (con sus pixeles) o no
    //      stencil xfis <cx> <cy> <alto> [tol] ASSERT de su lugar ----
    if (cmd == "stencil") {
        std::string sub; ss >> sub;
        if (sub == "set") {
            std::string path; ss >> path;
            if (path == "none") { StencilSet(NULL); return true; }
            Texture* t = TextureTake(path);
            if (!t) { err = "stencil: no pude cargar '" + path + "'"; return false; }
            StencilSet(t); TextureRelease(t);
            printf("      [stencil] %s (%dx%d)\n", path.c_str(), t->width, t->height);
            return true;
        }
        if (sub == "xf") {
            StencilXform& x = StencilTransform(); float r = 0; ss >> x.cx >> x.cy >> x.height >> r; x.rot = r * 3.14159265f / 180.0f;
            g_redraw = true; return true;
        }
        if (sub == "mix") { int n = 0; ss >> n; StencilMixMode() = n; return true; }
        if (sub == "edit") { int n = 0; ss >> n; StencilEditing() = (n != 0); g_redraw = true; return true; }
        if (sub == "is") {
            std::string w; ss >> w; const bool on = StencilOn();
            printf("      [stencil] %s\n", on ? "on" : "off");
            if (on != (w == "on")) { err = "stencil: no es " + w; return false; }
            return true;
        }
        if (sub == "xfis") {
            float cx = 0, cy = 0, h = 0, tol = 0.01f; ss >> cx >> cy >> h; if (!(ss >> tol)) tol = 0.01f;
            const StencilXform& x = StencilTransform();
            printf("      [stencil] centro %.3f %.3f alto %.3f giro %.1f\n", x.cx, x.cy, x.height, x.rot * 180.0f / 3.14159265f);
            if (fabsf(x.cx - cx) > tol || fabsf(x.cy - cy) > tol || fabsf(x.height - h) > tol) { err = "stencil: no esta donde se esperaba"; return false; }
            return true;
        }
        err = "stencil: uso: stencil set|xf|mix|edit|is|xfis"; return false;
    }
    // ---- brushradius <px> : el radio del pincel. 'brushradius is <px> [more|less|tol]' : ASSERT (mas grande / mas chico / igual) ----
    if (cmd == "brushradius") {
        std::string first; ss >> first;
        if (first == "is") {
            float e = 0; std::string how; ss >> e >> how;
            const float r = BrushGet().radiusPx;
            printf("      [brushradius] %.1f px (esperado %s %.1f)\n", r, how.empty() ? "=" : how.c_str(), e);
            const bool ok = how == "more" ? r > e + 0.5f : how == "less" ? r < e - 0.5f : fabsf(r - e) <= (how.empty() ? 0.5f : (float)atof(how.c_str()));
            if (!ok) { err = "brushradius: el radio no es el esperado"; return false; }
            return true;
        }
        BrushGet().radiusPx = first.empty() ? 40.0f : (float)atof(first.c_str());
        return true;
    }
    // ---- brushcolor r g b [a] [fuerza] : color (0..1) y fuerza del pincel ----
    if (cmd == "brushcolor") {
        // brushcolor is <r> <g> <b> [tol] : ASSERT del color del pincel (0..255)
        { std::streampos at = ss.tellg(); std::string w; ss >> w;
          if (w == "is") {
              int er = 0, eg = 0, eb = 0, tol = 2; ss >> er >> eg >> eb >> tol;
              const float* c = BrushGet().color;
              const int r = (int)(c[0] * 255 + 0.5f), g = (int)(c[1] * 255 + 0.5f), b = (int)(c[2] * 255 + 0.5f);
              printf("      [brushcolor] el pincel: %d %d %d (se espera %d %d %d +-%d)\n", r, g, b, er, eg, eb, tol);
              if (abs(r - er) > tol || abs(g - eg) > tol || abs(b - eb) > tol) { err = "brushcolor is: el pincel tiene otro color"; return false; }
              return true;
          }
          ss.clear(); ss.seekg(at); }
        float r = 1, g = 1, b = 1, a = 1, f = -1; ss >> r >> g >> b >> a >> f;
        BrushState& br = BrushGet(); br.color[0] = r; br.color[1] = g; br.color[2] = b; br.color[3] = a; br.palIdx = -1;
        if (f >= 0) br.force = f;
        return true;
    }
    // ---- texdab u v radioTexels : un toque del pincel (getColor/fuerza/curva del pincel) sobre la textura mostrada, con undo ----
    if (cmd == "texdab") {
        float u = 0.5f, v = 0.5f, r = 8; ss >> u >> v >> r;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texdab: no hay textura mostrada/editable"; return false; }
        BrushState& br = BrushGet(); unsigned char rgba[4];
        for (int q = 0; q < 4; q++) { float c = br.color[q]; if (c < 0) c = 0; if (c > 1) c = 1; rgba[q] = (unsigned char)(c * 255.0f + 0.5f); }
        UndoTextureStart(te);
        int rect[4] = { -1, -1, -1, -1 };
        const bool change = TexEditDab(te, u * te->w, v * te->h, r, rgba, br.force, EffectiveBrushFalloff(), rect);
        if (rect[0] >= 0) TexEditUpload(te, rect[0], rect[1], rect[2], rect[3]);
        UndoTextureConfirm(change);
        printf("      [texdab] (%.2f,%.2f) r=%.1f -> %s\n", u, v, r, change ? "painted" : "none");
        return true;
    }

    // ---- texfill u0 v0 u1 v1 r g b [a] : pinta un rectangulo de la textura mostrada con ese color (0..1) ----
    if (cmd == "texfill") {
        float u0 = 0, v0 = 0, u1 = 1, v1 = 1, r = 0, g = 0, b = 0, a = 1; ss >> u0 >> v0 >> u1 >> v1 >> r >> g >> b >> a;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texfill: no hay textura mostrada/editable"; return false; }
        const float cc[4] = { r, g, b, a }; unsigned char px[4];
        for (int k = 0; k < 4; k++) { float c = cc[k]; if (c < 0) c = 0; if (c > 1) c = 1; px[k] = (unsigned char)(c * 255.0f + 0.5f); }
        int x0 = (int)(u0 * te->w), y0 = (int)(v0 * te->h), x1 = (int)(u1 * te->w), y1 = (int)(v1 * te->h);
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > te->w) x1 = te->w; if (y1 > te->h) y1 = te->h;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) memcpy(&te->rgba[((size_t)y * te->w + x) * 4], px, 4);
        te->modified = true;
        TexEditUpload(te, x0, y0, x1, y1);
        RTInvalidate();
        return true;
    }
    // ---- uvexport w h ruta.png : el mapa UV de la malla activa (filtrado por la textura mostrada) a un PNG RGBA ----
    if (cmd == "uvexport") {
        int w = 0, h = 0; std::string path; ss >> w >> h >> path;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "uvexport: no hay malla activa"; return false; }
        std::string msg;
        if (!UVExportPNG(m, UVShownTexture(m), w, h, path, msg)) { err = "uvexport: " + msg; return false; }
        return true;
    }
    // ---- uvexportalpha w h x y alfa [tol] : rasteriza el mapa UV en memoria y compara el alfa de un pixel ----
    if (cmd == "uvexportalpha") {
        int w = 0, h = 0, x = 0, y = 0, ea = 0, tol = 2; ss >> w >> h >> x >> y >> ea >> tol;
        Mesh* m = ScriptActiveMesh();
        std::vector<unsigned char> rgba; int faces = 0;
        if (!UVExportRaster(m, UVShownTexture(m), w, h, rgba, &faces)) { err = "uvexportalpha: no hay UV"; return false; }
        if (x < 0 || y < 0 || x >= w || y >= h) { err = "uvexportalpha: fuera de la imagen"; return false; }
        const int a = rgba[((size_t)y * w + x) * 4 + 3];
        printf("      [uvexportalfa] (%d,%d) alfa=%d (%d caras)\n", x, y, a, faces);
        if (abs(a - ea) > tol) { char b[96]; sprintf(b, "uvexportalpha: alfa %d, se esperaba %d", a, ea); err = b; return false; }
        return true;
    }
    // ---- uvexportdef w h : el tamano que propone el popup (textura mostrada / 512 en PC) tiene que ser w x h ----
    if (cmd == "uvexportdef") {
        int ew = 0, eh = 0; ss >> ew >> eh;
        Mesh* m = ScriptActiveMesh();
        int w = 0, h = 0; UVExportDefaultSize(UVShownTexture(m), w, h);
        printf("      [uvexportdef] %dx%d (nombre '%s')\n", w, h, UVExportDefaultName(m, UVShownTexture(m)).c_str());
        if (w != ew || h != eh) { char b[96]; sprintf(b, "uvexportdef: %dx%d, se esperaba %dx%d", w, h, ew, eh); err = b; return false; }
        return true;
    }
    // ---- uvexportpopup : abre el formulario "Export UV Layout" (para uishot / popupinfo) ----
    if (cmd == "uvexportpopup") { OpenExportUVPopup(); return true; }
    // ---- uvexportnow : exporta con lo que dice el formulario (sin confirmar sobrescritura) ----
    if (cmd == "uvexportnow") {
        std::string path, msg;
        if (!ExportUVNow(path, msg)) { err = "uvexportnow: " + msg; return false; }
        printf("      [uvexportnow] -> %s\n", path.c_str());
        return true;
    }

    // ---- texpixel u v [er eg eb tol] : color del texel de la textura mostrada; con esperado, falla si no coincide ----
    if (cmd == "texpixel") {
        float u = 0, v = 0; ss >> u >> v;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texpixel: no hay textura mostrada/editable"; return false; }
        int x = (int)(u * te->w), y = (int)(v * te->h);
        if (x < 0) x = 0; if (y < 0) y = 0; if (x >= te->w) x = te->w - 1; if (y >= te->h) y = te->h - 1;
        const unsigned char* p = &te->rgba[((size_t)y * te->w + x) * 4];
        int er, eg, eb, tol;
        if (ss >> er >> eg >> eb >> tol) {
            if (abs((int)p[0] - er) > tol || abs((int)p[1] - eg) > tol || abs((int)p[2] - eb) > tol) {
                char b[160]; sprintf(b, "texpixel (%.2f,%.2f): (%d,%d,%d), se esperaba (%d,%d,%d)", u, v, p[0], p[1], p[2], er, eg, eb); err = b; return false;
            }
        } else printf("      [texpixel] (%.2f,%.2f) = (%d,%d,%d,%d)\n", u, v, p[0], p[1], p[2], p[3]);
        return true;
    }
    // ---- texsave / texext <ruta.png> / texint : guardar la textura mostrada, hacerla externa (PNG de disco) o interna ----
    if (cmd == "texsave" || cmd == "texext" || cmd == "texint") {
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = cmd + ": no hay textura mostrada/editable"; return false; }
        std::string msg; bool ok;
        if (cmd == "texsave") ok = TexEditSave(te, msg);
        else if (cmd == "texext") { std::string path; ss >> path; ok = TexEditMakeExternal(te, path, msg); }
        else ok = TexEditMakeInternal(te, msg);
        if (!ok) { err = cmd + ": " + msg; return false; }
        printf("      [%s] %s (externa=%s, etiqueta '%s')\n", cmd.c_str(), t->path.c_str(), TexEditIsExternal(t) ? "si" : "no", TexEditLabel(t).c_str());
        return true;
    }
    // ---- texlabel [esperado] : etiqueta de la textura mostrada (nombre + "*" si esta sin guardar) ----
    if (cmd == "texlabel") {
        std::string esp; ss >> esp;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        if (!t) { err = "texlabel: no hay textura mostrada"; return false; }
        const std::string lbl = TexEditLabel(t);
        if (!esp.empty() && lbl != esp) { err = "texlabel: '" + lbl + "', se esperaba '" + esp + "'"; return false; }
        printf("      [texlabel] '%s'\n", lbl.c_str());
        return true;
    }
    // ---- texpaint3d dx dy : un toque del pincel de TEXTURE PAINT en el viewport 3D activo, en (centro + dx, dy) ----
    // ================= EL MOTOR DE PINCELES, EL PIXEL ART, LAS TEXTURAS INDEXADAS Y LA BARRA DE PINTURA =================
    // ---- brush <id> : elige el pincel ("whisk3d/basic", "whisk3d/pixel", "classic/pencil"...) ----
    if (cmd == "brush") {
        std::string id; ss >> id;
        const int i = BrushFind(id);
        if (i < 0) { BrushPresets(); }
        const int j = BrushFind(id);
        if (j < 0) { err = "brush: no hay un pincel '" + id + "'"; return false; }
        BrushSetActive(j);
        printf("      [brush] %s (%s, tipo %d)\n", BrushActive().id.c_str(), BrushActive().group.c_str(), BrushActive().kind);
        return true;
    }
    // Exercise the brush editor through its UV toolbar and keyboard actions.
    if (cmd == "brushstudio") {
        std::string folder; ss >> folder;
        if (!w3dFileSystem::IsDir(folder)) { err = "brushstudio: missing temporary folder"; return false; }
        struct UserFolder {
            std::string previous;
            explicit UserFolder(const std::string& path) : previous(w3dFileSystem::GetUserDataDir()) {
                w3dFileSystem::SetUserDataDir(path);
            }
            ~UserFolder() { w3dFileSystem::SetUserDataDir(previous); }
        } isolated(folder);
        ViewportBase* vp = viewPortActive;
        if (!vp || vp->ViewportKind() != 4) { err = "brushstudio: UV editor is not active"; return false; }
        BrushReloadPresets("");
        vp->ToolbarSync();
        if (!PaintBarActivate(vp, PB_BrushEditor) || !PopUpActive) {
            err = "brushstudio: brush editor did not open"; return false;
        }
        BrushGet().radiusPx = 19;
        BrushGet().force = 0.75f;
        BrushPaintFalloff().type = FoConstant;
        BrushEditActive().blend = BrushBlendMultiply;
        BrushStamp& stamp = BrushEditActive().stamp;
        stamp.name = "QA stamp"; stamp.width = 2; stamp.height = 1;
        stamp.mask.push_back(255); stamp.mask.push_back(0);
        std::vector<unsigned char> dab, stroke;
        BrushPreviewPixels(dab, 128, 64, false);
        BrushPreviewPixels(stroke, 128, 64, true);
        if (dab == stroke || dab[(32*128+64)*4] >= 255 || dab[0] != 255) {
            err = "brushstudio: preview modes did not render different marks"; return false;
        }
        const int mouseX = vp->x + 4, mouseY = vp->y + 4;
        for (int i = 0; i < 6; ++i) LayoutKeyUI(LayoutKey::Down, mouseX, mouseY);
        LayoutKeyUI(LayoutKey::Enter, mouseX, mouseY);
        if (!g_activeTextField || !PopUpActive) { err = "brushstudio: name dialog did not open"; return false; }
        g_activeTextField->text = "Pincel QA";
        if (!PopUpActive->KeyInText(true)) { err = "brushstudio: name not accepted"; return false; }
        const std::string id = BrushActive().id;
        if (BrushActive().name != "Pincel QA" || BrushActive().preview.empty() ||
            !w3dFileSystem::FileExists(BrushActive().preview) || !w3dFileSystem::FileExists(BrushActive().sourcePath)) {
            err = "brushstudio: brush or PNG failed to save"; return false;
        }
        if (PopUpActive) PopUpActive->Close();
        BrushSetActive(0);
        BrushReloadPresets("");
        const int saved = BrushFind(id);
        if (saved < 0) { err = "brushstudio: missing saved brush after reload"; return false; }
        BrushSetActive(saved);
        if (BrushActive().kind != BrushKindBasic || BrushActive().blend != BrushBlendMultiply ||
            BrushPaintFalloff().type != FoConstant || BrushGet().radiusPx != 19 || BrushGet().force != 0.75f ||
            BrushActive().stamp.name != "QA stamp" || BrushActive().stamp.mask.size() != 2 ||
            BrushActive().stamp.mask[0] != 255 || BrushActive().stamp.mask[1] != 0) {
            err = "brushstudio: saved properties did not round-trip"; return false;
        }
        if (!PaintBarActivate(vp, PB_BrushEditor)) { err = "brushstudio: could not reopen editor"; return false; }
        for (int i = 0; i < 2; ++i) LayoutKeyUI(LayoutKey::Down, mouseX, mouseY);
        LayoutKeyUI(LayoutKey::Enter, mouseX, mouseY);
        FileBrowser* exportDialog = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!exportDialog || !exportDialog->withName) { err = "brushstudio: missing export dialog"; return false; }
        exportDialog->Open(folder);
        exportDialog->fileName.SetText("Externo");
        exportDialog->AcceptNow();
        if (!w3dFileSystem::FileExists(w3dFileSystem::JoinPath(folder, "Externo.myb")) ||
            !w3dFileSystem::FileExists(w3dFileSystem::JoinPath(folder, "Externo_prev.png"))) {
            err = "brushstudio: missing exported brush or preview"; return false;
        }
        LayoutKeyUI(LayoutKey::Up, mouseX, mouseY);
        LayoutKeyUI(LayoutKey::Enter, mouseX, mouseY);
        FileBrowser* importDialog = dynamic_cast<FileBrowser*>(PopUpActive);
        if (!importDialog || importDialog->withName) { err = "brushstudio: missing import dialog"; return false; }
        importDialog->Open(folder);
        if (!importDialog->EnterName("Externo.myb")) { err = "brushstudio: exported brush not listed"; return false; }
        importDialog->AcceptNow();
        if (BrushActive().name != "Externo" || BrushActive().stamp.mask.size() != 2 || BrushActive().preview.empty()) {
            err = "brushstudio: imported brush or preview missing"; return false;
        }
        if (PopUpActive) PopUpActive->Close();
        return true;
    }
    // ---- brushlist [min] : cuantos pinceles hay (y por grupo); con min, ERROR si hay menos ----
    if (cmd == "brushlist") {
        int mn = 0; ss >> mn;
        const std::vector<BrushPreset>& ps = BrushPresets();
        std::string groups; std::string last; int nSmudge = 0;
        for (size_t i = 0; i < ps.size(); i++) { if (ps[i].group != last) { groups += " " + ps[i].group; last = ps[i].group; } if (ps[i].smudges) nSmudge++; }
        printf("      [brushlist] %d pinceles (%d con smudge):%s\n", (int)ps.size(), nSmudge, groups.c_str());
        if ((int)ps.size() < mn) { char b[96]; sprintf(b, "brushlist: %d pinceles < %d", (int)ps.size(), mn); err = b; return false; }
        return true;
    }
    // ---- brushdir <carpeta|-> : otra carpeta de pinceles (las pruebas; "-" = la de siempre, res/brushes) ----
    if (cmd == "brushdir") { std::string d; ss >> d; BrushReloadPresets(d == "-" ? std::string() : d); printf("      [brushdir] %d pinceles\n", (int)BrushPresets().size()); return true; }
    // ---- pen <presion|off> [tiltx tilty] [eraser] : el LAPIZ de la tableta (como lo pone XInput2) ----
    if (cmd == "pen") {
        std::string a; ss >> a;
        PenState& p = BrushPen();
        if (a == "off") { p = PenState(); printf("      [pen] off\n"); return true; }
        p.active = true; p.pressure = (float)atof(a.c_str()); p.tiltX = 0; p.tiltY = 0; p.eraser = false;
        std::string t1, t2, t3; ss >> t1 >> t2 >> t3;
        if (!t1.empty() && t1 != "eraser") { p.tiltX = (float)atof(t1.c_str()); p.tiltY = (float)atof(t2.c_str()); if (t3 == "eraser") p.eraser = true; }
        else if (t1 == "eraser") p.eraser = true;
        printf("      [pen] presion %.2f, inclinacion %.2f %.2f%s\n", p.pressure, p.tiltX, p.tiltY, p.eraser ? ", goma" : "");
        return true;
    }
    if (cmd == "brushseed") { unsigned n = 1; ss >> n; BrushSeed(n); return true; }
    if (cmd == "brushstep") { double dt = -1; ss >> dt; BrushFixedStep(dt); return true; }
    if (cmd == "pixelsize") { int n = 1; ss >> n; BrushPixelSize() = n; return true; }
    if (cmd == "texelview") { std::string a; ss >> a; BrushTexelPreview() = (a != "off"); return true; }
    // (las ordenes del 3D de abajo: el viewport 3D activo, o el primero del layout)
    struct VP3 { static Viewport3D* Get() {
        if (viewPortActive && viewPortActive->ViewportKind() == 1) return (Viewport3D*)viewPortActive;
        struct VK { static ViewportBase* Find(ViewportBase* n) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == 1 ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA); if (a) return a; return Find(((ViewportColumn*)n)->childB); } };
        return (Viewport3D*)VK::Find(rootViewport); } };
    // ---- texpaint3dline dx0 dy0 dx1 dy1 [n] : un TRAZO 3D en linea recta (desde el centro de la vista, en n eventos) ----
    if (cmd == "texpaint3dline") {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0, n = 10; ss >> x0 >> y0 >> x1 >> y1 >> n;
        Viewport3D* vp = VP3::Get();
        if (!vp || InteractionMode != TexturePaint) { err = "texpaint3dline: hace falta la vista 3D en Texture Paint"; return false; }
        rootViewport->Render();
        extern bool W3dTexPaint3DLine(Viewport3D*, int, int, int, int, int);
        const int cx = vp->x + vp->width / 2, cy = vp->y + vp->height / 2;
        const bool change = W3dTexPaint3DLine(vp, cx + x0, cy + y0, cx + x1, cy + y1, n);
        printf("      [texpaint3dline] (%+d,%+d) -> (%+d,%+d): %s\n", x0, y0, x1, y1, change ? "painted" : "none");
        if (!change) { err = "texpaint3dline: no pinto nada"; return false; }
        return true;
    }
    // ---- texeloutline3d dx dy [min] : la VISTA DEL TEXEL en el 3D (cuantos poligonos); con min, ERROR si hay menos ----
    if (cmd == "texeloutline3d") {
        int dx = 0, dy = 0, mn = -1; ss >> dx >> dy >> mn;
        Viewport3D* vp = VP3::Get();
        if (!vp) { err = "texeloutline3d: no hay vista 3D"; return false; }
        rootViewport->Render();
        extern int W3dTexelOutline3D(Viewport3D*, int, int, int*);
        int pts = 0; const int n = W3dTexelOutline3D(vp, vp->x + vp->width / 2 + dx, vp->y + vp->height / 2 + dy, &pts);
        printf("      [texeloutline3d] %d poligono(s), %d puntos\n", n, pts);
        if (mn >= 0 && n < mn) { err = "texeloutline3d: menos poligonos de los esperados"; return false; }
        return true;
    }
    // ---- bbtype <celda 0|1> <texto> [corrimiento_px] [esperado] : la FILA DEL PINCEL con EVENTOS REALES (los del mouse
    //      y del teclado, por InputUserSDL3): click en la celda (0 = radio o tamaño del pixel, 1 = valor) que se corre
    //      'corrimiento' px entre apretar y soltar (como un lapiz o un dedo), escribir el numero y Enter. Con esperado:
    //      ERROR si el radio (o el tamaño del pixel, o el valor en %) no quedo en ese numero ----
    if (cmd == "bbtype") {
#ifndef W3D_SYMBIAN
        int idx = 0, jit = 0; float expect = -1; std::string txt; ss >> idx >> txt >> jit >> expect;
        Viewport3D* vp = VP3::Get();
        int cx, cy;
        extern bool BrushBarCellCenter(ViewportBase*, int, int&, int&);
        if (!vp || !BrushBarCellCenter(vp, idx, cx, cy)) { err = "bbtype: no hay fila del pincel (modo pintura?)"; return false; }
        extern void InputUserSDL3(SDL_Event&);
        SDL_Event e;
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEMOTION; e.motion.x = cx; e.motion.y = cy; InputUserSDL3(e);
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEBUTTONDOWN; e.button.button = SDL_BUTTON_LEFT; e.button.state = SDL_PRESSED;
        e.button.clicks = 1; e.button.x = cx; e.button.y = cy; InputUserSDL3(e);
        if (jit) { memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEMOTION; e.motion.x = cx + jit; e.motion.y = cy; e.motion.state = SDL_BUTTON_LMASK; InputUserSDL3(e); }
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEBUTTONUP; e.button.button = SDL_BUTTON_LEFT; e.button.state = SDL_RELEASED;
        e.button.clicks = 1; e.button.x = cx + jit; e.button.y = cy; InputUserSDL3(e);
        for (size_t i = 0; i < txt.size(); i++) {
            memset(&e, 0, sizeof(e)); e.type = SDL_TEXTINPUT; e.text.text[0] = txt[i]; e.text.text[1] = 0; InputUserSDL3(e);
        }
        memset(&e, 0, sizeof(e)); e.type = SDL_KEYDOWN; e.key.state = SDL_PRESSED; e.key.keysym.sym = SDLK_RETURN; e.key.keysym.scancode = SDL_SCANCODE_RETURN; InputUserSDL3(e);
        memset(&e, 0, sizeof(e)); e.type = SDL_KEYUP; e.key.state = SDL_RELEASED; e.key.keysym.sym = SDLK_RETURN; e.key.keysym.scancode = SDL_SCANCODE_RETURN; InputUserSDL3(e);
        const float got = (idx == 1) ? BrushGet().force * 100.0f : (PaintBarPixelSizeOn(vp) ? (float)BrushPixelSize() : BrushGet().radiusPx);
        printf("      [bbtype] celda %d, corrimiento %d px, '%s' -> %.1f\n", idx, jit, txt.c_str(), got);
        if (expect >= 0 && fabsf(got - expect) > 0.5f) { char b[96]; sprintf(b, "bbtype: quedo %.1f, se esperaba %.1f", got, expect); err = b; return false; }
        return true;
#else
        err = "bbtype: no en Symbian"; return false;
#endif
    }
    // ---- texeloutlineuv u v [lado_px] : la VISTA DEL TEXEL en el editor UV con el mouse en (u,v); con lado: ERROR si el
    //      cuadrado no mide eso (px de pantalla, +-1) ----
    if (cmd == "texeloutlineuv") {
        float u = 0.5f, v = 0.5f, side = -1; ss >> u >> v >> side;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        UVEditor* uv = (UVEditor*)VK::Find(rootViewport, 4);
        if (!uv) { err = "texeloutlineuv: no hay UV editor"; return false; }
        int mx, my; UVScreenOfUV(uv, u, v, mx, my); uv->lastMx = mx; uv->lastMy = my;
        float q[8];
        if (!UVTexelOutline(uv, q)) { err = "texeloutlineuv: no hay texel ahi"; return false; }
        const float w = q[2] - q[0], h = q[7] - q[1];
        printf("      [texeloutlineuv] cuadrado de %.1f x %.1f px\n", w, h);
        if (side > 0 && (fabsf(w - side) > 1.0f || fabsf(h - side) > 1.0f)) { err = "texeloutlineuv: el cuadrado no mide lo esperado"; return false; }
        return true;
    }
    // ---- uvscale <factor> : achica (o agranda) los UV de la malla activa alrededor del centro de la imagen (las pruebas
    //      del sangrado: islas con lugar afuera) ----
    if (cmd == "uvscale") {
        float f = 0.5f; ss >> f;
        Mesh* m = ScriptActiveMesh();
        if (!m || !m->uv) { err = "uvscale: no hay malla con UVs"; return false; }
        for (int i = 0; i < m->vertexSize; i++) { m->uv[i*2] = 0.5f + (m->uv[i*2] - 0.5f) * f; m->uv[i*2+1] = 0.5f + (m->uv[i*2+1] - 0.5f) * f; }
        m->skinGeomVersion++;
        printf("      [uvscale] %.2f (%d vertices)\n", f, m->vertexSize);
        return true;
    }
    // ---- texbleedcheck [tol] : el SANGRADO de la textura a la vista. Cada texel de AFUERA de las islas pegado a una
    //      (el primer anillo) tiene que tener el color promedio de los de adentro que toca (+-tol); y alguno tiene que
    //      ser distinto del fondo (hubo sangrado). Para usar despues de pintar una textura nueva ----
    if (cmd == "texbleedcheck") {
        int tol = 3; ss >> tol;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texbleedcheck: no hay textura a la vista"; return false; }
        TexBleedStrokeStart(te);
        const unsigned char* cov = TexBleedCoverMask();
        if (!cov || TexBleedCovered() <= 0) { err = "texbleedcheck: ninguna malla usa la textura"; return false; }
        int ring = 0, bad = 0, colored = 0, maxd = 0;
        for (int y = 0; y < te->h; y++) for (int x = 0; x < te->w; x++) {
            if (cov[(size_t)y * te->w + x]) continue;
            float sum[3] = { 0, 0, 0 }; int n = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                const int xx = x + dx, yy = y + dy;
                if (!(dx || dy) || xx < 0 || yy < 0 || xx >= te->w || yy >= te->h || !cov[(size_t)yy * te->w + xx]) continue;
                const unsigned char* p = &te->rgba[((size_t)yy * te->w + xx) * 4];
                for (int c = 0; c < 3; c++) sum[c] += p[c];
                n++;
            }
            if (!n) continue;
            ring++;
            const unsigned char* q = &te->rgba[((size_t)y * te->w + x) * 4];
            int d = 0;
            for (int c = 0; c < 3; c++) { const int dc = abs((int)(sum[c] / n + 0.5f) - (int)q[c]); if (dc > d) d = dc; }
            if (d > maxd) maxd = d;
            if (d > tol) bad++;
            if (abs((int)q[0] - 128) > 20 || abs((int)q[1] - 128) > 20 || abs((int)q[2] - 128) > 20) colored++;
        }
        printf("      [texbleedcheck] %d texels de borde afuera: %d con color nuevo, %d mal (dif max %d), islas %d texels\n",
               ring, colored, bad, maxd, TexBleedCovered());
        if (bad > 0) { err = "texbleedcheck: texels de afuera con otro color que el de la isla (linea en la costura)"; return false; }
        if (colored == 0) { err = "texbleedcheck: no hubo sangrado"; return false; }
        return true;
    }
    // ---- eyedropuv u v [r g b tol [drag u2 v2]] : el CUENTAGOTAS con Ctrl: apretar Ctrl, click y soltar sobre el editor
    //      UV en (u,v) (los mismos eventos del mouse); el color de lo que se ve pasa al pincel. Con r g b: ERROR si no es
    //      ese. Con 'drag u2 v2': apretar en (u,v), arrastrar hasta (u2,v2) y soltar ahi: el PROMEDIO del circulo ----
    // ---- eyedrop3d dx dy [r g b tol] : el CUENTAGOTAS con Ctrl en la VISTA 3D (Pintura de Textura), en el centro + (dx,dy):
    //      sobre la malla toma el TEXEL (sin la luz de la vista). ERROR si no salio de la textura o no es ese color ----
    if (cmd == "eyedrop3d") {
#ifndef W3D_SYMBIAN
        int dx = 0, dy = 0, er = -1, eg = -1, eb = -1, tol = 8; ss >> dx >> dy >> er >> eg >> eb >> tol;
        Viewport3D* vp = VP3::Get();
        if (!vp) { err = "eyedrop3d: no hay vista 3D"; return false; }
        const int mx = vp->x + vp->width / 2 + dx, my = vp->y + vp->height / 2 + dy;
        extern int W3dScreenHeight;
        const int w = MenuScreenW, h = W3dScreenHeight;
        extern bool EyedropEvent(SDL_Event&); extern void EyedropAfterRender(int, int); extern bool EyedropLastWasTexel();
        SDL_SetModState(KMOD_LCTRL);
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEMOTION; e.motion.x = mx; e.motion.y = my; EyedropEvent(e);
        rootViewport->Render(); LayoutRenderMenu(w, h); w3dEngine::Finish();   // (el mapa de oclusion de este cuadro)
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEBUTTONDOWN; e.button.button = SDL_BUTTON_LEFT; e.button.x = mx; e.button.y = my;
        const bool took = EyedropEvent(e);
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEBUTTONUP; e.button.button = SDL_BUTTON_LEFT; e.button.x = mx; e.button.y = my;
        EyedropEvent(e);
        rootViewport->Render(); LayoutRenderMenu(w, h); w3dEngine::Finish();
        EyedropAfterRender(w, h);
        SDL_SetModState(KMOD_NONE);
        { SDL_Event k; memset(&k, 0, sizeof(k)); k.type = SDL_KEYUP; EyedropEvent(k); }
        const float* c = BrushGet().color;
        const int r = (int)(c[0] * 255 + 0.5f), g = (int)(c[1] * 255 + 0.5f), b = (int)(c[2] * 255 + 0.5f);
        const bool texel = EyedropLastWasTexel();
        printf("      [eyedrop3d] (%+d,%+d): %s -> pincel %d %d %d (%s)\n", dx, dy, took ? "lo tomo el cuentagotas" : "NO lo tomo",
               r, g, b, texel ? "de la TEXTURA" : "de la pantalla");
        if (!took) { err = "eyedrop3d: el cuentagotas no tomo el click"; return false; }
        if (!texel) { err = "eyedrop3d: no salio de la textura (tomo la pantalla)"; return false; }
        if (er >= 0 && (abs(r - er) > tol || abs(g - eg) > tol || abs(b - eb) > tol)) { err = "eyedrop3d: no es el color esperado"; return false; }
        return true;
#else
        err = "eyedrop3d: no en Symbian"; return false;
#endif
    }
    if (cmd == "eyedropuv") {
#ifndef W3D_SYMBIAN
        float u = 0.5f, v = 0.5f; int er = -1, eg = -1, eb = -1, tol = 8; ss >> u >> v >> er >> eg >> eb >> tol;
        std::string dragW; float u2 = u, v2 = v; ss >> dragW;
        const bool drag = (dragW == "drag");
        if (drag) ss >> u2 >> v2;
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        UVEditor* uv = (UVEditor*)VK::Find(rootViewport, 4);
        if (!uv) { err = "eyedropuv: no hay UV editor"; return false; }
        int mx, my; UVScreenOfUV(uv, u, v, mx, my);
        int mx2 = mx, my2 = my; if (drag) UVScreenOfUV(uv, u2, v2, mx2, my2);
        extern int W3dScreenHeight;
        const int w = MenuScreenW, h = W3dScreenHeight;
        extern bool EyedropEvent(SDL_Event&); extern void EyedropAfterRender(int, int);
        SDL_SetModState(KMOD_LCTRL);
        SDL_Event e; memset(&e, 0, sizeof(e));
        e.type = SDL_MOUSEMOTION; e.motion.x = mx; e.motion.y = my; EyedropEvent(e);
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEBUTTONDOWN; e.button.button = SDL_BUTTON_LEFT; e.button.x = mx; e.button.y = my;
        const bool took = EyedropEvent(e);
        bool tookMotion = true;
        if (drag) {   // (el arrastre: el circulo crece; el cuadro de en medio lo muestra)
            memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEMOTION; e.motion.x = mx2; e.motion.y = my2; tookMotion = EyedropEvent(e);
            rootViewport->Render(); LayoutRenderMenu(w, h); w3dEngine::Finish(); EyedropAfterRender(w, h);
        }
        memset(&e, 0, sizeof(e)); e.type = SDL_MOUSEBUTTONUP; e.button.button = SDL_BUTTON_LEFT; e.button.x = mx2; e.button.y = my2;
        EyedropEvent(e);
        rootViewport->Render(); LayoutRenderMenu(w, h); w3dEngine::Finish();
        EyedropAfterRender(w, h);   // (el cuadro de despues: lee el pixel y lo aplica)
        SDL_SetModState(KMOD_NONE);
        { SDL_Event k; memset(&k, 0, sizeof(k)); k.type = SDL_KEYUP; EyedropEvent(k); }
        const float* c = BrushGet().color;
        const int r = (int)(c[0] * 255 + 0.5f), g = (int)(c[1] * 255 + 0.5f), b = (int)(c[2] * 255 + 0.5f);
        float scr[4] = { 0, 0, 0, 1 };
        EyedropSampleNow(mx, my, h, scr);   // (el cuadro sigue en el buffer: lo que se ve ahi)
        const int sr = (int)(scr[0] * 255 + 0.5f), sg = (int)(scr[1] * 255 + 0.5f), sb = (int)(scr[2] * 255 + 0.5f);
        printf("      [eyedropuv] (%.2f,%.2f) pantalla %d,%d: el click %s -> pincel %d %d %d (la pantalla ahi: %d %d %d)\n",
               u, v, mx, my, took ? "lo tomo el cuentagotas" : "NO lo tomo", r, g, b, sr, sg, sb);
        if (!took) { err = "eyedropuv: el cuentagotas no tomo el click (Ctrl en un modo de pintura)"; return false; }
        if (drag && !tookMotion) { err = "eyedropuv: el arrastre no fue del cuentagotas"; return false; }
        // (sobre la imagen que se pinta toma el TEXEL, no la pantalla: lo que se ve ahi puede estar filtrado entre texels)
        extern bool EyedropLastWasTexel();
        const bool texel = EyedropLastWasTexel();
        if (texel) printf("      [eyedropuv] el color salio de la TEXTURA (el texel)\n");
        if (!drag && !texel && (abs(r - sr) > 2 || abs(g - sg) > 2 || abs(b - sb) > 2)) { err = "eyedropuv: el pincel no quedo con el color de la pantalla"; return false; }
        if (er >= 0 && (abs(r - er) > tol || abs(g - eg) > tol || abs(b - eb) > tol)) { err = "eyedropuv: no es el color esperado"; return false; }
        return true;
#else
        err = "eyedropuv: no en Symbian"; return false;
#endif
    }
    // ---- texindexed <paleta> / texrgba / texpalette <paleta> : la textura que muestra el editor, indexada ----
    if (cmd == "texindexed" || cmd == "texrgba" || cmd == "texpalette") {
        std::string name; std::getline(ss, name); while (!name.empty() && name[0] == ' ') name.erase(0, 1);
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = cmd + ": no hay textura a la vista"; return false; }
        bool ok = (cmd == "texindexed") ? TexEditMakeIndexed(te, name) : (cmd == "texrgba") ? TexEditMakeRGBA(te) : TexEditSetIndexedPalette(te, name);
        printf("      [%s] %s -> %s (paleta '%s')\n", cmd.c_str(), name.c_str(), ok ? "ok" : "no", te->palette.c_str());
        if (!ok) { err = cmd + ": no se pudo"; return false; }
        return true;
    }
    // ---- texindex u v [esperado] : el INDICE del texel de la textura indexada a la vista ----
    if (cmd == "texindex") {
        float u = 0, v = 0; int expect = -1; ss >> u >> v >> expect;
        Mesh* m = ScriptActiveMesh(); Texture* t = UVShownTexture(m);
        TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te || !TexEditIsIndexed(te)) { err = "texindex: la textura no es indexada"; return false; }
        int x = (int)(u * te->w), y = (int)(v * te->h); if (x >= te->w) x = te->w - 1; if (y >= te->h) y = te->h - 1;
        const int got = te->index[(size_t)y * te->w + x];
        printf("      [texindex] (%.3f,%.3f) = %d\n", u, v, got);
        if (expect >= 0 && got != expect) { char b[96]; sprintf(b, "texindex: %d, se esperaba %d", got, expect); err = b; return false; }
        return true;
    }
    // ---- palnew <nombre> [base] / palset <paleta> <i> r g b [a] : paletas del proyecto para las pruebas ----
    if (cmd == "palnew") {
        std::string name; int base = 0; ss >> name >> base;
        if (W3dPalettes().empty()) {   // la primera: vacia, con un color (todas las paletas tienen los mismos colores)
            W3dPalettes().reserve(8);
            Palette p; p.name = name; W3dPalettes().push_back(p); W3dPalettes().back().colors.reserve(32);
            const float wcol[4] = { 1, 1, 1, 1 }; W3dPaletteAddColor("Color", wcol);
            printf("      [palnew] %s (la primera)\n", name.c_str()); return true;
        }
        const int i = W3dNewPalette(name, base);
        printf("      [palnew] %s -> %d\n", name.c_str(), i);
        if (i < 0) { err = "palnew: no se pudo"; return false; }
        return true;
    }
    if (cmd == "palset") {
        std::string name; int i = 0; float c[4] = { 0, 0, 0, 1 }; ss >> name >> i >> c[0] >> c[1] >> c[2] >> c[3];
        Palette* p = W3dPaletteByName(name);
        if (!p) { err = "palset: no hay paleta '" + name + "'"; return false; }
        while ((int)p->colors.size() <= i) { if (W3dPaletteAddColor("Color", c) < 0) { err = "palset: no entran mas colores"; return false; } }
        memcpy(p->colors[(size_t)i].rgba, c, sizeof(c));
        TexEditRefreshIndexed();
        return true;
    }
    // ---- paintbar <accion> ... : la barra de pintura sin la UI ----
    //   source history|<i>  pick <i>  add r g b a  dup <i>  copy <i>  paste <i>  delete <i>  histremove <i>  indexed  rgba
    //   expect <cuantas muestras>  color r g b [tol]  (el color del pincel)
    if (cmd == "paintbar") {
        std::string a; ss >> a;
        Mesh* m = ScriptActiveMesh(); Texture* tex = UVShownTexture(m);
        bool ok = true;
        if (a == "source") { std::string v; ss >> v; PaintBarSetSource(v == "history" ? -1 : atoi(v.c_str()), tex); }
        else if (a == "pick") { int i = 0; ss >> i; ok = PaintBarPick(i); }
        else if (a == "add") { float c[4] = { 0, 0, 0, 1 }; ss >> c[0] >> c[1] >> c[2] >> c[3]; ok = PaintPaletteAdd(c); }
        else if (a == "dup") { int i = 0; ss >> i; ok = PaintPaletteDuplicate(i); }
        else if (a == "copy") { int i = 0; ss >> i; ok = PaintPaletteCopy(i); }
        else if (a == "paste") { int i = 0; ss >> i; ok = PaintPalettePaste(i); }
        else if (a == "delete") { int i = 0; ss >> i; ok = PaintPaletteDelete(i); }
        else if (a == "histremove") { int i = 0; ss >> i; PaintHistoryRemove(i); }
        else if (a == "histclear") PaintHistoryClear();
        // menu <brush|stencil|mix|source> [3d|uv] : abre ese menu de la barra (como el click en su boton)
        else if (a == "menu") {
            std::string w, where; ss >> w >> where;
            const int role = w == "brush" ? PB_Brush : w == "stencil" ? PB_Stencil : w == "mix" ? PB_StencilMix : PB_Source;
            struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                            ViewportBase* x = Find(((ViewportColumn*)n)->childA, k); if (x) return x; return Find(((ViewportColumn*)n)->childB, k); } };
            ViewportBase* v = VK::Find(rootViewport, where == "uv" ? 4 : 1);
            if (rootViewport) rootViewport->Render();   // (la barra sincronizada: sus botones a la vista)
            ok = PaintBarOpenMenu(v, role);
            if (ok && OpenMenu) printf("      [paintbar] menu %s: %d opciones, cuadricula %d\n", w.c_str(), (int)OpenMenu->items.size(), OpenMenu->gridCell > 0 ? OpenMenu->GridColumns() : 0);
        }
        // previews <n|more> : ASSERT de cuantas vistas previas de pinceles hay en la memoria (more = alguna)
        else if (a == "previews") {
            std::string w; ss >> w; const int n = PaintPreviewsLoaded();
            printf("      [paintbar] %d vistas previas en la memoria\n", n);
            ok = (w == "more") ? n > 0 : n == atoi(w.c_str());
        }
        else if (a == "used") { float c[4] = { 0, 0, 0, 1 }; ss >> c[0] >> c[1] >> c[2] >> c[3]; PaintColorUsed(c); }
        // chosen <i|none> : ASSERT del color de la barra marcado como el del pincel
        else if (a == "chosen") {
            std::string w; ss >> w; const int c = PaintBarChosen();
            printf("      [paintbar] marcado: %d\n", c);
            ok = (w == "none") ? c < 0 : c == atoi(w.c_str());
        }
        // picker : abre el SELECTOR DE COLOR sobre el color del pincel (como su boton de la barra)
        else if (a == "picker") {
            if (!colorPicker) colorPicker = new ColorPicker();
            colorPicker->Open(BrushGet().color, 40, 40);
            colorPicker->SetPalette(&BrushGet().palIdx, ActiveObj, NULL);
            if (rootViewport) { rootViewport->Render(); extern int W3dScreenHeight; LayoutRenderMenu(MenuScreenW, W3dScreenHeight); }
            ok = PopUpActive == colorPicker;
        }
        // pickermenu <cur|orig> <n> [run i] : el DERECHO sobre la vista previa del selector abierto: ASSERT de n opciones;
        // con 'run i' elige la opcion i (0 = Copiar, 1 = Pegar)
        else if (a == "pickermenu") {
            std::string half, w; int n = 0, i = -1; ss >> half >> n >> w; if (w == "run") ss >> i;
            ok = false;
            if (colorPicker && PopUpActive == colorPicker) {
                int mx, my; colorPicker->PreviewPoint(half == "orig", mx, my);
                if (colorPicker->RightClick(mx, my) && OpenMenu) {
                    printf("      [paintbar] menu del selector (%s): %d opciones\n", half.c_str(), (int)OpenMenu->items.size());
                    ok = (int)OpenMenu->items.size() == n;
                    if (ok && i >= 0 && i < (int)OpenMenu->items.size()) {
                        PopupMenu* m = OpenMenu; const int id = m->items[(size_t)i]->id;
                        m->Close(); OpenMenu = NULL; m->Run(id);
                    } else if (OpenMenu) { OpenMenu->Close(); OpenMenu = NULL; }
                }
            }
        }
        else if (a == "pickerclose") { if (colorPicker && PopUpActive == colorPicker) colorPicker->Close(); }
        else if (a == "indexed") ok = PaintBarMakeIndexed(tex);
        else if (a == "rgba") ok = PaintBarMakeRGBA(tex);
        else if (a == "expect") {
            int n = 0; ss >> n;
            const int src = PaintBarSource();
            const int have = src < 0 ? PaintHistoryCount() : (int)W3dPalettes()[(size_t)src].colors.size();
            printf("      [paintbar] %d muestras (%s)\n", have, src < 0 ? "historial" : W3dPalettes()[(size_t)src].name.c_str());
            if (have != n) { char b[96]; sprintf(b, "paintbar expect: %d muestras, se esperaban %d", have, n); err = b; return false; }
            return true;
        } else if (a == "color") {
            float c[3] = { 0, 0, 0 }, tol = 0.01f; ss >> c[0] >> c[1] >> c[2] >> tol;
            const float* bc = BrushGet().color;
            printf("      [paintbar] color del pincel %.3f %.3f %.3f (indice %d)\n", bc[0], bc[1], bc[2], BrushGet().palIdx);
            for (int k = 0; k < 3; k++) if (fabsf(bc[k] - c[k]) > tol) { err = "paintbar color: no es el esperado"; return false; }
            return true;
        } else { err = "paintbar: accion desconocida '" + a + "'"; return false; }
        printf("      [paintbar] %s -> %s\n", a.c_str(), ok ? "ok" : "no");
        if (!ok) { err = "paintbar " + a + ": no se pudo"; return false; }
        return true;
    }
    if (cmd == "texpaint3d") {
        int dx = 0, dy = 0; ss >> dx >> dy;
        Viewport3D* vp = VP3::Get();   // (el activo, o el primer 3D del layout)
        if (!vp) { err = "texpaint3d: no hay vista 3D"; return false; }
        if (InteractionMode != TexturePaint) { err = "texpaint3d: hay que estar en Texture Paint (mode texture)"; return false; }
        rootViewport->Render();   // arma el mapa de oclusion de los modos de pintura
        extern bool W3dTexPaint3DHarness(Viewport3D*, int, int);
        const bool change = W3dTexPaint3DHarness(vp, vp->x + vp->width / 2 + dx, vp->y + vp->height / 2 + dy);
        printf("      [texpaint3d] (%+d,%+d) -> %s\n", dx, dy, change ? "painted" : "none");
        if (!change) { err = "texpaint3d: no pinto nada"; return false; }
        return true;
    }
    // ---- texpaintstroke <n> <radio> [maxms] : un trazo de n toques sin soltar (el dedo arrastrando); imprime los ms.
    //      Con maxms: ERROR si tardo mas (cuida que pintar no vuelva a ser lento) ----
    if (cmd == "texpaintstroke") {
        int n = 100; float radius = 80; double maxms = -1; ss >> n >> radius >> maxms;
        if (!viewPortActive || viewPortActive->ViewportKind() != 1 || InteractionMode != TexturePaint) { err = "texpaintstroke: hace falta la vista 3D en Texture Paint"; return false; }
        rootViewport->Render();
        extern double W3dTexPaint3DStrokeMs(Viewport3D*, int, float);
        const double ms = W3dTexPaint3DStrokeMs((Viewport3D*)viewPortActive, n, radius);
        printf("      [texpaintrazo] %d toques: %.0f ms (%.2f ms por toque)\n", n, ms, ms / (n > 0 ? n : 1));
        if (ms < 0) { err = "texpaintstroke: no se pudo pintar"; return false; }
        if (maxms > 0 && ms > maxms) { char b[96]; sprintf(b, "texpaintstroke: %.0f ms > %.0f", ms, maxms); err = b; return false; }
        return true;
    }
    // ---- texfaces : para cada cara de la malla activa dice si mira a la camara y si su texel central esta pintado
    //      (distinto del gris de fondo). Falla si alguna cara DE ESPALDAS quedo pintada o si ninguna de frente lo esta ----
    // ---- texpaintinfo : estado de la pintura de textura de la malla activa: material propio (no el por defecto),
    //      textura en memoria ("*"), UV sin pisarse. Falla si algo de eso no se cumple ----
    if (cmd == "texpaintinfo") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "texpaintinfo: sin malla"; return false; }
        extern Texture* WP3DPaintedTexture();
        Texture* t = WP3DPaintedTexture();
        const int p = UVShownPart(m);
        Material* mt = (p >= 0 && p < (int)m->materialsGroup.size()) ? m->materialsGroup[(size_t)p].material : NULL;
        const float sun = UVOverlappedFraction(m);
        printf("      [texpinturainfo] textura=%s material=%s (defecto=%d) uv pisadas=%.2f\n", t ? TexEditLabel(t).c_str() : "-",
               mt ? mt->name.c_str() : "-", mt == MaterialDefault ? 1 : 0, sun);
        if (!t || !mt || mt == MaterialDefault || sun > 0.05f) { err = "texpaintinfo: la pintura no quedo armada"; return false; }
        return true;
    }
    if (cmd == "texfaces") {
        int baseR = 128, baseG = 128, baseB = 128; ss >> baseR >> baseG >> baseB;   // el color con que arranco la textura
        Mesh* m = ScriptActiveMesh(); if (!m || !m->uv) { err = "texfaces: sin malla con UV"; return false; }
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "texfaces: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive; vp->BindView();
        Texture* t = UVShownTexture(m); TextureEditable* te = t ? TexEditGet(t) : NULL;
        if (!te) { err = "texfaces: sin textura editable"; return false; }
        Matrix4 W; m->GetWorldMatrix(W);
        int paintedFront = 0, front = 0, paintedBack = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const MeshFace& F = m->faces3d[f]; const int n = (int)F.idx.size(); if (n < 3) continue;
            Vector3 c(0,0,0), nrm(0,0,0); float u = 0, v = 0;
            std::vector<Vector3> wp((size_t)n);
            for (int k = 0; k < n; k++) { const int rv = F.idx[(size_t)k]; wp[(size_t)k] = W * Vector3(m->vertex[rv*3], m->vertex[rv*3+1], m->vertex[rv*3+2]); c = c + wp[(size_t)k]; u += m->uv[rv*2]; v += m->uv[rv*2+1]; }
            c = c * (1.0f / n); u /= n; v /= n;
            for (int k = 0; k < n; k++) { const Vector3& a = wp[(size_t)k]; const Vector3& b = wp[(size_t)((k+1)%n)]; nrm.x += (a.y-b.y)*(a.z+b.z); nrm.y += (a.z-b.z)*(a.x+b.x); nrm.z += (a.x-b.x)*(a.y+b.y); }
            const bool fromFront = nrm.Dot(c - vp->viewPos) < 0.0f;
            int x = (int)(u * te->w), y = (int)(v * te->h); if (x < 0) x = 0; if (y < 0) y = 0; if (x >= te->w) x = te->w - 1; if (y >= te->h) y = te->h - 1;
            const unsigned char* p = &te->rgba[((size_t)y * te->w + x) * 4];
            const bool painted = !(p[0] == baseR && p[1] == baseG && p[2] == baseB);
            printf("      [texcaras] cara %d: %s, texel central (%d,%d,%d) %s\n", (int)f, fromFront ? "de frente" : "de espaldas", p[0], p[1], p[2], painted ? "PINTADO" : "sin pintar");
            if (fromFront) { front++; if (painted) paintedFront++; } else if (painted) paintedBack++;
        }
        if (paintedBack) { err = "texfaces: se pintaron caras de espaldas"; return false; }
        if (front && !paintedFront) { err = "texfaces: ninguna cara de frente quedo pintada"; return false; }
        return true;
    }

    // ---- uvsaveclick : click REAL (eventos de mouse) en el boton de guardar (diskette) de la barra del primer UV editor ----
    if (cmd == "uvsaveclick") {
#ifndef W3D_SYMBIAN
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        if (rootViewport) rootViewport->Render();
        UVEditor* uv = (UVEditor*)VK::Find(rootViewport, 4);
        if (!uv) { err = "uvsaveclick: no hay UV editor en el layout"; return false; }
        uv->SyncBar(); uv->UpdateBar();
        Button* b = BarRoleBtn(uv->BarButtons, BRUV_Save);
        if (!b || !b->visible) { err = "uvsaveclick: el boton de guardar no esta visible"; return false; }
        const int bx = b->sx + b->width / 2, by = b->sy + b->height / 2;
        extern void InputUserSDL3(SDL_Event&);
        SDL_Event ev; memset(&ev, 0, sizeof(ev));
        ev.type = SDL_MOUSEMOTION; ev.motion.x = bx; ev.motion.y = by; InputUserSDL3(ev);
        memset(&ev, 0, sizeof(ev)); ev.type = SDL_MOUSEBUTTONDOWN; ev.button.button = SDL_BUTTON_LEFT; ev.button.x = bx; ev.button.y = by; ev.button.clicks = 1; ev.button.state = SDL_PRESSED; InputUserSDL3(ev);
        ev.type = SDL_MOUSEBUTTONUP; ev.button.state = SDL_RELEASED; InputUserSDL3(ev);
        printf("      [uvguardarclick] boton en (%d,%d), menu abierto=%d\n", bx, by, LayoutMenuOpen() ? 1 : 0);
        if (!LayoutMenuOpen()) { err = "uvsaveclick: el menu no se abrio"; return false; }
        return true;
#else
        err = "uvsaveclick: sin mouse de PC"; return false;
#endif
    }

    // ---- uvsave n : accion del menu guardar del editor UV (1 Guardar 3 en el w3d 4 exportar mapa 5 guardar como) ----
    // ---- uvoutside carpeta : "Guardar fuera del w3d..." de la textura con la carpeta ya elegida ----
    // ---- uvsave3d n : accion del menu guardar abierto desde la barra del 3D (pintura de textura) ----
    if (cmd == "uvsave3d") { int id = 0; ss >> id; extern void LayoutUVSaveAction3D(int); LayoutUVSaveAction3D(id); return true; }
    if (cmd == "uvsave") { int id = 0; ss >> id; extern void LayoutUVSaveAction(int); LayoutUVSaveAction(id); return true; }
    if (cmd == "uvoutside") { std::string c; ss >> c; extern void LayoutUVOutsideOfW3d(const std::string&); LayoutUVOutsideOfW3d(c); return true; }
    // ---- uvedit : entra/sale de la pintura de textura en el primer UV editor del layout (el boton "Edit") ----
    if (cmd == "uvedit") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        ViewportBase* v = VK::Find(rootViewport, 4);
        if (!v) { err = "uvedit: no hay UV editor en el layout"; return false; }
        UVToggleEditTexture((UVEditor*)v);
        printf("      [uveditar] modo textura=%s\n", ((UVEditor*)v)->uvMode == UVModeTexture ? "si" : "no");
        return true;
    }
    // ---- uvtexclick <u> <v> [<u2> <v2>] : un CLICK REAL del mouse en el editor UV, en el punto (u, v) de la imagen que
    //      muestra (con <u2> <v2>: apretar ahi, arrastrar hasta ese otro punto y soltar). Pasa por button_left /
    //      event_mouse_motion / mouse_button_up como el mouse de verdad: con el editor en pintura de textura ("uvedit")
    //      es un trazo del pincel, y se ve si el editor lo deja pintar en el modo en que esta el 3D ----
    if (cmd == "uvtexclick") {
        struct VK { static ViewportBase* Find(ViewportBase* n, int k) { if (!n) return NULL; if (n->isLeaf()) return n->ViewportKind() == k ? n : NULL;
                        ViewportBase* a = Find(((ViewportColumn*)n)->childA, k); if (a) return a; return Find(((ViewportColumn*)n)->childB, k); } };
        ViewportBase* v = VK::Find(rootViewport, 4);
        if (!v) { err = "uvtexclick: no hay UV editor en el layout"; return false; }
        UVEditor* uv = (UVEditor*)v;
        float u0 = 0.5f, v0 = 0.5f, u1 = -1.0f, v1 = -1.0f; ss >> u0 >> v0 >> u1 >> v1;
        int mx, my; UVScreenOfUV(uv, u0, v0, mx, my);
        ViewportBase* keepActive = viewPortActive;   // (la vista activa vuelve a ser la de antes: el 3D sigue siendo el 3D)
        viewPortActive = uv;
        uv->event_mouse_motion(mx, my);
        leftMouseDown = true;
        uv->button_left();
        if (u1 >= 0.0f && v1 >= 0.0f) {
            int ex, ey; UVScreenOfUV(uv, u1, v1, ex, ey);
            for (int i = 1; i <= 8; i++) uv->event_mouse_motion(mx + (ex - mx) * i / 8, my + (ey - my) * i / 8);
        }
        leftMouseDown = false;
        uv->mouse_button_up(1);
        viewPortActive = keepActive;
        printf("      [uvtexclick] (%.3f, %.3f) -> pantalla %d,%d\n", u0, v0, mx, my);
        return true;
    }
    // ---- newtexclean : borra del disco los PNG creados por newtex en esta sesion ----
    if (cmd == "newtexclean") {
        const int n = W3dGeneratedTexturesClear();
        printf("      [newtexclean] %d archivos borrados\n", n);
        return true;
    }

    handled = false;
    return false;
}
