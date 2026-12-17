#include "Helpers.h"
#include "io/lectura-escritura.h"
#include "test/W3dScript.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "WhiskUI/objects/UI.h"
#include "io/W3dZip.h"
#include "io/W3dMesh.h"
#include "io/W3dMeshBin.h"
#include <set>
#include "WhiskUI/objects/Rect2D.h"
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptMeshChangesCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ========================================================================
    //  dupmarcas: DUPLICAR (Shift+D) copia TODO lo que hace a la malla
    // ------------------------------------------------------------------------
    //  W3dDuplicateOne copiaba 30 campos y NO copiaba sharpEdges, seamEdges,
    //  looseEdges, looseVerts ni animations. O sea: marcar costuras y hacer
    //  Shift+D devolvia una copia SIN una sola costura y SIN AVISO -el aviso del
    //  escritor no salta porque las marcas directamente no existen en la copia-,
    //  y duplicar una malla con vertex animation devolvia la copia muerta.
    //  Escena POR DEFECTO (nada de RestartScene: en la reiniciada la copia
    //  cuelga de otro lado y el test perderia el flujo de trabajo habitual).
    // ========================================================================
    if (cmd == "dupmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [dupmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;

        std::string e2;
        // --- A) cubo con COSTURAS + BORDES FILOSOS + VERTEX ANIM ---------------
        if (!W3dRunCommand("add cube", e2))      { err = "dupmarcas: " + e2; return false; }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "dupmarks: no hay malla activa"; return false; }
        m->SetNameObj("ConMarcas");
        if (!W3dRunCommand("vtxsetup", e2))      { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode edit", e2))     { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))   { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("select edge 0", e2)) { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("select edge 1", e2)) { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))    { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))   { err = "dupmarcas: " + e2; return false; }
        const int shOrig = (int)m->sharpEdges.size(), seOrig = (int)m->seamEdges.size();
        const int anOrig = (int)m->animations.size();
        if (shOrig < 1 || seOrig < 1) { err = "dupmarks: no se marco ningun borde"; return false; }
        if (anOrig < 1 || m->animations[0]->frames.empty())
            { err = "dupmarks: la malla no quedo con vertex anim (el test no probaria nada)"; return false; }

        // Shift+D DE VERDAD: la misma funcion que la tecla y el menu Object > Duplicate Objects
        DeselectAll(); ActiveObj = m; m->Select();
        ObjSelects.clear(); ObjSelects.push_back(m);
        std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
        extern void DuplicatedObject();
        DuplicatedObject();
        state = editNavigation;   // Shift+D deja un MOVE agarrado: se suelta
        Mesh* cp = NULL;
        { std::vector<Object*> now; W3dAllObjects(SceneCollection, now);
          for (size_t i = 0; i < now.size() && !cp; i++) {
              bool was = false;
              for (size_t k = 0; k < before.size(); k++) if (before[k] == now[i]) was = true;
              if (!was && now[i]->getType() == ObjectType::mesh) cp = (Mesh*)now[i];
          } }
        if (!cp) { err = "dupmarks: Shift+D no dejo ninguna malla nueva"; return false; }

        const bool marksOk = (cp->sharpEdges == m->sharpEdges) && (cp->seamEdges == m->seamEdges);
        printf("      [dupmarcas] A copia '%s': sharp %d (orig %d), seam %d (orig %d) -> %s\n",
               cp->name.c_str(), (int)cp->sharpEdges.size(), shOrig,
               (int)cp->seamEdges.size(), seOrig, marksOk ? "IDENTICAS OK" : "DIFIEREN <-- MAL");
        if (!marksOk) ok = false;

        // las anims: misma cantidad, mismos keyframes, y BUFFERS PROPIOS (no compartidos)
        bool animOk = ((int)cp->animations.size() == anOrig);
        bool buffersOwn = true, sameContent = true;
        for (size_t a = 0; a < cp->animations.size() && a < m->animations.size(); a++) {
            VertexAnimation* x = cp->animations[a]; VertexAnimation* y = m->animations[a];
            if (!x || !y || x->frames.size() != y->frames.size()) { animOk = false; continue; }
            if (x == y) buffersOwn = false;
            for (size_t k = 0; k < x->frames.size(); k++) {
                const VertexFrame* fx = x->frames[k]; const VertexFrame* fy = y->frames[k];
                if (!fx || !fy) { animOk = false; continue; }
                if (fx == fy || (fx->positions && fx->positions == fy->positions)) buffersOwn = false;
                if (fx->frame != fy->frame) sameContent = false;
                if (fx->positions && fy->positions && y->vcount > 0 &&
                    memcmp(fx->positions, fy->positions, sizeof(GLfloat) * (size_t)y->vcount * 3) != 0)
                    sameContent = false;
            }
        }
        printf("      [dupmarcas] A anims de la copia=%d (orig %d) keyframes iguales=%s buffers propios (sin doble free)=%s\n",
               (int)cp->animations.size(), anOrig, (animOk && sameContent) ? "SI OK" : "NO <-- MAL",
               buffersOwn ? "SI OK" : "NO <-- MAL");
        if (!animOk || !sameContent || !buffersOwn) ok = false;

        // y la copia se GUARDA con sus marcas (el .w3dm es el formato real)
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(cp, txt, &av)) { err = "dupmarks: no pude escribir el .w3dm de la copia"; return false; }
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            for (size_t i = 0; i < av.size(); i++) printf("      [dupmarcas] aviso del escritor: %s\n", av[i].c_str());
            printf("      [dupmarcas] A .w3dm de la copia: bloques SHARP+SEAM %s | avisos=%d\n",
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            if (!has || !av.empty()) ok = false;
        }

        // --- B) GEOMETRIA SUELTA: borrar una esquina del plano deja dos aristas ---
        DeselectAll(); ObjSelects.clear();
        if (!W3dRunCommand("add plane", e2))    { err = "dupmarcas: " + e2; return false; }
        Mesh* s = ScriptActiveMesh();
        if (!s) { err = "dupmarks: no hay malla activa (B)"; return false; }
        s->SetNameObj("ConSueltos");
        if (!W3dRunCommand("mode edit", e2))    { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode vertex", e2)) { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))    { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("select vert 0", e2))  { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("editdelete", e2))   { err = "dupmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))  { err = "dupmarcas: " + e2; return false; }
        const int lEOrig = (int)s->looseEdges.size(), lVOrig = (int)s->looseVerts.size();
        if (lEOrig == 0 && lVOrig == 0)
            { err = "dupmarks: el borrado del vertice no dejo geometria suelta"; return false; }
        DeselectAll(); ActiveObj = s; s->Select();
        ObjSelects.clear(); ObjSelects.push_back(s);
        before.clear(); W3dAllObjects(SceneCollection, before);
        DuplicatedObject();
        state = editNavigation;
        Mesh* cs = NULL;
        { std::vector<Object*> now; W3dAllObjects(SceneCollection, now);
          for (size_t i = 0; i < now.size() && !cs; i++) {
              bool was = false;
              for (size_t k = 0; k < before.size(); k++) if (before[k] == now[i]) was = true;
              if (!was && now[i]->getType() == ObjectType::mesh) cs = (Mesh*)now[i];
          } }
        if (!cs) { err = "dupmarks: Shift+D no dejo ninguna malla nueva (B)"; return false; }
        const bool looseOk = (cs->looseEdges == s->looseEdges) && (cs->looseVerts == s->looseVerts);
        printf("      [dupmarcas] B copia de la geometria suelta: looseEdges %d (orig %d) looseVerts %d (orig %d) -> %s\n",
               (int)cs->looseEdges.size(), lEOrig, (int)cs->looseVerts.size(), lVOrig,
               looseOk ? "OK" : "SE PERDIO <-- MAL");
        if (!looseOk) ok = false;

        if (!ok) { err = "dupmarks: Shift+D sigue tirando marcas / geometria suelta / vertex anims"; return false; }
        printf("      [dupmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  sepmarcas: SEPARATE (P) se lleva las costuras QUE LE TOCAN
    // ------------------------------------------------------------------------
    //  La otra mitad del mismo fallo: SeparateSelectionEdit usa el clon de
    //  W3dDuplicateOne, asi que la parte separada salia SIN una sola costura.
    //  Y el arreglo no es copiar el set entero a ciegas: la parte separada tiene
    //  que quedarse con LAS ARISTAS QUE SON SUYAS. Con la copia ciega el pedazo
    //  se lleva 12 marcas de las cuales 8 no son aristas de el, y el escritor
    //  las tira con aviso en cada guardado (ruido eterno por algo que no existe).
    //  Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "sepmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [sepmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;

        std::string e2;
        if (!W3dRunCommand("add cube", e2))      { err = "sepmarcas: " + e2; return false; }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "sepmarks: no hay malla activa"; return false; }
        m->SetNameObj("Cubo Costurado");
        if (!W3dRunCommand("mode edit", e2))     { err = "sepmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "sepmarcas: " + e2; return false; }
        if (!W3dRunCommand("select all", e2))    { err = "sepmarcas: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "sepmarcas: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))    { err = "sepmarcas: " + e2; return false; }
        const int all = (int)m->seamEdges.size();
        printf("      [sepmarcas] cubo con TODAS las aristas marcadas: seam=%d sharp=%d\n",
               all, (int)m->sharpEdges.size());
        if (all < 12) { err = "sepmarks: no se marcaron las 12 aristas del cubo"; return false; }

        if (!W3dRunCommand("selmode face", e2))  { err = "sepmarcas: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))   { err = "sepmarcas: " + e2; return false; }
        if (!W3dRunCommand("select face 0", e2)) { err = "sepmarcas: " + e2; return false; }
        std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
        if (!W3dRunCommand("separate", e2))      { err = "sepmarcas: " + e2; return false; }
        Mesh* p = NULL;
        { std::vector<Object*> now; W3dAllObjects(SceneCollection, now);
          for (size_t i = 0; i < now.size() && !p; i++) {
              bool was = false;
              for (size_t k = 0; k < before.size(); k++) if (before[k] == now[i]) was = true;
              if (!was && now[i]->getType() == ObjectType::mesh) p = (Mesh*)now[i];
          } }
        if (!p) { err = "sepmarks: Separate no dejo ninguna malla nueva"; return false; }

        // la parte separada es UNA cara: 4 aristas -> tiene que traer EXACTAMENTE
        // sus 4 costuras (0 = el bug de siempre; 12 = la copia ciega)
        const int edges = (int)p->edges.size() / 2;
        printf("      [sepmarcas] parte separada '%s': verts=%d caras=%d aristas=%d | seam=%d sharp=%d\n",
               p->name.c_str(), p->vertexSize, (int)p->faces3d.size(), edges,
               (int)p->seamEdges.size(), (int)p->sharpEdges.size());
        if ((int)p->seamEdges.size() != edges || (int)p->sharpEdges.size() != edges) {
            printf("      [sepmarcas] esperaba %d de cada una (las aristas de ESTA parte) <-- MAL\n", edges);
            ok = false;
        }
        if (p->seamEdges.empty()) printf("      [sepmarcas] (la parte separada salio SIN costuras: el bug del dueno)\n");

        // el escritor es el juez: ni una marca huerfana en la parte NI en el original
        for (int q = 0; q < 2; q++) {
            Mesh* t = q ? m : p;
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(t, txt, &av)) { err = "sepmarks: no pude escribir el .w3dm"; return false; }
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            for (size_t i = 0; i < av.size(); i++)
                printf("      [sepmarcas] aviso del escritor sobre '%s': %s\n", t->name.c_str(), av[i].c_str());
            printf("      [sepmarcas] .w3dm de '%s': bloques SHARP+SEAM %s | avisos=%d\n",
                   t->name.c_str(), has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            if (!has || !av.empty()) ok = false;
        }
        if (!ok) { err = "sepmarks: Separate sigue sin llevarse (bien) las costuras"; return false; }
        printf("      [sepmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  delmarcas: BORRAR EN EDIT MODE poda las marcas que dejaron de ser arista
    // ------------------------------------------------------------------------
    //  Delete en Edit Mode es la operacion MAS frecuente y era la que nadie
    //  podaba: DeleteSelectionEdit reconstruye faces3d/looseEdges/looseVerts y
    //  nunca tiraba las sharp/seam que se quedaron sin arista. Caso de regresion: marcar una arista, borrar un extremo y el escritor tirando
    //  "no pude guardar N border(s) SHARP" EN CADA GUARDADO, para siempre.
    //  Ahora la poda vive en ComputeBorders (el unico lugar donde se recalculan
    //  las aristas), asi que Delete la hereda por donde entre.
    //  Cubre los 4 caminos del menu Delete: Vertices, Edges, Faces y borrar TODO.
    //  Escena POR DEFECTO (nada de RestartScene).
    // ========================================================================
    if (cmd == "delmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [delmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        // marca la arista 0 (seam + sharp) de un cubo nuevo y devuelve la malla +
        // los dos EXTREMOS de esa arista como indices de vertice EDITABLE.
        #define DELM_CUBE(mm, va, vb) \
            if (!W3dRunCommand("add cube", e2))      { err = "delmarcas: " + e2; return false; } \
            mm = ScriptActiveMesh(); \
            if (!mm) { err = "delmarks: no hay malla activa"; return false; } \
            if (!W3dRunCommand("mode edit", e2))     { err = "delmarcas: " + e2; return false; } \
            if (!W3dRunCommand("selmode edge", e2))  { err = "delmarcas: " + e2; return false; } \
            if (!W3dRunCommand("select none", e2))   { err = "delmarcas: " + e2; return false; } \
            if (!W3dRunCommand("select edge 0", e2)) { err = "delmarcas: " + e2; return false; } \
            if (!W3dRunCommand("seam mark", e2))     { err = "delmarcas: " + e2; return false; } \
            if (!W3dRunCommand("sharp mark", e2))    { err = "delmarcas: " + e2; return false; } \
            mm->EnsureEdit(); \
            if (!mm->edit || mm->edit->NumEdges() < 1) { err = "delmarks: la edit mesh no tiene aristas"; return false; } \
            va = mm->edit->lineIdx[0]; vb = mm->edit->lineIdx[1]; \
            if ((int)mm->sharpEdges.size() != 1 || (int)mm->seamEdges.size() != 1) \
                { err = "delmarks: no quedo marcada exactamente 1 arista"; return false; }

        // el escritor es el juez final: sin marcas huerfanas NO tiene nada que avisar
        #define DELM_JUDGE(mm, label) { \
            std::string txt; std::vector<std::string> av; \
            if (!W3dMeshWrite(mm, txt, &av)) { err = "delmarks: no pude escribir el .w3dm"; return false; } \
            for (size_t i = 0; i < av.size(); i++) printf("      [delmarcas] aviso del escritor: %s\n", av[i].c_str()); \
            printf("      [delmarcas] %s: sharp=%d seam=%d | avisos del escritor=%d %s\n", \
                   label, (int)mm->sharpEdges.size(), (int)mm->seamEdges.size(), \
                   (int)av.size(), av.empty() ? "OK" : "<-- MAL"); \
            if (!av.empty()) ok = false; \
        }

        // --- A) DELETE > VERTICES: se borra UN EXTREMO de la arista marcada ----
        //     La arista deja de existir (y las 3 caras de esa esquina con ella).
        {
            Mesh* m = NULL; int va = -1, vb = -1;
            DELM_CUBE(m, va, vb)
            (void)vb;
            if (!W3dRunCommand("selmode vertex", e2)) { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))    { err = "delmarcas: " + e2; return false; }
            char c[64]; sprintf(c, "select vert %d", va);
            if (!W3dRunCommand(c, e2))                { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("editdelete", e2))     { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("mode object", e2))    { err = "delmarcas: " + e2; return false; }
            const bool pruned = m->sharpEdges.empty() && m->seamEdges.empty();
            printf("      [delmarcas] A Delete>Vertices: la marca quedo %s\n",
                   pruned ? "PODADA OK" : "VIVA sin arista <-- MAL");
            if (!pruned) ok = false;
            DELM_JUDGE(m, "A Delete>Vertices")
        }

        // --- B) DELETE > EDGES: la ARISTA marcada se va y sus dos extremos QUEDAN.
        //     Es la variante FANTASMA: mirar solo si las POSICIONES siguen vivas da
        //     "si" y la marca se escribia sobre una arista que ya no esta.
        {
            Mesh* m = NULL; int va = -1, vb = -1;
            DELM_CUBE(m, va, vb)
            (void)va; (void)vb;
            if (!W3dRunCommand("editdelete", e2))  { err = "delmarcas: " + e2; return false; } // modo edge, arista 0 sel
            if (!W3dRunCommand("mode object", e2)) { err = "delmarcas: " + e2; return false; }
            const bool pruned = m->sharpEdges.empty() && m->seamEdges.empty();
            const bool vertsLive = (m->vertexSize > 0);
            printf("      [delmarcas] B Delete>Edges (posiciones vivas, arista no): verts=%d marca %s\n",
                   m->vertexSize, pruned ? "PODADA OK" : "VIVA (fantasma) <-- MAL");
            if (!pruned || !vertsLive) ok = false;
            DELM_JUDGE(m, "B Delete>Edges")
        }

        // --- C) DELETE > FACES: las marcas siguen mientras su arista tenga caras.
        {
            Mesh* m = NULL; int va = -1, vb = -1;
            DELM_CUBE(m, va, vb)
            (void)va; (void)vb;
            if (!W3dRunCommand("selmode face", e2))  { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))   { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("select face 0", e2)) { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("editdelete", e2))    { err = "delmarcas: " + e2; return false; }
            const bool shared = m->faces3d.size() == 5 && m->looseEdges.empty() &&
                                m->sharpEdges.size() == 1 && m->seamEdges.size() == 1;
            if (!shared) ok = false;
            DELM_JUDGE(m, "C Delete>Faces (arista compartida)")
            if (!W3dRunCommand("select all", e2))    { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("editdelete", e2))    { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("mode object", e2))   { err = "delmarcas: " + e2; return false; }
            if (!m->sharpEdges.empty() || !m->seamEdges.empty() || !m->looseEdges.empty()) ok = false;
            DELM_JUDGE(m, "C Delete>Faces (sin caras)")
        }

        // --- D) BORRAR TODA LA GEOMETRIA: no queda ni un punto -> ninguna marca
        //     puede sobrevivir. Esta es la rama que dejaba los sets vivos y el
        //     escritor avisando por algo que ya no existe, para siempre.
        {
            Mesh* m = NULL; int va = -1, vb = -1;
            DELM_CUBE(m, va, vb)
            (void)va; (void)vb;
            if (!W3dRunCommand("selmode vertex", e2)) { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("select all", e2))     { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("editdelete", e2))     { err = "delmarcas: " + e2; return false; }
            if (!W3dRunCommand("mode object", e2))    { err = "delmarcas: " + e2; return false; }
            const bool empty = (m->vertexSize == 0 && m->faces3d.empty());
            const bool pruned = m->sharpEdges.empty() && m->seamEdges.empty();
            printf("      [delmarcas] D borrar TODO: malla vacia=%s marcas %s\n",
                   empty ? "si" : "NO <-- MAL", pruned ? "PODADAS OK" : "VIVAS <-- MAL");
            if (!empty || !pruned) ok = false;
            DELM_JUDGE(m, "D borrar TODO")
        }

        // --- E) EL ESCRITOR SOLO, sin la poda: se le inyecta a mano una marca sobre
        //     una arista que NO existe pero cuyas dos POSICIONES si (la diagonal de
        //     una cara del cubo). Antes la escribia como si nada -esa es la variante
        //     fantasma-; ahora tiene que negarse Y avisar, y el aviso NO puede
        //     afirmar que "se movio el vertice" (aca no se movio nada).
        {
            if (!W3dRunCommand("add cube", e2)) { err = "delmarcas: " + e2; return false; }
            Mesh* m = ScriptActiveMesh();
            if (!m || !m->vertex || m->faces3d.empty() || m->faces3d[0].idx.size() < 3)
                { err = "delmarks: el cubo no tiene caras (E)"; return false; }
            const int d0 = m->faces3d[0].idx[0], d1 = m->faces3d[0].idx[2]; // DIAGONAL: no es arista
            m->sharpEdges.insert(Mesh::SharpEdgeKey(&m->vertex[d0*3], &m->vertex[d1*3]));
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "delmarks: no pude escribir el .w3dm (E)"; return false; }
            const bool noBlock = (txt.find("\nSHARP ") == std::string::npos);
            bool notice = false, lies = false;
            for (size_t i = 0; i < av.size(); i++) {
                printf("      [delmarcas] aviso del escritor: %s\n", av[i].c_str());
                if (av[i].find("SHARP") != std::string::npos) notice = true;
                if (av[i].find("se movio el vertice") != std::string::npos) lies = true;
            }
            printf("      [delmarcas] E marca sobre una DIAGONAL (posiciones vivas, arista no): "
                   "escrita=%s aviso=%s el aviso miente=%s\n",
                   noBlock ? "NO OK" : "SI (fantasma) <-- MAL",
                   notice ? "SI OK" : "NO <-- MAL", lies ? "SI <-- MAL" : "no OK");
            if (!noBlock || !notice || lies) ok = false;
        }
        #undef DELM_CUBE
        #undef DELM_JUDGE

        if (!ok) { err = "delmarks: borrar en Edit Mode sigue dejando marcas sin arista"; return false; }
        printf("      [delmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  modmarcas: APPLY MODIFIER (Subdivision) no deja marcas huerfanas
    // ------------------------------------------------------------------------
    //  ApplyActiveModifier (rama "otros tipos": Subdivision / Screw) realoca
    //  vertex/normals/uv/getColor y pisa faces3d SIN guard ni poda.
    //   - Catmull-Clark MUEVE los verts originales -> TODAS las claves quedan
    //     huerfanas y de golpe.
    //   - Simple es peor porque es SILENCIOSO: las posiciones sobreviven intactas
    //     pero cada arista marcada quedo PARTIDA EN DOS, asi que la marca apunta a
    //     una arista que no existe (y las dos mitades no heredan nada).
    //  Los dos casos los cierra la poda de ComputeBorders (via GenerateRender).
    // ========================================================================
    if (cmd == "modmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [modmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        for (int simple = 0; simple < 2; simple++) {
            const char* name = simple ? "Simple" : "Catmull-Clark";
            if (!W3dRunCommand("add cube", e2))     { err = "modmarcas: " + e2; return false; }
            Mesh* m = ScriptActiveMesh();
            if (!m) { err = "modmarks: no hay malla activa"; return false; }
            if (!W3dRunCommand("mode edit", e2))    { err = "modmarcas: " + e2; return false; }
            if (!W3dRunCommand("selmode edge", e2)) { err = "modmarcas: " + e2; return false; }
            if (!W3dRunCommand("select all", e2))   { err = "modmarcas: " + e2; return false; }
            if (!W3dRunCommand("seam mark", e2))    { err = "modmarcas: " + e2; return false; }
            if (!W3dRunCommand("sharp mark", e2))   { err = "modmarcas: " + e2; return false; }
            if (!W3dRunCommand("mode object", e2))  { err = "modmarcas: " + e2; return false; }
            const int shPrev = (int)m->sharpEdges.size();
            if (shPrev < 12) { err = "modmarks: no se marcaron las 12 aristas del cubo"; return false; }
            // posiciones de ANTES: sirven para distinguir los dos modos (Simple no las mueve)
            std::vector<GLfloat> posPrev(m->vertex, m->vertex + (size_t)m->vertexSize * 3);

            if (!W3dRunCommand("modadd subsurf", e2)) { err = "modmarcas: " + e2; return false; }
            char c[64]; sprintf(c, "modsub 1 %d", simple);
            if (!W3dRunCommand(c, e2))                { err = "modmarcas: " + e2; return false; }
            if (!W3dRunCommand("modapply", e2))       { err = "modmarcas: " + e2; return false; }

            // Simple conserva las 8 esquinas originales; Catmull-Clark las mueve todas.
            int kept = 0;
            for (size_t i = 0; i + 2 < posPrev.size(); i += 3)
                for (int j = 0; j < m->vertexSize; j++)
                    if (memcmp(&posPrev[i], &m->vertex[j*3], 12) == 0) { kept++; break; }
            const bool pruned = m->sharpEdges.empty() && m->seamEdges.empty();
            printf("      [modmarcas] %s: verts %d -> %d | esquinas originales que sobreviven=%d | marcas %s\n",
                   name, (int)(posPrev.size()/3), m->vertexSize, kept,
                   pruned ? "PODADAS OK" : "VIVAS sin arista <-- MAL");
            if (!pruned) ok = false;
            // el caso Simple SOLO prueba algo si las posiciones de verdad sobrevivieron
            if (simple && kept == 0) { err = "modmarks: Simple movio las esquinas (el caso silencioso no se probaria)"; return false; }

            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "modmarks: no pude escribir el .w3dm"; return false; }
            for (size_t i = 0; i < av.size(); i++) printf("      [modmarcas] aviso del escritor: %s\n", av[i].c_str());
            printf("      [modmarcas] %s .w3dm: bloque SHARP %s | avisos=%d %s\n", name,
                   (txt.find("\nSHARP ") == std::string::npos) ? "ausente OK" : "PRESENTE (fantasma) <-- MAL",
                   (int)av.size(), av.empty() ? "OK" : "<-- MAL");
            if (!av.empty() || txt.find("\nSHARP ") != std::string::npos) ok = false;
        }

        if (!ok) { err = "modmarks: Apply Modifier sigue dejando marcas sin arista"; return false; }
        printf("      [modmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  movmarcas: un MOVIMIENTO RE-ANCLA, NO poda (el orden importa)
    // ------------------------------------------------------------------------
    //  La poda vive en ComputeBorders y un move tambien termina ahi, asi que sin
    //  el orden correcto mover un vertice BORRARIA la marca en vez de seguirla:
    //  al empezar a mover, las claves (por POSICION) apuntan al lugar VIEJO y
    //  toda marca parece huerfana. El guard W3dMoveVerts re-ancla al cerrarse y
    //  mientras esta abierto la poda se saltea. Este test es el que se rompe si
    //  alguien invierte ese orden.
    //  Tambien cubre el UNDO del move, que es la MISMA clase de bug por la otra
    //  puerta (EditMoveUndo devolvia las posiciones sin re-anclar nada).
    // ========================================================================
    if (cmd == "movmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [movmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        if (!W3dRunCommand("add cube", e2))      { err = "movmarcas: " + e2; return false; }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "movmarks: no hay malla activa"; return false; }
        if (!W3dRunCommand("mode edit", e2))     { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))   { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("select edge 0", e2)) { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))    { err = "movmarcas: " + e2; return false; }
        m->EnsureEdit();
        if (!m->edit || m->edit->NumEdges() < 1) { err = "movmarks: la edit mesh no tiene aristas"; return false; }
        const int va = m->edit->lineIdx[0];
        if ((int)m->sharpEdges.size() != 1 || (int)m->seamEdges.size() != 1)
            { err = "movmarks: no quedo marcada exactamente 1 arista"; return false; }
        const std::string oldKey = *m->sharpEdges.begin();

        // --- A) mover UN SOLO extremo de la arista marcada (la topologia no cambia:
        //     la arista SIGUE existiendo, solo que en otro lugar) --------------
        if (!W3dRunCommand("selmode vertex", e2)) { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))    { err = "movmarcas: " + e2; return false; }
        { char c[64]; sprintf(c, "select vert %d", va);
          if (!W3dRunCommand(c, e2)) { err = "movmarcas: " + e2; return false; } }
        if (!W3dRunCommand("move 1.5", e2))       { err = "movmarcas: " + e2; return false; }
        const bool viveA = ((int)m->sharpEdges.size() == 1 && (int)m->seamEdges.size() == 1);
        const bool reanchored = viveA && (*m->sharpEdges.begin() != oldKey);
        printf("      [movmarcas] A mover 1 extremo: marcas sharp=%d seam=%d | clave %s\n",
               (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
               !viveA ? "PODADA <-- MAL (un move no poda)"
                      : (reanchored ? "RE-ANCLADA a la posicion nueva OK" : "SIN MOVER <-- MAL"));
        if (!viveA || !reanchored) ok = false;
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "movmarks: no pude escribir el .w3dm (A)"; return false; }
            for (size_t i = 0; i < av.size(); i++) printf("      [movmarcas] aviso del escritor: %s\n", av[i].c_str());
            const bool has = (txt.find("\nSHARP ") != std::string::npos) && (txt.find("\nSEAM ") != std::string::npos);
            printf("      [movmarcas] A .w3dm: bloques SHARP+SEAM %s | avisos=%d %s\n",
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size(), av.empty() ? "OK" : "<-- MAL");
            if (!has || !av.empty()) ok = false;
        }

        // --- B) CTRL+Z del move: las posiciones vuelven, la marca tambien tiene que
        //     volver a la clave vieja (y NO puede podarse en el camino) ---------
        if (!W3dRunCommand("undo", e2)) { err = "movmarcas: " + e2; return false; }
        const bool viveB = ((int)m->sharpEdges.size() == 1 && (int)m->seamEdges.size() == 1);
        const bool turn = viveB && (*m->sharpEdges.begin() == oldKey);
        printf("      [movmarcas] B undo del move: marcas sharp=%d seam=%d | clave %s\n",
               (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
               !viveB ? "PODADA <-- MAL" : (turn ? "de vuelta en la original OK" : "NO VOLVIO <-- MAL"));
        if (!viveB || !turn) ok = false;

        // --- C) mover TODA la malla (Apply-like: se mueven los 8 verts a la vez) --
        if (!W3dRunCommand("select all", e2)) { err = "movmarcas: " + e2; return false; }
        if (!W3dRunCommand("move 3.0", e2))   { err = "movmarcas: " + e2; return false; }
        const bool viveC = ((int)m->sharpEdges.size() == 1 && (int)m->seamEdges.size() == 1);
        printf("      [movmarcas] C mover la malla entera: marcas sharp=%d seam=%d %s\n",
               (int)m->sharpEdges.size(), (int)m->seamEdges.size(), viveC ? "OK" : "<-- MAL");
        if (!viveC) ok = false;
        if (!W3dRunCommand("mode object", e2)) { err = "movmarcas: " + e2; return false; }
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "movmarks: no pude escribir el .w3dm (C)"; return false; }
            for (size_t i = 0; i < av.size(); i++) printf("      [movmarcas] aviso del escritor: %s\n", av[i].c_str());
            const bool has = (txt.find("\nSHARP ") != std::string::npos) && (txt.find("\nSEAM ") != std::string::npos);
            printf("      [movmarcas] C .w3dm: bloques SHARP+SEAM %s | avisos=%d %s\n",
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size(), av.empty() ? "OK" : "<-- MAL");
            if (!has || !av.empty()) ok = false;
        }

        // --- D) EL ESTADO INTERMEDIO: alguien recalcula los bordes CON EL GUARD
        //     TODAVIA ABIERTO (pasa de verdad: el restore del loop cut lo hacia).
        //     Ahi las claves apuntan al lugar VIEJO y TODA marca parece huerfana:
        //     si la poda no se saltea, mover BORRA la marca en vez de seguirla.
        //     Se reproduce a mano porque es exactamente el orden que hay que
        //     proteger, no un efecto secundario de ninguna herramienta.
        if (m->sharpEdges.empty()) {
            printf("      [movmarcas] D no se corre: ya no queda ninguna marca viva <-- MAL\n");
            ok = false;
        } else {
            const std::string keyPrev = *m->sharpEdges.begin();
            {
                W3dMoveVerts mv(m);
                for (int i = 0; i < m->vertexSize; i++) m->vertex[i*3] += 0.75f; // mover TODO en X
                m->ComputeBorders();   // <-- recalculo A MEDIO MOVER (guard abierto)
            }                          // <-- recien aca se re-ancla
            m->ComputeBorders();       // y aca ya se puede podar
            const bool viveD = ((int)m->sharpEdges.size() == 1 && (int)m->seamEdges.size() == 1);
            const bool moved = viveD && (*m->sharpEdges.begin() != keyPrev);
            printf("      [movmarcas] D recalculo con el guard ABIERTO: marcas sharp=%d seam=%d | clave %s\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
                   !viveD ? "PODADA a mitad del movimiento <-- MAL"
                          : (moved ? "siguio al vertice OK" : "NO SE MOVIO <-- MAL"));
            if (!viveD || !moved) ok = false;
        }

        if (!ok) { err = "movmarks: mover vertices dejo de re-anclar las marcas (o las poda)"; return false; }
        printf("      [movmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  joinmarcas: JOIN (Ctrl+J) trae las costuras de la malla ANEXADA
    // ------------------------------------------------------------------------
    //  Mesh::AppendMeshTransformed mergeaba faces3d, materialsGroup,
    //  looseEdges, looseVerts, vertCtrlPoint, vertexGroups y uvGroups, y NO
    //  mergeaba sharpEdges ni seamEdges. Las de 'this' sobreviven (sus
    //  posiciones no se mueven), las de 'otra' se perdian ENTERAS y en silencio.
    //  Repro: dos cubos, marcar seams en el B, seleccionar B y A con A activo,
    //  Ctrl+J. Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "joinmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [joinmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;

        std::string e2;
        // --- A: el objeto ACTIVO del join. Le marco UNA arista para comprobar
        //        de paso que las suyas tampoco se pierden.
        if (!W3dRunCommand("add cube", e2))      { err = "joinmarcas: " + e2; return false; }
        Mesh* A = ScriptActiveMesh(); if (!A) { err = "joinmarks: sin malla A"; return false; }
        A->SetNameObj("CuboA");
        if (!W3dRunCommand("mode edit", e2))     { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))   { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("select edge 0", e2)) { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))   { err = "joinmarcas: " + e2; return false; }
        const int seA = (int)A->seamEdges.size();

        // --- B: CORRIDO y ROTADO (asi la matriz del join no es la identidad y el
        //        test prueba de verdad que las marcas viajan por M), TODO marcado
        if (!W3dRunCommand("add cube", e2))      { err = "joinmarcas: " + e2; return false; }
        Mesh* B = ScriptActiveMesh(); if (!B) { err = "joinmarks: sin malla B"; return false; }
        B->SetNameObj("CuboB");
        if (!W3dRunCommand("objpos 3 1 -2", e2)) { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("objrot 30", e2))     { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode edit", e2))     { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("select all", e2))    { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))    { err = "joinmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))   { err = "joinmarcas: " + e2; return false; }
        const int seB = (int)B->seamEdges.size(), shB = (int)B->sharpEdges.size();
        if (seB < 12 || shB < 12) { err = "joinmarks: B no quedo con sus 12 aristas marcadas"; return false; }

        // Ctrl+J de verdad: B y A seleccionados y A ACTIVO (ese es el repro; el ACTIVO es el
        // que sobrevive y recibe la geometria del otro). ActiveObj se fija DESPUES de los dos
        // Select() a proposito: Select() deja activo al ultimo que se selecciono.
        state = editNavigation; InteractionMode = ObjectMode;
        DeselectAll();
        B->Select(); A->Select();
        ActiveObj = A;
        ObjSelects.clear(); ObjSelects.push_back(A); ObjSelects.push_back(B);
        const int vPrev = A->vertexSize;
        JoinObjects();
        printf("      [joinmarcas] Ctrl+J: '%s' verts %d -> %d\n", A->name.c_str(), vPrev, A->vertexSize);
        if (A->vertexSize <= vPrev) { err = "joinmarks: el join no anexo nada (el test no probaria nada)"; return false; }
        printf("      [joinmarcas] tras Ctrl+J: seam %d (A tenia %d, B traia %d) | sharp %d (B traia %d)\n",
               (int)A->seamEdges.size(), seA, seB, (int)A->sharpEdges.size(), shB);
        if ((int)A->seamEdges.size() < seA + seB) { printf("      [joinmarcas] las costuras de B NO llegaron <-- MAL\n"); ok = false; }
        if ((int)A->sharpEdges.size() < shB)      { printf("      [joinmarcas] los sharp de B NO llegaron <-- MAL\n"); ok = false; }

        // y caen sobre PUNTOS REALES de la malla unida: el escritor no puede tener
        // nada que decir, y releer el .w3dm tiene que dar los MISMOS sets
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(A, txt, &av)) { err = "joinmarks: no pude escribir el .w3dm de la unida"; return false; }
            for (size_t i = 0; i < av.size(); i++) printf("      [joinmarcas] aviso del escritor: %s\n", av[i].c_str());
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            printf("      [joinmarcas] .w3dm de la unida: bloques SHARP+SEAM %s | avisos=%d\n",
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            if (!has || !av.empty()) ok = false;
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo info;
            if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "joinmarks: no pude releer el .w3dm"; return false; }
            const bool equal = (r->sharpEdges == A->sharpEdges) && (r->seamEdges == A->seamEdges);
            printf("      [joinmarcas] round-trip de las marcas: %s\n", equal ? "IDENTICAS OK" : "DIFIEREN <-- MAL");
            if (!equal) ok = false;
        }
        if (!ok) { err = "joinmarks: Ctrl+J sigue tirando las marcas de la malla anexada"; return false; }
        printf("      [joinmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  setorigen: OBJECT > SET ORIGIN mueve vertex[] CON guard y CON undo
    // ------------------------------------------------------------------------
    //  ScrollVertices escribia m->vertex[i*3] += d a mano y solo llamaba
    //  ComputeBorders: es EXACTAMENTE el bug del Apply Scale, por la otra puerta
    //  del menu (las tres entradas del submenu Set Origin pasan por ahi). Marcar
    //  costuras, mover el cursor 3D, Set Origin > Origin to 3D Cursor y guardar
    //  tiraba el aviso "su posicion ya no es un punto de la malla" y el .w3dm
    //  salia sin SHARP ni SEAM.
    //  Y de paso lo otro que faltaba en el mismo sitio: NO capturaba undo, o sea
    //  que Ctrl+Z no devolvia la geometria desplazada (ni el origen movido).
    //  Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "setorigin") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [setorigen] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;

        std::string e2;
        if (!W3dRunCommand("add cube", e2))      { err = "setorigen: " + e2; return false; }
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "setorigin: no hay malla activa"; return false; }
        m->SetNameObj("CuboOrigen");
        if (!W3dRunCommand("mode edit", e2))     { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))   { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("select edge 0", e2)) { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("select edge 2", e2)) { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))    { err = "setorigen: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))   { err = "setorigen: " + e2; return false; }
        const int shPrev = (int)m->sharpEdges.size(), prev = (int)m->seamEdges.size();
        if (shPrev < 1 || prev < 1) { err = "setorigin: no se marco ningun borde"; return false; }

        DeselectAll(); ActiveObj = m; m->Select();
        ObjSelects.clear(); ObjSelects.push_back(m);

        // ---- A) Origin to 3D Cursor (la entrada del repro) --------------------
        std::vector<GLfloat> geoPrev(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
        Vector3 posPrev = m->pos;
        cursor3D.pos = Vector3(1.0f, 2.0f, 3.0f);   // "mover el cursor 3D"
        SetOriginToCursor();                         // == Object > Set Origin > Origin to 3D Cursor
        const bool didMove = memcmp(&geoPrev[0], m->vertex, geoPrev.size() * sizeof(GLfloat)) != 0;
        printf("      [setorigen] A movio la geometria: %s | origen %.2f %.2f %.2f -> %.2f %.2f %.2f\n",
               didMove ? "si OK" : "NO (el caso no prueba nada) <-- MAL",
               posPrev.x, posPrev.y, posPrev.z, m->pos.x, m->pos.y, m->pos.z);
        if (!didMove) ok = false;
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "setorigin: no pude escribir el .w3dm"; return false; }
            const bool hasSharp = txt.find("\nSHARP ") != std::string::npos;
            const bool hasSeam  = txt.find("\nSEAM ")  != std::string::npos;
            for (size_t i = 0; i < av.size(); i++) printf("      [setorigen] aviso del escritor: %s\n", av[i].c_str());
            printf("      [setorigen] A sharp=%d seam=%d (eran %d/%d) | .w3dm: SHARP %s, SEAM %s | avisos=%d\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(), shPrev, prev,
                   hasSharp ? "OK" : "AUSENTE <-- MAL", hasSeam ? "OK" : "AUSENTE <-- MAL", (int)av.size());
            if (!hasSharp || !hasSeam || !av.empty()) ok = false;
            if ((int)m->sharpEdges.size() != shPrev || (int)m->seamEdges.size() != prev) ok = false;
        }
        // ---- A2) Ctrl+Z devuelve LA GEOMETRIA Y EL ORIGEN, en UN SOLO paso ----
        {
            UndoUndo();
            const bool geoReturns = (m->vertexSize * 3 == (int)geoPrev.size()) &&
                                   memcmp(&geoPrev[0], m->vertex, geoPrev.size() * sizeof(GLfloat)) == 0;
            const bool posReturns = (m->pos.x == posPrev.x && m->pos.y == posPrev.y && m->pos.z == posPrev.z);
            printf("      [setorigen] A2 Ctrl+Z: geometria %s | origen %s (%.2f %.2f %.2f)\n",
                   geoReturns ? "VUELVE OK" : "NO VUELVE <-- MAL",
                   posReturns ? "VUELVE OK" : "NO VUELVE <-- MAL", m->pos.x, m->pos.y, m->pos.z);
            if (!geoReturns || !posReturns) ok = false;
        }
        // ---- B) Geometry to Origin: la otra entrada, mismo embudo -------------
        {
            // primero se corre la geometria (Apply Location la hornea), sino el baricentro ya
            // esta en el origen y "Geometry to Origin" no mueve nada: el caso no probaria nada
            if (!W3dRunCommand("objpos 2 -1 0", e2))  { err = "setorigen: " + e2; return false; }
            if (!W3dRunCommand("apply location", e2)) { err = "setorigen: " + e2; return false; }
            std::vector<GLfloat> g2(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
            SetOriginGeometryToOrigin();
            const bool moved2 = memcmp(&g2[0], m->vertex, g2.size() * sizeof(GLfloat)) != 0;
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "setorigin: no pude escribir el .w3dm (B)"; return false; }
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            printf("      [setorigen] B Geometry to Origin: movio=%s sharp=%d seam=%d | bloques %s | avisos=%d\n",
                   moved2 ? "si" : "no", (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            for (size_t i = 0; i < av.size(); i++) printf("      [setorigen] aviso del escritor: %s\n", av[i].c_str());
            if (!has || !av.empty()) ok = false;
            if ((int)m->sharpEdges.size() != shPrev || (int)m->seamEdges.size() != prev) ok = false;
            if (moved2) {
                UndoUndo();
                const bool returns = memcmp(&g2[0], m->vertex, g2.size() * sizeof(GLfloat)) == 0;
                printf("      [setorigen] B2 Ctrl+Z: geometria %s\n", returns ? "VUELVE OK" : "NO VUELVE <-- MAL");
                if (!returns) ok = false;
            }
        }
        if (!ok) { err = "setorigin: Set Origin sigue tirando las marcas y/o sin undo"; return false; }
        printf("      [setorigen] OK\n");
        return true;
    }

    // ========================================================================
    //  mirmarcas: APPLY MIRROR conserva las marcas Y se las lleva al espejo
    // ------------------------------------------------------------------------
    //  Se lo habia dado por seguro POR ERROR: "los verts originales no se tocan"
    //  es FALSO cuando merge esta prendido, que es el DEFAULT. Los verts a menos
    //  de mergeDist del plano se SNAPEAN al plano, o sea que se MUEVEN, y ahi el
    //  guard tal cual no alcanza porque vertexSize CAMBIA (nN > nV): hay que
    //  snapshotear las nV posiciones viejas y re-anclar ANTES de crecer.
    //  Y ademas la MITAD ESPEJADA nacia sin ninguna marca (sus claves son
    //  posiciones nuevas): despues de Apply Mirror la mitad espejada perdia el
    //  SHADING filoso, que se ve en pantalla al instante. Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "mirmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [mirmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;

        std::string e2;
        if (!W3dRunCommand("add cube", e2)) { err = "mirmarcas: " + e2; return false; }
        Mesh* m = ScriptActiveMesh(); if (!m || m->vertexSize <= 0) { err = "mirmarks: sin malla"; return false; }
        m->SetNameObj("CuboEspejo");
        DeselectAll(); ActiveObj = m; m->Select();
        ObjSelects.clear(); ObjSelects.push_back(m);

        // El plano del Mirror es el X LOCAL en el origen. Se hornea una traslacion
        // para que la cara mas cercana quede a 0.0005 del plano: DENTRO del
        // mergeDist default (0.001) -> esos verts SE MUEVEN al snapear, que es
        // justo el caso que la enumeracion anterior dio por imposible.
        float minX = m->vertex[0];
        for (int i = 1; i < m->vertexSize; i++) if (m->vertex[i*3] < minX) minX = m->vertex[i*3];
        { char b[96]; snprintf(b, sizeof(b), "objpos %.6f 0 0", (double)(-minX + 0.0005f));
          if (!W3dRunCommand(b, e2)) { err = "mirmarcas: " + e2; return false; } }
        if (!W3dRunCommand("apply location", e2)) { err = "mirmarcas: " + e2; return false; }
        float newMin = m->vertex[0];
        for (int i = 1; i < m->vertexSize; i++) if (m->vertex[i*3] < newMin) newMin = m->vertex[i*3];
        printf("      [mirmarcas] cara mas cercana al plano: x=%.6f (mergeDist 0.001 -> snapea)\n", (double)newMin);
        if (!(newMin > 0.0f && newMin < 0.001f)) { err = "mirmarks: no logre poner la cara dentro del mergeDist"; return false; }

        if (!W3dRunCommand("mode edit", e2))    { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2)) { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("select all", e2))   { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))    { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))   { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))  { err = "mirmarcas: " + e2; return false; }
        const int shPrev = (int)m->sharpEdges.size(), prev = (int)m->seamEdges.size();
        if (shPrev < 12 || prev < 12) { err = "mirmarks: no quedaron marcadas las 12 aristas"; return false; }
        const int vPrev = m->vertexSize;

        if (!W3dRunCommand("modadd mirror", e2)) { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("modaxis x 1", e2))    { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("modmerge 1 0.001", e2)) { err = "mirmarcas: " + e2; return false; }
        if (!W3dRunCommand("modapply", e2))      { err = "mirmarcas: " + e2; return false; }
        printf("      [mirmarcas] tras Apply Mirror: verts %d -> %d | sharp %d -> %d | seam %d -> %d\n",
               vPrev, m->vertexSize, shPrev, (int)m->sharpEdges.size(), prev, (int)m->seamEdges.size());
        if (m->vertexSize <= vPrev) { err = "mirmarks: el mirror no espejo nada"; return false; }

        // (1) LA MITAD ORIGINAL: las 4 aristas de la cara que se SNAPEO al plano
        //     tienen que seguir marcadas, ahora con x == 0 exacto. Sin el
        //     re-anclaje sus claves apuntan a 0.0005 y no las tiene nadie.
        {
            int inPlane = 0;
            for (std::set<std::string>::const_iterator it = m->seamEdges.begin(); it != m->seamEdges.end(); ++it) {
                if (it->size() != 24) continue;
                float ax, bx; memcpy(&ax, it->data(), 4); memcpy(&bx, it->data() + 12, 4);
                if (ax == 0.0f && bx == 0.0f) inPlane++;
            }
            printf("      [mirmarcas] (1) costuras re-ancladas al plano (x==0 en los dos extremos): %d %s\n",
                   inPlane, inPlane > 0 ? "OK" : "<-- MAL (el snap del merge las dejo huerfanas)");
            if (inPlane <= 0) ok = false;
        }
        // (2) LA MITAD ESPEJADA: tiene que traer sus propias marcas (x < 0)
        {
            int mirrored = 0;
            for (std::set<std::string>::const_iterator it = m->sharpEdges.begin(); it != m->sharpEdges.end(); ++it) {
                if (it->size() != 24) continue;
                float ax, bx; memcpy(&ax, it->data(), 4); memcpy(&bx, it->data() + 12, 4);
                if (ax < 0.0f || bx < 0.0f) mirrored++;
            }
            printf("      [mirmarcas] (2) bordes filosos en la mitad ESPEJADA (algun extremo con x<0): %d %s\n",
                   mirrored, mirrored > 0 ? "OK" : "<-- MAL (la mitad espejada nacio lisa)");
            if (mirrored <= 0) ok = false;
            if ((int)m->sharpEdges.size() <= shPrev) {
                printf("      [mirmarcas] (2) el set de sharp no crecio <-- MAL\n"); ok = false;
            }
        }
        // (3) el escritor es el juez: ni una marca huerfana, y round-trip exacto
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "mirmarks: no pude escribir el .w3dm"; return false; }
            for (size_t i = 0; i < av.size(); i++) printf("      [mirmarcas] aviso del escritor: %s\n", av[i].c_str());
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            printf("      [mirmarcas] (3) .w3dm: bloques SHARP+SEAM %s | avisos=%d\n",
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            if (!has || !av.empty()) ok = false;
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo info;
            if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "mirmarks: no pude releer el .w3dm"; return false; }
            const bool equal = (r->sharpEdges == m->sharpEdges) && (r->seamEdges == m->seamEdges);
            printf("      [mirmarcas] (3) round-trip de las marcas: %s\n", equal ? "IDENTICAS OK" : "DIFIEREN <-- MAL");
            if (!equal) ok = false;
        }
        if (!ok) { err = "mirmarks: Apply Mirror sigue perdiendo marcas (o no las refleja)"; return false; }
        printf("      [mirmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  extmarcas: EXTRUIR NO BORRA LAS MARCAS (el extrude re-ancla el tramo que mueve)
    // ------------------------------------------------------------------------
    //  Mesh::ExtrudeEdit desplaza a mano las posiciones de la parte INTERIOR de
    //  la region por un epsilon, y no es un move puro (crece los arrays), asi
    //  que el guard W3dMoveVerts no le sirve. Con TODA la malla seleccionada la
    //  region no tiene contorno: se mueven LOS 8 VERTICES del cubo, ninguna
    //  clave (por POSICION) matchea y la poda de ComputeBorders se llevaba
    //  puestas las 12 sharp + 12 seam aunque la topologia quedara IDENTICA
    //  (8 verts / 6 caras / 12 aristas). caso de regresion, con "extrude 0.5" y
    //  con "extrude 0" (o sea SIN mover nada de nada).
    //  Cubre tambien el extrude PARCIAL, que es donde el re-anclaje tiene que
    //  ser fino: solo se sigue lo que se movio, y una marca que va del interior
    //  al contorno tiene que quedar sobre la arista de la TAPA.
    //  Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "extmarks") {
        PlayAnimation = false;
        bool ok = true;
        printf("      [extmarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        struct EM {
            // marcas que NO son una arista real de la malla (fantasmas). La poda deberia
            // dejar SIEMPRE 0; si aparece alguna, el re-anclaje invento una clave.
            static int Ghosts(Mesh* m, const std::set<std::string>& marks) {
                std::set<std::string> real;
                for (size_t i = 0; i + 1 < m->edges.size(); i += 2) {
                    int a = m->edges[i], b = m->edges[i+1];
                    if (a < 0 || b < 0 || a >= m->vertexSize || b >= m->vertexSize || a == b) continue;
                    real.insert(Mesh::SharpEdgeKey(&m->vertex[a*3], &m->vertex[b*3]));
                }
                int n = 0;
                for (std::set<std::string>::const_iterator it = marks.begin(); it != marks.end(); ++it)
                    if (!real.count(*it)) n++;
                return n;
            }
            // cubo nuevo con las 12 aristas marcadas sharp Y seam, en Edit Mode
            static Mesh* Cube12(std::string& e) {
                if (!W3dRunCommand("add cube", e))     return NULL;
                Mesh* m = ScriptActiveMesh(); if (!m)  return NULL;
                if (!W3dRunCommand("mode edit", e))    return NULL;
                if (!W3dRunCommand("selmode edge", e)) return NULL;
                if (!W3dRunCommand("select all", e))   return NULL;
                if (!W3dRunCommand("sharp mark", e))   return NULL;
                if (!W3dRunCommand("seam mark", e))    return NULL;
                return ((int)m->sharpEdges.size() == 12 && (int)m->seamEdges.size() == 12) ? m : NULL;
            }
            // el .w3dm no puede quedar con marcas huerfanas (el escritor es el juez)
            static bool WritingClean(Mesh* m, const char* phase) {
                std::string txt; std::vector<std::string> av;
                if (!W3dMeshWrite(m, txt, &av)) { printf("      [extmarcas] %s: no pude escribir el .w3dm\n", phase); return false; }
                for (size_t i = 0; i < av.size(); i++) printf("      [extmarcas] aviso del escritor: %s\n", av[i].c_str());
                const bool has = (txt.find("\nSHARP ") != std::string::npos) && (txt.find("\nSEAM ") != std::string::npos);
                printf("      [extmarcas] %s .w3dm: bloques SHARP+SEAM %s | avisos=%d %s\n", phase,
                       has ? "OK" : "AUSENTES <-- MAL", (int)av.size(), av.empty() ? "OK" : "<-- MAL");
                return has && av.empty();
            }
        };

        // --- A) TODA la malla en modo CARA, con desplazamiento (el) ---
        {
            Mesh* m = EM::Cube12(e2); if (!m) { err = "extmarks: A no pude marcar las 12 aristas: " + e2; return false; }
            const std::set<std::string> before = m->sharpEdges;
            if (!W3dRunCommand("selmode face", e2)) { err = "extmarcas: " + e2; return false; }
            if (!W3dRunCommand("select all", e2))   { err = "extmarcas: " + e2; return false; }
            if (!W3dRunCommand("extrude 0.5", e2))  { err = "extmarcas: " + e2; return false; }
            const int sh = (int)m->sharpEdges.size(), se = (int)m->seamEdges.size();
            const int ghost = EM::Ghosts(m, m->sharpEdges) + EM::Ghosts(m, m->seamEdges);
            int moved = 0;
            for (std::set<std::string>::const_iterator it = m->sharpEdges.begin(); it != m->sharpEdges.end(); ++it)
                if (!before.count(*it)) moved++;
            printf("      [extmarcas] A extrude 0.5 de TODA la malla (cara): sharp=%d seam=%d (esperado 12/12) | "
                   "fantasmas=%d | claves re-ancladas=%d/12 %s\n", sh, se, ghost, moved,
                   (sh == 12 && se == 12 && ghost == 0 && moved == 12) ? "OK" : "<-- MAL");
            if (sh != 12 || se != 12 || ghost != 0 || moved != 12) ok = false;
            if (!EM::WritingClean(m, "A")) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "extmarcas: " + e2; return false; }
        }

        // --- B) TODA la malla en modo ARISTA y con distancia 0: no se mueve NADA ---
        {
            Mesh* m = EM::Cube12(e2); if (!m) { err = "extmarks: B no pude marcar las 12 aristas: " + e2; return false; }
            if (!W3dRunCommand("select all", e2)) { err = "extmarcas: " + e2; return false; }  // sigue en selmode edge
            if (!W3dRunCommand("extrude 0", e2))  { err = "extmarcas: " + e2; return false; }
            const int sh = (int)m->sharpEdges.size(), se = (int)m->seamEdges.size();
            const int ghost = EM::Ghosts(m, m->sharpEdges) + EM::Ghosts(m, m->seamEdges);
            printf("      [extmarcas] B extrude 0 de TODA la malla (arista): sharp=%d seam=%d (esperado 12/12) | fantasmas=%d %s\n",
                   sh, se, ghost, (sh == 12 && se == 12 && ghost == 0) ? "OK" : "<-- MAL");
            if (sh != 12 || se != 12 || ghost != 0) ok = false;
            if (!EM::WritingClean(m, "B")) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "extmarcas: " + e2; return false; }
        }

        // --- C) PARCIAL con INTERIOR: las 3 caras que rodean un vertice. Ese vertice
        //        queda ADENTRO de la region -> se mueve (es el unico), y sus 3 marcas
        //        tienen que terminar sobre las aristas de la TAPA. Las otras 9 no se
        //        tocan: sus aristas siguen existiendo donde estaban.
        {
            Mesh* m = EM::Cube12(e2); if (!m) { err = "extmarks: C no pude marcar las 12 aristas: " + e2; return false; }
            if (!W3dRunCommand("selmode face", e2)) { err = "extmarcas: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))  { err = "extmarcas: " + e2; return false; }
            m->EnsureEdit(); EditMesh* e = m->edit;
            if (!e || e->NumVerts() <= 0) { err = "extmarks: C sin edit mesh"; return false; }
            const int kInt = 0;                                   // el vertice que va a quedar interior
            int faces = 0;
            for (int f = 0; f < e->NumFaces(); f++) {
                const IntRows::Row poly = e->faces[f];
                bool has = false;
                for (size_t c = 0; c < poly.size(); c++) if (poly[c] == kInt) has = true;
                if (has) { e->ToggleFace(f, false); faces++; }
            }
            const int gInt = e->editVerts[kInt];
            const std::string posInt((const char*)&m->vertex[gInt*3], 12);   // posicion del interior, ANTES
            const std::set<std::string> before = m->sharpEdges;
            int touchInt = 0;
            for (std::set<std::string>::const_iterator it = before.begin(); it != before.end(); ++it)
                if (it->substr(0,12) == posInt || it->substr(12,12) == posInt) touchInt++;
            if (faces != 3 || touchInt != 3) {
                printf("      [extmarcas] C el escenario no quedo armado (caras=%d, marcas que tocan el interior=%d, esperado 3 y 3)\n", faces, touchInt);
                err = "extmarks: C no pude armar las 3 caras alrededor de un vertice"; return false;
            }
            if (!W3dRunCommand("extrude 0.5", e2)) { err = "extmarcas: " + e2; return false; }
            const int sh = (int)m->sharpEdges.size(), se = (int)m->seamEdges.size();
            const int ghost = EM::Ghosts(m, m->sharpEdges) + EM::Ghosts(m, m->seamEdges);
            int still = 0;
            for (std::set<std::string>::const_iterator it = m->sharpEdges.begin(); it != m->sharpEdges.end(); ++it)
                if (before.count(*it)) still++;
            printf("      [extmarcas] C extrude 0.5 de 3 caras (1 vertice INTERIOR): sharp=%d seam=%d (esperado 12/12) | "
                   "fantasmas=%d | intactas=%d re-ancladas=%d (esperado 9 y 3) %s\n",
                   sh, se, ghost, still, sh - still,
                   (sh == 12 && se == 12 && ghost == 0 && still == 9) ? "OK" : "<-- MAL");
            if (sh != 12 || se != 12 || ghost != 0 || still != 9) ok = false;
            if (!EM::WritingClean(m, "C")) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "extmarcas: " + e2; return false; }
        }

        // --- D) PARCIAL sin interior (UNA cara): no se mueve un solo vertice, asi que
        //        las 12 claves tienen que quedar EXACTAMENTE como estaban.
        {
            Mesh* m = EM::Cube12(e2); if (!m) { err = "extmarks: D no pude marcar las 12 aristas: " + e2; return false; }
            const std::set<std::string> before = m->sharpEdges;
            if (!W3dRunCommand("selmode face", e2))  { err = "extmarcas: " + e2; return false; }
            if (!W3dRunCommand("select face 0", e2)) { err = "extmarcas: " + e2; return false; }
            if (!W3dRunCommand("extrude 0.5", e2))   { err = "extmarcas: " + e2; return false; }
            const int sh = (int)m->sharpEdges.size(), se = (int)m->seamEdges.size();
            const int ghost = EM::Ghosts(m, m->sharpEdges) + EM::Ghosts(m, m->seamEdges);
            const bool equal = (m->sharpEdges == before);
            printf("      [extmarcas] D extrude 0.5 de UNA cara: sharp=%d seam=%d (esperado 12/12) | fantasmas=%d | "
                   "claves %s %s\n", sh, se, ghost, equal ? "intactas OK" : "MOVIDAS <-- MAL",
                   (sh == 12 && se == 12 && ghost == 0 && equal) ? "OK" : "<-- MAL");
            if (sh != 12 || se != 12 || ghost != 0 || !equal) ok = false;
            if (!EM::WritingClean(m, "D")) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "extmarcas: " + e2; return false; }
        }

        if (!ok) { err = "extmarks: extruir sigue borrando (o inventando) marcas"; return false; }
        printf("      [extmarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  vamarcas: EDITAR CON LA MALLA POSADA POR UNA VERTEX ANIM NO BORRA LAS MARCAS
    // ------------------------------------------------------------------------
    //  El playback escribe vertex[] A PROPOSITO sin re-anclar (las marcas son de
    //  la malla en REPOSO: re-anclarlas por cuadro las destruiria). Entonces, con
    //  la malla POSADA, cualquier edicion dispara ComputeBorders -> la poda busca
    //  las aristas en las posiciones de reposo, no encuentra NINGUNA y se lleva
    //  todo.: marcar, animar, y editar con la malla posada.
    //  El invariante que se comprueba aca: POSADA la poda NO DECIDE NADA (igual
    //  que con un W3dMoveVerts abierto), y al volver a REPOSO decide lo mismo
    //  que hubiera decidido una malla SIN animacion.
    //  Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "vamarks") {
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern int  VertexAnimSetKey(VertexAnimation&, int, const GLfloat*, const GLbyte*, const GLfloat*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        PlayAnimation = false;
        bool ok = true;
        printf("      [vamarcas] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        struct VM {
            // cubo nuevo con las 12 aristas marcadas sharp Y seam, en Edit Mode
            static Mesh* Cube12(std::string& e) {
                if (!W3dRunCommand("add cube", e))     return NULL;
                Mesh* m = ScriptActiveMesh(); if (!m)  return NULL;
                if (!W3dRunCommand("mode edit", e))    return NULL;
                if (!W3dRunCommand("selmode edge", e)) return NULL;
                if (!W3dRunCommand("select all", e))   return NULL;
                if (!W3dRunCommand("sharp mark", e))   return NULL;
                if (!W3dRunCommand("seam mark", e))    return NULL;
                return ((int)m->sharpEdges.size() == 12 && (int)m->seamEdges.size() == 12) ? m : NULL;
            }
            // vertex anim de 2 keyframes: f1 = la pose actual (REPOSO / keyframe base),
            // f10 = todo al doble (la malla POSADA no se parece en nada al reposo)
            static VertexAnimation* Animate(Mesh* m) {
                extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
                extern void AnimSelVertex(Mesh*, int);
                extern int  VertexAnimSetKey(VertexAnimation&, int, const GLfloat*, const GLbyte*, const GLfloat*, int);
                VertexAnimation* an = new VertexAnimation(m, "VAMarcas"); an->target = m;
                NewActiveVertexAnimation(m, an); AnimSelVertex(m, (int)m->animations.size() - 1);
                VertexAnimSetKey(*an, 1, m->vertex, m->normals, NULL, KfLinear);
                std::vector<GLfloat> dob(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
                for (size_t i = 0; i < dob.size(); ++i) dob[i] *= 2.0f;
                VertexAnimSetKey(*an, 10, &dob[0], m->normals, NULL, KfLinear);
                return an;
            }
        };

        // --- A) EL INVARIANTE PELADO: POSADA, un recalculo de bordes no decide nada.
        //     Es el mismo repro minimo que la parte D de movmarcas hace con el guard.
        {
            Mesh* m = VM::Cube12(e2); if (!m) { err = "vamarks: A no pude marcar las 12 aristas: " + e2; return false; }
            VertexAnimation* an = VM::Animate(m);
            const bool rest = !m->PosedByVertexAnim();
            EvalVertexAnim(*an, m, 10.0f);                       // <-- la malla queda POSADA (todo x2)
            const bool posed = m->PosedByVertexAnim();
            m->ComputeBorders();                                 // <-- lo que dispara cualquier edicion
            const int sh = (int)m->sharpEdges.size(), se = (int)m->seamEdges.size();
            printf("      [vamarcas] A f1 en reposo=%s | f10 posada=%s | tras recalcular POSADA: sharp=%d seam=%d (esperado 12/12) %s\n",
                   rest ? "SI OK" : "NO <-- MAL", posed ? "SI OK" : "NO <-- MAL", sh, se,
                   (rest && posed && sh == 12 && se == 12) ? "OK" : "<-- MAL");
            if (!rest || !posed || sh != 12 || se != 12) ok = false;
            // y de vuelta en REPOSO la malla sigue entera: nada se podo porque nada se rompio
            EvalVertexAnim(*an, m, 1.0f);
            m->ComputeBorders();
            const int sh2 = (int)m->sharpEdges.size(), se2 = (int)m->seamEdges.size();
            printf("      [vamarcas] A de vuelta en REPOSO: sharp=%d seam=%d (esperado 12/12) %s\n",
                   sh2, se2, (sh2 == 12 && se2 == 12) ? "OK" : "<-- MAL");
            if (sh2 != 12 || se2 != 12) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "vamarcas: " + e2; return false; }
        }

        // --- B) CASO DE REGRESION: editar la topologia con la malla POSADA
        //     (loop cut) y despues volver a reposo. Referencia = el MISMO corte en
        //     un cubo SIN animacion: el resultado final tiene que ser IDENTICO.
        std::set<std::string> refSharp, refSeam;
        {
            Mesh* m = VM::Cube12(e2); if (!m) { err = "vamarks: B referencia sin anim: " + e2; return false; }
            if (!m->LoopCutEdit(0, 1, 0.0f)) { err = "vamarks: B el loop cut de referencia fallo"; return false; }
            refSharp = m->sharpEdges; refSeam = m->seamEdges;
            printf("      [vamarcas] B referencia SIN anim: el loop cut deja sharp=%d seam=%d (de 12: las aristas partidas se podan)\n",
                   (int)refSharp.size(), (int)refSeam.size());
            // si el corte no podara nada, el test no probaria que la poda vuelve a decidir
            if ((int)refSharp.size() >= 12) { err = "vamarks: B la referencia no podo ninguna marca (el test no probaria nada)"; return false; }
            if (refSharp.empty()) { err = "vamarks: B la referencia se quedo sin marcas"; return false; }
            if (!W3dRunCommand("mode object", e2)) { err = "vamarcas: " + e2; return false; }
        }
        {
            Mesh* m = VM::Cube12(e2); if (!m) { err = "vamarks: B animada: " + e2; return false; }
            VertexAnimation* an = VM::Animate(m);
            EvalVertexAnim(*an, m, 10.0f);                       // Pose evaluada durante la animacion
            if (!m->LoopCutEdit(0, 1, 0.0f)) { err = "vamarks: B el loop cut sobre la malla posada fallo"; return false; }
            const int shPos = (int)m->sharpEdges.size(), sePos = (int)m->seamEdges.size();
            printf("      [vamarcas] B loop cut con la malla POSADA: sharp=%d seam=%d (esperado 12/12: posada no se decide nada) %s\n",
                   shPos, sePos, (shPos == 12 && sePos == 12) ? "OK" : "<-- MAL");
            if (shPos != 12 || sePos != 12) ok = false;
            EvalVertexAnim(*an, m, 1.0f);                        // de vuelta a REPOSO...
            m->ComputeBorders();                                 // ... y recien ahi se poda de verdad
            const bool equal = (m->sharpEdges == refSharp) && (m->seamEdges == refSeam);
            printf("      [vamarcas] B de vuelta en REPOSO: sharp=%d seam=%d | %s\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
                   equal ? "IDENTICO a editar sin animacion OK" : "DISTINTO de la referencia <-- MAL");
            if (!equal) ok = false;
            {
                std::string txt; std::vector<std::string> av;
                if (!W3dMeshWrite(m, txt, &av)) { err = "vamarks: no pude escribir el .w3dm"; return false; }
                for (size_t i = 0; i < av.size(); i++) printf("      [vamarcas] aviso del escritor: %s\n", av[i].c_str());
                printf("      [vamarcas] B .w3dm: avisos=%d %s\n", (int)av.size(), av.empty() ? "OK" : "<-- MAL");
                if (!av.empty()) ok = false;
            }
            if (!W3dRunCommand("mode object", e2)) { err = "vamarcas: " + e2; return false; }
        }

        if (!ok) { err = "vamarks: editar con la malla posada sigue borrando las marcas"; return false; }
        printf("      [vamarcas] OK\n");
        return true;
    }

    // ========================================================================
    //  vaguardado: GUARDAR CON EL PLAYHEAD FUERA DEL CUADRO BASE
    // ------------------------------------------------------------------------
    //  El caso de regresion, por la puerta del GUARDADO: marcar, mover
    //  el playhead, Ctrl+S -> el archivo sale SIN NINGUNA MARCA y ademas con la
    //  POSE HORNEADA COMO GEOMETRIA. Son las dos puntas del mismo dato:
    //   - el .w3dm se escribia con la malla POSADA (SaveW3D no la devolvia al
    //     cuadro base; el camino viejo por GLB si lo hacia), asi que el cubo de
    //     +-1 quedaba guardado como la pose de +-5: al reabrir, esa deformacion
    //     ERA el modelo;
    //   - las claves de sharp/seam viven en el espacio de REPOSO, no resolvian
    //     contra las posiciones posadas y el escritor las daba TODAS por
    //     perdidas ("esa arista ya no existe en la malla").
    //  Escena POR DEFECTO. Se comprueban LAS DOS y ademas que la pose de la
    //  sesion siga puesta despues de guardar (guardar no mueve el playhead).
    // ========================================================================
    if (cmd == "vasaved") {
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::string w3dPath;
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        PlayAnimation = false;
        bool ok = true;
        printf("      [vaguardado] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;
        std::string dir = W3dDebugFile("vasaved") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);

        // |coord| mas grande de la malla: distingue el cubo (~1) de la pose (~5)
        struct MX { static float Of(Mesh* m) {
            float mx = 0.0f;
            for (int i = 0; i < m->vertexSize * 3; i++) { float a = fabsf(m->vertex[i]); if (a > mx) mx = a; }
            return mx; } };

        // --- cubo con las 12 aristas marcadas SHARP y SEAM ---------------------
        if (!W3dRunCommand("add cube", e2))     { err = "vaguardado: " + e2; return false; }
        Mesh* m = ScriptActiveMesh(); if (!m)   { err = "vasaved: no hay malla activa"; return false; }
        m->SetNameObj("CuboMarcado");
        if (!W3dRunCommand("mode edit", e2))    { err = "vaguardado: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2)) { err = "vaguardado: " + e2; return false; }
        if (!W3dRunCommand("select all", e2))   { err = "vaguardado: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))   { err = "vaguardado: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))    { err = "vaguardado: " + e2; return false; }
        if (!W3dRunCommand("mode object", e2))  { err = "vaguardado: " + e2; return false; }
        if ((int)m->sharpEdges.size() != 12 || (int)m->seamEdges.size() != 12)
            { err = "vasaved: no quedaron marcadas las 12 aristas del cubo"; return false; }
        const float maxRest = MX::Of(m);

        // --- vertex anim: f1 = la pose actual (REPOSO), f10 = todo x5 ----------
        VertexAnimation* an = new VertexAnimation(m, "VAGuardado"); an->target = m;
        NewActiveVertexAnimation(m, an); AnimSelVertex(m, (int)m->animations.size() - 1);
        VertexAnimSetKey(*an, 1, m->vertex, m->normals, NULL, KfLinear);
        {
            std::vector<GLfloat> pose(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
            for (size_t i = 0; i < pose.size(); i++) pose[i] *= 5.0f;
            VertexAnimSetKey(*an, 10, &pose[0], m->normals, NULL, KfLinear);
        }
        EvalVertexAnim(*an, m, 10.0f);          // <-- EL PLAYHEAD FUERA DEL CUADRO BASE
        const float posedMax = MX::Of(m);
        printf("      [vaguardado] reposo maxAbs=%.2f | posada maxAbs=%.2f | posada segun el Core: %s\n",
               maxRest, posedMax, m->PosedByVertexAnim() ? "SI OK" : "NO <-- MAL");
        if (!m->PosedByVertexAnim()) ok = false;
        if (posedMax < maxRest * 3.0f) { err = "vasaved: la pose no deformo nada (el test no probaria nada)"; return false; }

        // --- A) EL ESCRITOR, POSADO: escribe las 24 marcas y no pierde ninguna --
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "vasaved: A no pude escribir el .w3dm"; return false; }
            for (size_t i = 0; i < av.size(); i++) printf("      [vaguardado] aviso del escritor: %s\n", av[i].c_str());
            const bool sh = txt.find("\nSHARP 12 edge") != std::string::npos;
            const bool se = txt.find("\nSEAM 12 edge")  != std::string::npos;
            printf("      [vaguardado] A escritor POSADO: bloque SHARP 12 %s | SEAM 12 %s | avisos=%d %s\n",
                   sh ? "OK" : "AUSENTE <-- MAL", se ? "OK" : "AUSENTE <-- MAL",
                   (int)av.size(), av.empty() ? "OK" : "<-- MAL");
            if (!sh || !se || !av.empty()) ok = false;
        }

        // --- B) GUARDAR EL PROYECTO POSADO -------------------------------------
        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        if (!SaveW3D(proj)) { err = "vasaved: B fallo el guardado"; return false; }
        // guardar NO mueve el playhead: la sesion sigue mostrando la pose
        const float maxAfterSave = MX::Of(m);
        printf("      [vaguardado] B tras guardar, la malla EN MEMORIA sigue posada: maxAbs=%.2f (era %.2f) %s\n",
               maxAfterSave, posedMax,
               (fabsf(maxAfterSave - posedMax) < 0.001f && m->PosedByVertexAnim()) ? "OK" : "<-- MAL");
        if (fabsf(maxAfterSave - posedMax) >= 0.001f || !m->PosedByVertexAnim()) ok = false;

        // --- C) REABRIR: la geometria es la de REPOSO y las marcas estan --------
        OpenProjectNow(proj);
        Mesh* m2 = NULL;
        { std::vector<Object*> all; W3dAllObjects(SceneCollection, all);
          for (size_t i = 0; i < all.size() && !m2; i++)
              if (all[i] && all[i]->getType() == ObjectType::mesh && all[i]->name == "CuboMarcado")
                  m2 = (Mesh*)all[i]; }
        if (!m2) { err = "vasaved: C la malla no volvio a la escena"; return false; }
        // la malla de un RECURSO abre con la edicion (caras, marcas) PENDIENTE: el editor la lee al
        // seleccionar el objeto; el test mira las marcas, asi que la pide igual (MeshResource.h)
        if (!m2->pendingEdit.empty()) W3dMeshBinMaterializeEdit(m2);
        const float openMax = MX::Of(m2);
        const bool geoOk = (fabsf(openMax - maxRest) < 0.001f);
        printf("      [vaguardado] C reabierto: maxAbs=%.2f (reposo %.2f, pose %.2f) %s | sharp=%d seam=%d (esperado 12/12) %s\n",
               openMax, maxRest, posedMax, geoOk ? "OK" : "LA POSE QUEDO HORNEADA <-- MAL",
               (int)m2->sharpEdges.size(), (int)m2->seamEdges.size(),
               ((int)m2->sharpEdges.size() == 12 && (int)m2->seamEdges.size() == 12) ? "OK" : "<-- MAL");
        if (!geoOk) ok = false;
        if ((int)m2->sharpEdges.size() != 12 || (int)m2->seamEdges.size() != 12) ok = false;

        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "vasaved: guardar con el playhead movido sigue perdiendo marcas u horneando la pose"; return false; }
        printf("      [vaguardado] OK\n");
        return true;
    }

    // ========================================================================
    //  vamarcar: MARCAR sharp/seam CON LA MALLA POSADA ancla en REPOSO
    // ------------------------------------------------------------------------
    //  La puerta que CREA las claves tiene que respetar el MISMO invariante de
    //  pose que la que las poda. MarkOneEdge armaba la clave con las
    //  posiciones ACTUALES: posada, la clave nacia en el espacio de la POSE. El
    //  gate la protegia mientras siguiera posada, pero al volver a reposo esa
    //  clave no era ninguna arista y la poda -con razon, ya no esta posada- se
    //  llevaba TODO. Se eligio ANCLAR CONTRA EL KEYFRAME BASE en vez de prohibir
    //  marcar posado: el usuario marca mirando la pose que le resulta comoda y
    //  la marca queda en el MODELO, que es donde vive.
    //  La referencia es el MISMO cubo marcado SIN animacion: las claves tienen
    //  que salir IDENTICAS.
    //  Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "vamark") {
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        PlayAnimation = false;
        bool ok = true;
        printf("      [vamarcar] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        struct VM {
            // marca las 12 aristas del cubo activo (sharp Y seam), en Edit Mode
            static bool Mark12(std::string& e) {
                if (!W3dRunCommand("mode edit", e))    return false;
                if (!W3dRunCommand("selmode edge", e)) return false;
                if (!W3dRunCommand("select all", e))   return false;
                if (!W3dRunCommand("sharp mark", e))   return false;
                if (!W3dRunCommand("seam mark", e))    return false;
                return true;
            }
            // vertex anim de 2 keyframes: f1 = la pose actual (REPOSO), f10 = todo x5
            static VertexAnimation* Animate(Mesh* m) {
                extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
                extern void AnimSelVertex(Mesh*, int);
                VertexAnimation* an = new VertexAnimation(m, "VAMarcar"); an->target = m;
                NewActiveVertexAnimation(m, an); AnimSelVertex(m, (int)m->animations.size() - 1);
                VertexAnimSetKey(*an, 1, m->vertex, m->normals, NULL, KfLinear);
                std::vector<GLfloat> pose(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
                for (size_t i = 0; i < pose.size(); i++) pose[i] *= 5.0f;
                VertexAnimSetKey(*an, 10, &pose[0], m->normals, NULL, KfLinear);
                return an;
            }
        };

        // --- REFERENCIA: el mismo cubo marcado SIN animacion -------------------
        std::set<std::string> refSharp, refSeam;
        {
            if (!W3dRunCommand("add cube", e2)) { err = "vamarcar: " + e2; return false; }
            Mesh* m = ScriptActiveMesh(); if (!m) { err = "vamark: sin malla"; return false; }
            if (!VM::Mark12(e2)) { err = "vamark: referencia: " + e2; return false; }
            refSharp = m->sharpEdges; refSeam = m->seamEdges;
            if ((int)refSharp.size() != 12 || (int)refSeam.size() != 12)
                { err = "vamark: la referencia no marco las 12 aristas"; return false; }
            if (!W3dRunCommand("mode object", e2)) { err = "vamarcar: " + e2; return false; }
        }

        // --- EL CASO: cubo ANIMADO, marcado CON LA MALLA POSADA ----------------
        {
            if (!W3dRunCommand("add cube", e2)) { err = "vamarcar: " + e2; return false; }
            Mesh* m = ScriptActiveMesh(); if (!m) { err = "vamark: sin malla"; return false; }
            VertexAnimation* an = VM::Animate(m);
            EvalVertexAnim(*an, m, 10.0f);              // <-- POSADA antes de marcar
            if (!m->PosedByVertexAnim()) { err = "vamark: la malla no quedo posada (el test no probaria nada)"; return false; }
            if (!VM::Mark12(e2)) { err = "vamark: posada: " + e2; return false; }
            const int shPos = (int)m->sharpEdges.size(), sePos = (int)m->seamEdges.size();
            const bool keysOk = (m->sharpEdges == refSharp) && (m->seamEdges == refSeam);
            printf("      [vamarcar] marcado POSADA: sharp=%d seam=%d (esperado 12/12) | claves %s %s\n",
                   shPos, sePos, keysOk ? "en REPOSO (identicas a la referencia) OK" : "en el espacio de la POSE <-- MAL",
                   (shPos == 12 && sePos == 12 && keysOk) ? "OK" : "<-- MAL");
            if (shPos != 12 || sePos != 12 || !keysOk) ok = false;

            // --- de vuelta a REPOSO y una edicion cualquiera: la poda decide de
            //     verdad y NO se tiene que llevar nada (las claves son aristas).
            EvalVertexAnim(*an, m, 1.0f);
            if (m->PosedByVertexAnim()) { err = "vamark: el playhead volvio al cuadro base y la malla sigue 'posada'"; return false; }
            m->ComputeBorders();
            const int sh = (int)m->sharpEdges.size(), se = (int)m->seamEdges.size();
            printf("      [vamarcar] de vuelta en REPOSO y recalculando: sharp=%d seam=%d (esperado 12/12) %s\n",
                   sh, se, (sh == 12 && se == 12) ? "OK" : "<-- MAL");
            if (sh != 12 || se != 12) ok = false;

            // --- y el .w3dm sale entero, sin un solo aviso -------------------
            {
                std::string txt; std::vector<std::string> av;
                if (!W3dMeshWrite(m, txt, &av)) { err = "vamark: no pude escribir el .w3dm"; return false; }
                for (size_t i = 0; i < av.size(); i++) printf("      [vamarcar] aviso del escritor: %s\n", av[i].c_str());
                const bool blq = txt.find("\nSHARP 12 edge") != std::string::npos &&
                                 txt.find("\nSEAM 12 edge")  != std::string::npos;
                printf("      [vamarcar] .w3dm en reposo: bloques SHARP/SEAM 12 %s | avisos=%d %s\n",
                       blq ? "OK" : "AUSENTES <-- MAL", (int)av.size(), av.empty() ? "OK" : "<-- MAL");
                if (!blq || !av.empty()) ok = false;
            }
            if (!W3dRunCommand("mode object", e2)) { err = "vamarcar: " + e2; return false; }
        }

        if (!ok) { err = "vamark: marcar con la malla posada sigue anclando las claves en la pose"; return false; }
        printf("      [vamarcar] OK\n");
        return true;
    }

    // ========================================================================
    //  vareposo: EL GATE DE POSE NO SE ENVENENA (control de la REGRESION)
    // ------------------------------------------------------------------------
    //  El gate decidia "posada" comparando vertex[] contra frames[0] byte a
    //  byte, y esa comparacion NO PUEDE distinguir dos casos distintos:
    //    (a) la poso el PLAYBACK  -> la poda no debe decidir, y
    //    (b) la edito EL USUARIO sin autokey -> la poda debe decidir normal.
    //  Cualquier operacion que mueva vertex[] sin escribir el keyframe base
    //  -move/rotate/scale en Edit Mode, Set Origin, Apply Loc/Rot/Scale, Merge
    //  By Distance, Apply Mirror, Apply Modifier- caia en (b) y quedaba
    //  reportada como POSADA: la poda no volvia a decidir hasta que el usuario
    //  scrubeara al cuadro base, y mientras tanto sobrevivian marcas FANTASMA
    //  (aristas que ya no existen) mas un aviso al guardar que el usuario no
    //  podia accionar. La respuesta sale ahora de ESTADO REAL (Mesh::
    //  posedByAnim, que escribe SOLO el playback).
    //  CONTROL: el MISMO cubo sin animacion. Editar una malla animada que esta
    //  EN REPOSO DE VERDAD tiene que dar EXACTAMENTE lo mismo que sin animacion.
    //  Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "varest") {
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        PlayAnimation = false;
        bool ok = true;
        printf("      [vareposo] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        struct VR {
            // cubo nuevo con las 12 aristas marcadas sharp Y seam, en Edit Mode
            static Mesh* Cube12(std::string& e) {
                if (!W3dRunCommand("add cube", e))     return NULL;
                Mesh* m = ScriptActiveMesh(); if (!m)  return NULL;
                if (!W3dRunCommand("mode edit", e))    return NULL;
                if (!W3dRunCommand("selmode edge", e)) return NULL;
                if (!W3dRunCommand("select all", e))   return NULL;
                if (!W3dRunCommand("sharp mark", e))   return NULL;
                if (!W3dRunCommand("seam mark", e))    return NULL;
                return ((int)m->sharpEdges.size() == 12 && (int)m->seamEdges.size() == 12) ? m : NULL;
            }
            // move 0.5 de TODO en Edit Mode + un loop cut: el move no escribe ningun
            // keyframe (sin autokey) y el corte parte aristas -> la poda TIENE que
            // llevarse las marcas que dejaron de ser una arista.
            static bool EditAndCut(std::string& e) {
                if (!W3dRunCommand("selmode vertex", e)) return false;
                if (!W3dRunCommand("select all", e))     return false;
                if (!W3dRunCommand("move 0.5", e))       return false;
                if (!W3dRunCommand("loopcut 0 1 0", e))  return false;
                return true;
            }
        };

        // --- CONTROL: el cubo SIN animacion -----------------------------------
        std::set<std::string> refSharp, refSeam;
        {
            Mesh* m = VR::Cube12(e2); if (!m) { err = "varest: control: " + e2; return false; }
            if (!VR::EditAndCut(e2)) { err = "varest: control: " + e2; return false; }
            refSharp = m->sharpEdges; refSeam = m->seamEdges;
            printf("      [vareposo] CONTROL sin animacion: move 0.5 + loop cut deja sharp=%d seam=%d (de 12)\n",
                   (int)refSharp.size(), (int)refSeam.size());
            // si el corte no podara nada, el test no probaria que la poda vuelve a decidir
            if ((int)refSharp.size() >= 12) { err = "varest: el control no podo ninguna marca (el test no probaria nada)"; return false; }
            if (refSharp.empty()) { err = "varest: el control se quedo sin marcas"; return false; }
            if (!W3dRunCommand("mode object", e2)) { err = "vareposo: " + e2; return false; }
        }

        // --- EL CASO: el MISMO cubo, animado, EN REPOSO DE VERDAD -------------
        {
            Mesh* m = VR::Cube12(e2); if (!m) { err = "varest: caso: " + e2; return false; }
            // anim de 2 keyframes con el cuadro base EN LA POSE ACTUAL
            VertexAnimation* an = new VertexAnimation(m, "VAReposo"); an->target = m;
            NewActiveVertexAnimation(m, an); AnimSelVertex(m, (int)m->animations.size() - 1);
            VertexAnimSetKey(*an, 1, m->vertex, m->normals, NULL, KfLinear);
            {
                std::vector<GLfloat> pose(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
                for (size_t i = 0; i < pose.size(); i++) pose[i] *= 5.0f;
                VertexAnimSetKey(*an, 10, &pose[0], m->normals, NULL, KfLinear);
            }
            EvalVertexAnim(*an, m, 10.0f);   // el usuario mira la pose...
            EvalVertexAnim(*an, m,  1.0f);   // ...y vuelve al cuadro base: REPOSO DE VERDAD
            const bool restPrev = !m->PosedByVertexAnim();
            if (!VR::EditAndCut(e2)) { err = "varest: caso: " + e2; return false; }
            // EL PUNTO: un move sin autokey NO posa la malla. Antes, "vertex[] != frames[0]"
            // decia POSADA y la poda quedaba apagada para siempre.
            const bool restAfter = !m->PosedByVertexAnim();
            const bool equal = (m->sharpEdges == refSharp) && (m->seamEdges == refSeam);
            printf("      [vareposo] animada en el cuadro base: reposo antes de editar=%s | DESPUES del move sin autokey=%s\n",
                   restPrev ? "SI OK" : "NO <-- MAL", restAfter ? "SI OK" : "NO (gate envenenado) <-- MAL");
            printf("      [vareposo] tras move + loop cut: sharp=%d seam=%d | %s\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
                   equal ? "IDENTICO al control sin animacion OK" : "DISTINTO del control (marcas FANTASMA) <-- MAL");
            if (!restPrev || !restAfter || !equal) ok = false;

            // --- y guardar NO tiene que sacar ningun aviso nuevo ---------------
            {
                std::string txt; std::vector<std::string> av;
                if (!W3dMeshWrite(m, txt, &av)) { err = "varest: no pude escribir el .w3dm"; return false; }
                for (size_t i = 0; i < av.size(); i++) printf("      [vareposo] aviso del escritor: %s\n", av[i].c_str());
                printf("      [vareposo] .w3dm: avisos=%d %s\n", (int)av.size(), av.empty() ? "OK" : "<-- MAL");
                if (!av.empty()) ok = false;
            }

            // --- y el gate SIGUE funcionando cuando SI la posa el playback -----
            EvalVertexAnim(*an, m, 10.0f);
            const bool posed = m->PosedByVertexAnim();
            const std::set<std::string> before = m->sharpEdges;
            m->ComputeBorders();
            const bool intact = (m->sharpEdges == before);
            printf("      [vareposo] con el playback POSANDO de verdad: posada=%s | la poda no decide nada: %s\n",
                   posed ? "SI OK" : "NO <-- MAL", intact ? "SI OK" : "NO (se llevo marcas) <-- MAL");
            if (!posed || !intact) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "vareposo: " + e2; return false; }
        }

        if (!ok) { err = "varest: el gate de pose se sigue envenenando con una edicion sin autokey"; return false; }
        printf("      [vareposo] OK\n");
        return true;
    }

    // ========================================================================
    //  EL ESTADO DE POSE VIAJA CON LAS POSICIONES -- LOS TRES REPROS
    // ------------------------------------------------------------------------
    //  Mesh::posedByAnim dice en que espacio esta vertex[]: EL MODELO (false,
    //  donde viven las claves de sharp/seam y lo que se guarda) o LA POSE de un
    //  cuadro (true, donde ninguna decision por posicion vale). Era un miembro
    //  suelto que cada puerta que COPIA o RESTAURA vertex[] tenia que acordarse
    //  de arrastrar, y las que se olvidaron dejaban la copia diciendo "estoy en
    //  reposo" CON LA POSE ADENTRO: el gate se apaga, la poda borra TODAS las
    //  marcas y el guardado hornea la pose.
    //  Ahora las dos cosas van juntas en un solo valor (W3dPosVerts, Mesh.h).
    //  Los tres corren sobre la ESCENA POR DEFECTO y el juez final es EL
    //  ARCHIVO: se guarda el .w3d, se REABRE y se mira desde afuera.
    // ========================================================================
    if (cmd == "vadup" || cmd == "vasep" || cmd == "vaundo") {
        extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
        extern void AnimSelVertex(Mesh*, int);
        extern void EvalVertexAnim(const VertexAnimation&, Mesh*, float);
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::string w3dPath;
        const char* TAG = (cmd == "vadup") ? "vadup" : (cmd == "vasep" ? "vasep" : "vaundo");
        PlayAnimation = false;
        bool ok = true;
        printf("      [%s] escena por defecto: CollectionActive %s\n", TAG,
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;
        std::string e2;

        struct VP {
            // |coord| mas grande: distingue el cubo en REPOSO (~1) de la POSE (~5)
            static float MaxAbs(Mesh* m) {
                float mx = 0.0f;
                for (int i = 0; i < m->vertexSize * 3; i++) { float a = fabsf(m->vertex[i]); if (a > mx) mx = a; }
                return mx;
            }
            // cubo nuevo con las 12 aristas marcadas SHARP Y SEAM; queda en Modo Objeto
            static Mesh* Cube12(const char* name, std::string& e) {
                if (!W3dRunCommand("add cube", e))      return NULL;
                Mesh* m = ScriptActiveMesh(); if (!m)   return NULL;
                m->SetNameObj(name);
                if (!W3dRunCommand("mode edit", e))     return NULL;
                if (!W3dRunCommand("selmode edge", e))  return NULL;
                if (!W3dRunCommand("select all", e))    return NULL;
                if (!W3dRunCommand("sharp mark", e))    return NULL;
                if (!W3dRunCommand("seam mark", e))     return NULL;
                if (!W3dRunCommand("mode object", e))   return NULL;
                return ((int)m->sharpEdges.size() == 12 && (int)m->seamEdges.size() == 12) ? m : NULL;
            }
            // vertex anim de 2 keyframes: f1 = la pose actual (REPOSO / cuadro base), f10 = todo x5
            static VertexAnimation* Animate(Mesh* m, const char* name) {
                extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
                extern void AnimSelVertex(Mesh*, int);
                VertexAnimation* an = new VertexAnimation(m, name); an->target = m;
                NewActiveVertexAnimation(m, an); AnimSelVertex(m, (int)m->animations.size() - 1);
                VertexAnimSetKey(*an, 1, m->vertex, m->normals, NULL, KfLinear);
                std::vector<GLfloat> pose(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
                for (size_t i = 0; i < pose.size(); i++) pose[i] *= 5.0f;
                VertexAnimSetKey(*an, 10, &pose[0], m->normals, NULL, KfLinear);
                return an;
            }
            static Mesh* ByName(const std::string& n) {
                std::vector<Object*> all; W3dAllObjects(SceneCollection, all);
                for (size_t i = 0; i < all.size(); i++)
                    if (all[i] && all[i]->getType() == ObjectType::mesh && all[i]->name == n)
                        return (Mesh*)all[i];
                return NULL;
            }
            // la malla NUEVA que aparecio despues de 'antes' (la copia / el pedazo separado)
            static Mesh* Appeared(const std::vector<Object*>& prev) {
                std::vector<Object*> now; W3dAllObjects(SceneCollection, now);
                for (size_t i = 0; i < now.size(); i++) {
                    if (!now[i] || now[i]->getType() != ObjectType::mesh) continue;
                    bool was = false;
                    for (size_t k = 0; k < prev.size(); k++) if (prev[k] == now[i]) was = true;
                    if (!was) return (Mesh*)now[i];
                }
                return NULL;
            }
        };

        std::string dir = W3dDebugFile(TAG) + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);

        // ====================================================================
        //  vadup: Shift+D CON EL PLAYHEAD FUERA DEL CUADRO BASE
        // --------------------------------------------------------------------
        //  W3dDuplicateOne copiaba vertex[] (LA POSE), copiaba sharp/seam tal
        //  cual (claves en REPOSO) y clonaba las anims, pero NO copiaba
        //  posedByAnim -> la copia nacia "en reposo" con la pose adentro.
        //   (A) al guardar, el guard W3dRestVertexAnim no hacia nada y el
        //       .w3dm de la COPIA salia con la pose HORNEADA y sin bloques
        //       SHARP/SEAM (con aviso), mientras el ORIGINAL salia perfecto:
        //       esa asimetria era lo que mas confundia;
        //   (B) peor y en silencio: cualquier edicion posterior sobre la copia
        //       pasa por ComputeBorders -> PruneMarksNoEdge SIN gate,
        //       contra posiciones posadas -> borra TODAS las marcas.
        // ====================================================================
        if (cmd == "vadup") {
            extern void DuplicatedObject();
            Mesh* m = VP::Cube12("CuboDup", e2);
            if (!m) { err = "vadup: no pude marcar las 12 aristas: " + e2; return false; }
            const float maxRest = VP::MaxAbs(m);
            VertexAnimation* an = VP::Animate(m, "VADup");
            EvalVertexAnim(*an, m, 10.0f);                 // <-- EL PLAYHEAD FUERA DEL CUADRO BASE
            const float posedMax = VP::MaxAbs(m);
            if (!m->PosedByVertexAnim())    { err = "vadup: el original no quedo posado (el test no probaria nada)"; return false; }
            if (posedMax < maxRest * 3.0f) { err = "vadup: la pose no deformo nada (el test no probaria nada)"; return false; }

            std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
            DeselectAll(); ActiveObj = m; m->Select();
            ObjSelects.clear(); ObjSelects.push_back(m);
            DuplicatedObject();
            state = editNavigation;   // Shift+D deja un MOVE agarrado: se suelta
            Mesh* cp = VP::Appeared(before);
            if (!cp) { err = "vadup: Shift+D no dejo ninguna malla nueva"; return false; }
            const std::string nameCopy = cp->name;

            // EL PUNTO: el ESTADO viajo con las posiciones
            const bool stateOk = cp->PosedByVertexAnim();
            printf("      [vadup] copia '%s': maxAbs=%.2f (pose %.2f) | posada segun el Core: %s\n",
                   nameCopy.c_str(), VP::MaxAbs(cp), posedMax,
                   stateOk ? "SI OK" : "NO (el flag no viajo) <-- MAL");
            if (!stateOk) ok = false;

            // (B) la edicion siguiente sobre la copia NO se lleva las marcas
            const bool marksClone = (cp->sharpEdges == m->sharpEdges) && (cp->seamEdges == m->seamEdges);
            cp->ComputeBorders();      // <-- lo que dispara CUALQUIER edicion posterior
            printf("      [vadup] B tras un recalculo de bordes en la copia: sharp=%d seam=%d (esperado 12/12) %s | clon exacto=%s\n",
                   (int)cp->sharpEdges.size(), (int)cp->seamEdges.size(),
                   ((int)cp->sharpEdges.size() == 12 && (int)cp->seamEdges.size() == 12) ? "OK" : "SE PODO CONTRA LA POSE <-- MAL",
                   marksClone ? "SI OK" : "NO <-- MAL");
            if ((int)cp->sharpEdges.size() != 12 || (int)cp->seamEdges.size() != 12) ok = false;
            if (!marksClone) ok = false;

            // (A) EL ARCHIVO, DESDE AFUERA: guardar posado, reabrir y mirar las DOS mallas
            const std::string proj = dir + "/vadup.w3d";
            w3dPath = "";
            if (!SaveW3D(proj)) { err = "vadup: fallo el guardado"; return false; }
            OpenProjectNow(proj);
            for (int q = 0; q < 2; q++) {
                const std::string name = q ? nameCopy : std::string("CuboDup");
                Mesh* r = VP::ByName(name);
                if (!r) { err = "vadup: '" + name + "' no volvio de disco"; return false; }
                const float mx = VP::MaxAbs(r);
                const bool geoOk = (fabsf(mx - maxRest) < 0.001f);
                const bool mkOk  = ((int)r->sharpEdges.size() == 12 && (int)r->seamEdges.size() == 12);
                printf("      [vadup] A archivo reabierto '%s': maxAbs=%.2f (reposo %.2f, pose %.2f) %s | sharp=%d seam=%d %s\n",
                       name.c_str(), mx, maxRest, posedMax,
                       geoOk ? "OK" : "LA POSE QUEDO HORNEADA <-- MAL",
                       (int)r->sharpEdges.size(), (int)r->seamEdges.size(), mkOk ? "OK" : "<-- MAL");
                if (!geoOk || !mkOk) ok = false;
            }
            w3dPath = "";
            std::filesystem::remove_all(dir, ec);
            if (!ok) { err = "vadup: Shift+D posado sigue perdiendo el estado de pose"; return false; }
            printf("      [vadup] OK\n");
            return true;
        }

        // ====================================================================
        //  vasep: SEPARATE (P) CON EL PLAYHEAD FUERA DEL CUADRO BASE
        // --------------------------------------------------------------------
        //  El mismo olvido pero INMEDIATO y determinista: SeparateSelectionEdit
        //  clona con W3dDuplicateOne y llama explicito newValue->GenerateRender(),
        //  asi que el pedazo perdia el 100% de sus marcas EN EL ACTO (el diseno
        //  delega la poda justo ahi). Ademas de que el estado viaje, la cirugia
        //  del pedazo va EN REPOSO: posado, la poda no puede decidir y el
        //  pedazo se quedaria con las 12 marcas del cubo entero (8 huerfanas y
        //  un aviso del escritor en cada guardado). La REFERENCIA es el MISMO
        //  Separate sin animacion: tiene que dar exactamente lo mismo.
        // ====================================================================
        if (cmd == "vasep") {
            // --- CONTROL: el mismo Separate SIN animacion --------------------
            int refMarks = 0, refEdges = 0;
            {
                Mesh* mr = VP::Cube12("CuboSepRef", e2);
                if (!mr) { err = "vasep: control: " + e2; return false; }
                if (!W3dRunCommand("mode edit", e2))     { err = "vasep: control: " + e2; return false; }
                if (!W3dRunCommand("selmode face", e2))  { err = "vasep: control: " + e2; return false; }
                if (!W3dRunCommand("select none", e2))   { err = "vasep: control: " + e2; return false; }
                if (!W3dRunCommand("select face 0", e2)) { err = "vasep: control: " + e2; return false; }
                std::vector<Object*> prevR; W3dAllObjects(SceneCollection, prevR);
                if (!W3dRunCommand("separate", e2))      { err = "vasep: control: " + e2; return false; }
                Mesh* pr = VP::Appeared(prevR);
                if (!pr) { err = "vasep: el control no separo nada"; return false; }
                refEdges = (int)pr->edges.size() / 2;
                refMarks = (int)pr->sharpEdges.size();
                printf("      [vasep] CONTROL sin animacion: el pedazo tiene %d aristas y se lleva sharp=%d seam=%d\n",
                       refEdges, refMarks, (int)pr->seamEdges.size());
                if (refMarks != refEdges || (int)pr->seamEdges.size() != refEdges)
                    { err = "vasep: el control no reparte bien las marcas (el test no probaria nada)"; return false; }
                if (refMarks >= 12) { err = "vasep: el control no podo nada (el test no probaria nada)"; return false; }
                if (!W3dRunCommand("mode object", e2))   { err = "vasep: control: " + e2; return false; }
            }

            // --- EL CASO: el MISMO Separate, POSADO --------------------------
            Mesh* m = VP::Cube12("CuboSep", e2);
            if (!m) { err = "vasep: no pude marcar las 12 aristas: " + e2; return false; }
            const float maxRest = VP::MaxAbs(m);
            VertexAnimation* an = VP::Animate(m, "VASep");
            EvalVertexAnim(*an, m, 10.0f);                 // <-- EL PLAYHEAD FUERA DEL CUADRO BASE
            const float posedMax = VP::MaxAbs(m);
            if (!m->PosedByVertexAnim())    { err = "vasep: el original no quedo posado (el test no probaria nada)"; return false; }
            if (posedMax < maxRest * 3.0f) { err = "vasep: la pose no deformo nada (el test no probaria nada)"; return false; }

            if (!W3dRunCommand("mode edit", e2))     { err = "vasep: " + e2; return false; }
            if (!W3dRunCommand("selmode face", e2))  { err = "vasep: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))   { err = "vasep: " + e2; return false; }
            if (!W3dRunCommand("select face 0", e2)) { err = "vasep: " + e2; return false; }
            std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
            if (!W3dRunCommand("separate", e2))      { err = "vasep: " + e2; return false; }
            Mesh* p = VP::Appeared(before);
            if (!p) { err = "vasep: Separate no dejo ninguna malla nueva"; return false; }
            const std::string namePiece = p->name;
            if (!W3dRunCommand("mode object", e2))   { err = "vasep: " + e2; return false; }

            const int edges = (int)p->edges.size() / 2;
            const bool sameAsElControl = (edges == refEdges &&
                                            (int)p->sharpEdges.size() == refMarks &&
                                            (int)p->seamEdges.size()  == refMarks);
            printf("      [vasep] pedazo '%s' separado POSADO: aristas=%d sharp=%d seam=%d | %s\n",
                   namePiece.c_str(), edges, (int)p->sharpEdges.size(), (int)p->seamEdges.size(),
                   sameAsElControl ? "IDENTICO al control sin animacion OK"
                                     : "DISTINTO del control <-- MAL");
            if (p->sharpEdges.empty()) printf("      [vasep] (el pedazo salio SIN marcas: el bug del dueno)\n");
            if (!sameAsElControl) ok = false;

            // el pedazo queda EN SU MODELO (reposo): la cirugia se hizo ahi y el guard vio
            // que la topologia cambio, asi que no re-hornea ninguna pose. El playback lo posa.
            const bool pieceRest = (fabsf(VP::MaxAbs(p) - maxRest) < 0.001f) && !p->PosedByVertexAnim();
            printf("      [vasep] el pedazo queda en su MODELO: maxAbs=%.2f (reposo %.2f) posada=%s %s\n",
                   VP::MaxAbs(p), maxRest, p->PosedByVertexAnim() ? "SI" : "NO",
                   pieceRest ? "OK" : "<-- MAL");
            if (!pieceRest) ok = false;

            // EL ARCHIVO, DESDE AFUERA
            const std::string proj = dir + "/vasep.w3d";
            w3dPath = "";
            if (!SaveW3D(proj)) { err = "vasep: fallo el guardado"; return false; }
            OpenProjectNow(proj);
            {
                Mesh* r = VP::ByName(namePiece);
                if (!r) { err = "vasep: el pedazo no volvio de disco"; return false; }
                const float mx = VP::MaxAbs(r);
                const bool geoOk = (fabsf(mx - maxRest) < 0.001f);
                const bool mkOk  = ((int)r->sharpEdges.size() == refMarks && (int)r->seamEdges.size() == refMarks);
                printf("      [vasep] archivo reabierto '%s': maxAbs=%.2f (reposo %.2f, pose %.2f) %s | sharp=%d seam=%d (esperado %d) %s\n",
                       namePiece.c_str(), mx, maxRest, posedMax,
                       geoOk ? "OK" : "LA POSE QUEDO HORNEADA <-- MAL",
                       (int)r->sharpEdges.size(), (int)r->seamEdges.size(), refMarks, mkOk ? "OK" : "<-- MAL");
                if (!geoOk || !mkOk) ok = false;
            }
            w3dPath = "";
            std::filesystem::remove_all(dir, ec);
            if (!ok) { err = "vasep: Separate posado sigue sin repartir bien las marcas"; return false; }
            printf("      [vasep] OK\n");
            return true;
        }

        // ====================================================================
        //  vaundo: Ctrl+Z DE UNA OP DE TOPOLOGIA HECHA EN UN CUADRO POSADO
        // --------------------------------------------------------------------
        //  MeshGeoUndo snapshoteaba vertex[] y sharp/seam pero NO
        //  posedByAnim, y ApplyTo termina en s->ComputeBorders(): el undo
        //  escribia el vertex[] POSADO con el flag apagado y podaba TODAS las
        //  marcas contra la pose. Se nota justo cuando el usuario ya volvio al
        //  cuadro base (que es cuando el gate deberia estar apagado DE VERDAD).
        // ====================================================================
        if (cmd == "vaundo") {
            Mesh* m = VP::Cube12("CuboUndo", e2);
            if (!m) { err = "vaundo: no pude marcar las 12 aristas: " + e2; return false; }
            const float maxRest = VP::MaxAbs(m);
            VertexAnimation* an = VP::Animate(m, "VAUndo");
            EvalVertexAnim(*an, m, 10.0f);                 // <-- EL PLAYHEAD FUERA DEL CUADRO BASE
            const float posedMax = VP::MaxAbs(m);
            if (!m->PosedByVertexAnim())    { err = "vaundo: la malla no quedo posada (el test no probaria nada)"; return false; }
            if (posedMax < maxRest * 3.0f) { err = "vaundo: la pose no deformo nada (el test no probaria nada)"; return false; }

            // 1) UNA OP DE TOPOLOGIA CON LA MALLA POSADA (Delete > Faces empuja MeshGeoUndo)
            if (!W3dRunCommand("mode edit", e2))     { err = "vaundo: " + e2; return false; }
            if (!W3dRunCommand("selmode face", e2))  { err = "vaundo: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))   { err = "vaundo: " + e2; return false; }
            if (!W3dRunCommand("select face 0", e2)) { err = "vaundo: " + e2; return false; }
            const int facesPrev = (int)m->faces3d.size();
            if (!W3dRunCommand("editdelete", e2))    { err = "vaundo: " + e2; return false; }
            if ((int)m->faces3d.size() >= facesPrev)
                { err = "vaundo: el borrado no cambio la topologia (el test no probaria nada)"; return false; }

            // 2) EL USUARIO VUELVE AL CUADRO BASE (aca el gate se apaga DE VERDAD)
            EvalVertexAnim(*an, m, 1.0f);
            m->ComputeBorders();
            if (m->PosedByVertexAnim()) { err = "vaundo: la malla no volvio a reposo"; return false; }

            // 3) Ctrl+Z: el snapshot que vuelve ES EL POSADO -> tiene que volver CON su estado
            UndoUndo();
            const bool stateOk = m->PosedByVertexAnim();
            const bool posOk   = (fabsf(VP::MaxAbs(m) - posedMax) < 0.001f);
            printf("      [vaundo] tras Ctrl+Z: maxAbs=%.2f (pose %.2f, reposo %.2f) %s | posada segun el Core: %s\n",
                   VP::MaxAbs(m), posedMax, maxRest, posOk ? "OK" : "<-- MAL",
                   stateOk ? "SI OK" : "NO (el flag no se snapshoteo) <-- MAL");
            printf("      [vaundo] tras Ctrl+Z: caras=%d (eran %d) sharp=%d seam=%d (esperado 12/12) %s\n",
                   (int)m->faces3d.size(), facesPrev, (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
                   ((int)m->sharpEdges.size() == 12 && (int)m->seamEdges.size() == 12)
                       ? "OK" : "EL UNDO PODO CONTRA LA POSE <-- MAL");
            if (!stateOk || !posOk) ok = false;
            if ((int)m->faces3d.size() != facesPrev) ok = false;
            if ((int)m->sharpEdges.size() != 12 || (int)m->seamEdges.size() != 12) ok = false;

            // 4) y de vuelta en reposo la malla sigue entera (nada se podo porque nada se rompio)
            EvalVertexAnim(*an, m, 1.0f);
            m->ComputeBorders();
            printf("      [vaundo] de vuelta en REPOSO: sharp=%d seam=%d (esperado 12/12) %s\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
                   ((int)m->sharpEdges.size() == 12 && (int)m->seamEdges.size() == 12) ? "OK" : "<-- MAL");
            if ((int)m->sharpEdges.size() != 12 || (int)m->seamEdges.size() != 12) ok = false;
            if (!W3dRunCommand("mode object", e2)) { err = "vaundo: " + e2; return false; }

            // EL ARCHIVO, DESDE AFUERA (se guarda POSADO a proposito: se vuelve a la pose primero)
            EvalVertexAnim(*an, m, 10.0f);
            const std::string proj = dir + "/vaundo.w3d";
            w3dPath = "";
            if (!SaveW3D(proj)) { err = "vaundo: fallo el guardado"; return false; }
            OpenProjectNow(proj);
            {
                Mesh* r = VP::ByName("CuboUndo");
                if (!r) { err = "vaundo: la malla no volvio de disco"; return false; }
                const float mx = VP::MaxAbs(r);
                const bool geoOk = (fabsf(mx - maxRest) < 0.001f);
                const bool mkOk  = ((int)r->sharpEdges.size() == 12 && (int)r->seamEdges.size() == 12);
                printf("      [vaundo] archivo reabierto 'CuboUndo': maxAbs=%.2f (reposo %.2f, pose %.2f) %s | sharp=%d seam=%d %s\n",
                       mx, maxRest, posedMax, geoOk ? "OK" : "LA POSE QUEDO HORNEADA <-- MAL",
                       (int)r->sharpEdges.size(), (int)r->seamEdges.size(), mkOk ? "OK" : "<-- MAL");
                if (!geoOk || !mkOk) ok = false;
            }
            w3dPath = "";
            std::filesystem::remove_all(dir, ec);
            if (!ok) { err = "vaundo: el Ctrl+Z de una op posada sigue podando contra la pose"; return false; }
            printf("      [vaundo] OK\n");
            return true;
        }
    }

    // ========================================================================
    //  vanocargo: una VERTEX ANIM que no se puede leer NO se destruye al guardar
    // ------------------------------------------------------------------------
    //  Misma clase que la malla que no carga, y habia quedado abierta: si
    //  ReadFileBytes fallaba o VertexAnimDeserialize devolvia false, la anim
    //  quedaba con 0 frames y NO SALIA NI UNA LINEA DE LOG. Al guardar,
    //  WriteAnimsVertex no emite "buffers" (no hay frames) y
    //  W3dContainerWriter::PreserveTransient descarta A PROPOSITO todo lo
    //  huerfano bajo "animations/": el blob viejo se borraba del zip y la anim
    //  quedaba como cascara vacia PARA SIEMPRE. Repro de punta a punta.
    // ========================================================================
    if (cmd == "vanoloaded") {
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::string w3dPath;
        std::string dir = W3dDebugFile("vanoloaded") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        PlayAnimation = false;
        bool ok = true;

        std::string e2;
        if (!W3dRunCommand("add cube", e2)) { err = "vanocargo: " + e2; return false; }
        Mesh* m0 = ScriptActiveMesh(); if (!m0) { err = "vanoloaded: sin malla"; return false; }
        m0->SetNameObj("MallaAnimada");
        if (!W3dRunCommand("vtxsetup", e2)) { err = "vanocargo: " + e2; return false; }
        if (m0->animations.empty() || m0->animations[0]->frames.empty())
            { err = "vanoloaded: la malla no quedo con keyframes (el test no probaria nada)"; return false; }
        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        if (!SaveW3D(proj)) { err = "vanoloaded: fallo el guardado base"; return false; }

        // --- romper el blob de la anim ADENTRO del .w3d (magia 'W3DV' -> 'XXXX') ---
        std::string nameBin; size_t bytesBin = 0;
        {
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(proj, &ents)) { err = "vanoloaded: no pude leer el .w3d guardado"; return false; }
            W3dZipWriter w;
            for (size_t i = 0; i < ents.size(); i++)
                if (ents[i].name == "mimetype") w.Add(ents[i].name, ents[i].data);
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "mimetype") continue;
                const std::string& n = ents[i].name;
                const bool isAnim = n.compare(0, 11, "animations/") == 0;
                if (!isAnim || ents[i].data.size() < 4) { w.Add(n, ents[i].data); continue; }
                std::vector<unsigned char> d = ents[i].data;
                d[0] = 'X'; d[1] = 'X'; d[2] = 'X'; d[3] = 'X';   // ya no es un blob de vertex anim
                nameBin = n; bytesBin = d.size();
                w.Add(n, d);
            }
            if (nameBin.empty()) { err = "vanoloaded: el .w3d guardado no trae ningun blob de anim"; return false; }
            if (!w.Save(proj)) { err = "vanoloaded: no pude re-armar el .w3d"; return false; }
        }

        // --- abrirlo: la anim NO carga -> marcada, con aviso (no en silencio) ---
        OpenProjectNow(proj);
        Mesh* m = NULL;
        { std::vector<Object*> all; W3dAllObjects(SceneCollection, all);
          for (size_t i = 0; i < all.size() && !m; i++)
              if (all[i] && all[i]->getType() == ObjectType::mesh && !((Mesh*)all[i])->animations.empty())
                  m = (Mesh*)all[i]; }
        if (!m) { err = "vanoloaded: la malla animada no volvio a la escena"; return false; }
        VertexAnimation* a = m->animations[0];
        printf("      [vanocargo] tras abrir el .w3d con el blob roto: '%s' anim '%s' keyframes=%d | marcada 'no cargo': %s\n",
               m->name.c_str(), a->name.c_str(), (int)a->frames.size(), a->notLoaded ? "SI OK" : "NO <-- MAL");
        if (!a->frames.empty()) { printf("      [vanocargo] (la anim cargo: el lector deberia haberla rechazado)\n"); ok = false; }
        if (!a->notLoaded) ok = false;

        // --- y guardar encima TIENE que negarse, sin tocar el archivo ----------
        const std::string proj2 = dir + "/proy2.w3d";
        const bool saved = SaveW3D(proj2);
        printf("      [vanocargo] guardar la escena degradada: %s\n", saved ? "SE COMPLETO <-- MAL" : "FRENADO OK");
        if (saved) ok = false;

        // --- el .w3d de origen sigue con su blob (no se lo comio nadie) --------
        {
            std::vector<W3dZipEntry> ents;
            size_t now = 0; bool is = false;
            if (W3dZipRead(proj, &ents))
                for (size_t i = 0; i < ents.size(); i++)
                    if (ents[i].name == nameBin) { is = true; now = ents[i].data.size(); }
            printf("      [vanocargo] el .w3d de origen: '%s' %s (%d bytes, eran %d)\n",
                   nameBin.c_str(), is ? "intact" : "DESAPARECIO <-- MAL", (int)now, (int)bytesBin);
            if (!is || now != bytesBin) ok = false;
        }
        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "vanoloaded: una vertex anim que no se pudo leer se sigue destruyendo al guardar"; return false; }
        printf("      [vanocargo] OK\n");
        return true;
    }

    // ========================================================================
    //  uinocarga: una ESCENA UI que no parsea NO desaparece del proyecto
    // ------------------------------------------------------------------------
    //  LoadUIProject devolvia NULL con w3dLogfE (sin W3dAvisof) y el nodo no
    //  se creaba; al guardar, project.json salia sin ese nodo. Los bytes del
    //  .w3dui sobreviven por PreserveTransient, asi que no es destruccion, pero
    //  el usuario pierde la escena UI sin enterarse (queda un huerfano que ya no
    //  referencia nadie). Mismo criterio que la malla: avisar y FRENAR.
    // ========================================================================
    if (cmd == "uinoload") {
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::string w3dPath;
        extern std::string g_w3dUINotLoaded;
        std::string dir = W3dDebugFile("uinoload") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        PlayAnimation = false;
        bool ok = true;

        UI* esc = new UI(NULL, Vector3(0,0,0)); esc->SetNameObj("MenuPrincipal");
        Rect2D* panel = new Rect2D(esc); panel->SetNameObj("PanelDelMenu");
        (void)panel;
        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        if (!SaveW3D(proj)) { err = "uinoload: fallo el guardado base"; return false; }

        // --- romper el .w3dui ADENTRO del .w3d (deja de ser JSON) --------------
        std::string nameUi; size_t bytesUi = 0;
        {
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(proj, &ents)) { err = "uinoload: no pude leer el .w3d guardado"; return false; }
            W3dZipWriter w;
            for (size_t i = 0; i < ents.size(); i++)
                if (ents[i].name == "mimetype") w.Add(ents[i].name, ents[i].data);
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "mimetype") continue;
                const std::string& n = ents[i].name;
                const bool isUi = n.size() > 6 && n.compare(n.size() - 6, 6, ".w3dui") == 0;
                if (!isUi) { w.Add(n, ents[i].data); continue; }
                const std::string broken = "esto no es json {{{ <<< ";
                nameUi = n; bytesUi = broken.size();
                w.AddText(n, broken);
            }
            if (nameUi.empty()) { err = "uinoload: el .w3d guardado no trae ninguna escena UI"; return false; }
            if (!w.Save(proj)) { err = "uinoload: no pude re-armar el .w3d"; return false; }
        }

        // --- abrirlo: la escena UI no parsea -> el nodo no esta, pero se avisa --
        g_w3dUINotLoaded.clear();
        OpenProjectNow(proj);
        Object* returned = SceneCollection ? FindObjectByName(SceneCollection, "MenuPrincipal") : NULL;
        printf("      [uinocarga] tras abrir el .w3d con el .w3dui roto: nodo 'MenuPrincipal' %s | freno prendido: %s ('%s')\n",
               returned ? "is" : "NO ESTA (se omitio)", g_w3dUINotLoaded.empty() ? "NO <-- MAL" : "SI OK",
               g_w3dUINotLoaded.c_str());
        if (g_w3dUINotLoaded.empty()) ok = false;

        // --- y guardar encima TIENE que negarse (sino la escena sale del .w3d) --
        const std::string proj2 = dir + "/proy2.w3d";
        const bool saved = SaveW3D(proj2);
        printf("      [uinocarga] guardar el proyecto sin esa escena: %s\n", saved ? "SE COMPLETO <-- MAL" : "FRENADO OK");
        if (saved) ok = false;

        // --- el .w3d de origen sigue teniendo la entrada ------------------------
        {
            std::vector<W3dZipEntry> ents;
            size_t now = 0; bool is = false;
            if (W3dZipRead(proj, &ents))
                for (size_t i = 0; i < ents.size(); i++)
                    if (ents[i].name == nameUi) { is = true; now = ents[i].data.size(); }
            printf("      [uinocarga] el .w3d de origen: '%s' %s (%d bytes, eran %d)\n",
                   nameUi.c_str(), is ? "intact" : "DESAPARECIO <-- MAL", (int)now, (int)bytesUi);
            if (!is || now != bytesUi) ok = false;
        }
        g_w3dUINotLoaded.clear();
        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "uinoload: una escena UI que no parsea se sigue perdiendo del proyecto en silencio"; return false; }
        printf("      [uinocarga] OK\n");
        return true;
    }

    // ========================================================================
    //  olvidorigen: el cartel de "archivo externo que falta" SE PUEDE APAGAR
    // ------------------------------------------------------------------------
    //  Fallo que introdujimos: ahora TODA malla importada por el menu queda con
    //  el .obj/.fbx marcado como referencia externa. Si el usuario mueve o borra
    //  ese .obj (bajarlo a Descargas, importarlo y limpiar la carpeta es EL flujo
    //  tipico), CADA guardado tira "Guardado, pero 1 file(s) external(s) NO
    //  estan" y no habia NADA en la UI que mostrara ni borrara Mesh::origen.
    //  La geometria esta a salvo (va horneada en el .w3dm), o sea que el aviso
    //  era RUIDO IRREVERSIBLE. Ahora hay salida por el menu:
    //  Object > Set Origin > Clear Original File. Escena POR DEFECTO.
    // ========================================================================
    if (cmd == "forgetorigin") {
        extern bool SaveW3D(const std::string&);
        extern std::string w3dPath;
        std::string dir = W3dDebugFile("forgetorigin") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::string obj = dir + "/piramide.obj";
        {
            FILE* fp = fopen(obj.c_str(), "wb");
            if (!fp) { err = "forgetorigin: no pude escribir el .obj de prueba"; return false; }
            fputs("o Piramide\n"
                  "v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nv 0 2 0\n"
                  "f 1 2 3\nf 1 3 4\nf 1 5 2\nf 2 5 3\nf 3 5 4\nf 4 5 1\n", fp);
            fclose(fp);
        }
        PlayAnimation = false;
        bool ok = true;
        printf("      [olvidorigen] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija) OK");
        if (CollectionActive == SceneCollection) ok = false;

        if (!ImportModelByExtension(obj)) { err = "forgetorigin: el import fallo"; return false; }
        Mesh* imp = NULL;
        { std::vector<Object*> all; W3dAllObjects(SceneCollection, all);
          for (size_t i = 0; i < all.size() && !imp; i++)
              if (all[i] && all[i]->getType() == ObjectType::mesh && ((Mesh*)all[i])->origin == obj)
                  imp = (Mesh*)all[i]; }
        if (!imp) { err = "forgetorigin: la malla importada no quedo con 'origen'"; return false; }

        // EL FLUJO TIPICO: el usuario limpia la carpeta de Descargas
        std::filesystem::remove(obj, ec);
        printf("      [olvidorigen] el .obj original se borro del disco: %s\n",
               w3dFileSystem::FileExists(obj) ? "sigue ahi <-- MAL" : "ya no esta OK");

        // 1) el guardado deja constancia de que FALTA (y ese es el cartel eterno)
        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        { extern void NotificationsClear(); NotificationsClear(); }
        if (!SaveW3D(proj)) { err = "forgetorigin: fallo el guardado"; return false; }
        // ...pero NO es un error del guardado: el original es solo procedencia (la geometria viaja adentro). Antes salia
        // "Guardado, pero 1 archivo externo NO esta (ver EXTERNALS.txt)" y el usuario no sabia cual (en Android no hay
        // como abrir EXTERNALS.txt)
        {
            extern bool NotificationVisible(const std::string&);
            const bool red = NotificationVisible("piramide.obj");   // (el aviso rojo NOMBRA el archivo que falta)
            const bool saved = NotificationVisible(T("Project saved: "));
            printf("      [olvidorigen] 1b) el aviso del guardado: %s\n",
                   red ? "dice que FALTA un archivo <-- MAL (es solo el original)" : saved ? "Project saved OK" : "ninguno <-- MAL");
            if (red || !saved) ok = false;
        }
        {
            std::vector<W3dZipEntry> ents; std::string ext;
            if (!W3dZipRead(proj, &ents)) { err = "forgetorigin: no pude leer el .w3d"; return false; }
            for (size_t i = 0; i < ents.size(); i++)
                if (ents[i].name == "EXTERNALS.txt")
                    ext.assign(ents[i].data.empty() ? "" : (const char*)&ents[i].data[0], ents[i].data.size());
            const bool missing = ext.find("piramide.obj") != std::string::npos && ext.find("FALTA") != std::string::npos;
            printf("      [olvidorigen] 1) EXTERNALS.txt nombra el .obj como FALTA: %s\n",
                   missing ? "si (el cartel que hay que poder apagar)" : "NO <-- el test no prueba nada");
            if (!missing) ok = false;
        }
        // y la geometria esta a salvo adentro: el aviso es RUIDO, no una perdida
        {
            std::vector<W3dZipEntry> ents; bool hasMesh = false; size_t bytes = 0;
            if (W3dZipRead(proj, &ents))
                for (size_t i = 0; i < ents.size(); i++) {
                    const std::string& n = ents[i].name;
                    if (n.size() > 5 && (n.compare(n.size() - 5, 5, ".w3dm") == 0 || n.compare(n.size() - 5, 5, ".w3db") == 0)) { hasMesh = true; bytes += ents[i].data.size(); }
                }
            printf("      [olvidorigen] la geometria viaja ADENTRO del .w3d (.w3dm/.w3db): %s (%d bytes)\n",
                   hasMesh ? "si OK" : "NO <-- MAL", (int)bytes);
            if (!hasMesh) ok = false;
        }

        // 2) LA SALIDA: Object > Set Origin > Clear Original File
        DeselectAll(); ActiveObj = imp; imp->Select();
        ObjSelects.clear(); ObjSelects.push_back(imp);
        const int forgotten = ForgetOriginSelected();
        printf("      [olvidorigen] 2) Clear Original File: mallas que olvidaron su origen=%d | Mesh::origen ahora='%s'\n",
               forgotten, imp->origin.c_str());
        if (forgotten != 1 || !imp->origin.empty()) ok = false;

        // 3) y el cartel se apago: el proximo guardado ya no lo nombra
        const std::string proj2 = dir + "/proy2.w3d";
        if (!SaveW3D(proj2)) { err = "forgetorigin: fallo el segundo guardado"; return false; }
        {
            std::vector<W3dZipEntry> ents; std::string ext; bool hasMesh = false;
            if (!W3dZipRead(proj2, &ents)) { err = "forgetorigin: no pude leer el segundo .w3d"; return false; }
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "EXTERNALS.txt")
                    ext.assign(ents[i].data.empty() ? "" : (const char*)&ents[i].data[0], ents[i].data.size());
                const std::string& n = ents[i].name;
                if (n.size() > 5 && (n.compare(n.size() - 5, 5, ".w3dm") == 0 || n.compare(n.size() - 5, 5, ".w3db") == 0)) hasMesh = true;
            }
            const bool clean = ext.find("piramide.obj") == std::string::npos;
            printf("      [olvidorigen] 3) el .w3d nuevo NO nombra el .obj: %s | y la geometria sigue adentro: %s\n",
                   clean ? "OK" : "LO SIGUE NOMBRANDO <-- MAL (el cartel no se puede apagar)",
                   hasMesh ? "OK" : "SE PERDIO <-- MAL");
            if (!clean || !hasMesh) ok = false;
        }
        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "forgetorigin: el aviso de archivo externo faltante sigue sin poder apagarse"; return false; }
        printf("      [olvidorigen] OK\n");
        return true;
    }

    handled = false;
    return false;
}
