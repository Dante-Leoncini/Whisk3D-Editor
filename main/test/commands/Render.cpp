#include "Helpers.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RayTracer.h"
#include "render/MotionVectors.h"
#include "render/UpscalingFSR.h"
#include "render/Denoiser.h"
#include "render/RTGpu.h"
#include "render/PostProcess.h"
#include "objects/PostProcessObj.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/PopUp/PopUpBase.h"
#include "w3dTexture.h"
#include "base/W3dConfig.h"
#include "objects/Camera.h"
#include "w3dlog.h"
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptRenderCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- rtrender w h [pases] : trazado de rayos sincronico del viewport 3D activo a un buffer propio ----
    if (cmd == "rtrender") {
        int w = 0, h = 0, passes = 0; ss >> w >> h >> passes;
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "rtrender: no hay viewport 3D activo"; return false; }
        if (w < 1 || h < 1) { err = "rtrender: falta w h"; return false; }
        if (!RTHarnessRender(vp, w, h, passes)) { err = "rtrender: fallo"; return false; }
        return true;
    }
    // ---- rtpixel x y [er eg eb tol] : color del pixel del ultimo rtrender; con esperado, falla si no coincide ----
    // ---- matmap <mapa> numero | textura <ruta> | uv <N> | es numero|textura [uv N] [tex <hoja>] | ior <n> | esior <n> :
    //      los MAPAS del material activo (W3dMatMap: base normal emision rugosidad metalico alfa): pasar a numero o a
    //      textura (con esa textura, con undo), elegir su capa UV (0 = "UV 1"), o comprobar como quedo ----
    if (cmd == "matmap") {
        Material* mat = ScriptActiveMaterial();
        if (!mat || mat == MaterialDefault) { err = "matmap: no hay material activo (o es el por defecto)"; return false; }
        std::string m, that; ss >> m >> that;
        // 'ior <n>' / 'isior <n>': el NUMERO del IOR (el IOR tambien es un mapa: 'ior texture <ruta>', 'ior es number'...)
        { char* end = NULL; const float n = (float)strtod(that.c_str(), &end);
          const bool num = !that.empty() && end && *end == 0;
          if ((m == "ior" && num) || m == "isior") {
            if (m == "ior") { mat->ior = n; RTInvalidate(); return true; }
            printf("      [matmapa] ior %.3f\n", mat->ior);
            if (mat->ior < n - 0.001f || mat->ior > n + 0.001f) { err = "matmap: el ior no es el esperado"; return false; }
            return true;
          } }
        const int k = W3dMatMapByKey(m);
        if (k < 0) { err = "matmap: '" + m + "' no es un mapa (base normal emission roughness metallic alpha transmission ior)"; return false; }
        if (that == "number") {
            if (k < W3D_MAP_EMISSION) { err = "matmap: la base y el normal map son siempre textura"; return false; }
            UndoMaterialModStart(mat); mat->mapWithTexture[k] = false; UndoMaterialModCommit(); RTInvalidate(); return true;
        }
        if (that == "texture") {
            std::string path; ss >> path;
            Texture* t = TextureTake(path);
            if (!t) { err = "matmap: no pude cargar '" + path + "'"; return false; }
            extern void W3dMaterialSetMap(Material* mat, Texture* tex, int map);
            W3dMaterialSetMap(mat, t, k);
            TextureRelease(t);
            RTInvalidate();
            return true;
        }
        if (that == "uv") {
            int n = 0; ss >> n;
            UndoMaterialModStart(mat); mat->uvMap[k] = n; UndoMaterialModCommit(); RTInvalidate(); return true;
        }
        if (that == "openpopup") {   // ABRE el popup de verdad (el boton de la malla), lo dibuja y lo cierra
            extern void OpenUVMapPopup(Material*, Mesh*, int, const std::string&);
            OpenUVMapPopup(mat, ScriptActiveMesh(), k, "UV Map");
            if (!PopUpActive) { err = "matmap: el popup no se abrio"; return false; }
            if (rootViewport) rootViewport->Render();
            PopUpActive->Render();
            printf("      [matmapa] popup de la UV abierto (%dx%d)\n", PopUpActive->popUpWindow ? PopUpActive->popUpWindow->width : 0,
                   PopUpActive->popUpWindow ? PopUpActive->popUpWindow->height : 0);
            PopUpActive->Close();
            return true;
        }
        if (that == "popup") {   // lo que hace el ACCEPT del popup: matIndex useMat(0|1) uv|- objIndex (los indices desde 1)
            int im = 1, um = 1, io = 1; std::string un; ss >> im >> um >> un >> io;
            extern void UVMapPopupApply(Material*, Mesh*, int, int, bool, const std::string&, int);
            UVMapPopupApply(mat, ScriptActiveMesh(), k, im, um != 0, un == "-" ? std::string() : un, io);
            return true;
        }
        if (that == "uvobject") {   // el UV PERSONALIZADO del objeto activo para ese mapa ('-' = vuelve al indice)
            std::string n; ss >> n;
            Mesh* me = ScriptActiveMesh();
            if (!me) { err = "matmap: no hay malla activa"; return false; }
            me->SetUVCustomized(mat, k, n == "-" ? std::string() : n);
            RTInvalidate();
            return true;
        }
        if (that == "es") {
            std::string mode, k2; ss >> mode;
            const bool withTex = (k == W3D_MAP_BASE) ? (mat->texture != NULL) : (k == W3D_MAP_NORMAL) ? (mat->normalTexture != NULL) : mat->mapWithTexture[k];
            Texture* t = mat->MapTexture(k);
            printf("      [matmapa] %s: %s, uv %d, textura '%s'\n", m.c_str(), withTex ? "texture" : "number", mat->uvMap[k], t ? t->path.c_str() : "");
            if ((mode == "texture") != withTex) { err = "matmap: '" + m + "' no es " + mode; return false; }
            while (ss >> k2) {
                if (k2 == "uv") { int n = -1; ss >> n; if (mat->uvMap[k] != n) { err = "matmap: la capa UV no es la esperada"; return false; } }
                else if (k2 == "uvobjidx") {
                    int n = -2; ss >> n;
                    Mesh* me = ScriptActiveMesh();
                    const int has = me ? me->UVPersonalIndex(mat, k) : -1;
                    printf("      [matmapa] %s: indice propio del objeto %d\n", m.c_str(), has);
                    if (has != n) { err = "matmap: el indice propio del objeto no es el esperado"; return false; }
                }
                else if (k2 == "uvobj") {
                    std::string n; ss >> n;
                    Mesh* me = ScriptActiveMesh();
                    const std::string has = me ? me->UVCustomized(mat, k) : std::string();
                    printf("      [matmapa] %s: UV personalizado del objeto '%s'\n", m.c_str(), has.c_str());
                    if (has != (n == "-" ? std::string() : n)) { err = "matmap: el UV personalizado no es '" + n + "'"; return false; }
                }
                else if (k2 == "tex") {
                    std::string h; ss >> h;
                    const std::string p2 = t ? t->path : std::string();
                    if (p2.size() < h.size() || p2.compare(p2.size() - h.size(), h.size(), h) != 0) { err = "matmap: la textura no es '" + h + "'"; return false; }
                } else { err = "matmap: no entiendo '" + k2 + "'"; return false; }
            }
            return true;
        }
        err = "matmap: <mapa> numero | textura <ruta> | uv <N> | es numero|textura [uv N] [tex <hoja>]"; return false;
    }
    // ---- rtblur <0|1> [obturador] [centro|inicio|fin] : el desenfoque de movimiento TRAZADO (g_rt.blur) ----
    if (cmd == "rtblur") {
        int on = 0; float obt = 0.5f; std::string pos; ss >> on >> obt >> pos;
        g_rt.blur = (on != 0); g_rt.shutter = obt;
        g_rt.shutterPos = (pos == "start") ? 1 : (pos == "end") ? 2 : 0;
        { extern void RTRowsPanel(Properties*); RTRowsPanel(ScriptProps()); }
        RTInvalidate();
        return true;
    }
    // ---- rtref : guarda la ultima imagen del render a archivo como REFERENCIA ----
    // ---- rtdiff <umbral> <min> [max] : cuantos pixeles difieren de la referencia en mas de 'umbral' (en algun canal);
    //      assert de que sean al menos 'min' (y como mucho 'max') ----
    if (cmd == "rtref" || cmd == "rtdiff") {
        static std::vector<unsigned char> ref; static int rw = 0, rh = 0;
        std::vector<unsigned char> img; int w = 0, h = 0;
        if (!RTHarnessImage(img, w, h)) { err = cmd + ": sin render"; return false; }
        if (cmd == "rtref") { ref = img; rw = w; rh = h; return true; }
        if (ref.empty() || rw != w || rh != h) { err = "rtdiff: sin referencia del mismo tamano (rtref)"; return false; }
        int threshold = 30, mn = 0, mx = -1; ss >> threshold >> mn >> mx;
        int n = 0;
        for (size_t i = 0; i + 3 < img.size(); i += 4) {
            int d = 0;
            for (int k = 0; k < 3; k++) { const int e = abs((int)img[i + k] - (int)ref[i + k]); if (e > d) d = e; }
            if (d > threshold) n++;
        }
        printf("      [rtdif] %d pixeles distintos (> %d) de %d\n", n, threshold, w * h);
        if (n < mn) { char b[96]; sprintf(b, "rtdiff: %d pixeles distintos, se esperaban al menos %d", n, mn); err = b; return false; }
        if (mx >= 0 && n > mx) { char b[96]; sprintf(b, "rtdiff: %d pixeles distintos, se esperaban como mucho %d", n, mx); err = b; return false; }
        return true;
    }
    if (cmd == "rtpixel") {
        int x = 0, y = 0; ss >> x >> y;
        unsigned char p[3];
        if (!RTHarnessPixel(x, y, p)) { err = "rtpixel: sin render o fuera de la imagen"; return false; }
        int er, eg, eb, tol;
        if (ss >> er >> eg >> eb >> tol) {
            if (abs((int)p[0] - er) > tol || abs((int)p[1] - eg) > tol || abs((int)p[2] - eb) > tol) {
                char b[160]; sprintf(b, "rtpixel (%d,%d): (%d,%d,%d), se esperaba (%d,%d,%d)", x, y, p[0], p[1], p[2], er, eg, eb); err = b; return false;
            }
        } else w3dLogf("[rtpixel] (%d,%d) = (%d,%d,%d)", x, y, p[0], p[1], p[2]);
        return true;
    }
    // ---- rtopt rayos samples pases : opciones globales del trazado (g_rt) ----
    // ---- rtdenoiser <0 ninguno | 1 oidn | 2 optix> [si|no] : el denoiser del trazado de rayos; 'si' / 'no' = assert de que
    //      esta (o no) en esta maquina ----
    if (cmd == "rtdenoiser") {
        int d = 0; std::string esp; ss >> d >> esp;
        const bool has = W3dDenoiserAvailable(d);
        printf("      [rtdenoiser] %d (%s): %s en esta maquina\n", d, W3dDenoiserName(d), has ? "is" : "NO esta");
        if (esp == "skip") {   // (no esta en esta maquina: lo que sigue de la prueba no aplica, termina bien)
            if (!has) gScriptFinishOk = true; else { g_rt.denoiser = d; RTInvalidate(); }
            return true;
        }
        if (esp == "si" && !has) { err = "rtdenoiser: no esta"; return false; }
        if (esp == "no" && has) { err = "rtdenoiser: esta"; return false; }
        if (esp.empty()) { if (!has) { err = "rtdenoiser: no esta en esta maquina"; return false; } g_rt.denoiser = d; RTInvalidate(); }
        return true;
    }
    // ---- rtgpu <0|1> [saltar] : trazar en la CPU (0) o en la GPU (1, render/RTGpu.h). 'saltar' = sin GPU con Vulkan en esta
    //      maquina lo que sigue no aplica (termina bien) ----
    // ---- rtongpu <si|no> : el ultimo rtrender se hizo (o no) en la GPU ----
    if (cmd == "rtgpu") {
        int on = 1; std::string esp; ss >> on >> esp;
        const bool has = RTGpuAvailable();
        printf("      [rtgpu] %s: %s%s\n", on ? "GPU" : "CPU", has ? RTGpuName() : "sin GPU con Vulkan", RTGpuWithCoresRT() ? " (nucleos RTX)" : "");
        if (on && !has) { if (esp == "skip") { gScriptFinishOk = true; return true; } err = "rtgpu: no hay GPU con Vulkan"; return false; }
        g_rt.gpu = on != 0;
        RTInvalidate();
        return true;
    }
    if (cmd == "rtgpubands") {
        if (!RTGpuAvailable()) { printf("      [rtfranjas] sin GPU: se saltea\n"); return true; }
        extern Viewport3D* Viewport3DActive;
        if (rootViewport) rootViewport->Render();
        int changed = 0;
        unsigned long long full = 0, bands = 0;
        if (!Viewport3DActive || !RTHarnessGpuBands(Viewport3DActive, changed, full, bands)) {
            err = "rtgpubands: no se pudo comparar el render GPU"; return false;
        }
        printf("      [rtfranjas] pixeles distintos=%d, rayos imagen completa=%llu, franjas=%llu\n", changed, full, bands);
        if (changed || full != bands) {
            err = "rtgpubands: franjas superpuestas en la acumulacion"; return false;
        }
        return true;
    }
    if (cmd == "rtongpu") {
        std::string esp; ss >> esp;
        const bool in = RTHarnessInGpu();
        printf("      [rtengpu] el ultimo render: %s\n", in ? "GPU" : "CPU");
        if ((esp == "si") != in) { err = in ? "rtongpu: fue en la GPU" : "rtongpu: fue en la CPU"; return false; }
        return true;
    }
    // ---- rtnoise x0 y0 x1 y1 [menorque N | mayorque N] : el RUIDO del ultimo rtrender en esa zona (lo que cambia un pixel
    //      contra el de al lado, promedio, 0..255) ----
    if (cmd == "rtnoise") {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0; std::string k; float lim = 0.0f; ss >> x0 >> y0 >> x1 >> y1 >> k >> lim;
        double sum = 0.0; int n = 0;
        for (int y = y0; y <= y1; y++) for (int x = x0; x < x1; x++) {
            unsigned char a[3], b2[3];
            if (!RTHarnessPixel(x, y, a) || !RTHarnessPixel(x + 1, y, b2)) continue;
            for (int c = 0; c < 3; c++) sum += (a[c] > b2[c]) ? a[c] - b2[c] : b2[c] - a[c];
            n += 3;
        }
        const float r = n ? (float)(sum / n) : 0.0f;
        printf("      [rtruido] (%d,%d)-(%d,%d): %.2f\n", x0, y0, x1, y1, r);
        if (k == "lessthan" && !(r < lim)) { err = "rtnoise: hay mas ruido del esperado"; return false; }
        if (k == "greaterthan" && !(r > lim)) { err = "rtnoise: hay menos ruido del esperado"; return false; }
        return true;
    }
    // ---- background color R G B | fondo textura <ruta> | fondo modo 0|1 | fondo rot X Y Z | fondo luz <factor>
    //      fondo ver color R G B | ver rot X Y Z [tol] | ver modo N | ver textura <nombre|-> | ver lista N
    //      EL FONDO del render (tarjeta Render): color o textura 360 (equirectangular), su rotacion. 'ver' asserta ----
    if (cmd == "background") {
        std::string q; ss >> q;
        if (q == "color") { float r = 0, g = 0, b = 0; ss >> r >> g >> b; g_renderBg[0] = r; g_renderBg[1] = g; g_renderBg[2] = b; g_renderBgMode = 0; }
        else if (q == "mode") { int m = 0; ss >> m; g_renderBgMode = m ? 1 : 0; }
        else if (q == "rot") { ss >> g_renderBgRot[0] >> g_renderBgRot[1] >> g_renderBgRot[2]; }
        else if (q == "light") { float f = 1.0f; ss >> f; g_renderLightBackground = f < 0.0f ? 0.0f : f; }   // (la luz del fondo: 1 = 100%)
        else if (q == "texture") {
            std::string path; ss >> path;
            extern std::string W3dImportAsset(const std::string&, const char*);
            Texture* t = TextureTake(W3dImportAsset(path, 0));
            if (!t) { err = "background: no pude cargar " + path; return false; }
            W3dBackgroundSetTexture(t); TextureRelease(t); g_renderBgMode = 1;
        } else if (q == "show") {
            std::string k; ss >> k;
            if (k == "color") { float r = 0, g = 0, b = 0; ss >> r >> g >> b;
                printf("      [fondo] color %g %g %g\n", g_renderBg[0], g_renderBg[1], g_renderBg[2]);
                if (fabsf(g_renderBg[0] - r) > 1e-3f || fabsf(g_renderBg[1] - g) > 1e-3f || fabsf(g_renderBg[2] - b) > 1e-3f) { err = "background: el color no es el esperado"; return false; } }
            else if (k == "rot") { float x = 0, y = 0, z = 0, tol = 1e-3f; ss >> x >> y >> z; if (!(ss >> tol)) tol = 1e-3f;
                printf("      [fondo] rot %g %g %g\n", g_renderBgRot[0], g_renderBgRot[1], g_renderBgRot[2]);
                if (fabsf(g_renderBgRot[0] - x) > tol || fabsf(g_renderBgRot[1] - y) > tol || fabsf(g_renderBgRot[2] - z) > tol) { err = "background: la rotacion no es la esperada"; return false; } }
            else if (k == "mode") { int m = 0; ss >> m; printf("      [fondo] modo %d\n", g_renderBgMode); if (g_renderBgMode != m) { err = "background: el modo no es el esperado"; return false; } }
            else if (k == "list") { int n = 0; ss >> n; printf("      [fondo] %d textura(s) de fondo\n", (int)g_renderBgTexs.size()); if ((int)g_renderBgTexs.size() != n) { err = "background: la lista no es la esperada"; return false; } }
            else if (k == "texture") { std::string n; ss >> n;
                const std::string has = g_renderBgTex ? g_renderBgTex->path : std::string("-");
                printf("      [fondo] textura '%s'\n", has.c_str());
                if (n == "-" ? g_renderBgTex != NULL : has.find(n) == std::string::npos) { err = "background: la textura no es la esperada"; return false; } }
            else { err = "background: ver color|rot|modo|lista|textura"; return false; }
        } else { err = "background: uso: background color R G B | textura <ruta> | modo 0|1 | rot X Y Z | ver ..."; return false; }
        RTInvalidate(); g_redraw = true;
        return true;
    }
    if (cmd == "rtopt") {
        int r = 1, sm = 1, ps = 16, on = -1; ss >> r >> sm >> ps >> on;
        g_rt.rays = r < 1 ? 1 : r; g_rt.samples = sm < 1 ? 1 : sm; g_rt.passes = ps < 1 ? 1 : ps;
        if (on >= 0) g_rt.on = (on != 0);   // 4to parametro opcional: el tilde "Ray Tracing" de la tarjeta Render
        { extern void RTRowsPanel(Properties*); RTRowsPanel(ScriptProps()); }
        { extern void RebindMaterialMeshPart(); if (ScriptProps()) RebindMaterialMeshPart(); }
        RTInvalidate();
        return true;
    }
    // ---- rtlight radio rayos dir : tamano / rayos de sombra / direccional de la luz activa (o la primera) ----
    // ---- vectors W H [dx dy | objeto] [tol] [ruta] : el PASE DE VECTORES DE MOVIMIENTO (render/MotionVectors.h) de
    //      W x H desde el cuadro anterior (CurrentFrame-1) y el desenfoque por CPU del beauty. Imprime el movimiento medio
    //      de los pixeles que se mueven y lo exige (+- tol pixeles): dx dy a mano, u 'objeto' = lo que se movio el ORIGEN
    //      del objeto activo en la imagen (proyectado aparte, con la matriz de la imagen). 'vectors quieto W H': sin
    //      anterior, todo tiene que salir 128,128 ----
    if (cmd == "vectors") {
#ifndef W3D_SYMBIAN
        std::string a; ss >> a;
        const bool still = (a == "still");
        int w = still ? 0 : atoi(a.c_str()), h = 0; if (still) ss >> w; ss >> h;
        float ex = 0, ey = 0, tol = -1;
        std::string e1; ss >> e1;
        const bool perObject = (e1 == "object");
        if (!perObject && !e1.empty()) { ex = (float)atof(e1.c_str()); ss >> ey; }
        ss >> tol;
        if (!rootViewport) { err = "vectors: sin layout"; return false; }
        rootViewport->Render();
        extern Viewport3D* Viewport3DActive;
        Viewport3D* vp = Viewport3DActive;
        if (!vp || w <= 0 || h <= 0) { err = "vectors: sin viewport 3D o tamano invalido"; return false; }
        extern void ApplyAnimationObjects();
        W3dVecForget();
        if (!still) {
            // (el origen del objeto activo en la imagen, en cada cuadro: lo esperado con 'objeto')
            struct P { static bool Px(const float* M, const Vector3& p, int w, int h, float& x, float& y) {
                const float cx = M[0]*p.x + M[4]*p.y + M[8]*p.z + M[12], cy = M[1]*p.x + M[5]*p.y + M[9]*p.z + M[13];
                const float cw = M[3]*p.x + M[7]*p.y + M[11]*p.z + M[15];
                if (cw <= 1e-6f) return false;
                x = (cx / cw * 0.5f + 0.5f) * w; y = (0.5f - cy / cw * 0.5f) * h; return true; } };
            const int f = CurrentFrame;
            float x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool ok0 = false, ok1 = false;
            CurrentFrame = f - 1; ApplyAnimationObjects();
            float VP[16]; vp->MatrixImage(w, h, VP); W3dVecRemember(SceneCollection, VP);
            if (ActiveObj) ok0 = P::Px(VP, ActiveObj->GetGlobalPosition(), w, h, x0, y0);
            CurrentFrame = f; ApplyAnimationObjects();
            vp->MatrixImage(w, h, VP);
            if (ActiveObj) ok1 = P::Px(VP, ActiveObj->GetGlobalPosition(), w, h, x1, y1);
            if (perObject) {
                if (!ok0 || !ok1) { err = "vectors: el objeto activo no se ve"; return false; }
                ex = x1 - x0; ey = y1 - y0;
                printf("      [vectores] el origen del objeto se movio (%.2f, %.2f) px en la imagen\n", ex, ey);
            }
        }
        std::vector<unsigned char> vec, img, blurry;
        if (!vp->RenderABuffer(w, h, RenderType::Vectors, vec)) { err = "vectors: el pase no se renderizo"; return false; }
        // (el promedio, de los pixeles que SE MUEVEN: lo quieto de la escena no lo diluye)
        int n = 0, stillCount = 0, mov = 0; double sx = 0, sy = 0;
        for (size_t i = 0; i + 3 < vec.size(); i += 4) {
            if (vec[i] == 128 && vec[i + 1] == 128) stillCount++;
            if (vec[i + 2] != 255) continue;
            n++;
            if (vec[i] == 128 && vec[i + 1] == 128) continue;
            mov++; sx += ((int)vec[i] - 128) / W3D_VEC_STEPS_BY_PIXEL; sy += ((int)vec[i + 1] - 128) / W3D_VEC_STEPS_BY_PIXEL;
        }
        const float mx = mov ? (float)(sx / mov) : 0.0f, my = mov ? (float)(sy / mov) : 0.0f;
        // el DESENFOQUE: el beauty (GL) desenfocado a lo largo de los vectores cambia algun pixel (si algo se movio)
        int changed = 0;
        if (vp->RenderABuffer(w, h, RenderType::Rendered, img) && img.size() == vec.size()) {
            blurry.resize(img.size());
            W3dMotionBlur(&img[0], &vec[0], w, h, 1.0f, 12, &blurry[0]);
            for (size_t i = 0; i < img.size(); i += 4) if (abs((int)img[i] - (int)blurry[i]) > 8) changed++;
        }
        printf("      [vectores] %dx%d: %d px con geometria (%d se mueven), movimiento medio (%.2f, %.2f) px, %d quietos, desenfoque cambio %d px\n",
               w, h, n, mov, mx, my, stillCount, changed);
        { std::string path; ss >> path; if (!path.empty()) w3dEngine::SavePNG(path.c_str(), &vec[0], w, h, false); }
        if (n == 0) { err = "vectors: el pase no dibujo ninguna malla"; return false; }
        if (still) {
            if (stillCount != w * h) { err = "vectors: sin cuadro anterior todo tiene que salir quieto (128,128)"; return false; }
            if (changed != 0) { err = "vectors: quieto y el desenfoque cambio la imagen"; return false; }
            return true;
        }
        if (tol >= 0.0f && (fabsf(mx - ex) > tol || fabsf(my - ey) > tol)) { err = "vectors: el movimiento medio no es el esperado"; return false; }
        if (tol >= 0.0f && (fabsf(ex) > 1.0f || fabsf(ey) > 1.0f) && changed == 0) { err = "vectors: se movio y el desenfoque no cambio nada"; return false; }
        return true;
#else
        return true;
#endif
    }
    // ---- renderopt <vectores 0/1> <desenfoque 0/1> <obturador> : los tildes del pase de vectores y del desenfoque
    // ----
    if (cmd == "cavity") {
        std::string target, mode;
        int on;
        float ridge, valley;
        if (!(ss >> target >> on >> mode >> ridge >> valley) || (target != "view" && target != "render") ||
            (mode != "world" && mode != "screen" && mode != "both")) {
            err = "cavity view|render 0|1 world|screen|both ridge valley";
            return false;
        }
        extern Viewport3D* Viewport3DActive;
        if (!Viewport3DActive && rootViewport)
            rootViewport->Render();
        if (target == "view" && !Viewport3DActive) {
            err = "cavity: missing viewport";
            return false;
        }
        W3dCavity c;
        c.on = on != 0;
        c.space = mode == "world" ? W3dCavity::World : mode == "screen" ? W3dCavity::Screen : W3dCavity::Both;
        c.ridge = ridge;
        c.valley = valley;
        if (target == "view")
            Viewport3DActive->cavity = c;
        else {
            std::vector<PostProcess*> posts;
            W3dPostProcessesOf(SceneCollection, posts);
            PostProcess* post = posts.empty() ? new PostProcess(SceneCollection) : posts.back();
            W3dPostEffect* e = NULL;
            for (size_t i = 0; i < post->opt.effects.size(); ++i)
                if (post->opt.effects[i].type == W3dPostCavity)
                e = &post->opt.effects[i];
            if (!e) {
                W3dPostEffect effect;
                W3dPostDefaults(effect, W3dPostCavity);
                post->opt.effects.push_back(effect);
                e = &post->opt.effects.back();
            }
            post->opt.on = true;
            e->active = c.on;
            e->v[0] = ridge;
            e->v[1] = valley;
            e->v[2] = (float)c.space;
            g_render.post = true;
        }
        return true;
    }
    if (cmd == "renderopt") {
        int v = 0, d = 0; float ob = 0.5f; ss >> v >> d >> ob;
        if (!rootViewport) { err = "renderopt: sin layout"; return false; }
        rootViewport->Render(); ScriptProps();
        if (!PropsActive) { err = "renderopt: sin panel de propiedades"; return false; }
        g_render.vectors = (v != 0); g_render.blur = (d != 0); g_render.shutter = ob;
        return true;
    }
    // ---- exists <ruta> [no] : el archivo esta (o NO esta, con 'no') ----
    if (cmd == "exists") {
        std::string path, no; ss >> path >> no;
        const bool has = w3dFileSystem::FileExists(path);
        printf("      [existe] %s -> %s\n", path.c_str(), has ? "si" : "no");
        if (has == (no == "no")) { err = "exists: " + path + (has ? " esta y no tendria que estar" : " no esta"); return false; }
        return true;
    }
    // ---- rtgpushared : la GPU del trazado la comparten el viewport (aca a la mitad: escala 2) y el render a archivo
    //      (a tamano completo). El viewport trazando, un render a archivo en el medio y el viewport sigue: antes leia la
    //      imagen de la GPU del otro tamano en su buffer y se colgaba el editor (Render Image / F12 con la vista en
    //      Rendered). Sin GPU con Vulkan no hay nada que probar ----
    if (cmd == "rtgpushared") {
        if (!RTGpuAvailable()) { printf("      [rtgpucompartida] sin GPU: se saltea\n"); return true; }
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "rtgpushared: sin layout"; return false; }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "rtgpushared: sin viewport 3D"; return false; }
        const W3dRTOptions g0 = g_rt; const RenderType v0 = vp->view;
        g_rt.on = true; g_rt.gpu = true; g_rt.scale = 2; g_rt.passes = 100000; g_rt.onlyFinal = false;
        vp->view = RenderType::Rendered; RTInvalidate();
        for (int i = 0; i < 4; i++) rootViewport->Render();
        const bool ok = RTHarnessRender(vp, vp->width, vp->height, 2);
        const bool inGpu = RTHarnessInGpu();
        for (int i = 0; i < 4; i++) rootViewport->Render();
        g_rt = g0; vp->view = v0; RTInvalidate();
        rootViewport->Render();
        printf("      [rtgpucompartida] vista %dx%d (trazada a la mitad), a archivo %dx%d %s\n", vp->width, vp->height,
               vp->width, vp->height, inGpu ? "en la GPU" : "en la CPU");
        if (!ok) { err = "rtgpushared: el render a archivo fallo"; return false; }
        return true;
    }
    // ---- deletefile ruta : borra un archivo si esta (que la prueba arranque sin lo de la corrida anterior) ----
    if (cmd == "deletefile") {
        std::string path; ss >> path;
        remove(path.c_str());
        return true;
    }
    // ---- renderfields ver <ini> <fin> <fps> | rendercampos fijar ini|fin|fps <v> : los campos Inicio / Fin / FPS de la
    //      tarjeta Render. 'ver': muestran el rango y los fps de la escena / animacion activa (ERROR si no). 'fijar': se
    //      escribe en el campo como en la UI (su onChange) y la animacion activa tiene que quedar con ese valor ----
    if (cmd == "renderfields") {
        Properties* P = ScriptProps();
        if (!P || !P->propRenderStart || !P->propRenderEnd || !P->propRenderFps) { err = "renderfields: no hay tarjeta Render"; return false; }
        extern int StartFrame, EndFrame, AnimFPS;
        std::string q; ss >> q;
        P->RefreshTargetProperties();
        if (q == "show") {
            float a = 0, b = 0, c = 0; ss >> a >> b >> c;
            const float vi = P->propRenderStart->value ? *P->propRenderStart->value : -1.0f;
            const float vf = P->propRenderEnd->value ? *P->propRenderEnd->value : -1.0f;
            const float vp = P->propRenderFps->value ? *P->propRenderFps->value : -1.0f;
            printf("      [rendercampos] Inicio %g Fin %g FPS %g (animacion: %d %d %d)\n", vi, vf, vp, StartFrame, EndFrame, AnimFPS);
            if (vi != a || vf != b || vp != c) { err = "renderfields ver: los campos no son los esperados"; return false; }
            return true;
        }
        if (q == "set") {
            std::string k; float v = 0; ss >> k >> v;
            PropFloat* pf = (k == "start") ? P->propRenderStart : (k == "end") ? P->propRenderEnd : (k == "fps") ? P->propRenderFps : NULL;
            if (!pf || !pf->value) { err = "renderfields fijar ini|fin|fps <v>"; return false; }
            *pf->value = v;
            if (pf->onChange) pf->onChange();
            const int real = (k == "start") ? StartFrame : (k == "end") ? EndFrame : AnimFPS;
            printf("      [rendercampos] %s = %g -> animacion %d\n", k.c_str(), v, real);
            if (real != (int)v) { err = "renderfields fijar: la animacion activa no cambio"; return false; }
            return true;
        }
        err = "renderfields ver <ini> <fin> <fps> | fijar ini|fin|fps <v>"; return false;
    }
    // ---- renderrange ini fin : el rango de Render Animation, que es el de la escena / animacion activa (la tarjeta
    //      Render y el timeline muestran el mismo). 0 0 = vuelve al que habia antes del primer renderrango ----
    if (cmd == "renderrange") {
        static int prevStart = -1, prevEnd = -1;
        extern int StartFrame, EndFrame;
        int a = 0, b = 0; ss >> a >> b;
        if (a <= 0 && b <= 0) {
            if (prevStart >= 0) { AnimSetStart(prevStart); AnimSetEnd(prevEnd); prevStart = prevEnd = -1; }
            return true;
        }
        if (prevStart < 0) { prevStart = StartFrame; prevEnd = EndFrame; }
        AnimSetStart(a); AnimSetEnd(b);
        return true;
    }
    // ---- fsr : el REESCALADO FSR 1 (render/UpscalingFSR.h) sobre imagenes sinteticas x2: lo parejo queda parejo y un
    //      borde diagonal blanco/negro sale con MENOS grises en el medio que estirado con lineal (mas nitido) ----
    if (cmd == "fsr") {
        std::string sub; ss >> sub;
        if (sub == "view") {   // fsr vista: el viewport en Rendered con trazado x2 + FSR, unos cuadros
            if (!rootViewport) { err = "fsr vista: sin layout"; return false; }
            extern Viewport3D* Viewport3DActive;
            rootViewport->Render();
            Viewport3D* vp = Viewport3DActive;
            if (!vp) { err = "fsr vista: sin viewport 3D"; return false; }
            const bool on0 = g_rt.on; const int e0 = g_rt.scale, r0 = g_rt.upscaler;
            g_rt.on = true; g_rt.scale = 2; g_rt.upscaler = 1; vp->view = RenderType::Rendered; RTInvalidate();
            for (int i = 0; i < 40; i++) rootViewport->Render();
            int w = 0, h = 0; unsigned char c[3] = { 0, 0, 0 };
            const bool had = RTHarnessFsrView(w, h, c);
            g_rt.on = on0; g_rt.scale = e0; g_rt.upscaler = r0; RTInvalidate();
            printf("      [fsr] vista %dx%d: reescalado %dx%d centro (%d,%d,%d)\n", vp->width, vp->height, w, h, c[0], c[1], c[2]);
            if (!had) { err = "fsr vista: el viewport no reescalo con FSR"; return false; }
            if (w != vp->width || h != vp->height) { err = "fsr vista: el reescalado no es del tamano de la vista"; return false; }
            return true;
        }
        const int sw = 64, sh = 64, dw = 128, dh = 128;
        std::vector<unsigned char> src((size_t)sw * sh * 4), dst((size_t)dw * dh * 4), lin((size_t)dw * dh * 4);
        // 1) parejo: gris 100 -> gris 100
        for (size_t i = 0; i < src.size(); i += 4) { src[i] = src[i+1] = src[i+2] = 100; src[i+3] = 255; }
        W3dFSR1(&src[0], sw, sh, &dst[0], dw, dh, 0.2f, 0);
        int worstPer = 0;
        for (size_t i = 0; i < dst.size(); i += 4) { const int d = abs((int)dst[i] - 100); if (d > worstPer) worstPer = d; }
        // 2) borde diagonal (x > y*0.6+10: blanco)
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) {
            unsigned char* p = &src[((size_t)y * sw + x) * 4];
            p[0] = p[1] = p[2] = (x > y * 0.6f + 10.0f) ? 255 : 0; p[3] = 255;
        }
        W3dFSR1(&src[0], sw, sh, &dst[0], dw, dh, 0.2f, 0);
        // (el lineal de referencia: bilineal con los mismos centros de pixel)
        for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) {
            float fx = (x + 0.5f) * sw / (float)dw - 0.5f, fy = (y + 0.5f) * sh / (float)dh - 0.5f;
            int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - x0, ay = fy - y0;
            int x1 = x0 + 1, y1 = y0 + 1;
            if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= sw) x1 = sw - 1; if (y1 >= sh) y1 = sh - 1; if (x0 >= sw) x0 = sw - 1; if (y0 >= sh) y0 = sh - 1;
            const float v = src[((size_t)y0*sw+x0)*4] * (1-ax)*(1-ay) + src[((size_t)y0*sw+x1)*4] * ax*(1-ay)
                          + src[((size_t)y1*sw+x0)*4] * (1-ax)*ay + src[((size_t)y1*sw+x1)*4] * ax*ay;
            lin[((size_t)y*dw+x)*4] = (unsigned char)(v + 0.5f);
        }
        int grayFsr = 0, grayLin = 0;
        for (size_t i = 0; i < dst.size(); i += 4) { if (dst[i] > 30 && dst[i] < 225) grayFsr++; if (lin[i] > 30 && lin[i] < 225) grayLin++; }
        printf("      [fsr] parejo: peor diferencia %d; borde: %d grises con FSR, %d con lineal\n", worstPer, grayFsr, grayLin);
        if (worstPer > 1) { err = "fsr: una imagen pareja no quedo pareja"; return false; }
        if (grayFsr == 0 || grayFsr * 10 > grayLin * 8) { err = "fsr: el borde no salio mas nitido que con lineal"; return false; }
        return true;
    }
    if (cmd == "rtlight") {
        float radius = 0, rays = 0, dist = 0; int dir = 0; ss >> radius >> rays >> dir >> dist;   // dist: Light::distancia (opcional)
        Light* l = (ActiveObj && ActiveObj->getType() == ObjectType::light) ? (Light*)ActiveObj : NULL;
        if (!l) for (size_t i = 0; i < Lights.size() && !l; i++) l = Lights[i];
        if (!l) { err = "rtlight: sin luz en la escena"; return false; }
        l->rtRadius = radius; l->rtRays = rays; l->directional = (dir != 0); l->distance = dist;
        RTInvalidate();
        return true;
    }
    // ---- lightarea <square|rectangle|disk|ellipse|off> [ancho] [alto] : la luz activa (o la primera) pasa a ser DE AREA
    //      (Light::area) con esa forma y ese tamanio en metros; 'off' = vuelve a puntual ----
    // ---- lightarea es <forma|off> [ancho alto] : assert de como esta (p.ej. despues de guardar y volver a abrir) ----
    if (cmd == "lightarea") {
        static const char* kShapes[4] = { "square", "rectangle", "disk", "ellipse" };
        std::string a; ss >> a;
        Light* l = (ActiveObj && ActiveObj->getType() == ObjectType::light) ? (Light*)ActiveObj : NULL;
        if (!l) for (size_t i = 0; i < Lights.size() && !l; i++) l = Lights[i];
        if (!l) { err = "lightarea: sin luz en la escena"; return false; }
        const bool check = (a == "es");
        if (check) ss >> a;
        int f = -1;
        for (int k = 0; k < 4; k++) if (a == kShapes[k]) f = k;
        if (f < 0 && a != "off") { err = "lightarea: forma '" + a + "' (square|rectangle|disk|ellipse|off)"; return false; }
        float sx = -1.0f, sy = -1.0f; ss >> sx >> sy;
        if (check) {
            printf("      [lightarea] '%s': %s %s %.3f x %.3f\n", l->name.c_str(), l->area ? "area" : "no es de area",
                   kShapes[(l->areaShape >= 0 && l->areaShape < 4) ? l->areaShape : 0], l->areaSizeX, l->areaSizeY);
            if (f < 0) { if (l->area) { err = "lightarea: es de area"; return false; } return true; }
            if (!l->area || l->areaShape != f) { err = "lightarea: no es de area con esa forma"; return false; }
            if ((sx >= 0.0f && fabsf(l->areaSizeX - sx) > 1e-4f) || (sy >= 0.0f && fabsf(l->areaSizeY - sy) > 1e-4f)) {
                err = "lightarea: el tamanio no es el esperado"; return false; }
            return true;
        }
        if (f < 0) W3dLightSetType(l, 0);
        else {
            W3dLightSetType(l, 3); l->areaShape = f;
            if (sx > 0.0f) l->areaSizeX = sx;
            l->areaSizeY = (sy > 0.0f) ? sy : l->areaSizeX;
        }
        RTInvalidate(); g_redraw = true;
        return true;
    }
    // ---- skinbox <grados> : un CUBO SKINNEADO ("CajaPiel": todo su peso en el unico hueso de "EsqPiel") con el hueso
    //      POSADO <grados> en X (como en el modo Pose): lo que se dibuja NO es la malla de reposo. Queda activo (prueba
    //      del normal map por la pasada DOT3 sobre una malla con esqueleto) ----
    if (cmd == "skinbox") {
        float deg = 90.0f; ss >> deg;
        Armature* a = new Armature(NULL, Vector3(0, 0, 0)); a->SetNameObj("EsqPiel");
        { W3dBone r; r.name = "raiz"; r.parent = -1; r.head = Vector3(0, 0, 0); r.tail = Vector3(0, 1, 0); a->bones.push_back(r); }
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!m) { err = "skinbox: NewMesh fallo"; return false; }
        m->SetNameObj("CajaPiel");
        m->GenerateRender();
        WeightPaintEnsureMap(m);
        VertexGroup* vg = new VertexGroup("raiz");
        { std::vector<char> done(m->vertexSize, 0);
          for (int i = 0; i < m->vertexSize && i < (int)m->vertCtrlPoint.size(); i++) {
              const int cp = m->vertCtrlPoint[i];
              if (cp < 0 || cp >= (int)done.size() || done[cp]) continue;
              done[cp] = 1; vg->verts.push_back(cp); vg->weights.push_back(1.0f);
          } }
        m->vertexGroups.push_back(vg);
        m->skinArmature = a;
        PrepareAuthoredSkin(a);
        EvaluatePoseSkeleton(a, CurrentFrame);
        a->bones[0].poseR = Vector3(deg, 0, 0); a->poseDirty = true;
        m->lastSkinFrame = -999999;
        DeselectAll(); m->Select(); ActiveObj = (Object*)m;
        return true;
    }
    // ---- post on|off | post agregar <grano|foco|mov> [v0 v1 v2 v3] | post limpiar | post cpu [si|no] : la pila de
    //      POSTPROCESADO (render/PostProcess.h). 'cpu' = assert de si va por CPU (sin shaders) ----
    if (cmd == "post") {
        std::string sub; ss >> sub;
        // el postprocesado es un OBJETO del arbol: el primero de la escena, o uno nuevo al FINAL (donde se aplicaba antes)
        PostProcess* po = NULL;
        { std::vector<PostProcess*> ps; W3dPostProcessesOf(SceneCollection, ps); if (!ps.empty()) po = ps[0]; }
        if (!po && SceneCollection) { po = new PostProcess(SceneCollection); po->opt.on = false; }
        if (!po) { err = "post: sin escena"; return false; }
        W3dPostOptions& g_post = po->opt;
        struct PanelPost { ~PanelPost() { extern void PostRowsPanel(Properties*); PostRowsPanel(ScriptProps()); } } panelPost;   // (la tarjeta al dia)
        if (sub == "on" || sub == "off") { g_post.on = (sub == "on"); g_redraw = true; return true; }
        if (sub == "clear") { g_post.effects.clear(); g_post.active = -1; return true; }
        if (sub == "add") {
            std::string t; ss >> t;
            const int type = (t == "grain") ? W3dPostGrain : (t == "focus") ? W3dPostFocus : (t == "mov") ? W3dPostMotion :
                             (t == "bloom") ? W3dPostBloom : -1;
            if (type < 0) { err = "post agregar: tipo desconocido '" + t + "' (grano|foco|mov|bloom)"; return false; }
            W3dPostEffect e; W3dPostDefaults(e, type);
            // (los numeros en orden; el que sigue al ultimo parametro es la opcion de si/no: el color del grano, usar
            // el foco de la camara)
            const int np = (type == W3dPostGrain) ? 2 : (type == W3dPostFocus) ? 3 : (type == W3dPostBloom) ? 6 : 1;
            for (int k = 0; k <= np; k++) { float v; if (!(ss >> v)) break; if (k < np) e.v[k] = v; else e.opt = (v != 0.0f); }
            g_post.effects.push_back(e); g_post.active = (int)g_post.effects.size() - 1;
            return true;
        }
        if (sub == "cpu") {
            std::string esp; ss >> esp;
            printf("      [post] %s\n", W3dPostByCPU() ? "por CPU (sin shaders)" : "por GPU (shaders)");
            if (esp == "si" && !W3dPostByCPU()) { err = "post cpu: va por GPU"; return false; }
            if (esp == "no" && W3dPostByCPU()) { err = "post cpu: va por CPU"; return false; }
            return true;
        }
        err = "post: uso on|off|limpiar|agregar|cpu"; return false;
    }
    // ---- vpref : guarda los pixeles del viewport 3D (render REAL) como referencia ----
    // ---- vpdiff <umbral> <min> [max] [afuera] : cuantos pixeles del viewport difieren de la referencia en mas de 'umbral'
    //      ('afuera': solo los de FUERA del marco de la camara) ----
    if (cmd == "vpref" || cmd == "vpdiff") {
        static std::vector<unsigned char> ref; static int rw = 0, rh = 0;
        extern Viewport3D* Viewport3DActive; extern int W3dScreenHeight;
        if (!rootViewport) { err = cmd + ": sin layout"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = cmd + ": sin viewport 3D"; return false; }
        vp->Render(); w3dEngine::Finish();
        const int w = vp->width, h = vp->height, gy = W3dScreenHeight - vp->y - vp->height;
        std::vector<unsigned char> img((size_t)w * h * 4);
        w3dEngine::ReadPixelsRGBA(vp->x, gy, w, h, &img[0]);
        if (cmd == "vpref") { ref = img; rw = w; rh = h; return true; }
        if (ref.empty() || rw != w || rh != h) { err = "vpdiff: sin referencia (vpref)"; return false; }
        int threshold = 30, mn = 0, mx = -1; std::string zone; ss >> threshold >> mn >> mx >> zone;
        // 'afuera': solo los pixeles FUERA del marco de la camara (el postprocesado no los toca)
        int fx0 = 0, fx1 = w, fy0 = 0, fy1 = h;
        const bool outside = (zone == "outside");
        if (outside) {
            if (!vp->camFrameOn) { err = "vpdiff afuera: no se mira por la camara"; return false; }
            const float cx = (vp->camViewPanX * 0.5f + 0.5f) * w, cy = (0.5f - vp->camViewPanY * 0.5f) * h;
            const float hw = vp->camFrameNX * vp->camViewZoom * w * 0.5f, hh = vp->camFrameNY * vp->camViewZoom * h * 0.5f;
            fx0 = (int)(cx - hw) - 2; fx1 = (int)(cx + hw) + 2; fy0 = (int)(cy - hh) - 2; fy1 = (int)(cy + hh) + 2;   // (y el borde)
        }
        // 'obj <nombre> <radio>': solo los pixeles a menos de 'radio' del CENTRO de ese objeto en pantalla
        const bool zobj = (zone == "obj");
        float ocx = 0, ocy = 0; int orad = 0;
        if (zobj) {
            std::string on; ss >> on >> orad;
            Object* o = SceneCollection ? FindObjectByName(SceneCollection, on) : NULL;
            if (!o || !vp->ProjectPoint(o->GetGlobalPosition(), ocx, ocy)) { err = "vpdiff obj: no se ve '" + on + "'"; return false; }
        }
        int n = 0;
        for (size_t i = 0; i + 3 < img.size(); i += 4) {
            if (outside) {
                const int px = (int)((i / 4) % (size_t)w), py = h - 1 - (int)((i / 4) / (size_t)w);
                if (px >= fx0 && px < fx1 && py >= fy0 && py < fy1) continue;
            }
            if (zobj) {
                const float px = (float)((i / 4) % (size_t)w), py = (float)(h - 1 - (int)((i / 4) / (size_t)w));
                if ((px - ocx) * (px - ocx) + (py - ocy) * (py - ocy) > (float)(orad * orad)) continue;
            }
            int d = 0;
            for (int k = 0; k < 3; k++) { const int e = abs((int)img[i + k] - (int)ref[i + k]); if (e > d) d = e; }
            if (d > threshold) n++;
        }
        printf("      [vpdif] %d pixeles distintos (> %d) de %d\n", n, threshold, w * h);
        if (n < mn) { char b[96]; sprintf(b, "vpdiff: %d pixeles distintos, se esperaban al menos %d", n, mn); err = b; return false; }
        if (mx >= 0 && n > mx) { char b[96]; sprintf(b, "vpdiff: %d pixeles distintos, se esperaban como mucho %d", n, mx); err = b; return false; }
        return true;
    }
    // ---- camdof <0|1> [fStop] [foco m] [objeto] : la PROFUNDIDAD DE CAMPO de la camara activa (Camera::dof); 'objeto' =
    //      el foco lo sigue (sin el: la distancia a mano). Imprime la distancia enfocada y el radio de la lente ----
    if (cmd == "camdof") {
        int on = 0; float f = 2.8f, focus = 5.0f; std::string obj; ss >> on >> f >> focus >> obj;
        if (!CameraActive) { err = "camdof: sin camara activa"; return false; }
        CameraActive->dof = (on != 0); CameraActive->fStop = f; CameraActive->focusDist = focus; CameraActive->focusObject = obj;
        RTInvalidate(); g_redraw = true;
        printf("      [camdof] %s f/%.2f foco %.3f m (%s) lente %.4f m\n", CameraActive->dof ? "on" : "off", f,
               CameraActive->DistanceFocus(), obj.empty() ? "a mano" : obj.c_str(), CameraActive->LensRadius());
        return true;
    }
    // ---- lightfocus <corte> [exponente] : la luz activa (o la primera) pasa a FOCO con ese cono en grados (180 = sin cono) ----
    if (cmd == "lightfocus") {
        float cut = 180.0f, expo = 0.0f; ss >> cut >> expo;
        Light* l = (ActiveObj && ActiveObj->getType() == ObjectType::light) ? (Light*)ActiveObj : NULL;
        if (!l) for (size_t i = 0; i < Lights.size() && !l; i++) l = Lights[i];
        if (!l) { err = "lightfocus: sin luz en la escena"; return false; }
        l->spotCutoff = cut; l->spotExponent = expo; l->directional = false;
        RTInvalidate();
        return true;
    }
    // ---- renderimage : el boton "Render Image" de la tarjeta Render (Path + Nombre del panel) ----
    if (cmd == "renderimage") {
        extern void W3dHarnessRenderImage();
        if (!rootViewport) { err = "renderimage: no hay layout"; return false; }
        rootViewport->Render();   // puebla Viewport3DActive
        ScriptProps();            // y el panel de propiedades (Path / Nombre / Render Image)
        std::string dir, name; ss >> dir >> name;   // opcionales: carpeta + nombre.png (los campos del panel)
        if (!dir.empty()) g_render.folder = dir;
        if (!name.empty()) g_render.name = name;
        extern void SyncFieldsRender(Properties* P); SyncFieldsRender(PropsActive);
        W3dHarnessRenderImage();
        return true;
    }
    // ---- matpass 0|1|2 : el PASE del material de la parte 0 de la malla activa (opacos / calcomanias / transparentes) ----
    if (cmd == "matpass") {
        int k = 0; ss >> k;
        Mesh* m = ScriptActiveMesh(); if (!m || m->materialsGroup.empty() || !m->materialsGroup[0].material) { err = "matpass: sin material"; return false; }
        m->materialsGroup[0].material->order_pass = k < 0 ? 0 : (k > 2 ? 2 : k);
        return true;
    }

    // ---- rtsave ruta.png : guarda el ultimo rtrender ----
    if (cmd == "rtsave") {
        std::string path; ss >> path;
        if (path.empty() || !RTHarnessSave(path)) { err = "rtsave: no pude guardar"; return false; }
        return true;
    }
    // ---- rttris [min] : triangulos de la escena trazada (con min, falla si hay menos) ----
    if (cmd == "rttris") {
        int mn = -1; ss >> mn;
        const int n = RTHarnessTriangles();
        if (mn >= 0 && n < mn) { char b[96]; sprintf(b, "rttris: %d triangulos, se esperaban al menos %d", n, mn); err = b; return false; }
        w3dLogf("[rttris] %d", n);
        return true;
    }

    handled = false;
    return false;
}
