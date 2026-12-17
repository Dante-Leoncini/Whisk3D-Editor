#include "Helpers.h"
#include "w3dGraphics.h"
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "objects/MeshData.h"
#include "io/W3dResources.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "importers/import_obj.h"
#include "w3dTexture.h"
#include "objects/MeshResource.h"
#include "base/W3dConfig.h"
#include <set>
#include <algorithm>
#include "objects/Curve.h"
#include "objects/ObjectMode.h"
#include "variables.h"
#include <fstream>
#include <cstdio>

bool ScriptCachesCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- loadtex : procesa TODA la cola de texturas pendientes (headless normalmente no corre frames). Deja
    //      mat->texture/textureOn seteados para poder testear el export de texturas sin la GUI. ----
    if (cmd == "loadtex") {
        extern void LoadPendingTextures();
        // UN MATERIAL SIN TEXTURA NO ES, POR SI SOLO, UNA FALLA. Los blobs de sombra
        // horneados (`cajas-sombra`) son color de vertice + decal y NO declaran map_Kd:
        // con el conteo pelado ("47 de 48") no se distingue eso de haber PERDIDO una
        // textura. Se anota QUIEN pidio una imagen ANTES de vaciar la cola (al terminar,
        // la cola se libera y ya no se sabe) y despues se separan los dos casos.
        std::vector<Material*> requestedList;
        for (size_t i = 0; i < Materials.size(); i++)
            if (!PendingTextureOf(Materials[i]).empty() ||
                (Materials[i]->texture && !Materials[i]->texture->path.empty()))
                requestedList.push_back(Materials[i]);
        for (int i = 0; i < 100000; i++) LoadPendingTextures(); // vacia la cola (idempotente al terminar)
        int withTex = 0; std::vector<std::string> noRef, broken;
        for (size_t i = 0; i < Materials.size(); i++) {
            Material* m = Materials[i];
            if (m->textureOn && m->texture) { withTex++; continue; }
            bool requested = false;
            for (size_t k = 0; k < requestedList.size() && !requested; k++) if (requestedList[k] == m) requested = true;
            (requested ? broken : noRef).push_back(m->name);
        }
        printf("      [loadtex] materiales con textura=%d de %d\n", withTex, (int)Materials.size());
        printf("      [loadtex] sin map_Kd (legitimo)=%d:", (int)noRef.size());
        for (size_t i = 0; i < noRef.size(); i++) printf(" %s", noRef[i].c_str());
        printf("\n      [loadtex] con ruta que NO cargo=%d:", (int)broken.size());
        for (size_t i = 0; i < broken.size(); i++) printf(" %s", broken[i].c_str());
        printf("\n");
        // ASSERT opcional: loadtex <contex|sintex|rotas> <n>. El que importa es
        // `rotas 0`: un material que PIDE una imagen y no la carga es el sintoma
        // exacto de la regresion del contenedor v4 (la ref quedo "ext:...FALTA").
        std::string that; int n = -1; ss >> that >> n;
        if (that.empty()) return true;
        int real = (that == "withtex") ? withTex : (that == "notex") ? (int)noRef.size()
                 : (that == "broken") ? (int)broken.size() : -1;
        if (real < 0) { err = "loadtex: assert desconocido '" + that + "' (contex/sintex/rotas)"; return false; }
        if (real != n) {
            char b[128]; snprintf(b, sizeof(b), "loadtex: %s = %d, se esperaba %d", that.c_str(), real, n);
            err = b; return false;
        }
        printf("      [loadtex] assert OK: %s = %d\n", that.c_str(), n);
        return true;
    }
    // ---- texcache off|on : apaga/prende el CACHE DE TEXTURAS POR RUTA. Con el cache
    //      apagado el motor vuelve a hacer lo de antes (una copia en GPU por cada
    //      pedido de la misma ruta). Sirve para medir el ANTES y el DESPUES con el
    //      MISMO binario y la MISMA escena en una sola corrida. ----
    if (cmd == "texcache") {
        std::string sub; ss >> sub;
        if (sub == "off")      TexturesActiveCache(false);
        else if (sub == "on")  TexturesActiveCache(true);
        else { err = "texcache: uso: texcache off|on"; return false; }
        TexturesStatsReset();   // el A/B mide cada mitad por separado
        printf("      [texcache] cache por ruta %s\n", TexturesCacheIsActive() ? "PRENDIDO" : "APAGADO");
        return true;
    }
    // ---- meshcache off|on : A/B de la GEOMETRIA COMPARTIDA (MeshData.h). Con el
    //      cache apagado cada Wavefront del .w3d vuelve a poseer su copia de
    //      vertex/uv/normals/getColor/faces (el motor de antes). Mismo binario,
    //      misma escena, `meminfo` para las cuentas. ----
    if (cmd == "meshcache") {
        std::string sub; ss >> sub;
        if (sub == "off")      MeshesActiveCache(false);
        else if (sub == "on")  MeshesActiveCache(true);
        else { err = "meshcache: uso: meshcache off|on"; return false; }
        printf("      [mallacache] geometria compartida por ruta %s\n",
               MeshesCacheIsActive() ? "PRENDIDA" : "APAGADA");
        return true;
    }
    // ---- animcache off|on : A/B de los FRAMES COMPARTIDOS de las vertex anims
    //      (VertexAnimation.h). Apagado = cada instancia carga su juego de frames
    //      del disco, como antes. ----
    if (cmd == "animcache") {
        std::string sub; ss >> sub;
        if (sub == "off")      ActiveAnimsCache(false);
        else if (sub == "on")  ActiveAnimsCache(true);
        else { err = "animcache: uso: animcache off|on"; return false; }
        printf("      [animcache] frames compartidos %s\n",
               AnimsCacheIsActive() ? "PRENDIDOS" : "APAGADOS");
        return true;
    }
    // ---- meminfo [assert] : LA MEDICION del almacen de recursos (io/W3dResources.h).
    //      Lista por tipo (mallas/anims/texturas): descriptores LISTOS, refs totales y
    //      bytes compartidos; el contador de COW (desinstanciadas) y el RSS del proceso.
    //      Asserts (fallan el script):
    //        meminfo mallas <n>        descriptores LISTOS de tipo MALLA
    //        meminfo mallasrefs <n>    suma de refTotal de tipo MALLA
    //        meminfo mallasbytes <n>   bytes de los datos de malla compartidos
    //        meminfo anims <n>         descriptores LISTOS de tipo ANIM
    //        meminfo animsrefs <n>     suma de refTotal de tipo ANIM
    //        meminfo animsbytes <n>    bytes de los datos de anim compartidos
    //        meminfo desinst <n>       mallas desinstanciadas por COW ----
    if (cmd == "meminfo") {
        struct SumRefs { static long Of(int type) {
            std::vector<W3dResource*> rr; W3dResourcesList(type, rr);
            long s = 0; for (size_t i = 0; i < rr.size(); i++) s += rr[i]->refTotal;
            return s;
        } };
        // lo que NO se duplico gracias al almacen: cada ref extra habria sido,
        // sin cache, una copia entera del dato en el heap
        struct Saving { static long Of(int type) {
            std::vector<W3dResource*> rr; W3dResourcesList(type, rr);
            long s = 0;
            for (size_t i = 0; i < rr.size(); i++)
                if (rr[i]->refTotal > 1) s += rr[i]->bytes * (long)(rr[i]->refTotal - 1);
            return s;
        } };
        struct RssLocal { static long Kb() {
#ifdef __linux__
            FILE* f = fopen("/proc/self/statm", "r");
            if (!f) return -1;
            long tot = 0, resid = 0;
            if (fscanf(f, "%ld %ld", &tot, &resid) != 2) resid = -1;
            fclose(f);
            return resid > 0 ? resid * 4 : -1;
#else
            return -1;
#endif
        } };
        const int  vM = W3dLiveResources(W3DREC_MESH);
        const long rM = SumRefs::Of(W3DREC_MESH);
        const long bM = W3dResourcesBytes(W3DREC_MESH);
        const int  vA = W3dLiveResources(W3DREC_ANIM);
        const long rA = SumRefs::Of(W3DREC_ANIM);
        const long bA = W3dResourcesBytes(W3DREC_ANIM);
        const int  vT = W3dLiveResources(W3DREC_TEXTURE);
        const long bT = W3dResourcesBytes(W3DREC_TEXTURE);
        const long ahM = Saving::Of(W3DREC_MESH), ahA = Saving::Of(W3DREC_ANIM);
        printf("      [meminfo] mallas:   vivas=%d refs=%ld compartido=%ld B (%.1f KB) AHORRO=%ld B (%.1f KB)\n", vM, rM, bM, bM/1024.0, ahM, ahM/1024.0);
        printf("      [meminfo] anims:    vivas=%d refs=%ld compartido=%ld B (%.1f KB) AHORRO=%ld B (%.1f KB)\n", vA, rA, bA, bA/1024.0, ahA, ahA/1024.0);
        { extern void W3dTestsAnimsMeminfo(); W3dTestsAnimsMeminfo(); }   // clips de esqueleto (test/W3dTestsAnims.cpp)
        printf("      [meminfo] texturas: vivas=%d gpu=%ld B (%.1f KB)\n", vT, bT, bT/1024.0);
        printf("      [meminfo] desinstanciadas por COW=%d (mallas) + %d (anims)\n",
               W3dUninstantiatedMesh, AnimsUninstantiated());
        printf("      [meminfo] RSS del proceso=%ld KB\n", RssLocal::Kb());
        std::string sub; long expected = -1;
        if (!(ss >> sub)) return true;
        if (!(ss >> expected)) { err = "meminfo: falta el numero del assert"; return false; }
        long real = 0;
        if      (sub == "meshes")      real = vM;
        else if (sub == "meshesrefs")  real = rM;
        else if (sub == "meshesbytes") real = bM;
        else if (sub == "anims")       real = vA;
        else if (sub == "animsrefs")   real = rA;
        else if (sub == "animsbytes")  real = bA;
        else if (sub == "desinst")     real = W3dUninstantiatedMesh;
        else if (sub == "animsuninst") real = AnimsUninstantiated();
        else if (sub == "meshessaving") real = Saving::Of(W3DREC_MESH);
        else if (sub == "animssaving")  real = Saving::Of(W3DREC_ANIM);
        else { err = "meminfo: assert desconocido '" + sub + "' (mallas/mallasrefs/mallasbytes/anims/animsrefs/animsbytes/desinst)"; return false; }
        if (real != expected) {
            char buf[160];
            snprintf(buf, sizeof(buf), "meminfo %s: hay %ld y se esperaba %ld", sub.c_str(), real, expected);
            err = buf; return false;
        }
        printf("      [meminfo] assert OK (%s = %ld)\n", sub.c_str(), real);
        return true;
    }
    // ---- pool <paginas> <kbSize> : configura el POOL DE PAGINAS del almacen
    //      (streaming). `pool 0 0` lo desarma. En PC se usa chico a proposito
    //      (p.ej. `pool 64 64` = 4 MB) para provocar los limites reales. ----
    if (cmd == "pool") {
        int pages = -1; long kbSize = -1;
        ss >> pages >> kbSize;
        if (pages < 0 || kbSize < 0) { err = "pool: uso: pool <paginas> <tamKB>"; return false; }
        W3dResourcesPoolConfigure(pages, kbSize * 1024L);
        printf("      [pool] %d pagina(s) de %ld KB = %ld KB\n", pages, kbSize, pages * kbSize);
        return true;
    }
    // ---- poolinfo [vivas|total|bytes|pico|overflows <n>] : estado del pool ----
    if (cmd == "poolinfo") {
        printf("      [poolinfo] vivas=%d/%d pico=%d bytes=%ld overflows=%d\n",
               W3dResourcesLivePool(), W3dResourcesPoolPages(), W3dResourcesPoolPeak(),
               W3dResourcesPoolBytes(), W3dResourcesPoolOverflows());
        std::string sub; long expected = -1;
        if (!(ss >> sub)) return true;
        if (!(ss >> expected)) { err = "poolinfo: falta el numero del assert"; return false; }
        long real = 0;
        if      (sub == "live")     real = W3dResourcesLivePool();
        else if (sub == "total")     real = W3dResourcesPoolPages();
        else if (sub == "bytes")     real = W3dResourcesPoolBytes();
        else if (sub == "peak")      real = W3dResourcesPoolPeak();
        else if (sub == "overflows") real = W3dResourcesPoolOverflows();
        else { err = "poolinfo: assert desconocido '" + sub + "' (vivas/total/bytes/pico/overflows)"; return false; }
        if (real != expected) {
            char buf[120];
            snprintf(buf, sizeof(buf), "poolinfo %s: hay %ld y se esperaba %ld", sub.c_str(), real, expected);
            err = buf; return false;
        }
        printf("      [poolinfo] assert OK (%s = %ld)\n", sub.c_str(), real);
        return true;
    }
    // ---- pump [n] : corre la bomba del almacen n veces (default 1). En el juego
    //      corre sola una vez por frame; aca se maneja a mano para poder asertar
    //      el estado ENTRE cargas. ----
    if (cmd == "pump") {
        int n = 1; ss >> n; if (n < 1) n = 1;
        for (int i = 0; i < n; i++) W3dResourcesPump();
        printf("      [pump] %d bombeo(s)\n", n);
        return true;
    }
    // ---- purge : suelta EN BLOQUE todas las refs transitorias (lo que pasa al
    //      cambiar de curva / volver al menu). Imprime cuantos recursos murieron. ----
    if (cmd == "purge") {
        const int n = W3dResourcesPurgeTransient();
        printf("      [purgar] %d recurso(s) liberados\n", n);
        return true;
    }
    // ---- loadstest : registra los ops del tipo OTRO para las pruebas de
    //      streaming: Cargar lee el archivo entero (bytes = tamano real),
    //      Tam lo mide sin cargar. Con esto cualquier archivo del disco sirve
    //      de "recurso" sintetico. ----
    if (cmd == "loadstest") {
        struct OtherOps {
            static void* Load(const std::string& id, long* bytes) {
                std::vector<unsigned char>* blob = new std::vector<unsigned char>();
                if (!w3dFileSystem::ReadFileBytes(id.c_str(), *blob) || blob->empty()) {
                    delete blob; return NULL;
                }
                if (bytes) *bytes = (long)blob->size();
                return blob;
            }
            static bool Free(void* data) { delete (std::vector<unsigned char>*)data; return true; }
            static long Size(const std::string& id) {
                std::ifstream f(id.c_str(), std::ios::binary | std::ios::ate);
                return f.is_open() ? (long)f.tellg() : -1;
            }
        };
        W3dResourceOps ops;
        ops.Load = OtherOps::Load; ops.Free = OtherOps::Free; ops.Size = OtherOps::Size;
        W3dResourcesRegisterType(W3DREC_OTHER, ops);
        printf("      [cargastest] ops del tipo 'otro' registrados (archivo crudo)\n");
        return true;
    }
    // ---- loadsenter <curva> <adelante|atras> : entra a la curva por esa punta
    //      (purga transitorias EN BLOQUE + fila de entrada BLOQUEANTE). ----
    // ---- loadsnode <curva> <nodo> <adelante|atras> : cruza el nodo en esa
    //      direccion (fila del nodo ASYNC + suelta la opuesta m-/+1). ----
    if (cmd == "loadsenter" || cmd == "loadsnode") {
        std::string name; ss >> name;
        int node = -1;
        if (cmd == "loadsnode") ss >> node;
        std::string dir; ss >> dir;
        const bool forward = (dir == "forward");
        if (!forward && dir != "back") { err = cmd + ": la direccion es adelante|atras"; return false; }
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::curve) { err = cmd + ": no hay una curva '" + name + "'"; return false; }
        Curve* cv = (Curve*)o;
        if (cv->loadsHandle < 0) { err = cmd + ": la curva no tiene ListaCarga"; return false; }
        bool ok = (cmd == "loadsenter")
                ? W3dLoadsEnter(cv->loadsHandle, forward)
                : W3dLoadsCrossNode(cv->loadsHandle, node, forward);
        if (!ok) { err = cmd + ": handle invalido"; return false; }
        printf("      [%s] %s nodo=%d dir=%s filas(ad/at)=%d/%d\n", cmd.c_str(), name.c_str(), node,
               forward ? "forward" : "back",
               W3dLoadsRows(cv->loadsHandle, true), W3dLoadsRows(cv->loadsHandle, false));
        return true;
    }
    // ---- recinfo <tipo> <id> [estado <nombre>|refs <n>|trefs <n>] : el estado de
    //      UN recurso del almacen. tipo: textura|malla|anim|vis|audio|otro.
    //      estado esperado: NO_CARGADO|EN_VUELO|FIXUP|LISTO|FALLO|NADA (NADA =
    //      no existe el descriptor). ----
    if (cmd == "recinfo") {
        std::string stipo, id; ss >> stipo >> id;
        int type = -1;
        if      (stipo == "texture") type = W3DREC_TEXTURE;
        else if (stipo == "mesh")   type = W3DREC_MESH;
        else if (stipo == "anim")    type = W3DREC_ANIM;
        else if (stipo == "vis")     type = W3DREC_LIST_VIS;
        else if (stipo == "audio")   type = W3DREC_AUDIO;
        else if (stipo == "other")    type = W3DREC_OTHER;
        else { err = "recinfo: tipo desconocido '" + stipo + "'"; return false; }
        W3dResource* r = W3dResourceFind(type, id);
        static const char* kEst[] = { "NO_CARGADO", "EN_VUELO", "FIXUP", "LISTO", "FALLO" };
        printf("      [recinfo] %s:%s -> %s refs=%d trefs=%d pag=%d bytes=%ld\n",
               stipo.c_str(), id.c_str(),
               r ? kEst[r->state] : "NADA",
               r ? r->refTotal : 0, r ? r->transientRef : 0,
               r ? r->page : -1, r ? r->bytes : 0L);
        std::string sub; ss >> sub;
        if (sub.empty()) return true;
        if (sub == "state") {
            std::string esp; ss >> esp;
            std::string real = r ? kEst[r->state] : "NADA";
            if (real != esp) { err = "recinfo estado: es " + real + " y se esperaba " + esp; return false; }
        } else if (sub == "refs" || sub == "trefs") {
            long esp = -1; ss >> esp;
            long real = r ? (sub == "refs" ? r->refTotal : r->transientRef) : 0;
            if (real != esp) {
                char buf[120];
                snprintf(buf, sizeof(buf), "recinfo %s: hay %ld y se esperaba %ld", sub.c_str(), real, esp);
                err = buf; return false;
            }
        } else { err = "recinfo: assert desconocido '" + sub + "' (estado/refs/trefs)"; return false; }
        printf("      [recinfo] assert OK\n");
        return true;
    }
    // ---- compare <a> <b> : los dos archivos son BYTE A BYTE identicos. Es el gate
    //      de round-trip de la geometria compartida: guardar el proyecto con
    //      `mallacache on` y con `mallacache off` tiene que dar el MISMO .w3d. ----
    if (cmd == "compare") {
        std::string a, b; ss >> a >> b;
        if (a.empty() || b.empty()) { err = "compare: uso: compare <a> <b>"; return false; }
        std::ifstream fa(a.c_str(), std::ios::binary), fb(b.c_str(), std::ios::binary);
        if (!fa.is_open()) { err = "compare: no pude abrir " + a; return false; }
        if (!fb.is_open()) { err = "compare: no pude abrir " + b; return false; }
        std::vector<char> da((std::istreambuf_iterator<char>(fa)), std::istreambuf_iterator<char>());
        std::vector<char> db((std::istreambuf_iterator<char>(fb)), std::istreambuf_iterator<char>());
        if (da.size() != db.size()) {
            char buf[200];
            snprintf(buf, sizeof(buf), "compare: tamanos distintos (%ld vs %ld B)", (long)da.size(), (long)db.size());
            err = buf; return false;
        }
        for (size_t i = 0; i < da.size(); i++) if (da[i] != db[i]) {
            char buf[160];
            snprintf(buf, sizeof(buf), "compare: difieren en el byte %ld de %ld", (long)i, (long)da.size());
            err = buf; return false;
        }
        printf("      [comparar] identicos (%ld B)\n", (long)da.size());
        return true;
    }

    // ---- statslive [trisMin trisMax] : las ESTADISTICAS del overlay en vivo (lo que
    //      el pase de escena del viewport 3D EMITIO de verdad el ultimo frame: tris
    //      dibujados, draw calls, binds de textura y cambios de estado; la misma
    //      fuente que 'bench'). Dibuja un frame y las reporta; con trisMin/trisMax
    //      ASSERTA el rango de triangulos dibujados (es la prueba del "faces:
    //      dibujadas/total" del overlay de estadisticas). ----
    // ---- memtex : la MEMORIA de las texturas subidas (bytes con mips, cuantas y cuantas en 16 bits) ----
    if (cmd == "memtex") {
        std::string sub; ss >> sub;
        if (sub == "list") {
            // memtex lista: cada textura subida con su tamano, si es de 16 bits y lo que ocupa (de mayor a menor)
            std::vector<std::pair<long, std::string> > rows;
            std::set<unsigned int> seen;
            char b[512];
            for (size_t i = 0; i < Textures.size(); i++) {
                const Texture* t = Textures[i];
                long by = 0, bp = 0; bool d16 = false; int w = 0, h = 0;
                if (!t || !t->iID || !w3dEngine::TextureMemoryOf((unsigned)t->iID, by, bp, d16)) continue;
                w3dEngine::TextureSize((unsigned)t->iID, w, h);
                seen.insert((unsigned)t->iID);
                snprintf(b, sizeof b, "3D %4dx%-4d %s %7.1f KB (N95 %7.1f)  %s", w, h, d16 ? "16" : "32", by / 1024.0, bp / 1024.0, t->path.c_str());
                rows.push_back(std::make_pair(bp, std::string(b)));
            }
            std::vector<std::string> paths;
            extern void Texture2DList(std::vector<std::string>&);
            extern unsigned Texture2DGet(const std::string&, int*, int*);
            Texture2DList(paths);
            for (size_t i = 0; i < paths.size(); i++) {
                const unsigned id = Texture2DGet(paths[i], NULL, NULL);
                long by = 0, bp = 0; bool d16 = false; int w = 0, h = 0;
                if (!id || seen.count(id) || !w3dEngine::TextureMemoryOf(id, by, bp, d16)) continue;
                w3dEngine::TextureSize(id, w, h);
                seen.insert(id);
                snprintf(b, sizeof b, "2D %4dx%-4d %s %7.1f KB (N95 %7.1f)  %s", w, h, d16 ? "16" : "32", by / 1024.0, bp / 1024.0, paths[i].c_str());
                rows.push_back(std::make_pair(bp, std::string(b)));
            }
            std::sort(rows.begin(), rows.end());
            for (size_t i = rows.size(); i-- > 0; ) printf("      [memtex] %s\n", rows[i].second.c_str());
        }
        const w3dEngine::TextureMemory m = w3dEngine::TexturesMemory();
        printf("      [memtex] %d texturas (%d en 16 bits), %.2f MiB (todas en RGBA8 serian %.2f MiB; en el N95 ~%.2f MiB)\n",
               m.count, m.from16, m.bytes / 1048576.0, m.bytes32 / 1048576.0, m.bytesPot / 1048576.0);
        // y las MALLAS cargadas (arrays de render del recurso: un juego por malla aunque la usen muchos objetos)
        { long bm = 0; int nm = 0, nreg = 0;
          const std::vector<MeshResource*>& reg = W3dMeshesRegistry();
          for (size_t i = 0; i < reg.size(); i++) {
              const MeshResource* r = reg[i];
              if (!r) continue;
              nreg++;
              if (!r->vertex) continue;
              nm++;
              bm += (long)r->vertexSize * (12 + (r->normals ? 3 : 0) + (r->uv ? 8 : 0) + (r->vertexColor ? 4 : 0));
              bm += (long)r->facesSize * (long)sizeof(MeshIndex);
          }
          printf("      [memtex] mallas: %d en el registro, %d cargadas, %.2f MiB\n", nreg, nm, bm / 1048576.0); }
        return true;
    }

    // ---- texpending [n] : cuantas texturas quedan en la COLA DIFERIDA. Con n, aserta
    //      ese numero exacto. ----
    // ---- gametex : corre LA MISMA puerta que el boton Play del editor
    //      (GameWaitTextures): si queda algo en la cola diferida la vacia antes
    //      de arrancar. Prueba del pedido "no se puede dar play hasta que carguen
    //      todas las texturas". ----
    if (cmd == "texpending") {
        extern int PendingTextures();
        const int pend = PendingTextures();
        printf("      [texpend] en la cola diferida=%d\n", pend);
        int expected = -1;
        if (ss >> expected && pend != expected) {
            char buf[120];
            snprintf(buf, sizeof(buf), "texpending: hay %d pendiente(s) y se esperaba %d", pend, expected);
            err = buf; return false;
        }
        return true;
    }
    if (cmd == "gametex") {
        extern bool GameWaitTextures();
        extern int  PendingTextures();
        const int before = PendingTextures();
        const bool ok = GameWaitTextures();
        const int after = PendingTextures();
        printf("      [juegotex] pendientes antes=%d despues=%d (play %s)\n",
               before, after, ok ? "enabled" : "BLOQUEADO");
        if (!ok || after != 0) { err = "gametex: el Play arrancaria con texturas sin cargar"; return false; }
        return true;
    }
    // ---- pixelated [on|off] : el PIXELADO GLOBAL de la escena (la opcion que el .w3d
    //      declara con "pixelado: true"). Sin argumento solo informa. Es lo que hace
    //      que TODAS las texturas del 3D vayan NEAREST y SIN mipmaps. ----
    if (cmd == "pixelated") {
        std::string sub; ss >> sub;
        if (sub == "on")       w3dEngine::SetPixelatedGlobal(true);
        else if (sub == "off") w3dEngine::SetPixelatedGlobal(false);
        else if (sub == "es") { // assert: 'pixelated es true|false'
            std::string v; ss >> v;
            const bool esp = (v == "true" || v == "1");
            if (w3dEngine::PixelatedGlobal() != esp) {
                err = std::string("pixelated: global=") + (w3dEngine::PixelatedGlobal() ? "true" : "false")
                    + " y se esperaba " + (esp ? "true" : "false");
                return false;
            }
        }
        else if (!sub.empty()) { err = "pixelated: uso: pixelated [on|off|es true|false]"; return false; }
        printf("      [pixelado] global=%s\n", w3dEngine::PixelatedGlobal() ? "true" : "false");
        return true;
    }
    // ---- texinfo [assert] : LA MEDICION de memoria de texturas. Siempre lista las
    //      texturas vivas (tamano, refs, bytes de GPU), los totales, lo que el cache
    //      por ruta AHORRO y la RSS del proceso. Asserts (todos con un numero EXACTO,
    //      salvo 'max' que es una cota):
    //        texinfo max <bytes>        el total de GPU no supera <bytes>
    //        texinfo bytes <n>          el total de GPU es exactamente n
    //        texinfo subidos <n>        bytes ACUMULADOS subidos en esta corrida
    //        texinfo cargas <n>         cuantas veces se leyo una imagen del disco
    //        texinfo reusos <n>         cuantas veces el cache devolvio una ya cargada
    //        texinfo contenido <n>      texturas vivas que NO son de la UI
    //      Es la prueba permanente del bug "la misma textura cargada N veces". ----
    if (cmd == "texinfo") {
        std::string sub; ss >> sub;
        long maxBytes = -1;
        if (sub == "max") ss >> maxBytes;
        struct LocalRss { static long Kb() {
#if defined(__linux__)
            FILE* f = fopen("/proc/self/statm", "r");
            if (!f) return -1;
            unsigned long total = 0, resid = 0;
            if (fscanf(f, "%lu %lu", &total, &resid) != 2) { fclose(f); return -1; }
            fclose(f);
            return (long)(resid * 4u);
#else
            return -1;
#endif
        } };
        const int base = TexturesBase();
        long bytes = TexturesBytes(), saving = TexturesBytesSaved();
        int dup = 0;   // texturas con la MISMA ruta cargadas mas de una vez (el bug)
        for (size_t i = (size_t)base; i < Textures.size(); i++) {
            if (!Textures[i]) continue;
            for (size_t k = (size_t)base; k < i; k++)
                if (Textures[k] && Textures[k]->path == Textures[i]->path) { dup++; break; }
        }
        for (size_t i = (size_t)base; i < Textures.size(); i++) {
            Texture* t = Textures[i]; if (!t) continue;
            long b = (long)t->width * (long)t->height * 4L; if (t->withMipmaps) b += b / 3;
            printf("      [texinfo]   %dx%d refs=%d %7ld B  %s\n",
                   t->width, t->height, t->refs, b, t->path.c_str());
        }
        printf("      [texinfo] vivas=%d (UI fijadas=%d, de contenido=%d) duplicadas=%d\n",
               LiveTextures(), base, LiveTextures() - base, dup);
        printf("      [texinfo] pedidos=%d -> cargas de disco=%d + reusos del cache=%d\n",
               TexturesLoads() + TexturesReuses(), TexturesLoads(), TexturesReuses());
        printf("      [texinfo] SUBIDO a la GPU en esta corrida=%ld B (%.1f KB)\n",
               TexturesUploadedBytes(), TexturesUploadedBytes() / 1024.0);
        printf("      [texinfo] GPU ahora=%ld B (%.1f KB) | sin cache habria sido %ld B (%.1f KB) | AHORRO %ld B (%.1f KB)\n",
               bytes, bytes / 1024.0, bytes + saving, (bytes + saving) / 1024.0, saving, saving / 1024.0);
        printf("      [texinfo] RSS del proceso=%ld KB\n", LocalRss::Kb());
        if (sub.empty()) return true;
        if (sub == "max") {
            if (bytes > maxBytes) {
                char buf[160];
                snprintf(buf, sizeof(buf), "texinfo: %ld B de texturas supera el maximo %ld B", bytes, maxBytes);
                err = buf; return false;
            }
            return true;
        }
        long expected = 0; ss >> expected;
        long real = 0;
        if      (sub == "bytes")     real = bytes;
        else if (sub == "uploaded")   real = TexturesUploadedBytes();
        else if (sub == "loads")    real = TexturesLoads();
        else if (sub == "reuses")    real = TexturesReuses();
        else if (sub == "content") real = LiveTextures() - base;
        else { err = "texinfo: assert desconocido '" + sub + "' (max/bytes/subidos/cargas/reusos/contenido)"; return false; }
        if (real != expected) {
            char buf[160];
            snprintf(buf, sizeof(buf), "texinfo %s: hay %ld y se esperaba %ld", sub.c_str(), real, expected);
            err = buf; return false;
        }
        printf("      [texinfo] assert OK (%s = %ld)\n", sub.c_str(), real);
        return true;
    }

    handled = false;
    return false;
}
