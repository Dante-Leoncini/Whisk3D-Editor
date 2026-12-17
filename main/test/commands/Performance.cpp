#include "Helpers.h"
#include "script/SimGame.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "script/W3dScript.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/MeshData.h"
#include "edit/Modifier.h"
#include "edit/MeshEdit.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Properties.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/PopUp/ProgressPopup.h"
#include "objects/LOD.h"
#include "objects/Culling.h"
#include "objects/Routine.h"
#include "objects/MeshResource.h"
#include "objects/MeshFlows.h"
#include "objects/Particles.h"
#include "base/W3dConfig.h"
#include "io/W3dMeshBin.h"
#include "objects/VisSet.h"
#include "io/JsonW3d.h"
#include <set>
#include <algorithm>
#include "objects/Camera.h"
#include "config/W3dProfile.h"
#include "objects/Collection.h"
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "variables.h"
#include <cstdio>
#if defined(__GLIBC__)
#include <malloc.h>
#include <dlfcn.h>
#endif

bool UpdateFlipbooks(float dtSeg);

bool ScriptPerformanceCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- bordercheck : diagnostica el contorno skinneado. Cuenta aristas cuyos 2 extremos caen en DISTINTO vertex
    //      group (hueso) -> posRep las soldo cruzando piezas y el contorno estira mal (el drama de los pies de LISA). ----
    if (cmd == "bordercheck") {
        Mesh* found=NULL;
        { std::vector<Object*> stack; if (SceneCollection) stack.push_back(SceneCollection);
          while(!stack.empty() && !found){ Object* o=stack.back(); stack.pop_back();
            if (o->getType()==ObjectType::mesh && ((Mesh*)o)->skinArmature) found=(Mesh*)o;
            for (size_t i=0;i<o->Childrens.size();i++) stack.push_back(o->Childrens[i]); } }
        if (!found) { err="bordercheck: no hay malla con skinArmature"; return false; }
        Mesh* m=found;
        int nv=m->vertexSize;
        // control-point -> grupo (hueso) dominante. Un render-vert -> su control-point -> grupo.
        std::map<int,int> cpGroup; // control-point -> indice de grupo
        for (size_t g=0; g<m->vertexGroups.size(); g++)
            for (size_t j=0;j<m->vertexGroups[g]->verts.size();j++) cpGroup[m->vertexGroups[g]->verts[j]] = (int)g;
        int cross=0, noGroup=0, total=0;
        for (size_t e=0; e+1<m->edges.size(); e+=2){
            int a=m->edges[e], b=m->edges[e+1];
            if (a<0||a>=nv||b<0||b>=nv) continue;
            int ca=(a<(int)m->vertCtrlPoint.size())?m->vertCtrlPoint[a]:-1;
            int cb=(b<(int)m->vertCtrlPoint.size())?m->vertCtrlPoint[b]:-1;
            std::map<int,int>::iterator ia=cpGroup.find(ca), ib=cpGroup.find(cb);
            total++;
            if (ia==cpGroup.end()||ib==cpGroup.end()){ noGroup++; continue; }
            if (ia->second != ib->second) cross++;
        }
        printf("      [border] edges=%d  cruzan-2-huesos=%d  con-extremo-sin-grupo=%d  (posRep suelda por posicion de bind)\n",
               total, cross, noGroup);
        return true;
    }
    // ---- glaudit [frames] : AUDITORIA del cache de estado GL (P1). Renderiza N
    //      frames con la auditoria del pase de escena prendida: al cerrar cada pase
    //      se compara el cache del motor contra el estado REAL de GL (glIsEnabled/
    //      glGet, solo PC). Un desync = algo del pase toco GL crudo sin Invalidate
    //      -> FALLA (es la red de seguridad de sacar el Invalidate por malla). ----
    if (cmd == "glaudit") {
        int n = 3; ss >> n; if (n < 1) n = 1;
        namespace gfx = w3dEngine;
        if (!rootViewport) { err = "glaudit: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();   // warmup (texturas/VBOs fuera de la medicion)
        gfx::g_auditDesyncs = 0;
        gfx::g_auditScene = true;
        for (int i = 0; i < n; i++) rootViewport->Render();
        gfx::g_auditScene = false;
        printf("      [glaudit] %d frames, %d desyncs\n", n, gfx::g_auditDesyncs);
        if (gfx::g_auditDesyncs > 0) { err = "glaudit: " + std::to_string(gfx::g_auditDesyncs) + " desync(s) de estado GL en el pase de escena"; return false; }
        return true;
    }
    // ---- visinfo <malla> [nCeldasEsp [celdaEsp [trisDibujandoEsp]]] : estado del
    //      modificador Culling por triangulo en metodo CELDAS (VisSet/.w3dvis):
    //      celdas cargadas, celda activa (1-based; 0 = completa) y tris dibujando.
    //      Los argumentos opcionales son ASSERTS (fallan el script si no coinciden). ----
    if (cmd == "visinfo") {
        std::string name; ss >> name;
        int espCells = -1, espAct = -1, espTris = -1, espRuns = -1;
        ss >> espCells >> espAct >> espTris >> espRuns;
        if (name.empty()) { err = "visinfo: falta el nombre del objeto"; return false; }
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "visinfo: no hay una malla '" + name + "'"; return false; }
        Mesh* m = (Mesh*)o;
        int act = 0, tris = 0; bool ord = false;
        int nCells = W3dVisInfo(m, &act, &tris, &ord);
        if (nCells < 0) { err = "visinfo: '" + name + "' no tiene el modificador Culling en metodo celdas"; return false; }
        int draw = m->pvsFaces ? m->pvsFacesSize / 3 : m->facesSize / 3;
        printf("      [visinfo] '%s' celdas=%d celdaActiva=%d trisLista=%d dibujando=%d ordenado=%s pvsOrdenado=%s runsTransparentes=%d\n",
               m->name.c_str(), nCells, act, tris, draw, ord ? "si" : "no", m->pvsSorted ? "si" : "no",
               (int)m->pvsRuns.size());
        if (espCells >= 0 && nCells != espCells) { err = "visinfo: celdas=" + std::to_string(nCells) + " (esperaba " + std::to_string(espCells) + ")"; return false; }
        if (espAct >= 0 && act != espAct) { err = "visinfo: celdaActiva=" + std::to_string(act) + " (esperaba " + std::to_string(espAct) + ")"; return false; }
        if (espTris >= 0 && draw != espTris) { err = "visinfo: dibujando=" + std::to_string(draw) + " tris (esperaba " + std::to_string(espTris) + ")"; return false; }
        if (espRuns >= 0 && (int)m->pvsRuns.size() != espRuns) { err = "visinfo: runsTransparentes=" + std::to_string((int)m->pvsRuns.size()) + " (esperaba " + std::to_string(espRuns) + ")"; return false; }
        return true;
    }
    // ---- vissettest [legacy.pvs.json] : regresion COMPLETA de VisSet (el dato de
    //      visibilidad por triangulo del Core, formato/w3dvis.md):
    //        1. playlist sintetica CON ORDEN -> Guardar -> archivo -> LoadW3dvis ->
    //           Decodificar de TODAS las celdas == las listas de origen;
    //        2. Delta ida (0..n-1) y vuelta (n-1..0) == Decodificar en cada paso
    //           (la reversibilidad de referencia);
    //        3. round-trip byte a byte (Save(cargado) == bytes originales);
    //        4. bitset desde las mismas listas (sets iguales, orden ascendente);
    //        5. si se pasa un .pvs.json legacy: parsearlo -> FromLists == sus listas.
    if (cmd == "vissettest") {
        std::string legacy; ss >> legacy;
        // listas sinteticas deterministicas CON ORDEN: crecen, pierden, se reordenan.
        // LCG propio -> la misma secuencia en toda plataforma.
        const int nTris = 300, nCells = 23, K = 5;
        unsigned rng = 12345u;
        std::vector< std::vector<int> > lists(nCells);
        std::vector<int> cur;
        for (int c = 0; c < nCells; c++) {
            int changes = 1 + (int)(rng % 40u);
            for (int k = 0; k < changes; k++) {
                rng = rng * 1664525u + 1013904223u;
                unsigned r = (rng >> 8);
                int t = (int)(r % (unsigned)nTris);
                size_t pos = cur.empty() ? 0 : (size_t)((r >> 12) % (unsigned)(cur.size() + 1));
                bool is = false; size_t where = 0;
                for (size_t i = 0; i < cur.size(); i++) if (cur[i] == t) { is = true; where = i; break; }
                int action = (int)((r >> 20) % 3u);
                if (!is && action != 2) cur.insert(cur.begin() + pos, t);              // ADD
                else if (is && action == 2) cur.erase(cur.begin() + where);            // REMOVE
                else if (is) {                                                          // MOVE
                    cur.erase(cur.begin() + where);
                    size_t p2 = cur.empty() ? 0 : (size_t)((r >> 16) % (unsigned)(cur.size() + 1));
                    cur.insert(cur.begin() + p2, t);
                }
            }
            if (c == 7) cur.clear();   // una celda VACIA en el medio (valida)
            lists[c] = cur;
        }
        VisSet vs;
        if (!vs.FromListsPlaylist(lists, nTris, K, true)) { err = "vissettest: DesdeListasPlaylist fallo"; return false; }
        std::vector<unsigned char> bytes;
        if (!vs.Save(bytes)) { err = "vissettest: Guardar fallo"; return false; }
        {   // pasa por DISCO de verdad (el archivo es el contrato con los conversores)
            FILE* f = fopen("prueba_visset_rt.w3dvis", "wb");
            if (!f) { err = "vissettest: no pude escribir prueba_visset_rt.w3dvis"; return false; }
            fwrite(&bytes[0], 1, bytes.size(), f); fclose(f);
        }
        std::vector<unsigned char> read;
        { FILE* f = fopen("prueba_visset_rt.w3dvis", "rb");
          if (!f) { err = "vissettest: no pude releer el archivo"; return false; }
          fseek(f, 0, SEEK_END); long fn = ftell(f); fseek(f, 0, SEEK_SET);
          read.resize((size_t)fn);
          if (fn > 0 && fread(&read[0], 1, (size_t)fn, f) != (size_t)fn) { fclose(f); err = "vissettest: lectura corta"; return false; }
          fclose(f); }
        VisSet vc; std::string verr;
        if (!vc.LoadW3dvis(read.empty() ? NULL : &read[0], read.size(), &verr)) { err = "vissettest: CargarW3dvis: " + verr; return false; }
        if (vc.nTris != nTris || vc.nCells != nCells || vc.K != K || vc.mode != VisSet::ModePlaylist || !vc.orderFarToNear) { err = "vissettest: header no coincide"; return false; }
        // 1) Decodificar de todas las celdas == listas de origen (CON su orden)
        std::vector<unsigned> lst;
        for (int c = 0; c < nCells; c++) {
            if (!vc.Decode(c, lst)) { err = "vissettest: Decodificar(" + std::to_string(c) + ") fallo"; return false; }
            bool equal = (lst.size() == lists[c].size());
            for (size_t i = 0; equal && i < lst.size(); i++) equal = ((int)lst[i] == lists[c][i]);
            if (!equal) { err = "vissettest: Decodificar(" + std::to_string(c) + ") != lista de origen"; return false; }
        }
        // 2) Delta IDA y VUELTA == Decodificar en cada paso
        if (!vc.Decode(0, lst)) { err = "vissettest: Decodificar(0)"; return false; }
        for (int c = 1; c < nCells; c++) {
            if (!vc.Delta(c - 1, c, lst)) { err = "vissettest: Delta ida " + std::to_string(c); return false; }
            bool equal = (lst.size() == lists[c].size());
            for (size_t i = 0; equal && i < lst.size(); i++) equal = ((int)lst[i] == lists[c][i]);
            if (!equal) { err = "vissettest: Delta ida != Decodificar en " + std::to_string(c); return false; }
        }
        for (int c = nCells - 1; c > 0; c--) {
            if (!vc.Delta(c, c - 1, lst)) { err = "vissettest: Delta vuelta " + std::to_string(c); return false; }
            bool equal = (lst.size() == lists[c - 1].size());
            for (size_t i = 0; equal && i < lst.size(); i++) equal = ((int)lst[i] == lists[c - 1][i]);
            if (!equal) { err = "vissettest: Delta vuelta != Decodificar en " + std::to_string(c - 1); return false; }
        }
        // 3) round-trip byte a byte
        std::vector<unsigned char> bytes2;
        if (!vc.Save(bytes2) || bytes2 != bytes) { err = "vissettest: round-trip byte a byte fallo"; return false; }
        // 4) BITSET desde las mismas listas: sets iguales (ascendente)
        VisSet vb;
        if (!vb.FromLists(lists, nTris)) { err = "vissettest: DesdeListas(bitset) fallo"; return false; }
        std::vector<unsigned char> bbytes;
        if (!vb.Save(bbytes)) { err = "vissettest: Guardar(bitset) fallo"; return false; }
        VisSet vb2;
        if (!vb2.LoadW3dvis(&bbytes[0], bbytes.size(), &verr)) { err = "vissettest: CargarW3dvis(bitset): " + verr; return false; }
        for (int c = 0; c < nCells; c++) {
            if (!vb2.Decode(c, lst)) { err = "vissettest: bitset Decodificar " + std::to_string(c); return false; }
            std::vector<int> order(lists[c]);
            std::sort(order.begin(), order.end());
            bool equal = (lst.size() == order.size());
            for (size_t i = 0; equal && i < lst.size(); i++) equal = ((int)lst[i] == order[i]);
            if (!equal) { err = "vissettest: bitset != set esperado en " + std::to_string(c); return false; }
        }
        // 5) legacy .pvs.json -> bitset (la entrada vieja no muere nunca)
        if (!legacy.empty()) {
            std::vector<unsigned char> jbl;
            if (!w3dFileSystem::ReadFileBytes(legacy, jbl) || jbl.empty()) { err = "vissettest: no pude leer " + legacy; return false; }
            std::string js((const char*)&jbl[0], jbl.size());
            JParser pair(js.c_str(), js.size());
            JVal* root = pair.Value();
            std::vector< std::vector<int> > lj;
            int maxTri = -1;
            if (root && root->type == 4) {
                JVal* tris = JChild(root, "tris", 5);
                if (tris) for (size_t i = 0; i < tris->list.size(); i++) {
                    std::vector<int> l;
                    JVal* sec = tris->list[i];
                    if (sec && sec->type == 5)   // filas compactas (JVal::nums)
                        for (size_t k = 0; k < JRowLen(sec); k++)
                            if (JRowIsNum(sec, k)) { int t = (int)JRowNum(sec, k, 0); l.push_back(t); if (t > maxTri) maxTri = t; }
                    lj.push_back(l);
                }
            }
            delete root;
            if (lj.empty()) { err = "vissettest: " + legacy + " sin sectores"; return false; }
            VisSet vl;
            if (!vl.FromLists(lj, maxTri + 1)) { err = "vissettest: DesdeListas(legacy) fallo"; return false; }
            for (size_t c = 0; c < lj.size(); c++) {
                if (!vl.Decode((int)c, lst)) { err = "vissettest: legacy Decodificar"; return false; }
                std::vector<int> order(lj[c]);
                std::sort(order.begin(), order.end());
                bool equal = (lst.size() == order.size());
                for (size_t i = 0; equal && i < lst.size(); i++) equal = ((int)lst[i] == order[i]);
                if (!equal) { err = "vissettest: legacy != sector " + std::to_string(c); return false; }
            }
            printf("      [vissettest] legacy '%s': %d sectores -> bitset OK\n", legacy.c_str(), (int)lj.size());
        }
        printf("      [vissettest] playlist %d celdas (K=%d) + bitset: decode/delta ida-vuelta/round-trip OK (%d bytes)\n",
               nCells, K, (int)bytes.size());
        return true;
    }
    // ---- budget <archivo.json> [bloque] [frames] [jugando] : renderiza N frames
    //      (opcionalmente JUGANDO, como benchjuego) y compara el MAXIMO por frame de los
    //      contadores del render contra el presupuesto del json. Si algun contador
    //      presente en el json se pasa -> FALLA el harness (ese es el gate).
    //      Formato del json: plano { "dc": 50, ... } o por bloques { "n95": {...} }.
    //      Claves: dc, trisOpacos, trisBlend, texbinds, bytesSubidos, stateChanges,
    //      mallas. cpuRenderMs se REPORTA pero no se gatea en PC (los ms se validan en
    //      dispositivo; los CONTEOS son identicos en toda plataforma). ----
    if (cmd == "budget") {
        std::string file, tok; ss >> file;
        std::string block; int n = 60; bool playing = false;
        while (ss >> tok) {
            if (tok == "playing") playing = true;
            else if (!tok.empty() && (tok[0] >= '0' && tok[0] <= '9')) n = atoi(tok.c_str());
            else block = tok;
        }
        if (n < 1) n = 1;
        if (file.empty()) { err = "budget: falta el archivo .json"; return false; }
        std::vector<unsigned char> jb;
        if (!w3dFileSystem::ReadFileBytes(file, jb) || jb.empty()) { err = "budget: no pude leer " + file; return false; }
        std::string js((const char*)&jb[0], jb.size());
        JParser pair(js.c_str(), js.size());
        JVal* root = pair.Value();
        if (!root || root->type != 4) { delete root; err = "budget: json invalido"; return false; }
        JVal* lim = root;
        if (!block.empty()) {
            lim = JChild(root, block.c_str(), 4);
            if (!lim) { delete root; err = "budget: no hay bloque '" + block + "' en " + file; return false; }
        } else if (JChild(root, "dc", 1) == NULL) {
            // sin bloque pedido y sin claves planas: agarrar el PRIMER bloque objeto
            for (std::map<std::string, JVal*>::iterator it = root->obj.begin(); it != root->obj.end(); ++it)
                if (it->second && it->second->type == 4) { lim = it->second; block = it->first; break; }
        }
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { delete root; err = "budget: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { delete root; err = "budget: no hay viewport 3D en el layout"; return false; }
        bool camPrev = vp->ViewFromCameraActive;
        if (CameraActive) vp->ViewFromCameraActive = true;
        extern void SimTickPlay(float); extern void SimStop(); extern void ApplyAnimationObjects();
        const float dt = 1.0f / 60.0f;
        if (playing) { ActiveAnimKind = 2; AnimIsGame = true; StartFrame = 1; PlayAnimation = true; }
        SDL_GL_SetSwapInterval(0);
        for (int i = 0; i < 5; i++) {   // warmup (VBOs/caches/start() de scripts)
            if (playing) {
                SimTickPlay(dt); UpdateAnimations(dt); UpdateAnimatedMaterials(dt); UpdateUVAnims(dt); UpdateFlipbooks(dt);
                W3dParticlesTick(dt); { extern void W3dVisZonesTick(); W3dVisZonesTick(); } ApplyAnimationObjects();
            }
            vp->Render(); gfx::Finish();
        }
        long mxDc = 0, mxOp = 0, mxBl = 0, mxTx = 0, mxUp = 0, mxSt = 0, mxMa = 0;
        long mxCatEsc = 0, mxCatPair = 0, mxCatUI = 0;
        double msRender = 0.0;
        for (int i = 0; i < n; i++) {
            gfx::StatsReset();
            if (playing) {
                SimTickPlay(dt); UpdateAnimations(dt); UpdateAnimatedMaterials(dt); UpdateUVAnims(dt); UpdateFlipbooks(dt);
                W3dParticlesTick(dt); { extern void W3dVisZonesTick(); W3dVisZonesTick(); } ApplyAnimationObjects();
            }
            double t0 = W3dNowMs();
            vp->Render();
            msRender += W3dNowMs() - t0;
            gfx::Finish();
            if (gfx::g_statDrawTris     > mxDc) mxDc = gfx::g_statDrawTris;
            if (gfx::g_opaqueStatTris   > mxOp) mxOp = gfx::g_opaqueStatTris;
            if (gfx::g_statTrisBlend    > mxBl) mxBl = gfx::g_statTrisBlend;
            if (gfx::g_statTexBinds     > mxTx) mxTx = gfx::g_statTexBinds;
            if (gfx::g_statUploadBytes  > mxUp) mxUp = gfx::g_statUploadBytes;
            if (gfx::g_statStateChanges > mxSt) mxSt = gfx::g_statStateChanges;
            if (gfx::g_statMeshes       > mxMa) mxMa = gfx::g_statMeshes;
            if (gfx::g_statDcCat[gfx::StatCatScene]     > mxCatEsc) mxCatEsc = gfx::g_statDcCat[gfx::StatCatScene];
            if (gfx::g_statDcCat[gfx::StatCatParticles] > mxCatPair) mxCatPair = gfx::g_statDcCat[gfx::StatCatParticles];
            if (gfx::g_statDcCat[gfx::StatCatUI]         > mxCatUI)  mxCatUI  = gfx::g_statDcCat[gfx::StatCatUI];
        }
        if (playing) { PlayAnimation = false; SimStop(); }
        SDL_GL_SetSwapInterval(1);
        vp->ViewFromCameraActive = camPrev;
        printf("      [presupuesto] %s%s%s | %d frames%s | max/frame: dc=%ld (escena=%ld part=%ld ui=%ld) trisOpacos=%ld trisBlend=%ld texbinds=%ld bytesSubidos=%ld stateChanges=%ld mallas=%ld | cpuRender=%.2f ms\n",
               file.c_str(), block.empty() ? "" : " block=", block.c_str(), n,
               playing ? " JUGANDO" : "", mxDc, mxCatEsc, mxCatPair, mxCatUI,
               mxOp, mxBl, mxTx, mxUp, mxSt, mxMa, msRender / n);
        std::string faults;
        struct MeasureChk { const char* key; long measured; };
        MeasureChk chk[] = {
            { "dc", mxDc }, { "opaqueTris", mxOp }, { "trisBlend", mxBl },
            { "texbinds", mxTx }, { "uploadedBytes", mxUp }, { "stateChanges", mxSt },
            { "meshes", mxMa }, { "dcParticles", mxCatPair },
        };
        for (size_t i = 0; i < sizeof(chk) / sizeof(chk[0]); i++) {
            int limit = JI(lim, chk[i].key, -1);
            if (limit >= 0 && chk[i].measured > limit)
                faults += std::string(faults.empty() ? "" : ", ") + chk[i].key + "=" +
                          std::to_string(chk[i].measured) + ">" + std::to_string(limit);
            // "<clave>Min": PISO ademas del techo (ej. trisOpacosMin asegura que un
            // lote/culling no hizo DESAPARECER geometria: dibujar de menos tambien falla)
            int floor = JI(lim, (std::string(chk[i].key) + "Min").c_str(), -1);
            if (floor >= 0 && chk[i].measured < floor)
                faults += std::string(faults.empty() ? "" : ", ") + chk[i].key + "=" +
                          std::to_string(chk[i].measured) + "<" + std::to_string(floor) + "(min)";
        }
        { float ms = JF(lim, "cpuRenderMs", -1.0f);
          if (ms >= 0.0f) printf("      [presupuesto] cpuRenderMs medido=%.2f tope=%.2f (informativo en PC; los ms se gatean en dispositivo)\n",
                                 msRender / n, ms); }
        delete root;
        if (!faults.empty()) { err = "budget EXCEDIDO: " + faults; return false; }
        printf("      [presupuesto] dentro del presupuesto\n");
        return true;
    }
    // ---- bench <frames> : renderiza la escena N frames al backbuffer (la ventana del modo
    //      script existe, solo que nunca entra al main loop) y reporta ms/frame PROMEDIO +
    //      desglose: draw calls de triangulos, indices (~verts transformados), mallas
    //      dibujadas, binds REALES de textura y el corte del Culling (visibles/total).
    //      Mira por la CAMARA ACTIVA (= la vista del juego) si la escena tiene una.
    //      vsync OFF durante la medicion (sino el swap clava todo a 60fps y no se ve el
    //      costo real) y glFinish por frame (drena la GPU: mide CPU+GPU de verdad).
    //      Dos numeros: 'escena' = SOLO el viewport 3D (lo que pesa el juego) y 'editor' =
    //      el frame entero de la UI (paneles/outliner/timeline encima). ----
    if (cmd == "bench") {
        int n = 60; ss >> n; if (n < 1) n = 1;
        std::string opt; ss >> opt;
        // 'noswap': no presenta el frame -> glFinish mide SOLO el trabajo de GPU (sin el
        // bloqueo del compositor esperando el vblank del present anterior). Compara con la
        // pasada normal para separar "GPU ocupada" de "esperando la pantalla".
        const bool withSwap = (opt != "noswap");
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "bench: no hay layout de viewports"; return false; }
        // primer render del layout: puebla Viewport3DActive (UpdateViewOrbit lo setea) y
        // ejercita las cargas diferidas (texturas pendientes) fuera de la medicion
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "bench: no hay viewport 3D en el layout"; return false; }
        bool camPrev = vp->ViewFromCameraActive;
        if (CameraActive) vp->ViewFromCameraActive = true; // la vista DEL JUEGO
        SDL_GL_SetSwapInterval(0);
        for (int i = 0; i < 5; i++) { vp->Render(); gfx::Finish(); } // warmup (VBOs/caches)
        // ---- pasada 1: SOLO la escena 3D (el costo del juego) ----
        double msScene = 0.0, msCpu = 0.0, msEnd = 0.0, msScn = 0.0;
        long dc = 0, dcv = 0, idx = 0, binds = 0, meshes = 0, cullVis = 0, cullTot = 0;
        long stCh = 0, upB = 0, trO = 0, trB = 0, catP = 0, catU = 0;
        for (int i = 0; i < n; i++) {
            gfx::StatsReset(); g_cullChildrenTotal = 0; g_cullVisibleChildren = 0;
            g_prof.scene = 0.0; // desglose: cuanto de la CPU es el traversal de la escena
            double t0 = W3dNowMs();
            vp->Render();
            double t1 = W3dNowMs();
            gfx::Finish();
            double t2 = W3dNowMs();
            msScene += t2 - t0; msCpu += t1 - t0; msEnd += t2 - t1; msScn += g_prof.scene;
            dc += gfx::g_statDrawTris; dcv += gfx::g_statDrawVBO; idx += gfx::g_statIndices;
            binds += gfx::g_statTexBinds; meshes += gfx::g_statMeshes;
            stCh += gfx::g_statStateChanges; upB += gfx::g_statUploadBytes;
            trO += gfx::g_opaqueStatTris; trB += gfx::g_statTrisBlend;
            catP += gfx::g_statDcCat[gfx::StatCatParticles]; catU += gfx::g_statDcCat[gfx::StatCatUI];
            cullVis += g_cullVisibleChildren; cullTot += g_cullChildrenTotal;
            if (withSwap && LayoutSwapBuffers) LayoutSwapBuffers();
        }
        // ---- pasada 2: el frame ENTERO del editor (todos los paneles + la UI) ----
        double msEditor = 0.0;
        for (int i = 0; i < n; i++) {
            double t0 = W3dNowMs();
            rootViewport->Render();
            gfx::Finish();
            msEditor += W3dNowMs() - t0;
            if (withSwap && LayoutSwapBuffers) LayoutSwapBuffers();
        }
        SDL_GL_SetSwapInterval(1); // restaurar vsync (como arranca la app)
        vp->ViewFromCameraActive = camPrev;
        printf("      [bench] %d frames | escena: %.2f ms/frame (%.0f fps) | editor entero: %.2f ms/frame (%.0f fps)\n",
               n, msScene / n, (msScene > 0.0) ? 1000.0 * n / msScene : 0.0,
               msEditor / n, (msEditor > 0.0) ? 1000.0 * n / msEditor : 0.0);
        printf("      [bench] desglose escena: cpu=%.2f ms (traversal=%.2f) + glFinish(gpu)=%.2f ms\n",
               msCpu / n, msScn / n, msEnd / n);
        printf("      [bench] por frame: drawcalls=%ld (vbo=%ld) indices=%ld mallas=%ld texbinds=%ld | culling: %ld/%ld hijos visibles\n",
               dc / n, dcv / n, idx / n, meshes / n, binds / n, cullVis / n, cullTot / n);
        printf("      [bench] presupuesto/frame: stateChanges=%ld bytesSubidos=%ld trisOpacos=%ld trisBlend=%ld | dc particulas=%ld ui=%ld\n",
               stCh / n, upB / n, trO / n, trB / n, catP / n, catU / n);
        return true;
    }
    // ---- heap [etiqueta] : la memoria del heap EN USO ahora (malloc de glibc: lo pedido y no liberado, mas los bloques
    //      grandes que van por mmap). Para ver cuanto queda tomado despues de entrar y salir de un modo, de abrir un
    //      proyecto o de cerrar un panel. Fuera de glibc no imprime nada. ----
    if (cmd == "heap") {
        std::string label; std::getline(ss, label);
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
        struct mallinfo2 mi = mallinfo2();
        printf("      [heap]%s en uso: %.2f MB (arena %.2f MB + mmap %.2f MB)\n", label.c_str(),
               (double)(mi.uordblks + mi.hblkhd) / 1048576.0, (double)mi.uordblks / 1048576.0, (double)mi.hblkhd / 1048576.0);
        // con el perfilador de heap cargado (LD_PRELOAD=tools/perfil/heap.so): QUIEN tiene tomada esa memoria
        { void (*dump)(const char*) = (void (*)(const char*))dlsym(RTLD_DEFAULT, "w3d_heapdump"); if (dump) dump(label.c_str()); }
#endif
        return true;
    }
    // ---- benchui <frames> [tipo] : el cuadro ENTERO del layout, sin escena obligatoria (los paneles de
    //      propiedades, outliner, timeline...). Con 'tipo' (1=3D 2=outliner 3=propiedades 5=timeline...)
    //      maximiza ese viewport antes (y lo restaura al final): es lo que se ve en un telefono. Imprime la
    //      CPU por cuadro (sin glFinish), las llamadas de dibujo y en cuantos cuadros el dibujo dejo pedido
    //      OTRO cuadro (g_redraw): si son todos, el panel no deja dormir al editor. ----
    if (cmd == "benchui") {
        int n = 60, kind = 0; ss >> n >> kind; if (n < 1) n = 1;
        namespace gfx = w3dEngine;
        if (!rootViewport) { err = "benchui: no hay layout de viewports"; return false; }
        bool maxed = false;
        if (kind > 0 && !LayoutIsMaximized()) {
            struct VK { static ViewportBase* Find(ViewportBase* v, int k) { if (!v) return NULL; if (v->isLeaf()) return v->ViewportKind() == k ? v : NULL;
                            ViewportBase* a = Find(((ViewportColumn*)v)->childA, k); return a ? a : Find(((ViewportColumn*)v)->childB, k); } };
            ViewportBase* v = VK::Find(rootViewport, kind);
            if (!v) { err = "benchui: no hay un viewport de ese tipo"; return false; }
            viewPortActive = v;
            LayoutMaximize(); maxed = true;
        }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        SDL_GL_SetSwapInterval(0);
        for (int i = 0; i < 5; i++) { rootViewport->Render(); gfx::Finish(); }
        double msCpu = 0.0, msAll = 0.0; long dc = 0, st = 0; int asked = 0;
        for (int i = 0; i < n; i++) {
            gfx::StatsReset(); g_redraw = false;
            const double t0 = W3dNowMs();
            rootViewport->Render();
            const double t1 = W3dNowMs();
            gfx::Finish();
            msCpu += t1 - t0; msAll += W3dNowMs() - t0;
            dc += gfx::g_statDrawTris; st += gfx::g_statStateChanges;
            if (g_redraw) asked++;
            if (LayoutSwapBuffers) LayoutSwapBuffers();
        }
        SDL_GL_SetSwapInterval(1);
        if (maxed) LayoutMaximize();
        printf("      [benchui] %d cuadros | cpu=%.3f ms/cuadro | con glFinish=%.3f ms | drawcalls=%ld stateChanges=%ld | pidieron otro cuadro: %d/%d\n",
               n, msCpu / n, msAll / n, dc / n, st / n, asked, n);
        return true;
    }
    // ---- benchgame <frames> [noswap] : como bench pero JUGANDO: arranca el modo juego
    //      (--juego: sim + scripts lua + fisica + snapshot de rewind) y mide el frame
    //      COMPLETO con su desglose: sim (lua+fisica+snapshot), anims (esqueletos/
    //      materiales/uv) y render. Al final PARA el juego y restaura la escena. ----
    // ---- cullcameras [frames] : corre la cinematica registrando QUE mallas ven las camaras (pasan el
    //      autocull y se dibujan) en algun frame, y BORRA las mallas que NUNCA se ven (exterior, fondos
    //      tapados). Deja la escena lista para guardar un .w3d "interior real". Solo toca mallas (no
    //      camaras/luces/emisores). Pensado para preparar demos de juego en PC. ----
    if (cmd == "cullcameras") {
        int n = 1600; ss >> n; if (n < 1) n = 1;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "cullcameras: no hay layout"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render();
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "cullcameras: no hay viewport 3D"; return false; }
        bool camPrev = vp->ViewFromCameraActive;
        if (CameraActive) vp->ViewFromCameraActive = true;
        ActiveAnimKind = 2; AnimIsGame = true; StartFrame = 1; PlayAnimation = true;
        extern void SimTickPlay(float); extern void SimStop(); extern void ApplyAnimationObjects();
        extern bool g_meshAutocull; const bool cullPrev = g_meshAutocull; g_meshAutocull = true;
        extern bool g_cullRecord; extern void W3dCullViewClear(); extern bool W3dCullViewHas(const char*); extern int W3dCullViewCount();
        // MUTE: con el audio mudo, sound() devuelve nil -> los scripts de demo (frameskip: t=soundPosition)
        // caen a t=t+dt y la cinematica AVANZA por ticks (headless no corre en tiempo real). dt=1/30 = el reloj
        // de la cinematica (30 fps), asi 'frames' ticks recorren toda la escena y sus cortes de camara.
        const bool mutePrev = w3dEngine::ConfigMute(); w3dEngine::ConfigSetMute(true);
        const float dt = 1.0f / 30.0f;
        for (int i = 0; i < 5; i++) {   // warmup: start() de los scripts + primera pose
            SimTickPlay(dt); UpdateAnimations(dt); W3dParticlesTick(dt);
            { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            ApplyAnimationObjects(); vp->Render();
        }
        W3dCullViewClear(); g_cullRecord = true;
        for (int i = 0; i < n; i++) {
            SimTickPlay(dt); UpdateAnimations(dt); UpdateAnimatedMaterials(dt); UpdateUVAnims(dt); UpdateFlipbooks(dt);
            W3dParticlesTick(dt); { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            ApplyAnimationObjects(); vp->Render();
        }
        g_cullRecord = false;
        PlayAnimation = false; SimStop(); vp->ViewFromCameraActive = camPrev; g_meshAutocull = cullPrev;
        w3dEngine::ConfigSetMute(mutePrev);
        const int views = W3dCullViewCount();
        // recolectar las mallas NUNCA vistas (type mesh) y borrarlas del arbol
        std::vector<Mesh*> aDelete;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::mesh && !W3dCullViewHas(o->name.c_str())) aDelete.push_back((Mesh*)o);
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        extern void W3dFreeSubtree(Object*);
        int deleted = 0;
        for (size_t i = 0; i < aDelete.size(); i++) {
            Object* o = aDelete[i]; Object* parent = o->Parent ? o->Parent : SceneCollection;
            for (size_t k = 0; k < parent->Childrens.size(); k++) if (parent->Childrens[k] == o) { parent->Childrens.erase(parent->Childrens.begin() + k); break; }
            if (ActiveObj == o) ActiveObj = NULL;
            W3dFreeSubtree(o); deleted++;
        }
        DeselectAll(); ObjSelects.clear();
        printf("      [cullcamaras] %d frames | mallas vistas por las camaras=%d | borradas (nunca vistas)=%d\n", n, views, deleted);
        return true;
    }
    if (cmd == "benchgame") {
        int n = 300; ss >> n; if (n < 1) n = 1;
        // tokens opcionales en cualquier orden: 'noswap' (no presenta el frame) y
        // 'key:<nombre>' (mantiene esa tecla APRETADA durante el bench -> el juego CORRE:
        // avanza por el nivel, se cargan trozos nuevos, los enemigos animan = peor caso real)
        // 'escena': el Play del TIMELINE de la escena (no el juego): avanza un frame por cuadro (las tiras de los
        // esqueletos, las curvas, las luces) y al final informa el trazado de rayos
        bool withSwap = true, sceneObj = false; std::string keyHold;
        { std::string opt; while (ss >> opt) {
              if (opt == "noswap") withSwap = false;
              else if (opt == "scene") sceneObj = true;
              else if (opt.compare(0, 4, "key:") == 0) keyHold = opt.substr(4); } }
        namespace gfx = w3dEngine;
        extern Viewport3D* Viewport3DActive;
        if (!rootViewport) { err = "benchgame: no hay layout de viewports"; return false; }
        { extern void LoadPendingTextures(); LoadPendingTextures(); }
        rootViewport->Render(); // puebla Viewport3DActive
        Viewport3D* vp = Viewport3DActive;
        if (!vp) { err = "benchgame: no hay viewport 3D en el layout"; return false; }
        bool camPrev = vp->ViewFromCameraActive;
        if (CameraActive) vp->ViewFromCameraActive = true; // la vista DEL JUEGO
        // modo juego + play (lo mismo que arrancar con --juego)
        if (sceneObj) { ActiveAnimKind = 0; AnimIsGame = false; PlayAnimation = true; AnimPlayDir = 1; }
        else { ActiveAnimKind = 2; AnimIsGame = true; StartFrame = 1; PlayAnimation = true; }
        extern void SimTickPlay(float); extern void SimStop(); extern void ApplyAnimationObjects();
        SDL_GL_SetSwapInterval(0);
        if (!keyHold.empty()) W3dScriptKey(keyHold.c_str(), true); // jugar de verdad
        const float dt = 1.0f / 60.0f;
        for (int i = 0; i < 5; i++) { // warmup (start() de los scripts + VBOs/caches)
            SimTickPlay(dt); UpdateAnimations(dt); UpdateAnimatedMaterials(dt); UpdateUVAnims(dt); UpdateFlipbooks(dt);
            W3dParticlesTick(dt);   // el mismo tick del main loop (emisores del juego)
            { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            ApplyAnimationObjects(); vp->Render(); gfx::Finish();
            if (withSwap && LayoutSwapBuffers) LayoutSwapBuffers();
        }
        double msSim = 0.0, msAnim = 0.0, msRender = 0.0, msEnd = 0.0;
        long dc = 0, dcv = 0, idx = 0, binds = 0, meshes = 0, cullVis = 0, cullTot = 0;
        long stCh = 0, upB = 0, trO = 0, trB = 0, catP = 0, catU = 0;
        // DIAGNOSTICO skinning (mismo contador que el log del N95): instalar un reloj ms y leer
        // g_skinPerf* para ver si el incremental corta o cae al camino COMPLETO en modo juego.
        extern unsigned int (*g_skinClockMs)(); extern int g_skinPerfMs, g_skinPerfSkins, g_completeSkinPerf;
        struct ClockPC { static unsigned int Ms(){ return (unsigned int)W3dNowMs(); } };
        g_skinClockMs = ClockPC::Ms; g_skinPerfMs = 0; g_skinPerfSkins = 0; g_completeSkinPerf = 0;
        { extern double g_routinesMs, g_uiMs; g_routinesMs = g_uiMs = 0.0; double d[SIM_PERF_N]; SimPerfBreakdown(d, true); }
        for (int i = 0; i < n; i++) {
            gfx::StatsReset(); g_cullChildrenTotal = 0; g_cullVisibleChildren = 0;
            double t0 = W3dNowMs();
            SimTickPlay(dt);                       // scripts lua + fisica + snapshot de rewind
            double t1 = W3dNowMs();
            UpdateAnimations(dt);                  // vertex/skel anims (skinning va en el render)
            UpdateAnimatedMaterials(dt);
            UpdateUVAnims(dt);
            UpdateFlipbooks(dt);                  // flipbooks unificados (junto a UpdateUVAnims)
            W3dParticlesTick(dt);                 // emisores de particulas (como el main loop)
            { extern void W3dVisZonesTick(); W3dVisZonesTick(); }
            if (sceneObj && CurrentFrame < EndFrame) CurrentFrame++;
            ApplyAnimationObjects();             // keyframes de transform
            double t2 = W3dNowMs();
            vp->Render();
            double t3 = W3dNowMs();
            gfx::Finish();
            double t4 = W3dNowMs();
            msSim += t1 - t0; msAnim += t2 - t1; msRender += t3 - t2; msEnd += t4 - t3;
            dc += gfx::g_statDrawTris; dcv += gfx::g_statDrawVBO; idx += gfx::g_statIndices;
            binds += gfx::g_statTexBinds; meshes += gfx::g_statMeshes;
            stCh += gfx::g_statStateChanges; upB += gfx::g_statUploadBytes;
            trO += gfx::g_opaqueStatTris; trB += gfx::g_statTrisBlend;
            catP += gfx::g_statDcCat[gfx::StatCatParticles]; catU += gfx::g_statDcCat[gfx::StatCatUI];
            cullVis += g_cullVisibleChildren; cullTot += g_cullChildrenTotal;
            if (withSwap && LayoutSwapBuffers) LayoutSwapBuffers();
        }
        if (!keyHold.empty()) W3dScriptKey(keyHold.c_str(), false);
        PlayAnimation = false; SimStop(); // parar el juego y RESTAURAR la escena del editor
        SDL_GL_SetSwapInterval(1);
        vp->ViewFromCameraActive = camPrev;
        double msTot = msSim + msAnim + msRender + msEnd;
        printf("      [benchjuego] %d frames | total: %.2f ms/frame (%.0f fps)\n",
               n, msTot / n, (msTot > 0.0) ? 1000.0 * n / msTot : 0.0);
        if (g_rt.on) printf("      [benchjuego] trazado: %.1f imagenes terminadas/s, %.0f Mrayos/s (frame %d)\n",
                            RTImagesPerSecond(), RTRaysPerSecond() / 1e6, CurrentFrame);
        printf("      [benchjuego] desglose: sim=%.2f anims=%.2f render(cpu)=%.2f glFinish(gpu)=%.2f ms\n",
               msSim / n, msAnim / n, msRender / n, msEnd / n);
        { extern double g_routinesMs, g_uiMs;
          printf("      [benchjuego] render por frame: rutinas=%.3f hud=%.3f ms\n", g_routinesMs / n, g_uiMs / n);
          g_routinesMs = g_uiMs = 0.0; }
        { double d[SIM_PERF_N]; const int nt = SimPerfBreakdown(d, true); const double k = nt > 0 ? 1.0 / nt : 0.0;
          printf("      [benchjuego] logica por tick: fisica=%.3f hitbox=%.3f lua=%.3f anim=%.3f streaming=%.3f ms (%d ticks)\n",
                 d[SIM_PERF_PHYSICS] * k, d[SIM_PERF_HITBOX] * k, d[SIM_PERF_LUA] * k, d[SIM_PERF_ANIM] * k, d[SIM_PERF_STREAM] * k, nt); }
        printf("      [benchjuego] por frame: drawcalls=%ld (vbo=%ld) indices=%ld mallas=%ld texbinds=%ld | culling: %ld/%ld hijos visibles\n",
               dc / n, dcv / n, idx / n, meshes / n, binds / n, cullVis / n, cullTot / n);
        printf("      [benchjuego] presupuesto/frame: stateChanges=%ld bytesSubidos=%ld trisOpacos=%ld trisBlend=%ld | dc particulas=%ld ui=%ld\n",
               stCh / n, upB / n, trO / n, trB / n, catP / n, catU / n);
        printf("      [benchjuego] skinning: %.2f ms/frame | recalc=%.1f/frame completos=%.1f/frame (si completos~=recalc el incremental NO corta)\n",
               (double)g_skinPerfMs / n, (double)g_skinPerfSkins / n, (double)g_completeSkinPerf / n);
        g_skinClockMs = 0;
        return true;
    }
    // ---- RUTINAS (objetos avanzados: listas de pasos del render) ----
    //  rutina <nombre> [padre]                     crea una rutina vacia (al final del padre, o de la escena)
    //  rutinapaso <rutina> <tipo> [k=v ...]        agrega un paso a la lista que se edita:
    //                                              n0..n4=numero|@memoria[i]  ref=nombre  on=0|1  entero=N  modo=N
    //  rutinalista <rutina> <modo>                 la lista que se edita (defecto solido material render alambre zbuffer)
    //  rutinausar <rutina> <modo> <lista>          que lista usa ese modo (la de un modo, o "defecto")
    //  rutinainfo <rutina>                         los pasos de cada lista, si es valida y el motivo
    //  memoria <nombre> <i> <valor>                escribe una memoria (lo mismo que setMemory de lua)
    if (cmd == "routine" || cmd == "routinestep" || cmd == "routinelist" || cmd == "routineuse" || cmd == "routineinfo" || cmd == "routinesel" ||
        cmd == "routineset" || cmd == "routinerepeat") {
        std::string name; ss >> name;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (cmd == "routine") {
            std::string parent; ss >> parent;
            Object* p  = parent.empty() ? NULL : FindObjectByName(SceneCollection, parent);
            Routine* r = new Routine(p, name);
            printf("      [rutina] creada '%s' en '%s'\n", r->name.c_str(), r->Parent ? r->Parent->name.c_str() : "?");
            return true;
        }
        if (!o || o->getType() != ObjectType::routine) { printf("      [rutina] no hay una rutina '%s'\n", name.c_str()); return false; }
        Routine* r = (Routine*)o;
        static const char* modes[] = { "default", "solid", "material", "render", "wire", "zbuffer" };
        if (cmd == "routinesel") { int i = 0; ss >> i; r->activeStep = i; return true; }   // el paso elegido (0..)
        // rutinarepetir <rutina> <n> : el BUCLE de rutina (la lista corre n veces)
        if (cmd == "routinerepeat") { int n = 1; ss >> n; r->repeat = (float)n; g_w3dRoutinesGen++; return true; }
        // routineset <rutina> <i> on 0|1 | mode N | n v1 v2...   un campo del paso i (0..) de la lista que se edita (como
        // setStep). mode: la opcion del paso (Clear color: 0 Auto, 1 el color propio)
        if (cmd == "routineset") {
            int i = 0; std::string field; ss >> i >> field;
            std::vector<W3dStep>& L = r->lists[r->editedList];
            if (i < 0 || i >= (int)L.size()) { err = "routineset: no hay ese paso"; return false; }
            if (field == "on") { int v = 1; ss >> v; L[(size_t)i].on = (v != 0); }
            else if (field == "mode") { int v = 0; ss >> v; L[(size_t)i].mode = v; }
            else { float v; int k = 0; while (k < 5 && (ss >> v)) { L[(size_t)i].n[k].v = v; L[(size_t)i].n[k].ref.clear(); k++; } }
            g_w3dRoutinesGen++;
            return true;
        }
        if (cmd == "routinelist" || cmd == "routineuse") {
            std::string m, l; ss >> m >> l;
            int im = -1, il = -1;
            for (int k = 0; k < Routine::ModeN; k++) { if (m == modes[k]) im = k; if (l == modes[k]) il = k; }
            if (im < 0) { printf("      [rutina] modo desconocido '%s'\n", m.c_str()); return false; }
            if (cmd == "routinelist") r->editedList = im;
            else r->use[im] = (signed char)(il <= 0 ? -1 : il);
            r->dirty = true;
            return true;
        }
        if (cmd == "routinestep") {
            std::string type; ss >> type;
            const int t = W3dStepFromName(type);
            if (t < 0) { printf("      [rutina] paso desconocido '%s'\n", type.c_str()); return false; }
            W3dStep p = W3dNewStep(t);
            std::string kv;
            while (ss >> kv) {
                size_t eq = kv.find('=');
                if (eq == std::string::npos) continue;
                std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
                if (k == "ref") p.ref = v;
                else if (k == "on") p.on = (v != "0");
                else if (k == "integer") p.integer = atoi(v.c_str());
                else if (k == "mode") p.mode = atoi(v.c_str());
                else if (k == "sub" || k == "range") p.sub = atoi(v.c_str());
                else if (k == "ref2") p.ref2 = v;
                else if (k == "constructor") r->constructor = (v != "0");
                else if (k.size() == 2 && k[0] == 'n' && k[1] >= '0' && k[1] <= '4') {
                    W3dNum& n = p.n[k[1] - '0'];
                    if (!v.empty() && v[0] == '@') n.ref = v; else { n.v = (float)atof(v.c_str()); n.ref.clear(); }
                }
            }
            r->lists[r->editedList].push_back(p);
            r->dirty = true;
            return true;
        }
        // rutinainfo: lo del ULTIMO CUADRO dibujado (la validacion depende de como estaban los arrays en ese punto del
        // cuadro) y una validacion ahora mismo (con el estado de afuera del dibujo)
        printf("      [rutina] '%s' ultimo cuadro: ejecutada=%d invalida=%d%s%s\n", r->name.c_str(), r->run ? 1 : 0,
               r->invalid ? 1 : 0, r->invalid ? " reason=" : "", r->invalid ? r->reason.c_str() : "");
        extern bool W3dRoutineValidate(Routine*);
        const bool ok = W3dRoutineValidate(r);
        printf("      [rutina] '%s' valida=%s%s%s\n", r->name.c_str(), ok ? "si" : "NO", ok ? "" : " reason=", ok ? "" : r->reason.c_str());
        for (int m = 0; m < Routine::ModeN; m++) {
            if (m > 0 && r->lists[m].empty() && r->use[m] < 0) continue;
            printf("      [rutina]   lista %s (usa %s): %d pasos\n", modes[m], r->use[m] < 0 ? "default" : modes[(int)r->use[m]], (int)r->lists[m].size());
            for (size_t i = 0; i < r->lists[m].size(); i++) {
                const W3dStep& p = r->lists[m][i];
                std::string nums;
                for (int k = 0; k < W3dStepNumbers(p); k++) {
                    char b[96];
                    if (!p.n[k].ref.empty()) snprintf(b, sizeof b, " %s=%s(%g)", W3dStepNumberName(p, k), p.n[k].ref.c_str(), p.n[k].Value());
                    else snprintf(b, sizeof b, " %s=%g", W3dStepNumberName(p, k), p.n[k].v);
                    nums += b;
                }
                printf("      [rutina]     %d. %s%s%s%s%s on=%d entero=%d modo=%d sub=%d\n", (int)i + 1, W3dStepName(p.type),
                       p.ref.empty() ? "" : " ref=", p.ref.c_str(), p.ref.empty() || p.ptr || W3dStepRef(p.type) == RefFunction ? "" : "(NO RESUELTA)", nums.c_str(), p.on ? 1 : 0, p.integer, p.mode, p.sub);
            }
        }
        return true;
    }
    // ---- routinemenu <cual> [fila] : abre un desplegable de la tarjeta Routine (0 Add, 1 referencia, 2 opcion, 3 luz,
    //      4 Render mode), lista sus filas y, con 'fila', pasa el mouse por ella (abre su submenu) ----
    if (cmd == "routinemenu") {   // [x]: el menu pegado a esa x (-1 = contra el borde derecho), para probar los submenus
        int which = 0, row = -1, xm = -9999, wm = 0; ss >> which >> row >> xm >> wm;   // [ancho]: pantalla simulada
        const int wReal = MenuScreenW;
        if (wm > 0) MenuScreenW = wm;
        extern void PropsRoutineOpenMenu(int);
        PropsRoutineOpenMenu(which);
        PopupMenu* m = OpenMenu;
        if (!m || !m->open) { MenuScreenW = wReal; printf("      [rutinamenu] no abrio\n"); return false; }
        if (xm != -9999) {
            m->x = xm < 0 ? MenuScreenW - m->width : xm;
            if (m->openSubmenu) { m->openSubmenu->Close(); m->openSubmenu = NULL; m->selectIndex = -1; }
        }
        for (size_t i = 0; i < m->items.size(); i++)
            printf("      [rutinamenu] %d. %s%s icono=%d\n", (int)i, m->items[i]->text.c_str(), m->items[i]->submenu ? " >" : "", m->items[i]->icon);
        if (row >= 0 && row < (int)m->items.size()) {
            int oy = m->title.empty() ? 0 : (RowHeightGS + gapGS);
            m->MouseMove(m->x + m->width / 2, m->y + borderGS + oy + row * (RowHeightGS + gapGS) + 1);
            PopupMenu* s = m->openSubmenu;
            if (s) for (size_t i = 0; i < s->items.size(); i++)
                printf("      [rutinamenu]    %s icono=%d\n", s->items[i]->text.c_str(), s->items[i]->icon);
            // donde quedaron (el submenu no tiene que tapar al menu entero: queda una columna para pasar el mouse)
            printf("      [rutinamenu] menu x=%d..%d  submenu x=%d..%d  pantalla=%d\n", m->x, m->x + m->width,
                   s ? s->x : -1, s ? s->x + s->width : -1, MenuScreenW);
            // (un nivel mas: el submenu del submenu, si su primera fila tiene)
            if (s && !s->items.empty() && s->items[0]->submenu) {
                int oy2 = s->title.empty() ? 0 : (RowHeightGS + gapGS);
                s->MouseMove(s->x + s->width / 2, s->y + borderGS + oy2 + 1);
                PopupMenu* s2 = s->openSubmenu;
                printf("      [rutinamenu] nivel 3: submenu x=%d..%d  sub-submenu x=%d..%d\n", s->x, s->x + s->width,
                       s2 ? s2->x : -1, s2 ? s2->x + s2->width : -1);
            }
        }
        MenuScreenW = wReal;
        return true;
    }
    // ---- panelmouse down|move|up <x> <y> : el MOUSE (boton izquierdo) sobre el panel de propiedades que esta en
    //      (x, y), como lo manda el loop del editor: el click, el arrastre y el soltar (prueba los arrastres de las
    //      listas). paneltecla <tecla> : una tecla a ese panel (x, g, delete, up, down, return, escape o un caracter) ----
    if (cmd == "panelmouse" || cmd == "panelkey") {
        static int lastX = 0, lastY = 0;
        extern bool leftMouseDown;
        if (cmd == "panelkey") {
            std::string t; ss >> t;
            int k = t.size() == 1 ? (int)t[0] : t == "delete" ? (int)W3dK_DELETE : t == "up" ? (int)W3dK_UP : t == "down" ? (int)W3dK_DOWN :
                    t == "return" ? (int)W3dK_RETURN : t == "escape" ? (int)W3dK_ESCAPE : 0;
            if (!PropsActive || !k) { err = "panelkey: sin panel activo o tecla desconocida"; return false; }
            PropsActive->event_key_down(k, false);
            if (rootViewport) rootViewport->Render();
            return true;
        }
        std::string q; int mx = 0, my = 0; ss >> q >> mx >> my;
        if (!rootViewport) { err = "panelmouse: sin layout"; return false; }
        rootViewport->Render();
        ViewportBase* v = FindViewportUnderMouse(rootViewport, mx, my);
        if (!v || v->ViewportKind() != 3) { err = "panelmouse: no hay un panel de propiedades ahi"; return false; }
        Properties* pr = (Properties*)v;
        if (q == "down") { leftMouseDown = true; pr->ClickIn(mx, my); }
        else if (q == "move") { dx = mx - lastX; dy = my - lastY; pr->event_mouse_motion(mx, my); }
        else if (q == "up") { leftMouseDown = false; pr->mouse_button_up(W3dMB_IZQ); }
        else { err = "panelmouse: down|move|up"; return false; }
        lastX = mx; lastY = my;
        rootViewport->Render();
        return true;
    }
    // ---- gamepure : el modo SOLO JUEGO del editor (VERDE+0): entra / pasa a cover / sale (como la tecla) e imprime
    //      el estado del constructor de las rutinas ----
    if (cmd == "gamepure") {
        extern void LayoutPureGameToggle();
        extern int g_pureGame;
        LayoutPureGameToggle();
        printf("      [juegopuro] modo=%d soloJuego=%d generacion=%u constructor=%d\n", g_pureGame, g_w3dOnlyGame ? 1 : 0,
               g_w3dConstructorGen, W3dHasConstructor() ? 1 : 0);
        return true;
    }
    // ---- meshesinfo <archivo.json> : las MALLAS 3D del proyecto para quien arma rutinas desde afuera (el conversor de
    //      Daytona): por malla su carpeta, vertices, que arrays trae, su caja y sus PARTES (material, rango en el index
    //      buffer, triangulos e indices como TIRA de triangulos). Carga cada una (y la suelta) ----
    if (cmd == "meshesinfo") {
        std::string path; ss >> path;
        FILE* f = fopen(path.c_str(), "wb");
        if (!f) { err = "meshesinfo: no se puede escribir " + path; return false; }
        const std::vector<MeshResource*>& reg = W3dMeshesRegistry();
        fprintf(f, "{\"meshes\": [\n");
        int n = 0;
        for (size_t i = 0; i < reg.size(); i++) {
            MeshResource* r = reg[i];
            if (!r || r->deleted) continue;
            const bool ok = W3dMeshResourceRetain(r);
            // (una malla solo en GPU se relee: las tiras se arman de sus indices; la proxima corrida la vuelve a soltar)
            if (ok && r->onlyGPU) W3dMeshResourceEnsureRAM(r);
            float mn[3] = { 0, 0, 0 }, mx[3] = { 0, 0, 0 };
            if (ok) W3dMeshPartBox(r, -1, mn, mx);
            fprintf(f, "%s  {\"name\": \"%s\", \"folder\": \"%s\", \"verts\": %d, \"normals\": %d, \"uv\": %d, "
                       "\"colors\": %d, \"box\": [%g, %g, %g, %g, %g, %g], \"parts\": [",
                    n ? ",\n" : "", r->name.c_str(), r->folder.c_str(), r->vertexSize, W3dMeshResourceHasArray(r, W3DMD_NOR) ? 1 : 0,
                    W3dMeshResourceHasArray(r, W3DMD_UV) ? 1 : 0, W3dMeshResourceHasArray(r, W3DMD_COL) ? 1 : 0,
                    mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
            for (size_t k = 0; ok && k < r->parts.size(); k++) {
                const W3dMeshBinPart& pa = r->parts[k];
                float a[3], b[3];
                W3dMeshPartBox(r, (int)k, a, b);
                fprintf(f, "%s{\"name\": \"%s\", \"material\": \"%s\", \"start\": %d, \"count\": %d, \"strip\": %d, "
                           "\"box\": [%g, %g, %g, %g, %g, %g]}",
                        k ? ", " : "", pa.name.c_str(), pa.material.c_str(), pa.start, pa.count,
                        W3dMeshFlowIndices(r, (int)k, RPrimStripTriangles), a[0], a[1], a[2], b[0], b[1], b[2]);
            }
            fprintf(f, "]}");
            if (ok) W3dMeshResourceRelease(r);
            n++;
        }
        fprintf(f, "\n]}\n");
        fclose(f);
        printf("      [mallasinfo] %d mallas -> %s\n", n, path.c_str());
        return true;
    }
    // ---- routineprofile on|off|ver : el PERFIL de las rutinas: por tipo de paso, cuantas veces corrio y cuantas llamadas
    //      GL hizo (draws + binds + estados + otras) desde el 'on' ----
    if (cmd == "routineprofile") {
        std::string q; ss >> q;
        if (q == "on") { for (int t = 0; t < StepN; t++) { g_routineProfileTimes[t] = 0; g_routineProfileGL[t] = 0; } g_routineProfile = true; return true; }
        if (q == "off") { g_routineProfile = false; return true; }
        // rutinaperfil es <paso> <veces> : ASSERTEA cuantas veces corrio ese tipo de paso desde el 'on'
        if (q == "es") {
            std::string pn; long v = -1; ss >> pn >> v;
            const int t = W3dStepFromName(pn);
            if (t < 0) { err = "routineprofile es: paso desconocido '" + pn + "'"; return false; }
            printf("      [rutinaperfil] %s veces=%ld\n", pn.c_str(), g_routineProfileTimes[t]);
            if (g_routineProfileTimes[t] != v) { err = "routineprofile es: '" + pn + "' corrio " + std::to_string(g_routineProfileTimes[t]) + " veces"; return false; }
            return true;
        }
        long tv = 0, tg = 0;
        for (int t = 0; t < StepN; t++) {
            if (!g_routineProfileTimes[t]) continue;
            printf("      [rutinaperfil] %-16s veces=%7ld gl=%7ld\n", W3dStepName(t), g_routineProfileTimes[t], g_routineProfileGL[t]);
            tv += g_routineProfileTimes[t]; tg += g_routineProfileGL[t];
        }
        printf("      [rutinaperfil] TOTAL veces=%ld gl=%ld\n", tv, tg);
        return true;
    }
    if (cmd == "memory") {
        std::string name; int i = 0; float v = 0; ss >> name >> i >> v;
        if (i < 0 || i >= W3D_MEMORY_SIZE) return false;
        W3dMemory(name)[i] = v;
        return true;
    }
    // ---- memories <nombre> <i> <valor> [tol] : ASSERTEA una memoria (lo que escribio una rutina, un Culling o lua) ----
    if (cmd == "memories") {
        std::string name; int i = 0; float v = 0, tol = 1e-4f; ss >> name >> i >> v; ss >> tol;
        if (i < 0 || i >= W3D_MEMORY_SIZE) { err = "memories: indice fuera de rango"; return false; }
        const float real = W3dMemory(name)[i];
        if (fabsf(real - v) > tol) {
            char b[160]; snprintf(b, sizeof(b), "memories: @%s[%d] = %g, se esperaba %g", name.c_str(), i, real, v);
            err = b; return false;
        }
        printf("      [memoriaes] @%s[%d] = %g OK\n", name.c_str(), i, real);
        return true;
    }
    // ---- cullmemory <culling> <nombre> : el PVS por hijo del Culling (metodo bsp) a las memorias <nombre>0, <nombre>1... ----
    if (cmd == "cullmemory") {
        std::string name, mem; ss >> name >> mem;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::culling) { err = "cullmemory: no hay un Culling '" + name + "'"; return false; }
        ((Culling*)o)->visibleMemory = mem;
        g_redraw = true;
        return true;
    }
    // ---- skinbench <frames> : mide el costo de SkinMesh (forzando recompute cada frame) sobre la 1er malla skinneada. ----
    // ---- lodinfo : lista los objetos LOD (umbrales + hijo elegido con la vista actual) y
    //      Culling (onlyCameraActive + hijos) de la escena -> verificar carga/roundtrip v4. ----
    if (cmd == "lodinfo") {
        std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
        int nl = 0, nc = 0, ncol = 0;
        while (!st.empty()) { Object* o = st.back(); st.pop_back();
            if (o->getType() == ObjectType::lod) { LOD* l = (LOD*)o; nl++;
                int pick = l->PickedChild();
                printf("      [lod] '%s' distancias=\"%s\" soloCamaraActiva=%s hijos=%d elegido=%d\n",
                       l->name.c_str(), l->DistancesText().c_str(),
                       l->onlyCameraActive ? "true" : "false",
                       (int)l->Childrens.size(), pick);
                // la distancia MEDIDA a cada hijo (al AABB en mundo, 0 si la camara
                // esta adentro; -1 = ese hijo no tiene geometria y cae al origen)
                for (int k = 0; k < (int)l->Childrens.size(); k++)
                    printf("      [lod]   hijo[%d] '%s' distAabb=%.3f%s\n", k,
                           l->Childrens[k]->name.c_str(), l->DistanceToChild(k),
                           k == pick ? "  <- se dibuja" : "");
            }
            if (o->getType() == ObjectType::culling) { Culling* cu = (Culling*)o; nc++;
                printf("      [culling] '%s' activo=%s soloCamaraActiva=%s distanciaMax=%g hijos=%d\n",
                       cu->name.c_str(), cu->active ? "true" : "false",
                       cu->onlyCameraActive ? "true" : "false",
                       cu->distanceMax, (int)cu->Childrens.size());
            }
            // Collection con orden para transparentes. OJO: la raiz Scene tambien
            // reporta tipo collection pero NO es una Collection (sin Parent) -> no castear.
            if (o->getType() == ObjectType::collection && o->Parent) {
                Collection* col = (Collection*)o; ncol++;
                printf("      [coleccion] '%s' ordenarPorCamara=%s ordenarUnaVez=%s hijos=%d\n",
                       col->name.c_str(), col->sortByCamera ? "true" : "false",
                       col->sortOnce ? "true" : "false", (int)col->Childrens.size());
            }
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
        printf("      [lodinfo] %d LOD, %d Culling, %d Collection\n", nl, nc, ncol);
        return true;
    }
    // ---- lodpicked <lod> <indice> [dibujado] : ASSERT del hijo que el LOD dibuja con la
    //      vista actual. Es el par de `vporbita`: se mueve la vista y se verifica que conmute
    //      donde tiene que conmutar (incluida la histeresis, que depende del nivel anterior).
    //      Con `dibujado` NO se re-mide con la vista del harness: se assertea el hijo que
    //      quedo dibujado por el frame (rootViewport entero). Es la unica forma de ver
    //      decisiones que solo existen DURANTE el render, como la herencia de
    //      onlyCameraActive de un Culling padre (el re-computo del harness corre fuera de
    //      ese scope y mentiria). ----
    // ---- lodrender <lod> 0|1 : el flag "Render con el primero" (LOD::renderFirst) ----
    // ---- lodfinal <lod> <esperado> : el hijo que dibuja el render FINAL (w3dRenderFinal) y el que toma el trazado de
    //      rayos (RenderPick), y que el viewport sigue eligiendo por distancia ----
    if (cmd == "lodrender" || cmd == "lodfinal") {
        std::string name; int v = -1; ss >> name >> v;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::lod) { err = cmd + ": no hay un LOD '" + name + "'"; return false; }
        LOD* l = (LOD*)o;
        if (cmd == "lodrender") { l->renderFirst = (v != 0); printf("      [lodrender] '%s' %d\n", name.c_str(), v); return true; }
        const int vista = l->PickedChild();
        const bool final0 = w3dEngine::w3dRenderFinal;
        w3dEngine::w3dRenderFinal = true;
        const int fin = l->PickedChild();
        w3dEngine::w3dRenderFinal = final0;
        const int rt = l->RenderPick();
        printf("      [lodfinal] '%s' render=%d trazado=%d vista=%d (renderFirst %d)\n", name.c_str(), fin, rt, vista,
               l->renderFirst ? 1 : 0);
        if (!l->renderFirst && (fin != vista || rt != vista)) {   // (sin el flag: la distancia, como siempre)
            char buf[160]; snprintf(buf, sizeof(buf), "lodfinal: '%s' sin renderFirst render=%d trazado=%d y la vista %d",
                                    name.c_str(), fin, rt, vista);
            err = buf; return false;
        }
        if (v >= 0 && (fin != v || rt != v)) {
            char buf[160]; snprintf(buf, sizeof(buf), "lodfinal: '%s' render=%d trazado=%d, se esperaba %d", name.c_str(), fin, rt, v);
            err = buf; return false;
        }
        return true;
    }
    if (cmd == "lodpicked") {
        std::string name; int expected = -1; std::string mode; ss >> name >> expected >> mode;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::lod) { err = "lodpicked: no hay un LOD '" + name + "'"; return false; }
        LOD* l = (LOD*)o;
        // el LOD decide DURANTE el render (ahi esta bindeada la vista): hay que dibujar
        rootViewport->Render();
        if (mode == "drawn") {
            // lo que el FRAME dejo dibujado (el ultimo viewport del layout en dibujar
            // este LOD es el que decide); nada de re-medir con la vista del harness
            int pick = l->LastDrawn();
            printf("      [lodelegido] '%s' dibujado=%d\n", name.c_str(), pick);
            if (expected >= 0 && pick != expected) {
                char buf[160]; snprintf(buf, sizeof(buf), "lodpicked: '%s' dejo dibujado el hijo %d y se esperaba el %d",
                                        name.c_str(), pick, expected);
                err = buf; return false;
            }
            return true;
        }
        { extern Viewport3D* Viewport3DActive; if (Viewport3DActive) Viewport3DActive->Render(); }
        int pick = l->PickedChild();
        printf("      [lodelegido] '%s' elegido=%d", name.c_str(), pick);
        for (int k = 0; k < (int)l->Childrens.size(); k++) printf("  d[%d]=%.3f", k, l->DistanceToChild(k));
        printf("\n");
        if (expected >= 0 && pick != expected) {
            char buf[160]; snprintf(buf, sizeof(buf), "lodpicked: '%s' dibuja el hijo %d y se esperaba el %d",
                                    name.c_str(), pick, expected);
            err = buf; return false;
        }
        return true;
    }
    // ---- simstep : el boton > del timeline con la partida en PAUSA (SimStep: simula un frame) ----
    if (cmd == "simstep") {
        extern bool SimStep(int); extern bool SimActive(); extern int SimCurrentFrame();
        if (!SimActive()) { err = cmd + ": no hay una partida cargada (falta juego on + simplay)"; return false; }
        SimStep(1);
        printf("      [%s] frame=%d\n", cmd.c_str(), SimCurrentFrame());
        return true;
    }
    // ---- cullactive <culling> [on|off]: el CHECKBOX "Active" del objeto Culling (la
    //      MISMA propiedad que bindea el panel). Sin argumento solo informa. Es lo que
    //      la escena de prueba: apagarlo y ver TODO el escenario, prenderlo y ver
    //      desaparecer lo que queda fuera del marco 4:3 de la camara del juego. Ademas
    //      DIBUJA un frame y reporta cuantos hijos pasaron el cull, asi el A/B queda
    //      medido en el mismo comando (el total lo confirma `bench`). ----
    // ---- bspinfo <culling> [archivo <ruta>]: el metodo Bsp del Culling: carga el dato (o lo cambia), dibuja un
    //      frame y reporta el cluster de la camara y cuantos hijos pasaron el PVS. Es el assert de prueba_bsp.w3s.
    if (cmd == "bspinfo") {
        std::string name, sub; ss >> name >> sub;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::culling) { err = "bspinfo: no hay un Culling '" + name + "'"; return false; }
        Culling* cu = (Culling*)o;
        if (sub == "file") { std::string r; ss >> r; cu->bspFile = r; cu->bspLoaded = false; cu->bspCluster = -1; cu->method = Culling::Bsp; }
        // ASSERTS opcionales (prueba_bsp_pvs.w3s): `cluster <n>` = la hoja donde cayo la camara activa,
        // `pvs <n>` = cuantos hijos pasaron el PVS (antes del frustum). Se pueden encadenar: cluster 0 pvs 2
        int clusterEsp = -2, pvsEsp = -1, leavesEsp = -1, drawsEsp = -1, facesEsp = -1;
        for (std::string k = sub; !k.empty(); k.clear(), ss >> k) {
            if (k == "cluster") ss >> clusterEsp;
            else if (k == "pvs") ss >> pvsEsp;
            else if (k == "leaves") ss >> leavesEsp;      // (el mundo del v2) hojas dibujadas
            else if (k == "draws") ss >> drawsEsp;       // glDrawElements del mundo (uno por material visible)
            else if (k == "faces") ss >> facesEsp;       // caras juntadas
        }
        g_cullChildrenTotal = 0; g_cullVisibleChildren = 0;
        if (rootViewport) rootViewport->Render();
        { extern Viewport3D* Viewport3DActive; if (Viewport3DActive) {
            g_cullChildrenTotal = 0; g_cullVisibleChildren = 0; Viewport3DActive->Render(); } }
        int passPvs = 0;
        for (size_t k = 0; k < cu->bspVisible.size(); k++) if (cu->bspVisible[k]) passPvs++;
        printf("      [bspinfo] '%s' metodo=%s archivo='%s' valido=%s nodos=%d hojas=%d clusters=%d hijosDato=%d cluster=%d pvs=%d/%d frustum=%d/%d\n",
               cu->name.c_str(), CullingMethodName(cu->method), cu->bspFile.c_str(), cu->bsp.Valid() ? "si" : "no",
               (int)cu->bsp.nodes.size(), (int)cu->bsp.leafCluster.size(), cu->bsp.nClusters, (int)cu->bsp.children.size(),
               cu->bspCluster, passPvs, (int)cu->Childrens.size(), g_cullVisibleChildren, g_cullChildrenTotal);
        if (clusterEsp != -2 && cu->bspCluster != clusterEsp) {
            char b[160]; snprintf(b, sizeof(b), "bspinfo: la camara cayo en el cluster %d y se esperaba %d", cu->bspCluster, clusterEsp);
            err = b; return false;
        }
        if (pvsEsp >= 0 && passPvs != pvsEsp) {
            char b[160]; snprintf(b, sizeof(b), "bspinfo: pasaron el PVS %d hijos y se esperaban %d", passPvs, pvsEsp);
            err = b; return false;
        }
        if (cu->world.Valid()) {
            const WorldBsp::Stats& u = cu->world.last;
            printf("      [bspinfo] mundo: materiales=%d grupos=%d caras=%d | dibujadas: hojas=%d caras=%d draws=%d tris=%d\n",
                   (int)cu->world.materials.size(), (int)cu->world.groups.size(), (int)cu->world.faces.size(),
                   u.leaves, u.faces, u.draws, u.tris);
            if (leavesEsp >= 0 && u.leaves != leavesEsp) { char b[160]; snprintf(b, sizeof(b), "bspinfo: el mundo dibujo %d hojas y se esperaban %d", u.leaves, leavesEsp); err = b; return false; }
            if (drawsEsp >= 0 && u.draws != drawsEsp) { char b[160]; snprintf(b, sizeof(b), "bspinfo: el mundo hizo %d draws y se esperaban %d", u.draws, drawsEsp); err = b; return false; }
            if (facesEsp >= 0 && u.faces != facesEsp) { char b[160]; snprintf(b, sizeof(b), "bspinfo: el mundo junto %d caras y se esperaban %d", u.faces, facesEsp); err = b; return false; }
        } else if (leavesEsp >= 0 || drawsEsp >= 0 || facesEsp >= 0) { err = "bspinfo: el Culling no tiene mundo (.w3dbsp v2)"; return false; }
        return true;
    }
    if (cmd == "cullactive") {
        std::string name, sub; ss >> name >> sub;
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::culling) { err = "cullactive: no hay un Culling '" + name + "'"; return false; }
        Culling* cu = (Culling*)o;
        if      (sub == "on")  cu->active = true;
        else if (sub == "off") cu->active = false;
        else if (!sub.empty()) { err = "cullactive: uso: cullactive <culling> [on|off]"; return false; }
        // el cull decide DURANTE el render (ahi esta bindeada la vista): hay que dibujar
        g_cullChildrenTotal = 0; g_cullVisibleChildren = 0;
        if (rootViewport) rootViewport->Render();
        { extern Viewport3D* Viewport3DActive; if (Viewport3DActive) {
            g_cullChildrenTotal = 0; g_cullVisibleChildren = 0; Viewport3DActive->Render(); } }
        printf("      [cullactivo] '%s' activo=%s soloCamaraActiva=%s -> %d/%d hijos dibujados\n",
               name.c_str(), cu->active ? "true" : "false",
               cu->onlyCameraActive ? "true" : "false", g_cullVisibleChildren, g_cullChildrenTotal);
        return true;
    }
    // ---- cullvisible <min> <max> : ASSERT sobre los hijos que PASARON el cull en el
    //      ultimo frame dibujado (los mismos contadores que muestra `bench`). Se encadena
    //      con cullactivo: apagado tiene que dar TODOS, prendido tiene que dar menos. ----
    if (cmd == "cullvisible") {
        int mn = -1, mx = -1; ss >> mn >> mx;
        printf("      [cullvisibles] %d/%d hijos pasaron el cull\n", g_cullVisibleChildren, g_cullChildrenTotal);
        if (mn >= 0 && g_cullVisibleChildren < mn) {
            char b[140]; snprintf(b, sizeof(b), "cullvisible: pasaron %d y el minimo era %d", g_cullVisibleChildren, mn);
            err = b; return false;
        }
        if (mx >= 0 && g_cullVisibleChildren > mx) {
            char b[140]; snprintf(b, sizeof(b), "cullvisible: pasaron %d y el maximo era %d", g_cullVisibleChildren, mx);
            err = b; return false;
        }
        return true;
    }

    // ---- setsector <objeto> <s> : fija el sector ACTIVO del modificador "Culling" (PVS)
    //      de la malla, como el bind lua setSector(obj, s). s 1-based; 0/fuera de rango =
    //      malla completa. Para probar el fallback y el swap del IBO sin pasar por lua. ----
    if (cmd == "setsector") {
        std::string name; int sec = 0; ss >> name >> sec;
        if (name.empty()) { err = "setsector: falta el nombre del objeto"; return false; }
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "setsector: no hay una malla '" + name + "'"; return false; }
        if (!W3dPVSSetSectorObj(o, sec)) { err = "setsector: '" + name + "' no tiene modificador Culling"; return false; }
        printf("      [setsector] '%s' sector=%d\n", o->name.c_str(), sec);
        return true;
    }
    // ---- pvsinfo <objeto> [sectoresEsp [activoEsp [trisActivoEsp]]] : el estado del
    //      modificador "Culling" POR TRIANGULO (PVS) de una malla: sectores cargados del
    //      sidecar <modelo>.pvs.json, tris por sector y sector ACTIVO. Los argumentos
    //      opcionales son ASSERTS (fallan el script si no coinciden): sectores totales,
    //      sector activo y tris del sector activo. ----
    if (cmd == "pvsinfo") {
        std::string name; ss >> name;
        int espSec = -1, espAct = -1, espTris = -1;
        ss >> espSec >> espAct >> espTris;   // los que falten quedan en -1 (sin assert)
        if (name.empty()) { err = "pvsinfo: falta el nombre del objeto"; return false; }
        Mesh* m = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty() && !m) { Object* o = st.back(); st.pop_back();
              if (o->name == name && o->getType() == ObjectType::mesh) { m = (Mesh*)o; break; }
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!m) { err = "pvsinfo: no hay una malla '" + name + "'"; return false; }
        Modifier* mod = NULL;
        for (size_t i = 0; i < m->modifiers.size(); i++)
            if (m->modifiers[i] && m->modifiers[i]->type == ModifierType::CullingTri) { mod = m->modifiers[i]; break; }
        if (!mod) { err = "pvsinfo: '" + name + "' no tiene modificador Culling"; return false; }
        int nsec = (int)mod->pvsSectors.size();
        printf("      [pvsinfo] '%s' metodo=%s sectores=%d sectorActivo=%d trisMalla=%d dibujando=%d\n",
               m->name.c_str(), mod->methodPVS == 1 ? "cells" : "triangles",
               nsec, mod->sectorPVS, m->facesSize / 3,
               m->pvsFaces ? m->pvsFacesSize / 3 : m->facesSize / 3);
        for (int sct = 0; sct < nsec; sct++)
            printf("      [pvsinfo]   sector %d: %d tris%s\n", sct + 1,
                   (int)mod->pvsSectors[sct].size(), (sct + 1 == mod->sectorPVS) ? " (activo)" : "");
        if (espSec >= 0 && nsec != espSec) { err = "pvsinfo: sectores=" + std::to_string(nsec) + " (esperaba " + std::to_string(espSec) + ")"; return false; }
        if (espAct >= 0 && mod->sectorPVS != espAct) { err = "pvsinfo: sectorActivo=" + std::to_string(mod->sectorPVS) + " (esperaba " + std::to_string(espAct) + ")"; return false; }
        if (espTris >= 0) {
            int draw = m->pvsFaces ? m->pvsFacesSize / 3 : m->facesSize / 3;
            if (draw != espTris) { err = "pvsinfo: dibujando=" + std::to_string(draw) + " tris (esperaba " + std::to_string(espTris) + ")"; return false; }
        }
        return true;
    }

    // ---- normstats <name> : normales de la malla -> #verts, normales DISTINTAS y posiciones con MAS DE UNA normal
    //      (= verts "split" = bordes FILOSOS). Si un rebuild promedia las normales, los splits desaparecen. ----
    if (cmd == "normstats" || cmd == "normtest") {
        std::string nm; ss>>nm; Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if(!o || o->getType()!=ObjectType::mesh){ err=cmd+": malla no encontrada"; return false; }
        Mesh* m=(Mesh*)o;
        struct S { static void stats(Mesh* m, int& nv, int& distinct, int& splits, double& sum){
            nv = m->vertexSize; distinct=0; splits=0; sum=0;
            if(!m->normals||!m->vertex||m->vertexSize<=0) return;
            std::set<std::string> setN; std::map<std::string, std::set<std::string> > byPos;
            for(int i=0;i<m->vertexSize;i++){
                char nb[3]={(char)m->normals[i*3],(char)m->normals[i*3+1],(char)m->normals[i*3+2]};
                std::string kn(nb,3); setN.insert(kn);
                char pb[12]; memcpy(pb,&m->vertex[i*3],4); memcpy(pb+4,&m->vertex[i*3+1],4); memcpy(pb+8,&m->vertex[i*3+2],4);
                byPos[std::string(pb,12)].insert(kn);
                sum += (double)m->normals[i*3]*3 + (double)m->normals[i*3+1]*5 + (double)m->normals[i*3+2]*7; }
            distinct=(int)setN.size();
            for(std::map<std::string,std::set<std::string> >::iterator it=byPos.begin();it!=byPos.end();++it) if(it->second.size()>1) splits++;
        } };
        int nv0,d0,s0; double c0; S::stats(m,nv0,d0,s0,c0);
        printf("      [normstats] '%s' verts=%d normales_distintas=%d posiciones_con_split(bordes filosos)=%d checksum=%.0f\n", nm.c_str(), nv0,d0,s0,c0);
        if (cmd == "normtest"){
            m->GenerateRender(false); int nv1,d1,s1; double c1; S::stats(m,nv1,d1,s1,c1);
            printf("      [normtest] tras GenerarRender(FALSE=preservar): verts=%d distintas=%d splits=%d checksum=%.0f -> %s\n",
                nv1,d1,s1,c1, (s1==s0 && d1==d0)?"OK (normales PRESERVADAS)":"CAMBIARON!");
            m->GenerateRender(true);  int nv2,d2,s2; double c2; S::stats(m,nv2,d2,s2,c2);
            printf("      [normtest] tras GenerarRender(TRUE=recomputar):  verts=%d distintas=%d splits=%d checksum=%.0f -> %s\n",
                nv2,d2,s2,c2, (s2!=s0||d2!=d0)?"recomputo (los splits/normales cambian = lo que rompia el join)":"sin cambio");
        }
        return true;
    }
    // ---- matdist <name> : cuenta cuantas caras (faces3d) hay por indice de material -> verifica que reimport preserva
    //      el material POR-CARA (bug: ConvertToES1 dejaba todas en mat=0 -> colapso de meshparts al rebuildear/exportar). ----
    if (cmd == "matdist") {
        std::string nm; ss>>nm; Object* o = SceneCollection ? FindObjectByName(SceneCollection, nm) : NULL;
        if(!o || o->getType()!=ObjectType::mesh){ err="matdist: malla no encontrada"; return false; }
        Mesh* m=(Mesh*)o; std::vector<int> cnt(m->materialsGroup.size()+1, 0); int noZero=0;
        for(size_t f=0;f<m->faces3d.size();f++){ int mm=m->faces3d[f].mat; if(mm<0||mm>=(int)m->materialsGroup.size()) mm=(int)m->materialsGroup.size(); cnt[mm]++; }
        for(size_t g=0;g<m->materialsGroup.size();g++){ if(cnt[g]>0) noZero++; }
        printf("      [matdist] '%s' grupos=%d caras=%d | grupos con caras=%d\n", nm.c_str(), (int)m->materialsGroup.size(), (int)m->faces3d.size(), noZero);
        for(size_t g=0;g<m->materialsGroup.size();g++) printf("         mat[%d] '%s' caras=%d\n", (int)g, m->materialsGroup[g].name.c_str(), cnt[g]);
        return true;
    }
    // ---- fpstest : crea un clip SPARSE (2 keyframes: frame 1 y 20) en el 1er armature, exporta glTF, reimporta y dumpea
    //      los frames del clip reimportado -> verifica que el fps se preserva (bug: adivinaba fps=1 -> frame 20 -> frame 2). ----
    if (cmd == "fpstest") {
        Armature* a=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !a){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature) a=(Armature*)o; for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!a){err="fpstest: sin armature";return false;}
        CreateAnimation(a); int ci=a->activeAnim; SkeletalAnimation* clip=a->animations[ci]; clip->name="SparseTest"; clip->FrameRate=24;
        BoneTrack& tr=clip->TrackOf(0);
        // curvas INDEPENDIENTES por componente: X en los frames 1 y 20; Y solo en el 10 -> se prueba que cada canal
        // guarda SUS propios frames (con el modelo viejo X/Y/Z estaban obligados a compartirlos).
        { AnimProperty& ap=tr.PropertyOf(AnimRotation, AnimX); SetKeyCurve(ap, 1, 0.0f); SetKeyCurve(ap, 20, 45.0f); }
        { AnimProperty& ap=tr.PropertyOf(AnimRotation, AnimY); SetKeyCurve(ap, 10, 30.0f); }
        clip->startFrame=1; clip->endFrame=20;
        extern int ActiveAnimKind; extern Armature* ActiveAnimArm; ActiveAnimKind=1; ActiveAnimArm=a; a->activeAnim=ci;
        printf("      [fpstest] clip SPARSE creado: 2 keyframes @ frames 1,20 fps=24 rango[1..20]\n");
        std::string path=W3dDebugFile("fpstest")+".gltf";   // antes: ruta ABSOLUTA de Windows de otra maquina (el test no corria aca)
        extern bool ExportGLTF(const std::string&, bool, bool); extern bool ImportGLTF(const std::string&);
        if(!ExportGLTF(path, false, false)){ err="fpstest: fallo export"; return false; }
        if(!ImportGLTF(path)){ err="fpstest: fallo import"; return false; }
        // buscar el ULTIMO armature con un clip 'SparseTest'
        Armature* re=NULL; SkeletalAnimation* rc=NULL; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature){ Armature* ar=(Armature*)o;
            for(size_t k=0;k<ar->animations.size();k++) if(ar->animations[k]->name.find("SparseTest")!=std::string::npos){ re=ar; rc=ar->animations[k]; } }
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(!rc){ err="fpstest: no se encontro el clip reimportado"; return false; }
        printf("      [fpstest] REIMPORTADO clip '%s' fps=%d rango[%d..%d]\n", rc->name.c_str(), rc->FrameRate, rc->startFrame, rc->endFrame);
        const char* cn[3] = {"X","Y","Z"};
        for(size_t t=0;t<rc->tracks.size();t++) for(size_t p=0;p<rc->tracks[t].Properties.size();p++){ AnimProperty& ap=rc->tracks[t].Properties[p];
            if(ap.Property!=AnimRotation) continue; int c=ap.component; if(c<0||c>2)c=0;
            printf("         Rot.%s bone=%d: %d keys @", cn[c], rc->tracks[t].bone, (int)ap.keyframes.size());
            for(size_t k=0;k<ap.keyframes.size();k++) printf(" %d(%.1f)", ap.keyframes[k].frame, ap.keyframes[k].value); printf("\n"); }
        return true;
    }
    // ---- animdensity : dumpea la densidad de KEYFRAMES del clip 0 del 1er armature (para saber si la animacion se guardo
    //      sparse -o horneada frame a frame-). Total de keys, rango, keys/property y densidad (keys / span de frames). ----
    if (cmd == "animdensity") {
        // junta TODOS los armatures y elige el 1ro CON clips (puede haber armatures auxiliares sin animacion)
        std::vector<Armature*> arms; { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty()){ Object* o=st.back(); st.pop_back(); if(o->getType()==ObjectType::armature) arms.push_back((Armature*)o); for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); } }
        if(arms.empty()){err="animkeys: sin armature";return false;}
        Armature* a=NULL; for(size_t i=0;i<arms.size();i++){ printf("      [animkeys] armature '%s' clips=%d\n", arms[i]->name.c_str(), (int)arms[i]->animations.size()); if(!a && !arms[i]->animations.empty()) a=arms[i]; }
        if(!a){err="animkeys: ningun armature tiene clips";return false;}
        SkeletalAnimation* c=a->animations[0];
        long totalKeys=0; int props=0; int minF=0x7fffffff,maxF=0; int maxKeysProp=0;
        for(size_t t=0;t<c->tracks.size();t++) for(size_t p=0;p<c->tracks[t].Properties.size();p++){
            int nk=(int)c->tracks[t].Properties[p].keyframes.size(); totalKeys+=nk; props++;
            if(nk>maxKeysProp)maxKeysProp=nk;
            for(int k=0;k<nk;k++){ int f=c->tracks[t].Properties[p].keyframes[k].frame; if(f<minF)minF=f; if(f>maxF)maxF=f; } }
        int span = (maxF>=minF)?(maxF-minF+1):0;
        printf("      [animkeys] clip '%s' rango[%d..%d] span=%d frames | huesos animados=%d properties=%d\n",
            c->name.c_str(), c->startFrame, c->endFrame, span, (int)c->tracks.size(), props);
        printf("      [animkeys] TOTAL keyframes=%ld | max keys en una property=%d | densidad=%.2f keys/frame por property (1.0 = horneado frame a frame)\n",
            totalKeys, maxKeysProp, span>0?((float)maxKeysProp/(float)span):0.0f);
        // muestra 1 hueso: sus properties y las primeras frames de cada una
        if(!c->tracks.empty()){ BoneTrack& tr=c->tracks[0]; int bi=tr.bone;
            printf("      [animkeys] ej hueso '%s':\n", (bi>=0&&bi<(int)a->bones.size())?a->bones[bi].name.c_str():"?");
            for(size_t p=0;p<tr.Properties.size();p++){ AnimProperty& ap=tr.Properties[p];
                const char* pn=(ap.Property==AnimPosition)?"Pos":(ap.Property==AnimRotation)?"Rot":"Scl";
                printf("         %s: %d keys @ frames", pn, (int)ap.keyframes.size());
                for(size_t k=0;k<ap.keyframes.size() && k<12;k++) printf(" %d", ap.keyframes[k].frame);
                printf("%s\n", ap.keyframes.size()>12?" ...":""); } }
        return true;
    }

    handled = false;
    return false;
}
