#include "Helpers.h"
#include "test/W3dScript.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/MeshEdit.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Pick3D.h"
#include "edit/PolyMesh.h"
#include "ViewPorts/ViewPort3D.h"
#include <set>
#include <algorithm>
#include "ViewPorts/PopUp/RedoMeshPanel.h"
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>
#include "base/W3dNoNearFar.h"

bool ScriptTopologyCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- vcolor : el pincel de VERTEX COLOR. Misma pasada que el de pesos (circulo, falloff,
    //      mascara, marcas) pero escribiendo color en la capa activa. Cubre: mezcla segun
    //      intensidad*falloff, capa Per-Vertex (todos los corners de una posicion quedan del
    //      MISMO color), color POR INDICE de paleta (no se mezcla: el falloff decide quien) y
    //      el undo por trazo. ----
    if (cmd == "vcolor") {
        bool ok = true;
        const bool pvPrev = BrushGet().perVertex; BrushGet().perVertex = false;   // este test mide el pincel POR CORNER
        struct VP {   // proyector sintetico: cada render-vert en su columna
            Mesh* m;
            static bool Proj(void* ctx, int i, float& sx, float& sy) {
                VP* c = (VP*)ctx;
                if (i < 0 || i >= c->m->vertexSize) return false;
                sx = (float)i * 3.0f; sy = 0.0f;   // todos cerca: el pincel los agarra a todos
                return true;
            }
        };
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!o) { err = "vcolor: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o;
        DeselectAll(); o->Select(); ActiveObj = m;
        m->GenerateRender();
        if (!m->vertexColor) {   // el pincel la crea sola al primer trazo; aca se prepara igual
            m->vertexColor = new GLubyte[(size_t)m->vertexSize * 4];
            for (int i = 0; i < m->vertexSize * 4; i++) m->vertexColor[i] = 255;
        }
        m->PopulateLayers();
        const int layer = m->activeColor;
        if (layer < 0 || layer >= (int)m->colorLayers.size()) { err = "vcolor: la malla no tiene capa de color"; return false; }
        ColorLayer* cl = m->colorLayers[layer];
        const int nC = m->CountCorners();
        VP ctx; ctx.m = m;
        unsigned char red[4] = { 255, 0, 0, 255 };

        // 1) MEZCLA: intensidad 0.5 sobre blanco -> gris rojizo (no llega a rojo pleno)
        W3dFalloff plane; plane.type = FoConstant;   // sin caida: la cuenta es exacta y clara
        BrushStrokeReset();
        bool didPaint = BrushApplyColor(m, layer, 0.0f, 0.0f, 10000.0f, 0.5f, red, -1, VP::Proj, &ctx, NULL, &plane);
        const int r0 = cl->color[0], g0 = cl->color[1];
        const bool mix = didPaint && r0 == 255 && g0 > 100 && g0 < 155;  // 255 -> ~127 en verde
        printf("      [vcolor] mezcla al 50%%: rgba(%d,%d,%d) sobre blanco (esp verde ~127) -> %s\n",
               r0, g0, (int)cl->color[2], mix?"OK":"MAL");
        if (!mix) ok = false;

        // 2) al 100% queda el color EXACTO
        BrushStrokeReset();
        BrushApplyColor(m, layer, 0.0f, 0.0f, 10000.0f, 1.0f, red, -1, VP::Proj, &ctx, NULL, &plane);
        const bool full = cl->color[0] == 255 && cl->color[1] == 0 && cl->color[2] == 0;
        printf("      [vcolor] al 100%%: rgba(%d,%d,%d) (esp 255,0,0) -> %s\n",
               (int)cl->color[0], (int)cl->color[1], (int)cl->color[2], full?"OK":"MAL");
        if (!full) ok = false;

        // 3) PER-VERTICE: todos los corners de una MISMA posicion quedan del mismo color, aunque
        //    el pincel toque uno solo. Es la diferencia con Per-Corner y lo que lo hace destructivo.
        for (size_t i = 0; i < cl->color.size(); i++) cl->color[i] = 255;   // blanco de nuevo
        cl->perVertex = true;
        unsigned char blue[4] = { 0, 0, 255, 255 };
        struct VP1 {  // ahora SOLO el render-vert 0 cae adentro del circulo
            Mesh* m;
            static bool Proj(void* ctx, int i, float& sx, float& sy) {
                VP1* c = (VP1*)ctx;
                if (i < 0 || i >= c->m->vertexSize) return false;
                sx = (i == 0) ? 0.0f : 10000.0f; sy = 0.0f;
                return true;
            }
        };
        VP1 ctx1; ctx1.m = m;
        BrushStrokeReset();
        BrushApplyColor(m, layer, 0.0f, 0.0f, 50.0f, 1.0f, blue, -1, VP1::Proj, &ctx1, NULL, &plane);
        int blueCount = 0;
        for (int i = 0; i < nC; i++) if (cl->color[(size_t)i*4+2] == 255 && cl->color[(size_t)i*4] == 0) blueCount++;
        // el vertice del corner 0 lo comparten 3 caras del cubo -> 3 corners azules
        const bool byVert = (blueCount == 3);
        printf("      [vcolor] Per-Vertex: corners pintados por tocar UNO = %d (cubo: 3 caras comparten el vertice) -> %s\n",
               blueCount, byVert?"OK":"MAL");
        if (!byVert) ok = false;

        // 4) POR INDICE de paleta: el indice no se mezcla (el falloff decide QUIEN, no cuanto)
        cl->perVertex = false;
        cl->byIndex = true;
        cl->index.assign((size_t)nC, -1);
        BrushStrokeReset();
        BrushApplyColor(m, layer, 0.0f, 0.0f, 10000.0f, 1.0f, red, 3, VP::Proj, &ctx, NULL, &plane);
        int withIdx = 0;
        for (int i = 0; i < nC; i++) if (cl->index[(size_t)i] == 3) withIdx++;
        const bool idxOk = (withIdx == nC);
        printf("      [vcolor] por indice: corners con indice 3 = %d de %d -> %s\n", withIdx, nC, idxOk?"OK":"MAL");
        if (!idxOk) ok = false;

        // 5) UNDO por trazo: el snapshot devuelve colores E indices
        cl->byIndex = false;
        for (size_t i = 0; i < cl->color.size(); i++) cl->color[i] = 255;
        UndoColorStart(m, layer);
        BrushStrokeReset();
        BrushApplyColor(m, layer, 0.0f, 0.0f, 10000.0f, 1.0f, red, -1, VP::Proj, &ctx, NULL, &plane);
        const bool prevUndo = (cl->color[0] == 255 && cl->color[1] == 0);
        UndoColorConfirm(true);
        UndoUndo();
        const bool returned = (cl->color[0] == 255 && cl->color[1] == 255 && cl->color[2] == 255);
        printf("      [vcolor] undo del trazo: pinto=%s | deshacer restaura el blanco=%s\n",
               prevUndo?"OK":"MAL", returned?"OK":"MAL");
        if (!prevUndo || !returned) ok = false;

        // 6) CORNERS INDIVIDUALES: el caso real. Los 2-3 corners que comparten una esquina caen
        //    en el MISMO punto del vertice, asi que si el pincel testeara ahi seria imposible
        //    pintar uno solo (agarraba los 3 juntos, que es el bug que se reporto). El pincel
        //    tiene que testear la posicion del CUADRADITO: corrida hacia el centro de su cara.
        {
            cl->perVertex = false;
            for (size_t i = 0; i < cl->color.size(); i++) cl->color[i] = 255;
            // proyector REALISTA: cada render-vert en la posicion de SU VERTICE -> los corners
            // que comparten esquina se superponen, igual que en pantalla.
            struct VPV {
                Mesh* m;
                static bool Proj(void* ctx, int i, float& sx, float& sy) {
                    VPV* c = (VPV*)ctx;
                    if (i < 0 || i >= (int)c->m->vertCtrlPoint.size()) return false;
                    const int cp = c->m->vertCtrlPoint[i];
                    if (cp < 0) return false;
                    sx = (float)((cp % 4) * 200); sy = (float)((cp / 4) * 200);
                    return true;
                }
            };
            WeightPaintEnsureMap(m);
            VPV ctxv; ctxv.m = m;
            // la posicion del cuadradito del corner 0 (MISMA cuenta que el editor: el centro de
            // la cara en pantalla y un 25% hacia el). Si el editor cambia el corrimiento, este
            // test lo tiene que ver.
            const std::vector<int>& face0 = m->faces3d[0].idx;
            float cx0 = 0.0f, cy0 = 0.0f, sumX = 0.0f, sumY = 0.0f;
            for (size_t k = 0; k < face0.size(); k++) {
                float sx, sy; VPV::Proj(&ctxv, face0[k], sx, sy);
                sumX += sx; sumY += sy;
                if (k == 0) { cx0 = sx; cy0 = sy; }
            }
            const float ccx = sumX / (float)face0.size(), ccy = sumY / (float)face0.size();
            const float objX = cx0 + (ccx - cx0) * 0.25f, objY = cy0 + (ccy - cy0) * 0.25f;

            unsigned char green[4] = { 0, 255, 0, 255 };
            BrushStrokeReset();
        BrushApplyColor(m, layer, objX, objY, 20.0f, 1.0f, green, -1, VPV::Proj, &ctxv, NULL, &plane);
            int painted = 0;
            for (int i = 0; i < nC; i++) if (cl->color[(size_t)i*4+1] == 255 && cl->color[(size_t)i*4] == 0) painted++;
            // cuantos corners comparten ese vertice (en un cubo, 3): con el bug se pintaban TODOS
            int share = 0;
            { const int cp0 = m->vertCtrlPoint[face0[0]];
              for (size_t f = 0; f < m->faces3d.size(); f++)
                for (size_t k = 0; k < m->faces3d[f].idx.size(); k++)
                    if (m->vertCtrlPoint[m->faces3d[f].idx[k]] == cp0) share++; }
            const bool individual = (painted == 1);
            printf("      [vcolor] corner individual: pintados=%d de %d que comparten esa esquina -> %s\n",
                   painted, share, individual?"OK":"MAL");
            if (!individual) ok = false;
        }

        // 7) FUSION Per-Corner -> Per-Vertex: los corners que comparten posicion quedan con el
        //    PROMEDIO de sus colores. Antes el flag solo cambiaba el horneado y los colores de
        //    los otros corners seguian guardados intactos (volver atras devolvia todo): no
        //    perdia nada, pero tampoco mezclaba, que es lo que uno espera al unificar.
        {
            cl->perVertex = false; cl->byIndex = false;
            for (size_t i = 0; i < cl->color.size(); i++) cl->color[i] = 0;
            WeightPaintEnsureMap(m);
            // los corners de UN vertice: al primero se le pone 255 en rojo, a los otros 0
            const int cpX = m->vertCtrlPoint[m->faces3d[0].idx[0]];
            std::vector<int> own;
            { int L = 0;
              for (size_t f = 0; f < m->faces3d.size(); f++)
                for (size_t c = 0; c < m->faces3d[f].idx.size(); c++, L++)
                    if (m->vertCtrlPoint[m->faces3d[f].idx[c]] == cpX) own.push_back(L); }
            if (own.empty()) { err = "vcolor: el cubo no dio corners para el vertice"; return false; }
            cl->color[(size_t)own[0] * 4] = 255;                 // uno rojo, el resto en 0
            const int expected = (int)(255.0f / (float)own.size() + 0.5f);   // el promedio
            const bool hadChange = VertexColorMergePerVertex(m, layer);
            bool allEqual = true;
            for (size_t k = 0; k < own.size(); k++)
                if ((int)cl->color[(size_t)own[k] * 4] != expected) allEqual = false;
            printf("      [vcolor] fusion Per-Vertex: %d corners de esa esquina -> todos en %d (promedio de 255 y ceros)=%s cambio=%s\n",
                   (int)own.size(), expected, allEqual?"OK":"MAL", hadChange?"OK":"MAL");
            if (!allEqual || !hadChange) ok = false;
        }

        BrushGet().perVertex = pvPrev;
        UndoClear();
        if (!ok) { err = "vcolor: ver los MAL de arriba"; return false; }
        return true;
    }

    // ---- booltest : el modificador BOOLEAN (no destructivo). Dos cubos que se solapan a medias;
    //      se asierta sobre la MALLA GENERADA (la que se ve), para las 3 operaciones:
    //        * la caja envolvente: union = la de los dos; difference = la de A menos el pedazo
    //          comido; intersect = solo el solape
    //        * CERRADA: cada arista compartida por exactamente 2 caras (sino hay agujeros)
    //        * poligonos: hay quads que sobrevivieron (no se triangulo todo)
    //      y el CACHE: sin tocar nada no se regenera; mover el target si; editar el target si. ----
    if (cmd == "booltest") {
        bool ok = true;
        Object* oa = NewMesh(MeshType(MeshType::cube), NULL, false);
        Object* ob = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!oa || !ob) { err = "booltest: NewMesh fallo"; return false; }
        Mesh* A = (Mesh*)oa; Mesh* B = (Mesh*)ob;
        A->GenerateRender(); B->GenerateRender();
        // B corrido +1 en X: se solapa con la mitad derecha de A (cubo de 2 de lado centrado)
        B->pos.x = 1.0f; { extern bool g_objectsMoved; g_objectsMoved = true; }
        DeselectAll(); oa->Select(); ActiveObj = A;
        UndoModAdd(A, ModifierType::Boolean);
        Modifier* md = A->modifiers.back();
        md->target = B;

        struct BT {
            // caja envolvente + cerrada + cuantos quads, de la malla GENERADA
            static void Measure(Mesh* m, float& x0, float& x1, int& quads, int& open) {
                x0 = 1e9f; x1 = -1e9f; quads = 0; open = 0;
                if (!m->genValid || !m->genVertex) return;
                for (int i = 0; i < m->genVertexSize; i++) { float x = m->genVertex[i*3]; if (x < x0) x0 = x; if (x > x1) x1 = x; }
                // las caras se hornean como poligonos en el Apply, pero la GEN es triangulos de render:
                // los quads se cuentan con el mismo pipeline que el Apply (PolyMesh del stack)
                std::map<std::pair<int,int>, int> edges;   // por POSICION cuantizada: cuantas caras la usan
                std::map<std::string,int> pos;
                std::vector<int> rv((size_t)m->genVertexSize, 0);
                for (int i = 0; i < m->genVertexSize; i++) {
                    int q[3] = { (int)floorf(m->genVertex[i*3]*1000.0f+0.5f), (int)floorf(m->genVertex[i*3+1]*1000.0f+0.5f), (int)floorf(m->genVertex[i*3+2]*1000.0f+0.5f) };
                    std::string k((const char*)q, sizeof(q));
                    std::map<std::string,int>::iterator it = pos.find(k);
                    if (it == pos.end()) { rv[(size_t)i] = (int)pos.size(); pos[k] = rv[(size_t)i]; } else rv[(size_t)i] = it->second;
                }
                for (int t = 0; t + 2 < m->genFacesSize; t += 3) {
                    int a = rv[(size_t)m->genFaces[t]], b = rv[(size_t)m->genFaces[t+1]], c = rv[(size_t)m->genFaces[t+2]];
                    int e[3][2] = { {a,b}, {b,c}, {c,a} };
                    for (int k = 0; k < 3; k++) { int p = e[k][0], q = e[k][1]; if (p == q) continue;
                        std::pair<int,int> key = (p < q) ? std::make_pair(p,q) : std::make_pair(q,p);
                        edges[key]++; }
                }
                // en una malla de triangulos cerrada, las aristas del BORDE de los triangulos internas a un
                // quad aparecen 2 veces (las diagonales tambien): solo una arista con 1 uso es un agujero
                std::vector<Vector3> P((size_t)pos.size());
                for (int i = 0; i < m->genVertexSize; i++) P[(size_t)rv[(size_t)i]] = Vector3(m->genVertex[i*3], m->genVertex[i*3+1], m->genVertex[i*3+2]);
                // aristas con UN solo uso: candidatas a agujero...
                std::vector<std::pair<Vector3,Vector3> > loose;
                for (std::map<std::pair<int,int>,int>::iterator it = edges.begin(); it != edges.end(); ++it)
                    if (it->second == 1) loose.push_back(std::make_pair(P[(size_t)it->first.first], P[(size_t)it->first.second]));
                // ...salvo que sean una T-JUNCTION: el BSP parte la arista de la costura coplanar de UN
                // lado (-1..0 y 0..1) y no del otro (-1..1). Es la misma linea cubierta dos veces, no un
                // agujero. Una suelta cuya punto medio cae SOBRE otra suelta colineal esta tapada.
                struct TJ { static bool OverSegment(const Vector3& q, const Vector3& a, const Vector3& b) {
                    Vector3 ab = b - a; const float L2 = ab.LengthSq(); if (L2 < 1e-12f) return false;
                    const float t = (q - a).Dot(ab) / L2; if (t < -1e-3f || t > 1.0f + 1e-3f) return false;
                    return ((a + ab * t) - q).Length() < 1e-3f; } };
                for (size_t i = 0; i < loose.size(); i++) {
                    const Vector3 mid = (loose[i].first + loose[i].second) * 0.5f;
                    bool covered = false;
                    for (size_t j = 0; j < loose.size() && !covered; j++) {
                        if (i == j) continue;
                        // la otra cubre a esta (esta es la mitad) o esta cubre a la otra (esta es la larga)
                        const Vector3 midJ = (loose[j].first + loose[j].second) * 0.5f;
                        if (TJ::OverSegment(mid, loose[j].first, loose[j].second) ||
                            TJ::OverSegment(midJ, loose[i].first, loose[i].second)) covered = true;
                    }
                    if (!covered) {
                        if (open < 4) printf("         AGUJERO: (%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f)\n",
                            loose[i].first.x, loose[i].first.y, loose[i].first.z, loose[i].second.x, loose[i].second.y, loose[i].second.z);
                        open++;
                    }
                }
                (void)quads;
            }
        };
        const char* names[3] = { "intersect", "union", "difference" };
        // caja esperada en X: A = [-1,1], B = [0,2]
        const float espX0[3] = { 0.0f, -1.0f, -1.0f };
        const float espX1[3] = { 1.0f,  2.0f,  0.0f };
        for (int op = 0; op < 3; op++) {
            md->boolOp = op;
            A->GenerateMeshModified();
            float x0, x1; int quads, open;
            BT::Measure(A, x0, x1, quads, open);
            const bool box = A->genValid && fabsf(x0 - espX0[op]) < 1e-3f && fabsf(x1 - espX1[op]) < 1e-3f;
            const bool closed = (open == 0);
            printf("      [booltest] %-10s caja X=[%.2f, %.2f] (esp [%.0f, %.0f]) %s | sin agujeros (%d) %s | caras=%d\n",
                   names[op], x0, x1, espX0[op], espX1[op], box?"OK":"MAL", open, closed?"OK":"MAL", A->genFacesSize/3);
            if (!box || !closed) ok = false;
        }
        // POLIGONOS: el Apply baja el stack a faces3d. Se mide con el mismo pipeline (sin aplicar):
        // en la DIFERENCIA la cara izquierda de A (x=-1) no la toca ningun plano de B -> sigue quad.
        {
            md->boolOp = 2;
            PolyMesh W; bool sm = false;
            extern bool Mesh_ApplyStackPublic(Mesh*, PolyMesh&, bool&);
            int quads = 0, ngons = 0, tris = 0;
            if (Mesh_ApplyStackPublic(A, W, sm))
                for (size_t f = 0; f < W.F.size(); f++) { size_t n = W.F[f].size(); if (n == 3) tris++; else if (n == 4) quads++; else ngons++; }
            printf("      [booltest] poligonos de la diferencia: quads=%d ngons=%d tris=%d (esp quads>=1: la cara que ningun plano corta sigue quad) -> %s\n",
                   quads, ngons, tris, (quads >= 1)?"OK":"MAL");
            if (quads < 1) ok = false;
        }
        // EL: un prisma angosto y alto atraviesa el cubo -> la tapa y el fondo quedan
        // con agujero (si o si hay que cortarlas), pero las 4 PAREDES no las toca nada y tienen que
        // salir INTACTAS: quads, sin un solo vertice de mas. Es lo que rompia el BSP con planos
        // infinitos (el lado del prisma partia las paredes que ni tocaba).
        {
            B->pos = Vector3(0.0f, 0.0f, 0.0f); B->scale = Vector3(0.5f, 2.0f, 0.5f);
            { extern bool g_objectsMoved; g_objectsMoved = true; }
            md->boolOp = 2;
            PolyMesh W; bool sm = false;
            extern bool Mesh_ApplyStackPublic(Mesh*, PolyMesh&, bool&);
            int intactWalls = 0, total = 0;
            if (Mesh_ApplyStackPublic(A, W, sm)) {
                total = (int)W.F.size();
                // una pared intacta = un quad cuyos 4 vertices son ESQUINAS del cubo (|x|=|y|=|z|=1)
                for (size_t f = 0; f < W.F.size(); f++) {
                    if (W.F[f].size() != 4) continue;
                    bool corners = true;
                    for (size_t k = 0; k < 4; k++) { const Vector3& q = W.P[(size_t)W.F[f][k]];
                        if (fabsf(fabsf(q.x) - 1.0f) > 1e-4f || fabsf(fabsf(q.y) - 1.0f) > 1e-4f || fabsf(fabsf(q.z) - 1.0f) > 1e-4f) corners = false; }
                    if (corners) intactWalls++;
                }
            }
            // ...y la TAPA (y=1) tiene que ser UN solo ngon con ojo de cerradura: los 4 vertices
            // originales en el borde + los 4 del prisma adentro, unidos por un corte de ancho cero
            // (el puente aparece dos veces). Ni vertices nuevos sobre el borde, ni abanico.
            // la tapa (y=1) queda en DOS poligonos simples: la "U" (4 esquinas + 4 del prisma = 8) y el
            // "cuadrado" (2 esquinas + 2 del prisma); ninguna cara repite un vertice
            int caps = 0, capU = 0, capQuad = 0, repeated = 0;
            for (size_t f = 0; f < W.F.size(); f++) {
                bool inCap = true;
                for (size_t k = 0; k < W.F[f].size() && inCap; k++) if (fabsf(W.P[(size_t)W.F[f][k]].y - 1.0f) > 1e-4f) inCap = false;
                if (!inCap) continue;
                caps++;
                if (W.F[f].size() == 8) capU++; else if (W.F[f].size() == 4) capQuad++;
                for (size_t k = 0; k < W.F[f].size(); k++) for (size_t k2 = k + 1; k2 < W.F[f].size(); k2++) if (W.F[f][k] == W.F[f][k2]) repeated++;
            }
            // triangulacion: cada cara triangulada tiene que cubrir EXACTAMENTE su area, con todos los
            // triangulos del mismo lado (un abanico cruzado o una oreja mal recortada se nota aca)
            int badTris = 0;
            { std::vector<float> pos; for (size_t i = 0; i < W.P.size(); i++) { pos.push_back(W.P[i].x); pos.push_back(W.P[i].y); pos.push_back(W.P[i].z); }
              for (size_t f = 0; f < W.F.size(); f++) {
                const std::vector<int>& id = W.F[f]; const int nn = (int)id.size(); if (nn < 3) continue;
                Vector3 nrm(0, 0, 0), av(0, 0, 0);
                for (int i = 0; i < nn; i++) { const Vector3& p0 = W.P[(size_t)id[i]]; const Vector3& p1 = W.P[(size_t)id[(i + 1) % nn]];
                    nrm.x += (p0.y - p1.y) * (p0.z + p1.z); nrm.y += (p0.z - p1.z) * (p0.x + p1.x); nrm.z += (p0.x - p1.x) * (p0.y + p1.y);
                    av += Vector3::Cross(p0, p1); }
                if (nrm.Length() < 1e-9f) continue;
                nrm = nrm.Normalized();
                const float areaPoly = 0.5f * av.Dot(nrm);
                std::vector<MeshIndex> tri; W3dTriangulateFace(&pos[0], id, tri);
                float areaTris = 0.0f; bool negative = false;
                for (size_t t = 0; t + 2 < tri.size(); t += 3) {
                    const Vector3& p0 = W.P[tri[t]]; const Vector3& p1 = W.P[tri[t + 1]]; const Vector3& p2 = W.P[tri[t + 2]];
                    const float at = 0.5f * Vector3::Cross(p1 - p0, p2 - p0).Dot(nrm);
                    if (at < -1e-5f) negative = true;
                    areaTris += at; }
                if (negative || fabsf(areaTris - areaPoly) > 1e-3f * (areaPoly > 1.0f ? areaPoly : 1.0f)) {
                    badTris++; printf("         TRIANGULACION MAL: cara %d (%d corners) area poly %.4f tris %.4f%s\n", (int)f, nn, areaPoly, areaTris, negative ? " (triangulo dado vuelta)" : ""); }
              } }
            const bool eyeOk = (caps == 2) && (capU == 1) && (capQuad == 1) && (repeated == 0) && (badTris == 0);
            printf("      [booltest] prisma a traves de la tapa: quads intactos=%d (esp 4: las paredes) de %d caras -> %s | tapa: %d caras (U de 8: %d, quad: %d, vertices repetidos: %d; esp 2/1/1/0) | triangulacion mal: %d -> %s\n",
                   intactWalls, total, (intactWalls >= 4) ? "OK" : "MAL", caps, capU, capQuad, repeated, badTris, eyeOk ? "OK" : "MAL");
            if (intactWalls < 4 || !eyeOk) ok = false;
            B->scale = Vector3(1.0f, 1.0f, 1.0f); B->pos = Vector3(1.0f, 0.0f, 0.0f);
            { extern bool g_objectsMoved; g_objectsMoved = true; }
        }

        // CACHE: regenerar cuesta; sin cambios NO tiene que pasar. Se mide con el contador de diagnostico.
        {
            extern long g_genMeshCount;
            A->GenerateMeshModified();
            // un frame de descarga: el setup dejo prendidos g_objectsMoved/g_meshesEdited (y el
            // primer frame inicializa el cambio de modo). Lo que se mide es el REPOSO de despues.
            UpdateActiveEditMesh();
            const long before = g_genMeshCount;
            UpdateActiveEditMesh(); UpdateActiveEditMesh();      // dos "frames" sin tocar nada
            const bool still = (g_genMeshCount == before);
            B->pos.x = 1.5f; { extern bool g_objectsMoved; g_objectsMoved = true; }
            UpdateActiveEditMesh();                                   // el target se movio
            const bool byMove = (g_genMeshCount > before);
            const long prev2 = g_genMeshCount;
            B->vertex[0] += 0.01f; B->RefreshRender();                  // el target se EDITO (sube geoVersion)
            UpdateActiveEditMesh();
            const bool byEdit = (g_genMeshCount > prev2);
            printf("      [booltest] cache: sin cambios no regenera=%s | mover el target regenera=%s | editar el target regenera=%s\n",
                   still?"OK":"MAL", byMove?"OK":"MAL", byEdit?"OK":"MAL");
            if (!still || !byMove || !byEdit) ok = false;
        }
        // EDIT MODE y APPLY (lo que y "al aplicar
        // quedo mal"). Escena fresca por comandos del harness: cubo menos prisma (0.5, 2, 0.5).
        {
            const int n0 = SceneCollection ? (int)SceneCollection->Childrens.size() : 0;
            std::string e2; char cmdb[64]; bool built = true;
            if (!W3dRunCommand("add cube", e2)) built = false;
            if (!W3dRunCommand("add cube", e2)) built = false;
            sprintf(cmdb, "active %d", n0 + 1);      if (built && !W3dRunCommand(cmdb, e2)) built = false;
            if (built && !W3dRunCommand("objscale 0.5 2 0.5", e2)) built = false;
            sprintf(cmdb, "active %d", n0);          if (built && !W3dRunCommand(cmdb, e2)) built = false;
            if (built && !W3dRunCommand("modadd boolean", e2)) built = false;
            sprintf(cmdb, "modtarget %d", n0 + 1);   if (built && !W3dRunCommand(cmdb, e2)) built = false;
            Mesh* A2 = built ? ScriptActiveMesh() : NULL;
            if (!A2) { printf("      [booltest] edit/apply: no se pudo armar la escena (%s) -> MAL\n", e2.c_str()); ok = false; }
            else {
                // 32 triangulos: 4 paredes (8) + tapa U(8 corners)=6 + quad=2, fondo idem (8), 4 paredes del agujero (8)
                const int espTris = 32;
                const int trisObj = A2->genValid ? A2->genFacesSize / 3 : -1;
                bool editOk = false; int trisEdit = -1;
                if (W3dRunCommand("mode edit", e2)) { trisEdit = A2->genValid ? A2->genFacesSize / 3 : -1; editOk = (trisEdit == espTris); W3dRunCommand("mode object", e2); }
                printf("      [booltest] preview: objeto=%d tris, edit mode=%d tris (esp %d los dos) -> %s\n", trisObj, trisEdit, espTris, (trisObj == espTris && editOk) ? "OK" : "MAL");
                if (trisObj != espTris || !editOk) ok = false;
                // APPLY: faces3d tiene que quedar con la tapa en U + quad, sin tapa del agujero, sin vertices
                // repetidos, y el index buffer del render con 32 triangulos que cubren exactamente cada cara
                if (!W3dRunCommand("modapply", e2)) { printf("      [booltest] apply fallo: %s -> MAL\n", e2.c_str()); ok = false; }
                else {
                    int caps = 0, U = 0, quads = 0, lids = 0, rep = 0, badTri = 0;
                    for (size_t f = 0; f < A2->faces3d.size(); f++) {
                        const std::vector<int>& id = A2->faces3d[f].idx; const int nn = (int)id.size(); if (nn < 3) continue;
                        bool inCap = true, small = true;
                        for (int k = 0; k < nn; k++) { const float* q = A2->vertex + id[k] * 3;
                            if (fabsf(q[1] - 1.0f) > 1e-4f) inCap = false;
                            if (fabsf(q[0]) > 0.6f || fabsf(q[2]) > 0.6f) small = false; }
                        for (int k = 0; k < nn; k++) for (int k2 = k + 1; k2 < nn; k2++) if (id[k] == id[k2]) rep++;
                        if (inCap) { caps++; if (nn == 8) U++; else if (nn == 4 && small) lids++; else if (nn == 4) quads++; }
                        // triangulacion de ESTA cara (la misma que arma el index buffer)
                        Vector3 nrm(0, 0, 0), av(0, 0, 0);
                        for (int i = 0; i < nn; i++) { const float* a = A2->vertex + id[i] * 3; const float* b = A2->vertex + id[(i + 1) % nn] * 3;
                            Vector3 p0(a[0], a[1], a[2]), p1(b[0], b[1], b[2]);
                            nrm.x += (p0.y - p1.y) * (p0.z + p1.z); nrm.y += (p0.z - p1.z) * (p0.x + p1.x); nrm.z += (p0.x - p1.x) * (p0.y + p1.y);
                            av += Vector3::Cross(p0, p1); }
                        if (nrm.Length() < 1e-9f) continue;
                        nrm = nrm.Normalized();
                        const float areaPoly = 0.5f * av.Dot(nrm);
                        std::vector<MeshIndex> tri; W3dTriangulateFace(A2->vertex, id, tri);
                        float areaTris = 0.0f; bool neg = false;
                        for (size_t t = 0; t + 2 < tri.size(); t += 3) {
                            const float* a = A2->vertex + tri[t] * 3; const float* b = A2->vertex + tri[t + 1] * 3; const float* c = A2->vertex + tri[t + 2] * 3;
                            Vector3 p0(a[0], a[1], a[2]), p1(b[0], b[1], b[2]), p2(c[0], c[1], c[2]);
                            const float at = 0.5f * Vector3::Cross(p1 - p0, p2 - p0).Dot(nrm);
                            if (at < -1e-5f) neg = true; areaTris += at; }
                        if (neg || fabsf(areaTris - areaPoly) > 1e-3f * (areaPoly > 1.0f ? areaPoly : 1.0f)) {
                            badTri++; printf("         APPLY TRIANGULACION MAL: cara %d (%d corners) area poly %.4f tris %.4f%s\n", (int)f, nn, areaPoly, areaTris, neg ? " (dado vuelta)" : ""); }
                    }
                    const int trisBuf = A2->facesSize / 3;
                    const bool applyOk = (caps == 2) && (U == 1) && (quads == 1) && (lids == 0) && (rep == 0) && (badTri == 0) && (trisBuf == espTris);
                    printf("      [booltest] apply: caras=%d | tapa: %d caras (U de 8: %d, quad: %d, tapa del agujero: %d, repetidos: %d; esp 2/1/1/0/0) | triangulacion mal: %d | index buffer %d tris (esp %d) -> %s\n",
                           (int)A2->faces3d.size(), caps, U, quads, lids, rep, badTri, trisBuf, espTris, applyOk ? "OK" : "MAL");
                    if (!applyOk) ok = false;
                }
            }
        }
        UndoClear();
        if (!ok) { err = "booltest: ver los MAL de arriba"; return false; }
        return true;
    }

    // ---- connectpath : Connect Vertex Path (J) sobre los 2 vertices seleccionados de la malla activa ----
    if (cmd == "connectpath") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::string msg; const bool okc = ConnectVerticesEdit(m, NULL, NULL, msg);   // vista frontal (x,y)
        printf("      [connectpath] %s -> %s\n", msg.c_str(), okc ? "OK" : "none");
        if (!okc) { err = "connectpath: " + msg; return false; }
        return true;
    }
    // ---- connecttest : Connect Vertex Path (J) de punta a punta ----
    if (cmd == "connecttest") {
        bool ok = true; std::string e2, msg;
        // helper local: vertice editable mas cercano a (x,y,z)
        struct CT { static int Near(EditMesh* e, float x, float y, float z) { int best = -1; float md = 1e30f;
            for (int k = 0; k < e->NumVerts(); k++) { float dx = e->pos[(size_t)k*3]-x, dy = e->pos[(size_t)k*3+1]-y, dz = e->pos[(size_t)k*3+2]-z; float d = dx*dx+dy*dy+dz*dz; if (d < md) { md = d; best = k; } }
            return best; }
            static int Sides(Mesh* m, int n) { int c = 0; for (size_t f = 0; f < m->faces3d.size(); f++) if ((int)m->faces3d[f].idx.size() == n) c++; return c; }
            static bool Sane(Mesh* m) { for (size_t f = 0; f < m->faces3d.size(); f++) { const std::vector<int>& id = m->faces3d[f].idx; if (id.size() < 3) return false;
                for (size_t i = 0; i < id.size(); i++) for (size_t j = i + 1; j < id.size(); j++) if (id[i] == id[j]) return false; } return true; } };
        // (1) CUBO: diagonal de la tapa -> el quad queda en 2 triangulos; 7 caras
        if (!W3dRunCommand("add cube", e2)) { err = "connecttest: " + e2; return false; }
        // el cubo nuevo se llama Cubo.001 si la escena ya trae un Cubo, o Cubo si no
        if (!W3dRunCommand("selobj Cubo.001", e2) && !W3dRunCommand("selobj Cubo", e2)) { err = "connecttest: no encuentro el cubo"; return false; }
        if (!W3dRunCommand("mode edit", e2)) { err = "connecttest: " + e2; return false; }
        W3dRunCommand("selmode vert", e2);
        Mesh* m = ScriptActiveMesh(); if (m) m->EnsureEdit();
        if (!m || !m->edit) { err = "connecttest: sin malla en edit"; return false; }
        EditMesh* e = m->edit;
        { int a = CT::Near(e, -1, 1, -1), b = CT::Near(e, 1, 1, 1);
          e->ToggleVert(a, true); e->ToggleVert(b, false);
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg); e = m->edit;
          const bool good = r && m->faces3d.size() == 7 && CT::Sides(m, 3) == 2 && CT::Sides(m, 4) == 5 && CT::Sane(m);
          printf("      [connecttest] quad en diagonal: %s -> caras=%d (tris=%d quads=%d; esp 7: 2 tris + 5 quads) -> %s\n", msg.c_str(), (int)m->faces3d.size(), CT::Sides(m, 3), CT::Sides(m, 4), good ? "OK" : "MAL");
          if (!good) ok = false; }
        // (2) ya unidos por una arista -> no hace nada
        { int a = CT::Near(e, -1, 1, -1), b = CT::Near(e, 1, 1, -1);
          e->ToggleVert(a, true); e->ToggleVert(b, false);
          const size_t before = m->faces3d.size();
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg); e = m->edit;
          const bool good = !r && m->faces3d.size() == before;
          printf("      [connecttest] ya conectados: '%s' (esp no hace nada) -> %s\n", msg.c_str(), good ? "OK" : "MAL");
          if (!good) ok = false; }
        // (3) esquinas OPUESTAS del cubo: camino por la superficie = una diagonal + una arista -> 1 corte mas
        { int a = CT::Near(e, -1, -1, 1), b = CT::Near(e, 1, 1, -1);
          e->ToggleVert(a, true); e->ToggleVert(b, false);
          const size_t before = m->faces3d.size();
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg); e = m->edit;
          const bool good = r && m->faces3d.size() == before + 1 && CT::Sane(m);
          printf("      [connecttest] esquinas opuestas del cubo: %s -> caras %d -> %d (esp +1) -> %s\n", msg.c_str(), (int)before, (int)m->faces3d.size(), good ? "OK" : "MAL");
          if (!good) ok = false; }
        W3dRunCommand("mode object", e2);
        // (4) CILINDRO: dos vertices opuestos de la tapa -> el 8-gon queda en 2 pentagonos
        if (!W3dRunCommand("add cylinder", e2)) { err = "connecttest: " + e2; return false; }
        if (!W3dRunCommand("selobj Cilindro.001", e2) && !W3dRunCommand("selobj Cilindro", e2)) { err = "connecttest: no encuentro el cilindro"; return false; }
        if (!W3dRunCommand("mode edit", e2)) { err = "connecttest: " + e2; return false; }
        W3dRunCommand("selmode vert", e2);
        m = ScriptActiveMesh(); if (m) m->EnsureEdit();
        if (!m || !m->edit) { err = "connecttest: sin cilindro en edit"; return false; }
        e = m->edit;
        float ymax = -1e30f, ymin = 1e30f, rmax = 0.0f;
        for (int k = 0; k < e->NumVerts(); k++) { const float y = e->pos[(size_t)k*3+1]; if (y > ymax) ymax = y; if (y < ymin) ymin = y;
            const float r2 = e->pos[(size_t)k*3]*e->pos[(size_t)k*3] + e->pos[(size_t)k*3+2]*e->pos[(size_t)k*3+2]; if (r2 > rmax) rmax = r2; }
        const float R = sqrtf(rmax);
        { int a = CT::Near(e, R, ymax, 0), b = CT::Near(e, -R, ymax, 0);
          const int ngonPrev = CT::Sides(m, 8), facesPrev = (int)m->faces3d.size();
          e->ToggleVert(a, true); e->ToggleVert(b, false);
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg); e = m->edit;
          const bool good = r && (int)m->faces3d.size() == facesPrev + 1 && CT::Sides(m, 5) == 2 && CT::Sides(m, 8) == ngonPrev - 1 && CT::Sane(m);
          printf("      [connecttest] tapa del cilindro: %s -> caras %d -> %d, pentagonos=%d, 8-gons %d -> %d (esp +1 / 2 / -1) -> %s\n", msg.c_str(), facesPrev, (int)m->faces3d.size(), CT::Sides(m, 5), ngonPrev, CT::Sides(m, 8), good ? "OK" : "MAL");
          if (!good) ok = false; }
        // (5) corte RECTO por el lateral (vista frontal x,y): de un vertice de la tapa de arriba (90 grados,
        // x=0) a uno de la tapa de abajo dos columnas mas alla (180 grados, x=-R). La linea cruza la arista
        // vertical de 135 grados: ahi nace UN vertice nuevo y los dos quads que atraviesa se parten en
        // dos (triangulo + quad cada uno): +1 vertice editable, +2 caras, y quedan seleccionados a, b y el nuevo
        { int a = CT::Near(e, 0, ymax, R), b = CT::Near(e, -R, ymin, 0);
          const int facesPrev = (int)m->faces3d.size(), vertsPrev = e->NumVerts();
          e->ToggleVert(a, true); e->ToggleVert(b, false);
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg); e = m->edit;
          int sel = 0; for (size_t k = 0; k < e->vertSel.size(); k++) if (e->vertSel[k]) sel++;
          const bool good = r && (int)m->faces3d.size() == facesPrev + 2 && e->NumVerts() == vertsPrev + 1 && CT::Sane(m) && sel == 3;
          printf("      [connecttest] corte recto por el lateral: %s -> caras %d -> %d, verts %d -> %d, seleccionados=%d (esp +2 / +1 / 3) -> %s\n", msg.c_str(), facesPrev, (int)m->faces3d.size(), vertsPrev, e->NumVerts(), sel, good ? "OK" : "MAL");
          if (!good) ok = false; }
        W3dRunCommand("mode object", e2);
        // (6) ARRANQUE EN LA SILUETA: de frente, el quad de adelante y el de atras se proyectan IGUAL,
        // asi que cual tomar no se puede decidir con el dibujo 2D. De theta=0 (el contorno) a theta=135
        // (el frente): por adelante son 3 tramos y por atras 5, o sea que el corto va por adelante y todo
        // lo que quede seleccionado tiene z>=0.
        { Object* o6 = NewMesh(MeshType(MeshType::cylinder), NULL, false);
          if (!o6) { err = "connecttest: NewMesh del cilindro (6) fallo"; return false; }
          DeselectAll(); o6->Select(); ActiveObj = o6;
          if (!W3dRunCommand("mode edit", e2)) { err = "connecttest: " + e2; return false; }
          W3dRunCommand("selmode vert", e2);
          m = ScriptActiveMesh(); if (m) m->EnsureEdit();
          if (!m || !m->edit) { err = "connecttest: sin cilindro (6) en edit"; return false; }
          e = m->edit;
          float ymax6 = -1e30f, ymin6 = 1e30f, rmax6 = 0.0f;
          for (int k = 0; k < e->NumVerts(); k++) { const float y = e->pos[(size_t)k*3+1]; if (y > ymax6) ymax6 = y; if (y < ymin6) ymin6 = y;
              const float rr = e->pos[(size_t)k*3]*e->pos[(size_t)k*3] + e->pos[(size_t)k*3+2]*e->pos[(size_t)k*3+2]; if (rr > rmax6) rmax6 = rr; }
          const float R6 = sqrtf(rmax6), D6 = R6 * 0.70710678f;
          const int a6 = CT::Near(e, R6, ymax6, 0), b6 = CT::Near(e, -D6, ymin6, D6);
          e->ToggleVert(a6, true); e->ToggleVert(b6, false);
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg); e = m->edit;
          int sel = 0; float zmin = 1e30f;
          for (size_t k = 0; k < e->vertSel.size(); k++) if (e->vertSel[k]) { sel++; const float z = e->pos[k*3+2]; if (z < zmin) zmin = z; }
          const bool good = r && sel == 4 && zmin > -1e-3f && CT::Sane(m);
          printf("      [connecttest] arranque en la silueta: %s -> seleccionados=%d z minimo=%.3f (esp 4 / z>=0: el camino corto va por adelante) -> %s\n", msg.c_str(), sel, zmin, good ? "OK" : "MAL");
          if (!good) ok = false;
          W3dRunCommand("mode object", e2); }
        UndoClear();
        if (!ok) { err = "connecttest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- boolpaint : el Boolean y los modos de PINTURA. Reproduce el reporte "en vertex/weight
    //      paint desaparecen face corners y vertices de mas, y sacar el Boolean no lo arregla". ----
    if (cmd == "boolpaint") {
        bool ok = true;
        Object* oa = NewMesh(MeshType(MeshType::cube), NULL, false);
        Object* ob = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!oa || !ob) { err = "boolpaint: NewMesh fallo"; return false; }
        Mesh* A = (Mesh*)oa; Mesh* B = (Mesh*)ob;
        A->GenerateRender(); B->GenerateRender();
        B->pos.x = 1.0f; { extern bool g_objectsMoved; g_objectsMoved = true; }   // se solapa con la mitad de A
        DeselectAll(); oa->Select(); ActiveObj = A;
        struct BP {
            static int Corners(Mesh* m) { int c = 0; for (size_t f = 0; f < m->faces3d.size(); f++) c += (int)m->faces3d[f].idx.size(); return c; }
            static void Log(const char* stage, Mesh* m) {
                printf("      [boolpaint] %-20s verts=%3d corners=%3d caras=%2d mapaCP=%3d gen=%s(%d)\n", stage,
                       m->vertexSize, Corners(m), (int)m->faces3d.size(), (int)m->vertCtrlPoint.size(),
                       m->genValid ? "si" : "no", m->genValid ? m->genVertexSize : 0); } };
        BP::Log("cubo solo", A);
        // VERTEX PAINT: un render-vert POR CORNER, igual que ViewPort3D al entrar al modo
        W3dRenderCornersSeparated(true); A->GenerateRender(); A->vertexPaintOn = true;
        BP::Log("vertex paint ON", A);
        const int vertsPaint = A->vertexSize, cornersPaint = BP::Corners(A);
        const bool separated = (A->vertexSize == cornersPaint);
        printf("      [boolpaint] un vert por corner al entrar (%d/%d): %s\n", A->vertexSize, cornersPaint, separated ? "OK" : "MAL");
        if (!separated) ok = false;
        // el Boolean, con el modo de pintura PRENDIDO
        UndoModAdd(A, ModifierType::Boolean);
        A->activeModifier = (int)A->modifiers.size() - 1;
        A->modifiers.back()->target = B;
        A->GenerateMeshModified();
        BP::Log("con boolean", A);
        // y sacarlo: tiene que volver todo a como estaba
        A->DeleteActiveModifier(); A->GenerateMeshModified();
        BP::Log("boolean quitado", A);
        { const bool returns = (A->vertexSize == vertsPaint) && (BP::Corners(A) == cornersPaint) && (A->vertexSize == BP::Corners(A));
          printf("      [boolpaint] al sacar el Boolean vuelve a %d verts / %d corners: %s\n", vertsPaint, cornersPaint, returns ? "OK" : "MAL");
          if (!returns) ok = false; }
        // WEIGHT PAINT sobre la misma malla: el mapa render-vert -> control-point tiene que ser del tamano de la malla
        W3dRenderCornersSeparated(false); A->GenerateRender(); A->vertexPaintOn = false;
        WeightPaintEnsureMap(A); A->weightPaintOn = true;
        BP::Log("weight paint ON", A);
        { const bool mapSane = ((int)A->vertCtrlPoint.size() == A->vertexSize) && A->vertexSize > 0;
          printf("      [boolpaint] mapa render->control-point del tamano de la malla (%d/%d): %s\n", (int)A->vertCtrlPoint.size(), A->vertexSize, mapSane ? "OK" : "MAL");
          if (!mapSane) ok = false; }
        A->weightPaintOn = false;
        // Con el Boolean vivo: la malla GENERADA es la que se dibuja en los modos de pintura, asi que su
        // color (genColor) tiene que seguir al pincel. Si queda congelado, pintar no se veria.
        { W3dRenderCornersSeparated(true); A->GenerateRender(); A->vertexPaintOn = true;   // el modo importa: el rehacer va guardado tras el
          UndoModAdd(A, ModifierType::Boolean);
          A->activeModifier = (int)A->modifiers.size() - 1;
          A->modifiers.back()->target = B;
          A->GenerateMeshModified();
          if (!A->vertexColor) { A->vertexColor = new GLubyte[(size_t)A->vertexSize * 4]; for (int i = 0; i < A->vertexSize*4; i++) A->vertexColor[i] = 255; }
          A->PopulateLayers();
          const bool hasGenCol = A->genValid && A->genColor && A->genVertexSize > 0;
          int redPrev = 0; if (hasGenCol) for (int i = 0; i < A->genVertexSize; i++) if (A->genColor[i*4] > 200 && A->genColor[i*4+1] < 60) redPrev++;
          // pintar la CAPA de rojo (es la fuente: ApplyLayersToRender copia capa -> render, no al reves)
          if (A->activeColor >= 0 && A->activeColor < (int)A->colorLayers.size()) {
              std::vector<GLubyte>& cap = A->colorLayers[A->activeColor]->color;
              for (size_t i = 0; i + 3 < cap.size(); i += 4) { cap[i] = 255; cap[i+1] = 0; cap[i+2] = 0; cap[i+3] = 255; } }
          A->ApplyLayersToRender();
          int redAfter = 0; if (A->genValid && A->genColor) for (int i = 0; i < A->genVertexSize; i++) if (A->genColor[i*4] > 200 && A->genColor[i*4+1] < 60) redAfter++;
          // los que NO quedan rojos son las caras que aporta el TARGET del Boolean: llevan su color, no el de A
          const bool still = hasGenCol && redPrev == 0 && redAfter > 0;
          printf("      [boolpaint] genColor sigue al pincel: rojos %d -> %d de %d (el resto son caras del target) -> %s\n", redPrev, redAfter, A->genVertexSize, still ? "OK" : "MAL");
          if (!still) ok = false;
          A->DeleteActiveModifier(); A->GenerateMeshModified();
          A->vertexPaintOn = false; W3dRenderCornersSeparated(false); A->GenerateRender(); }
        UndoClear();
        if (!ok) { err = "boolpaint: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- slidetest : Vertex Slide (Shift+V / G-G). Desliza el vertice por una de sus aristas de 0 a
    //      100% y, con Auto Merge, al confirmar lo suelda con el vecino y simplifica la topologia:
    //      es el paso que sigue al J (cortar con J, juntar con G-G). ----
    if (cmd == "slidetest") {
        bool ok = true; std::string e2;
        if (!viewPortActive || viewPortActive->ViewportKind() != 1) { err = "slidetest: el viewport activo no es 3D"; return false; }
        Viewport3D* vp = (Viewport3D*)viewPortActive; vp->BindView();
        struct SL {
            static int Near(EditMesh* e, float x, float y, float z) { int best = -1; float md = 1e30f;
                for (int k = 0; k < e->NumVerts(); k++) { float dx=e->pos[(size_t)k*3]-x, dy=e->pos[(size_t)k*3+1]-y, dz=e->pos[(size_t)k*3+2]-z;
                    float d = dx*dx+dy*dy+dz*dz; if (d < md) { md = d; best = k; } } return best; }
            static int Positions(Mesh* m) { std::set<std::string> s;
                for (int i = 0; i < m->vertexSize; i++) { int q[3] = { (int)floorf(m->vertex[i*3]*1000.0f+0.5f), (int)floorf(m->vertex[i*3+1]*1000.0f+0.5f), (int)floorf(m->vertex[i*3+2]*1000.0f+0.5f) };
                    s.insert(std::string((const char*)q, sizeof(q))); } return (int)s.size(); }
            static bool Sane(Mesh* m) { for (size_t f = 0; f < m->faces3d.size(); f++) { const std::vector<int>& id = m->faces3d[f].idx;
                if (id.size() < 3) return false;
                for (size_t i = 0; i < id.size(); i++) for (size_t j = i+1; j < id.size(); j++) if (id[i] == id[j]) return false; } return true; } };
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!o) { err = "slidetest: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
        if (!W3dRunCommand("mode edit", e2)) { err = "slidetest: " + e2; return false; }
        W3dRunCommand("selmode vert", e2);
        m->EnsureEdit(); EditMesh* e = m->edit;
        if (!e) { err = "slidetest: sin edit"; return false; }
        const int a = SL::Near(e, -1, 1, -1), b = SL::Near(e, 1, 1, -1);   // vecinos por una arista de la tapa
        e->SelectAll(false); e->ToggleVert(a, true);
        Matrix4 Wm; m->GetWorldMatrix(Wm);
        const Vector3 pa = Wm * Vector3(e->pos[(size_t)a*3], e->pos[(size_t)a*3+1], e->pos[(size_t)a*3+2]);
        const Vector3 pb = Wm * Vector3(e->pos[(size_t)b*3], e->pos[(size_t)b*3+1], e->pos[(size_t)b*3+2]);
        float ax, ay, bx, by;
        if (!vp->ProjectPoint(pa, ax, ay) || !vp->ProjectPoint(pb, bx, by)) { err = "slidetest: los vertices no proyectan"; return false; }
        m->PopulateLayers();
        VertexSlideCurrentOptions().correctUV = true;
        const bool amPrev = g_autoMerge;
        vp->Render();
        Button* mergeButton = BarRoleBtn(vp->BarButtons, BR_AutoMerge);
        if (!mergeButton || !mergeButton->visible || mergeButton->icon != IconType::autoMerge) {
            err = "slidetest: falta el botón de autofusión"; return false;
        }
        vp->barFocusIndex = BarRoleIdx(vp->BarButtons, BR_AutoMerge);
        vp->UpdateBar();
        for (int toggle = 0; toggle < 2; ++toggle) {
            const bool before = g_autoMerge;
            LayoutClickUI(mergeButton->sx + mergeButton->width/2, mergeButton->sy + mergeButton->height/2);
            vp->Render();
            if (before == g_autoMerge || (mergeButton->tint != NULL) != g_autoMerge) {
                err = "slidetest: el botón no conmutó o no reflejó el estado"; return false;
            }
        }
        const int posPrev = SL::Positions(m);      // ANTES de deslizar: si se mide despues ya estan encimadas
        LayoutSlideVerticesEdit();
        { const bool started = EditSlideActive() && EditXformActive();
          printf("      [slidetest] Shift+V arranca el slide: activo=%d (esp 1) -> %s\n", started ? 1 : 0, started ? "OK" : "MAL");
          if (!started) ok = false; }
        // arrastrar HACIA el vecino, pasandose: el factor tiene que clampear en 1
        EditSlideMouse((int)((bx - ax) * 1.5f), (int)((by - ay) * 1.5f));
        { e = m->edit;
          const float t = EditSlideFactor();
          const float dx = e->pos[(size_t)a*3] - 1.0f, dy = e->pos[(size_t)a*3+1] - 1.0f, dz = e->pos[(size_t)a*3+2] + 1.0f;
          const bool onTop = (dx*dx + dy*dy + dz*dz) < 1e-4f;
          printf("      [slidetest] al 100%% queda encima del vecino: t=%.2f pos=(%.2f,%.2f,%.2f) esp (1,1,-1) -> %s\n",
                 t, e->pos[(size_t)a*3], e->pos[(size_t)a*3+1], e->pos[(size_t)a*3+2], (t > 0.99f && onTop) ? "OK" : "MAL");
          if (!(t > 0.99f && onTop)) ok = false; }
        // confirmar CON Auto Merge: se sueldan y la topologia se simplifica
        typedef std::vector<std::vector<float> > FaceCorners;
        const auto corners = [](const Mesh* mesh) {
            FaceCorners result;
            for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
                std::vector<float> face;
                const std::vector<int>& ring = mesh->faces3d[f].idx;
                for (size_t c = 0; c < ring.size(); ++c) {
                    const int v = ring[c];
                    const int prev = ring[(c + ring.size() - 1) % ring.size()];
                    if (memcmp(mesh->vertex + v*3, mesh->vertex + prev*3, 3*sizeof(float)) == 0) continue;
                    for (int axis = 0; axis < 3; ++axis) face.push_back(mesh->vertex[v*3+axis]);
                    face.push_back(mesh->uv[v*2]);
                    face.push_back(mesh->uv[v*2+1]);
                }
                result.push_back(face);
            }
            return result;
        };
        const FaceCorners preview = corners(m);
        g_autoMerge = true;
        EditXformConfirm();
        g_autoMerge = amPrev;
        { const int posAfter = SL::Positions(m);
          int tris = 0, quads = 0;
          for (size_t f = 0; f < m->faces3d.size(); f++) { const int n = (int)m->faces3d[f].idx.size(); if (n == 3) tris++; else if (n == 4) quads++; }
          // las dos caras que tenian los DOS vertices pierden un corner: quedan triangulos, y ninguna cara
          // repite un vertice (la arista que colapso se fue). Las otras cuatro siguen siendo quads.
          const bool good = posAfter == posPrev - 1 && tris == 2 && quads == 4 && SL::Sane(m) && !EditSlideActive();
          printf("      [slidetest] Auto Merge al confirmar: posiciones %d -> %d (esp -1), caras %d tris + %d quads (esp 2+4), sana=%d, slide apagado=%d -> %s\n",
                 posPrev, posAfter, tris, quads, SL::Sane(m) ? 1 : 0, EditSlideActive() ? 0 : 1, good ? "OK" : "MAL");
          if (!good) ok = false; }
        if (!RedoMeshPanelActive() || corners(m) != preview) {
            err = "slidetest: la fusión perdió las UV de la vista previa o la tarjeta"; return false;
        }
        VertexSlideCurrentOptions().factor = 0.5f;
        VertexSlideRedoApply();
        if (m->edit->NumVerts() != 8 || SL::Positions(m) != 8) {
            err = "slidetest: al bajar el factor no volvió el vértice"; return false;
        }
        VertexSlideCurrentOptions().factor = 1.0f;
        VertexSlideRedoApply();
        if (m->edit->NumVerts() != 7 || corners(m) != preview) {
            err = "slidetest: al volver a 100% no recuperó la fusión con sus UV"; return false;
        }
        // Ctrl+Z: la geometria vuelve Y la malla EDITABLE tiene que volver con ella (el reporte era que
        // el mesh editable quedaba viejo hasta mover un vertice).
        { int steps = 0;
          while (steps < 4 && SL::Positions(m) != 8) { UndoUndo(); steps++; }
          m->EnsureEdit(); EditMesh* eu = m->edit;
          const int posU = SL::Positions(m);
          int quadsU = 0; for (size_t f = 0; f < m->faces3d.size(); f++) if (m->faces3d[f].idx.size() == 4) quadsU++;
          // la editable tiene que tener un vertice por posicion de la malla restaurada, y sus pos deben coincidir
          bool editSane = (eu != NULL) && (eu->NumVerts() == posU);
          if (editSane) { int outside = 0;
              for (int k = 0; k < eu->NumVerts(); k++) { bool has = false;
                  for (int i = 0; i < m->vertexSize && !has; i++) {
                      const float dx = eu->pos[(size_t)k*3] - m->vertex[i*3], dy = eu->pos[(size_t)k*3+1] - m->vertex[i*3+1], dz = eu->pos[(size_t)k*3+2] - m->vertex[i*3+2];
                      if (dx*dx + dy*dy + dz*dz < 1e-6f) has = true; }
                  if (!has) outside++; }
              if (outside > 0) editSane = false; }
          const bool good = steps == 1 && posU == 8 && quadsU == 6 && editSane;
          printf("      [slidetest] Ctrl+Z (%d pasos): posiciones=%d quads=%d, editable con %d verts sincronizada=%d (esp 8 / 6 / si) -> %s\n",
                 steps, posU, quadsU, eu ? eu->NumVerts() : -1, editSane ? 1 : 0, good ? "OK" : "MAL");
          if (!good) ok = false; }
        // G-G-G: sobre un move YA en curso, la segunda G entra al slide y la tercera vuelve a trasladar,
        // sin confirmar nada en el medio (es el mismo modal cambiando de recorrido).
        { m->EnsureEdit(); EditMesh* e3 = m->edit; e3->SelectAll(false);
          e3->ToggleVert(SL::Near(e3, -1, -1, -1), true);
          const bool g1 = EditXformStart(translation, ViewAxis) && !EditSlideActive();
          EditSlideToggle(); const bool g2 = EditSlideActive() && EditXformActive();
          EditSlideToggle(); const bool g3 = !EditSlideActive() && EditXformActive();
          EditXformCancel();
          const bool good = g1 && g2 && g3 && !EditXformActive();
          printf("      [slidetest] G=mover G-G=slide G-G-G=mover otra vez: %d/%d/%d, Esc cierra=%d -> %s\n",
                 g1?1:0, g2?1:0, g3?1:0, EditXformActive()?0:1, good ? "OK" : "MAL");
          if (!good) ok = false; }
        UndoRedo();
        m->EnsureEdit();
        if (!m->edit || m->edit->NumVerts() != 7 || corners(m) != preview) {
            err = "slidetest: rehacer no recuperó la topología y las UV"; return false;
        }
        m->ApplyLayersToRender();
        if (corners(m) != preview) {
            err = "slidetest: la capa UV guardada difiere de la vista previa"; return false;
        }
        W3dRunCommand("mode object", e2);
        UndoClear();
        if (!ok) { err = "slidetest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- barinfo : roles y visibilidad de los botones de la barra del viewport 3D activo ----
    if (cmd == "barinfo") {
        ViewportBase* v = viewPortActive;
        if (!v || v->ViewportKind() != 1) { err = "barinfo: el viewport activo no es 3D"; return false; }
        printf("      [barinfo] barCard=%d botones=%d:", v->barCard ? 1 : 0, (int)v->BarButtons.size());
        for (size_t i = 0; i < v->BarButtons.size(); i++) printf(" %d%s", v->BarButtons[i]->role, v->BarButtons[i]->visible ? "" : "(oculto)");
        printf("\n"); return true;
    }
    // ---- vcollayer : la cadena capa de color -> vertexColor[] (render) -> VBO. Pintar tiene que
    //      llegar al render Y invalidar el VBO (skinGeomVersion), y cambiar la capa activa tambien.
    //      Era el bug del "cubo blanco con vertex color": se pintaba la capa pero el VBO de Object
    //      Mode seguia con el blanco inicial. ----
    if (cmd == "vcollayer") {
        bool ok = true;
        struct VP { Mesh* m;
            static bool Proj(void* ctx, int i, float& sx, float& sy) { VP* c = (VP*)ctx; if (i < 0 || i >= c->m->vertexSize) return false; sx = (float)i * 3.0f; sy = 0.0f; return true; } };
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!o) { err = "vcollayer: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o;
        DeselectAll(); o->Select(); ActiveObj = m;
        m->GenerateRender();
        if (!m->vertexColor) { m->vertexColor = new GLubyte[(size_t)m->vertexSize * 4]; for (int i = 0; i < m->vertexSize * 4; i++) m->vertexColor[i] = 255; }
        m->PopulateLayers();
        if (m->activeColor < 0 || m->colorLayers.empty()) { err = "vcollayer: sin capa de color"; return false; }
        VP ctx; ctx.m = m; W3dFalloff plane; plane.type = FoConstant;
        unsigned char red[4] = { 255, 0, 0, 255 }, blue[4] = { 0, 0, 255, 255 };
        struct C { static bool Is(const Mesh* m, unsigned char r, unsigned char g, unsigned char b) {
            for (int i = 0; i < m->vertexSize; i++) if (m->vertexColor[i*4] != r || m->vertexColor[i*4+1] != g || m->vertexColor[i*4+2] != b) return false; return true; } };
        // 1) pintar rojo la capa A: el render queda rojo y el VBO invalidado
        m->vboGeomVer = 0;   // como si el draw ya hubiera subido el VBO con el blanco inicial
        BrushStrokeReset();
        BrushApplyColor(m, m->activeColor, 0.0f, 0.0f, 10000.0f, 1.0f, red, -1, VP::Proj, &ctx, NULL, &plane);
        { const bool inval = (m->vboGeomVer == 0xFFFFFFFFu);
          const bool good = C::Is(m, 255, 0, 0) && inval;
          printf("      [vcollayer] pintar rojo: render rgb(%d,%d,%d) (esp rojo) | VBO invalidado=%s -> %s\n", m->vertexColor[0], m->vertexColor[1], m->vertexColor[2], inval ? "si" : "NO", good ? "OK" : "MAL");
          if (!good) ok = false; }
        // 2) capa B = copia de A, pintada de azul
        const int layerA = m->activeColor;
        DuplicateActiveColorLayer(m);
        const int layerB = m->activeColor;
        BrushStrokeReset();
        BrushApplyColor(m, layerB, 0.0f, 0.0f, 10000.0f, 1.0f, blue, -1, VP::Proj, &ctx, NULL, &plane);
        { const bool good = layerB != layerA && (int)m->colorLayers.size() == 2 && C::Is(m, 0, 0, 255);
          printf("      [vcollayer] capa B (copia) pintada azul: capas=%d activa=%d render rgb(%d,%d,%d) (esp azul) -> %s\n", (int)m->colorLayers.size(), layerB, m->vertexColor[0], m->vertexColor[1], m->vertexColor[2], good ? "OK" : "MAL");
          if (!good) ok = false; }
        // 3) volver a la capa A: el render vuelve a rojo y el VBO se invalida (la capa A sigue intacta)
        m->vboGeomVer = 0;   // como si el draw hubiera subido el VBO: el cambio de capa lo tiene que volver a invalidar
        m->activeColor = layerA; m->ApplyLayersToRender();
        { const bool inval = (m->vboGeomVer == 0xFFFFFFFFu);
          const bool good = C::Is(m, 255, 0, 0) && inval;
          printf("      [vcollayer] volver a la capa A: render rgb(%d,%d,%d) (esp rojo) | VBO invalidado=%s -> %s\n", m->vertexColor[0], m->vertexColor[1], m->vertexColor[2], inval ? "si" : "NO", good ? "OK" : "MAL");
          if (!good) ok = false; }
        // 4) el boton "por vertice" del pincel: pintar en la posicion de un vertice colorea TODOS sus corners
        //    (3 en la esquina de un cubo); por corner, con el mismo proyector, solo los que caen en el circulo
        {
            struct PPV { Mesh* m; static bool Proj(void* ctx, int i, float& sx, float& sy) { PPV* c = (PPV*)ctx; if (i < 0 || i >= c->m->vertexSize) return false;
                sx = c->m->vertex[i*3] * 100.0f; sy = c->m->vertex[i*3+2] * 100.0f + c->m->vertex[i*3+1] * 1000.0f; return true; } };
            PPV pctx; pctx.m = m;
            unsigned char green[4] = { 0, 255, 0, 255 };
            // capa nueva limpia (blanca) para medir
            DuplicateActiveColorLayer(m); ColorLayer* cn = m->colorLayers[(size_t)m->activeColor];
            for (size_t i = 0; i < cn->color.size(); i++) cn->color[i] = 255; m->ApplyLayersToRender();
            int rv = -1; for (int i = 0; i < m->vertexSize && rv < 0; i++) if (m->vertex[i*3] > 0.99f && m->vertex[i*3+1] > 0.99f && m->vertex[i*3+2] > 0.99f) rv = i;
            float sx = 0, sy = 0; PPV::Proj(&pctx, rv, sx, sy);
            BrushGet().perVertex = true; BrushStrokeReset();
            BrushApplyColor(m, m->activeColor, sx, sy, 2.0f, 1.0f, green, -1, PPV::Proj, &pctx, NULL, &plane);
            int greenCount = 0, copies = 0;
            for (int i = 0; i < m->vertexSize; i++) { const bool same = m->vertex[i*3] > 0.99f && m->vertex[i*3+1] > 0.99f && m->vertex[i*3+2] > 0.99f;
                const bool v = m->vertexColor[i*4] == 0 && m->vertexColor[i*4+1] == 255 && m->vertexColor[i*4+2] == 0;
                if (same) { copies++; if (v) greenCount++; } else if (v) greenCount += 100; }
            const bool good = rv >= 0 && copies == 3 && greenCount == 3;
            printf("      [vcollayer] pincel por VERTICE en (1,1,1): corners del vertice=%d verdes=%d (esp 3 y 3, ningun otro) -> %s\n", copies, greenCount, good ? "OK" : "MAL");
            if (!good) ok = false;
        }
        UndoClear();
        if (!ok) { err = "vcollayer: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- loopcutpaint: despues de un LOOP CUT, la pintura de pesos sigue siendo POR VERTICE (todas
    //      las copias de una posicion comparten control-point) y la de color POR CORNER puede pintar
    //      cualquier corner (un render-vert por corner mientras se pinta). ----
    if (cmd == "loopcutpaint") {
        bool ok = true; std::string e2;
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false);
        if (!o) { err = "loopcutpaint: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o;
        DeselectAll(); o->Select(); ActiveObj = m;
        m->GenerateRender();
        // Un gradiente lineal da un peso esperado exacto en cualquier arista del cubo.
        VertexGroup* gradient = new VertexGroup("Gradient");
        m->vertexGroups.push_back(gradient);
        std::set<int> addedCP;
        for (int v=0; v<m->vertexSize; ++v) {
            const int cp=m->vertCtrlPoint[v];
            if (!addedCP.insert(cp).second) continue;
            const GLfloat* p=m->vertex+v*3;
            gradient->verts.push_back(cp);
            gradient->weights.push_back((p[0]+p[1]+p[2]+3.f)/6.f);
        }
        if (!W3dRunCommand("mode edit", e2) || !W3dRunCommand("loopcut 0 1 0.5", e2) || !W3dRunCommand("loopcut 3 1 0.5", e2)) { err = "loopcutpaint: " + e2; return false; }
        std::map<int,float> cutWeights;
        for (size_t k=0; k<gradient->verts.size(); ++k) cutWeights[gradient->verts[k]]=gradient->weights[k];
        for (int v=0; v<m->vertexSize; ++v) {
            const GLfloat* p=m->vertex+v*3;
            if (fabsf(cutWeights[m->vertCtrlPoint[v]] - (p[0]+p[1]+p[2]+3.f)/6.f) > 0.0001f) {
                err="loopcutpaint: peso incorrecto en el corte interpolado"; return false;
            }
        }
        // El pincel se prueba, como cuando se crea un grupo nuevo, desde peso cero.
        m->vertexGroups.push_back(new VertexGroup("Paint"));
        m->activeGroup=(int)m->vertexGroups.size()-1;
        extern void WP3DSyncPaintMode();
        if (!W3dRunCommand("mode weight", e2)) { err = "loopcutpaint: " + e2; return false; }
        WP3DSyncPaintMode();
        const int nV = m->vertexSize;
        // un vert NUEVO del loop cut (no es esquina del cubo: alguna coordenada no es +-1) con copias
        struct LC { static int Cut(Mesh* m) { for (int i = 0; i < m->vertexSize; i++) { const float* q = m->vertex + i*3;
            if (fabsf(fabsf(q[0]) - 1.0f) > 1e-3f || fabsf(fabsf(q[1]) - 1.0f) > 1e-3f || fabsf(fabsf(q[2]) - 1.0f) > 1e-3f) return i; } return -1; } };
        // (1) PESOS: mapa completo y UN control-point por posicion
        int noCP = 0, mixed = 0;
        { const bool hasRep = ((int)m->posRep.size() == nV) && ((int)m->vertCtrlPoint.size() == nV);
          std::map<int,int> cpOf;
          for (int i = 0; i < nV; i++) {
              if ((int)m->vertCtrlPoint.size() != nV || m->vertCtrlPoint[i] < 0) { noCP++; continue; }
              if (!hasRep) continue;
              const int rep = m->posRep[i];
              std::map<int,int>::iterator it = cpOf.find(rep);
              if (it == cpOf.end()) cpOf[rep] = m->vertCtrlPoint[i]; else if (it->second != m->vertCtrlPoint[i]) mixed++;
          }
          const bool good = (noCP == 0) && (mixed == 0) && (int)m->vertCtrlPoint.size() == nV;
          printf("      [loopcutpaint] pesos tras 2 loop cuts: verts=%d sin CP=%d posiciones con CP mezclado=%d (esp 0 / 0) -> %s\n", nV, noCP, mixed, good ? "OK" : "MAL");
          if (!good) ok = false; }
        // (2) pintar pesos en UNA posicion (proyector por posicion): todas sus copias reciben el peso
        { struct PP { Mesh* m; static bool Proj(void* ctx, int i, float& sx, float& sy) { PP* c = (PP*)ctx; if (i < 0 || i >= c->m->vertexSize) return false;
              sx = c->m->vertex[i*3] * 100.0f; sy = c->m->vertex[i*3+2] * 100.0f + c->m->vertex[i*3+1] * 1000.0f; return true; } };
          PP ctx; ctx.m = m;
          const int g = WeightPaintStrokeStart(m);
          const int target = LC::Cut(m);
          if (target < 0) { printf("      [loopcutpaint] no encontre un vert del corte -> MAL\n"); ok = false; }
          else {
              float sx, sy; PP::Proj(&ctx, target, sx, sy);
              BrushStrokeReset();
              BrushApply(m, g, sx, sy, 5.0f, 1.0f, WPAdd, PP::Proj, &ctx, NULL);
              int copies = 0, withWeight = 0, otherWithWeight = 0;
              for (int i = 0; i < nV; i++) {
                  const bool same = fabsf(m->vertex[i*3] - m->vertex[target*3]) < 1e-4f && fabsf(m->vertex[i*3+1] - m->vertex[target*3+1]) < 1e-4f && fabsf(m->vertex[i*3+2] - m->vertex[target*3+2]) < 1e-4f;
                  const float w = WeightOf(m, g, m->vertCtrlPoint[i]);
                  if (same) { copies++; if (w > 0.99f) withWeight++; } else if (w > 0.0f) otherWithWeight++;
              }
              const bool good = copies >= 2 && withWeight == copies && otherWithWeight == 0;
              printf("      [loopcutpaint] pintar pesos en un vert del corte (%.1f,%.1f,%.1f): copias=%d con peso=%d, otros con peso=%d (esp todas / 0) -> %s\n", m->vertex[target*3], m->vertex[target*3+1], m->vertex[target*3+2], copies, withWeight, otherWithWeight, good ? "OK" : "MAL");
              if (!good) ok = false; }
          W3dRunCommand("mode object", e2); }
        // (3) COLOR por corner: en Vertex Paint hay un render-vert POR CORNER y se pinta uno solo
        if (!W3dRunCommand("mode vertex", e2)) { err = "loopcutpaint: " + e2; return false; }
        WP3DSyncPaintMode();
        { int corners = 0; for (size_t f = 0; f < m->faces3d.size(); f++) corners += (int)m->faces3d[f].idx.size();
          const bool separated = (m->vertexSize == corners) && W3dRenderSeparatedCornersActive();
          printf("      [loopcutpaint] vertex paint: render verts=%d corners=%d flag=%d (esp iguales: un vert por corner) -> %s\n", m->vertexSize, corners, W3dRenderSeparatedCornersActive() ? 1 : 0, separated ? "OK" : "MAL");
          if (!separated) ok = false;
          if (!m->vertexColor) { m->vertexColor = new GLubyte[(size_t)m->vertexSize * 4]; for (int i = 0; i < m->vertexSize * 4; i++) m->vertexColor[i] = 255; }
          m->PopulateLayers();
          const int target = LC::Cut(m);   // un corner del corte (hay varios render-verts ahi: uno por cara)
          // proyector por POSICION (x100): los corners de una misma posicion caen en el mismo punto, y el
          // pincel por corner los separa metiendo cada uno hacia el centro de SU cara (WPCornersInScreen).
          struct PP2 { Mesh* m; static bool Proj(void* ctx, int i, float& sx, float& sy) { PP2* c = (PP2*)ctx; if (i < 0 || i >= c->m->vertexSize) return false;
              sx = c->m->vertex[i*3] * 100.0f; sy = c->m->vertex[i*3+2] * 100.0f + c->m->vertex[i*3+1] * 1000.0f; return true; } };
          PP2 ctx; ctx.m = m;
          std::vector<float> cxs, cys; std::vector<char> oks;
          WPCornersInScreen(m, PP2::Proj, &ctx, cxs, cys, oks);
          int cornerL = -1; { int L = 0; for (size_t f = 0; f < m->faces3d.size() && cornerL < 0; f++) for (size_t k = 0; k < m->faces3d[f].idx.size(); k++, L++) if (m->faces3d[f].idx[k] == target) { cornerL = L; break; } }
          unsigned char red[4] = { 255, 0, 0, 255 }; W3dFalloff plane; plane.type = FoConstant;
          BrushStrokeReset(); BrushGet().perVertex = false;   // por CORNER: se pinta uno solo
          const bool didPaint = target >= 0 && cornerL >= 0 && cornerL < (int)cxs.size() &&
                             BrushApplyColor(m, m->activeColor, cxs[(size_t)cornerL], cys[(size_t)cornerL], 2.0f, 1.0f, red, -1, PP2::Proj, &ctx, NULL, &plane);
          int redCopies = 0, copies = 0;
          for (int i = 0; i < m->vertexSize; i++) {
              if (target < 0) break;
              const bool same = fabsf(m->vertex[i*3] - m->vertex[target*3]) < 1e-4f && fabsf(m->vertex[i*3+1] - m->vertex[target*3+1]) < 1e-4f && fabsf(m->vertex[i*3+2] - m->vertex[target*3+2]) < 1e-4f;
              if (!same) continue; copies++;
              if (m->vertexColor[i*4] == 255 && m->vertexColor[i*4+1] == 0 && m->vertexColor[i*4+2] == 0) redCopies++;
          }
          const bool good = didPaint && copies >= 2 && redCopies == 1;
          printf("      [loopcutpaint] pintar UN corner del corte: copias en esa posicion=%d, rojas=%d (esp >=2 / 1: solo el corner pintado) -> %s\n", copies, redCopies, good ? "OK" : "MAL");
          if (!good) ok = false; }
        W3dRunCommand("mode object", e2);
        WP3DSyncPaintMode();
        { const bool merged = !W3dRenderSeparatedCornersActive();
          printf("      [loopcutpaint] salir de vertex paint: corners separados=%s (esp no) -> %s\n", merged ? "no" : "si", merged ? "OK" : "MAL");
          if (!merged) ok = false; }
        UndoClear();
        if (!ok) { err = "loopcutpaint: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- wpvisible [esperado] : face corners visibles (marcas/pincel) de la malla activa en el
    //      viewport 3D activo, con el mapa de oclusion del ULTIMO frame dibujado (uishot antes) ----
    if (cmd == "wpvisible") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        extern int WP3DVisibleCorners(Mesh*);
        int expected = -1; ss >> expected;
        const int n = WP3DVisibleCorners(m);
        int corners = 0; for (size_t f = 0; f < m->faces3d.size(); f++) corners += (int)m->faces3d[f].idx.size();
        printf("      [wpvisibles] %s: %d corners visibles de %d (oclusion=%s)%s\n", m->name.c_str(), n, corners, WPOcclusionActive(m) ? "si" : "no",
               expected >= 0 ? ((n == expected) ? " -> OK" : " -> MAL") : "");
        if (expected >= 0 && n != expected) { char b[96]; sprintf(b, "wpvisible: esperaba %d, hay %d", expected, n); err = b; return false; }
        return true;
    }
    // ---- shadetest : el shading por cara (Face > Shade Smooth/Flat) SOBREVIVE a las operaciones que
    //      rehacen la topologia: J (corte recto), loop cut, y el stack de modificadores (subsurf) con su Apply. ----
    if (cmd == "shadetest") {
        bool ok = true; std::string e2, msg;
        struct SH {
            static Vector3 FaceN(const Mesh* m, size_t f) { const std::vector<int>& id = m->faces3d[f].idx; Vector3 n(0,0,0); const int nn = (int)id.size();
                for (int i = 0; i < nn; i++) { const float* a = m->vertex + id[i]*3; const float* b = m->vertex + id[(i+1)%nn]*3;
                    n.x += (a[1]-b[1])*(a[2]+b[2]); n.y += (a[2]-b[2])*(a[0]+b[0]); n.z += (a[0]-b[0])*(a[1]+b[1]); }
                return n.Normalized(); }
            static Vector3 CornerN(const Mesh* m, int gv) { return Vector3(m->normals[gv*3]/127.0f, m->normals[gv*3+1]/127.0f, m->normals[gv*3+2]/127.0f).Normalized(); }
            static float Degrees(const Vector3& a, const Vector3& b) { float d = a.Dot(b); if (d > 1) d = 1; if (d < -1) d = -1; return acosf(d) * 57.2958f; }
            // caras PLANAS (segun su flag y el global) cuyos corners no llevan la normal de la cara
            static int FlatBad(const Mesh* m) { int bad = 0; for (size_t f = 0; f < m->faces3d.size(); f++) { const int sm = m->faces3d[f].smooth; const bool flat = (sm == 0) || (sm < 0 && !m->meshSmooth); if (!flat) continue;
                const Vector3 n = FaceN(m, f); for (size_t c = 0; c < m->faces3d[f].idx.size(); c++) if (Degrees(CornerN(m, m->faces3d[f].idx[c]), n) > 2.0f) { bad++; break; } } return bad; }
            // caras SUAVES cuyos corners no coinciden con la normal del corner vecino (misma posicion, otra cara suave)
            static int SmoothBad(const Mesh* m) { int wrong = 0; const int nV = m->vertexSize; const bool hasRep = ((int)m->posRep.size() == nV);
                for (size_t f = 0; f < m->faces3d.size(); f++) { const int sm = m->faces3d[f].smooth; const bool smooth = (sm == 1) || (sm < 0 && m->meshSmooth); if (!smooth) continue;
                    for (size_t c = 0; c < m->faces3d[f].idx.size(); c++) { const int gv = m->faces3d[f].idx[c]; const int rep = hasRep ? m->posRep[gv] : gv; const Vector3 n = CornerN(m, gv); bool bad = false;
                        for (size_t g = 0; g < m->faces3d.size() && !bad; g++) { const int sg = m->faces3d[g].smooth; if (!((sg == 1) || (sg < 0 && m->meshSmooth))) continue;
                            for (size_t d = 0; d < m->faces3d[g].idx.size(); d++) { const int gw = m->faces3d[g].idx[d]; if ((hasRep ? m->posRep[gw] : gw) != rep) continue; if (Degrees(CornerN(m, gw), n) > 2.0f) { bad = true; break; } } }
                        if (bad) { wrong++; break; } } } return wrong; }
            static int With(const Mesh* m, int v) { int c = 0; for (size_t f = 0; f < m->faces3d.size(); f++) if (m->faces3d[f].smooth == v) c++; return c; }
            static int Near(EditMesh* e, float x, float y, float z) { int best = -1; float md = 1e30f; for (int k = 0; k < e->NumVerts(); k++) { float dx = e->pos[(size_t)k*3]-x, dy = e->pos[(size_t)k*3+1]-y, dz = e->pos[(size_t)k*3+2]-z; float d = dx*dx+dy*dy+dz*dz; if (d < md) { md = d; best = k; } } return best; }
        };
        // (a) cubo PLANO + J: sigue plano
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); m->EnsureEdit(); EditMesh* e = m->edit; W3dRunCommand("selmode vert", e2);
          e->ToggleVert(SH::Near(e, -1, -1, 1), true); e->ToggleVert(SH::Near(e, 1, 1, -1), false);
          const bool r = ConnectVerticesEdit(m, NULL, NULL, msg);
          const int bad = SH::FlatBad(m);
          const bool good = r && bad == 0 && SH::With(m, 1) == 0 && !m->meshSmooth;   // ninguna cara paso a suave
          printf("      [shadetest] cubo plano + J: %s, caras=%d (suaves=%d), meshSmooth=%d, planas con normal torcida=%d (esp 0 suaves, flat global, 0) -> %s\n", msg.c_str(), (int)m->faces3d.size(), SH::With(m, 1), m->meshSmooth ? 1 : 0, bad, good ? "OK" : "MAL");
          if (!good) ok = false; W3dRunCommand("mode object", e2); }
        // (b) cubo SUAVE (Shade Smooth sobre todas las caras) + loop cut: sigue suave, sin caras que vuelvan a flat
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); m->EnsureEdit(); W3dRunCommand("selmode face", e2); m->edit->SelectAll(true);
          const bool sh = m->ShadeEdit(true);
          const int smoothPrev = SH::With(m, 1);
          W3dRunCommand("loopcut 0 1 0.5", e2);
          const int smooth = SH::With(m, 1), noFlag = SH::With(m, -1), bad = SH::SmoothBad(m);
          const bool good = sh && smoothPrev == 6 && smooth == (int)m->faces3d.size() && noFlag == 0 && bad == 0;
          printf("      [shadetest] cubo suave + loop cut: caras=%d con smooth=%d sin flag=%d, suaves con normal partida=%d (esp todas / 0 / 0) -> %s\n", (int)m->faces3d.size(), smooth, noFlag, bad, good ? "OK" : "MAL");
          if (!good) ok = false; W3dRunCommand("mode object", e2); }
        // (c) MIXTO: todo suave salvo la tapa (flat) + subsurf: el preview y el Apply respetan el flag por cara
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); m->EnsureEdit(); W3dRunCommand("selmode face", e2); m->edit->SelectAll(true); m->ShadeEdit(true);
          m->EnsureEdit(); EditMesh* e = m->edit; e->SelectAll(false);
          for (size_t f = 0; f < e->faces.size(); f++) { bool cap = true; for (size_t c = 0; c < e->faces[f].size(); c++) if (fabsf(e->pos[(size_t)e->faces[f][c]*3+1] - 1.0f) > 1e-4f) cap = false; if (cap) e->ToggleFace((int)f, true); }
          m->ShadeEdit(false);
          W3dRunCommand("mode object", e2);
          const int flatPrev = SH::With(m, 0), smoothPrev = SH::With(m, 1);
          W3dRunCommand("modadd subsurf", e2);
          PolyMesh W; bool sm = false; extern bool Mesh_ApplyStackPublic(Mesh*, PolyMesh&, bool&);
          int wFlat = 0, wSmooth = 0; if (Mesh_ApplyStackPublic(m, W, sm)) for (size_t f = 0; f < W.F.size(); f++) { const int fs = PolySmoothOf(W, f); if (fs == 0) wFlat++; else if (fs == 1) wSmooth++; }
          // Lo que se VE en la vista previa: las NORMALES de la malla generada. Lo de arriba mira el dato
          // del stack; esto mira genNormals, que es lo que dibuja el render con el modificador VIVO.
          m->GenerateMeshModified();
          int hard = 0, soft = 0;
          if (m->genValid && m->genNormals && m->genFaces)
              for (int t = 0; t + 2 < m->genFacesSize; t += 3) {
                  const int i0 = m->genFaces[t], i1 = m->genFaces[t+1], i2 = m->genFaces[t+2];
                  bool equal = true;
                  for (int q = 0; q < 3; q++) if (m->genNormals[i0*3+q] != m->genNormals[i1*3+q] || m->genNormals[i0*3+q] != m->genNormals[i2*3+q]) equal = false;
                  if (equal) hard++; else soft++; }
          { const bool goodN = hard > 0 && soft > 0;
            printf("      [shadetest] normales de la GENERADA: tris duros=%d blandos=%d (esp los dos > 0: la tapa flat sigue dura) -> %s\n",
                   hard, soft, goodN ? "OK" : "MAL");
            if (!goodN) ok = false; }
          W3dRunCommand("modapply", e2);
          const int flat = SH::With(m, 0), smooth = SH::With(m, 1), bad = SH::FlatBad(m), badS = SH::SmoothBad(m);
          const bool good = flatPrev == 1 && smoothPrev == 5 && wFlat == 4 && wSmooth == 20 && flat == 4 && smooth == 20 && bad == 0 && badS == 0;
          printf("      [shadetest] mixto + subsurf: antes flat=%d smooth=%d | stack flat=%d smooth=%d | apply flat=%d smooth=%d, planas torcidas=%d suaves partidas=%d (esp 1/5 | 4/20 | 4/20, 0, 0) -> %s\n",
                 flatPrev, smoothPrev, wFlat, wSmooth, flat, smooth, bad, badS, good ? "OK" : "MAL");
          if (!good) ok = false; }
        // (e) caras que HEREDAN (-1) sobre una malla PLANA: ningun modificador puede suavizarlas por su
        // cuenta. Era el bug: subsurf y screw prendian outSmooth y suavizaban la malla ENTERA, asi que el
        // flat se perdia apenas ponias el modificador.
        { struct SW { static void Count(Mesh* m, int& hard, int& soft) { hard = 0; soft = 0;
              if (!m->genValid || !m->genNormals || !m->genFaces) return;
              for (int t = 0; t + 2 < m->genFacesSize; t += 3) { const int i0=m->genFaces[t], i1=m->genFaces[t+1], i2=m->genFaces[t+2];
                  bool ig = true; for (int q=0;q<3;q++) if (m->genNormals[i0*3+q]!=m->genNormals[i1*3+q] || m->genNormals[i0*3+q]!=m->genNormals[i2*3+q]) ig=false;
                  if (ig) hard++; else soft++; } } };
          // subsurf: subdividir NO es suavizar -> el cubo plano sigue entero facetado
          { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o;
            DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
            int withFlag = 0; for (size_t f = 0; f < m->faces3d.size(); f++) if (m->faces3d[f].smooth != -1) withFlag++;
            W3dRunCommand("modadd subsurf", e2); m->GenerateMeshModified();
            int hard = 0, soft = 0; SW::Count(m, hard, soft);
            const bool good = withFlag == 0 && !m->meshSmooth && hard > 0 && soft == 0;
            printf("      [shadetest] cubo plano (todo hereda) + subsurf: tris duros=%d blandos=%d (esp 0 blandos: no se suaviza solo) -> %s\n",
                   hard, soft, good ? "OK" : "MAL");
            if (!good) ok = false; }
          // screw: su opcion Smooth vale para las caras que BARRE, no para las que ya estaban
          { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o;
            DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
            W3dRunCommand("modadd screw", e2); m->GenerateMeshModified();
            int hard = 0, soft = 0; SW::Count(m, hard, soft);
            const bool good = hard > 0 && soft > 0;
            printf("      [shadetest] cubo plano + screw (Smooth ON): tris duros=%d blandos=%d (esp los dos: barrido suave, resto duro) -> %s\n",
                   hard, soft, good ? "OK" : "MAL");
            if (!good) ok = false; } }
        UndoClear();
        if (!ok) { err = "shadetest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- loopcuttri : (1) un loop cut que termina en un TRIANGULO le mete el vert nuevo al triangulo
    //      (queda quad, sin agujero); (2) el loop select (Alt+click) termina en una "T". ----
    if (cmd == "loopcuttri") {
        bool ok = true; std::string e2;
        struct LT {
            static int Vert(EditMesh* e, float x, float y, float z) { int best=-1; float md=1e30f; for (int k=0;k<e->NumVerts();k++){ float dx=e->pos[(size_t)k*3]-x, dy=e->pos[(size_t)k*3+1]-y, dz=e->pos[(size_t)k*3+2]-z; float d=dx*dx+dy*dy+dz*dz; if (d<md){ md=d; best=k; } } return best; }
            static int Edge(EditMesh* e, int a, int b) { for (int eg=0; eg<e->NumEdges(); eg++){ int u=e->lineIdx[(size_t)eg*2], v=e->lineIdx[(size_t)eg*2+1]; if ((u==a&&v==b)||(u==b&&v==a)) return eg; } return -1; }
            static int Sides(const Mesh* m, int n) { int c=0; for (size_t f=0;f<m->faces3d.size();f++) if ((int)m->faces3d[f].idx.size()==n) c++; return c; }
            // aristas (por posicion) usadas por una sola cara = borde abierto = agujero en una malla cerrada
            static int Open(const Mesh* m) { const int nV=m->vertexSize; const bool hasRep=((int)m->posRep.size()==nV); std::map<std::pair<int,int>,int> cnt;
                for (size_t f=0;f<m->faces3d.size();f++){ const std::vector<int>& id=m->faces3d[f].idx; const int n=(int)id.size();
                    for (int i=0;i<n;i++){ int a=id[i], b=id[(i+1)%n]; a=hasRep?m->posRep[a]:a; b=hasRep?m->posRep[b]:b; if (a==b) continue; if (a>b){int t=a;a=b;b=t;} cnt[std::make_pair(a,b)]++; } }
                int ab=0; for (std::map<std::pair<int,int>,int>::iterator it=cnt.begin(); it!=cnt.end(); ++it) if (it->second==1) ab++; return ab; }
        };
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); if (!o) { err="loopcuttri: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
        W3dRunCommand("mode edit", e2); m->EnsureEdit(); W3dRunCommand("selmode face", e2);
        // la tapa (y=1) en 2 triangulos
        { EditMesh* e = m->edit; e->SelectAll(false);
          for (size_t f=0; f<e->faces.size(); f++){ bool cap=true; for (size_t c=0;c<e->faces[f].size();c++) if (fabsf(e->pos[(size_t)e->faces[f][c]*3+1]-1.0f)>1e-4f) cap=false; if (cap) e->ToggleFace((int)f, true); }
          m->TriangulateSelectionEdit(); }
        m->EnsureEdit();
        const int trisPrev = LT::Sides(m,3), facesPrev = (int)m->faces3d.size();
        // loop cut sobre la arista de ABAJO del frente: el corte sube por el frente, baja por atras y pasa por
        // el fondo; en la tapa termina contra los 2 triangulos (uno por lado)
        { EditMesh* e = m->edit; const int a = LT::Vert(e, -1, -1, 1), b = LT::Vert(e, 1, -1, 1); const int eg = LT::Edge(e, a, b);
          if (eg < 0) { err = "loopcuttri: no encuentro la arista"; return false; }
          const bool r = m->LoopCutEdit(eg, 1, 0.5f);
          const int tris = LT::Sides(m,3), open = LT::Open(m);
          const bool good = r && trisPrev == 2 && facesPrev == 7 && tris == 0 && (int)m->faces3d.size() == 10 && open == 0;
          printf("      [loopcuttri] corte que termina en triangulos: caras %d -> %d, tris %d -> %d, bordes abiertos=%d (esp 7->10, 2->0, 0) -> %s\n", facesPrev, (int)m->faces3d.size(), trisPrev, tris, open, good ? "OK" : "MAL");
          if (!good) ok = false; }
        // loop select desde la arista del corte en el frente: sube hasta la "T" de la tapa y termina;
        // por abajo recorre fondo y atras hasta la otra "T" -> 3 aristas, ni una mas
        m->EnsureEdit();
        { EditMesh* e = m->edit; W3dRunCommand("selmode edge", e2);
          const int a = LT::Vert(e, 0, -1, 1), b = LT::Vert(e, 0, 1, 1); const int eg = LT::Edge(e, a, b);
          if (eg < 0) { err = "loopcuttri: no encuentro la arista del corte"; return false; }
          e->SelectLoopEdge(eg, true);
          int sel = 0; for (size_t k=0;k<e->edgeSel.size();k++) if (e->edgeSel[k]) sel++;
          const bool good = (sel == 3);
          printf("      [loopcuttri] loop select desde el corte: %d aristas (esp 3: frente, fondo y atras; frena en las T de la tapa) -> %s\n", sel, good ? "OK" : "MAL");
          if (!good) ok = false; }
        W3dRunCommand("mode object", e2);
        UndoClear();
        if (!ok) { err = "loopcuttri: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- editcage : la JAULA editable (EditMesh) vs la malla real: para ver si quedo vieja tras un undo ----
    if (cmd == "editcage") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        int sel = 0; if (m->edit) for (size_t k = 0; k < m->edit->vertSel.size(); k++) if (m->edit->vertSel[k]) sel++;
        printf("      [editcage] %s: edit=%s verts=%d faces=%d sel=%d | malla: verts=%d faces3d=%d | undo=%s redo=%s\n", m->name.c_str(), m->edit ? "si" : "NO",
               m->edit ? m->edit->NumVerts() : -1, m->edit ? m->edit->NumFaces() : -1, sel, m->vertexSize, (int)m->faces3d.size(), UndoHasSomething() ? "si" : "no", UndoHasRedo() ? "si" : "no");
        return true;
    }
    // Comprueba un corte real y los ajustes posteriores en una pieza rígida del rig.
    if (cmd == "loopcutrig") {
        std::string groupName; ss >> groupName;
        Mesh* m = ScriptActiveMesh();
        if (!m || InteractionMode != EditMode) { err="falta la malla en edición"; return false; }
        m->EnsureEdit();
        int group = -1;
        for (size_t g = 0; g < m->vertexGroups.size(); ++g)
            if (m->vertexGroups[g]->name == groupName) group = (int)g;
        if (!m->edit || group < 0) { err="falta el grupo del corte"; return false; }
        const VertexGroup& vg = *m->vertexGroups[group];
        std::set<int> cps(vg.verts.begin(), vg.verts.end());
        int edge = -1;
        for (size_t f = 0; f < m->faces3d.size(); ++f) {
            const MeshFace& face = m->faces3d[f];
            if (face.idx.size() != 4 || !cps.count(m->vertCtrlPoint[face.idx[0]])) continue;
            for (size_t ef = 0; ef < m->edit->faceSrc.size(); ++ef)
                if (m->edit->faceSrc[ef] == (int)f) { edge = m->edit->faceEdges[ef][0]; break; }
            if (edge >= 0) break;
        }
        if (edge < 0) { err="el grupo no tiene un cuadrilátero para cortar"; return false; }
        const int originalVerts = m->vertexSize;
        std::set<std::string> originalPositions;
        typedef std::pair<std::string,int> BoundPoint;
        std::set<BoundPoint> originalBindings;
        for (int i = 0; i < originalVerts; ++i) {
            const std::string pos((const char*)&m->vertex[i*3], sizeof(GLfloat)*3);
            originalPositions.insert(pos);
            originalBindings.insert(BoundPoint(pos,m->vertCtrlPoint[i]));
        }
        EditSelectMode = SelEdge;
        m->edit->SelectAll(false);
        m->edit->edgeSel[edge] = 1; m->edit->activeIdx = edge;
        LayoutLoopCutFromActive();
        for (int i = 0; i < 3 && LoopCutActive(); ++i) LoopCutClickLeft(0,0);
        for (int pass = 0; pass < 3; ++pass) {
            if (pass) LoopCutRedoApply(pass+1, 0.25f, true, LoopCutGetCandSel());
            const VertexGroup& weights = *m->vertexGroups[group];
            std::set<int> weighted(weights.verts.begin(), weights.verts.end());
            std::set<BoundPoint> seen;
            int added = 0;
            if ((int)m->vertCtrlPoint.size() != m->vertexSize) { err="mapa de pesos incompleto"; return false; }
            for (int i = 0; i < m->vertexSize; ++i) {
                std::string pos((const char*)&m->vertex[i*3], sizeof(GLfloat)*3);
                if (originalPositions.count(pos)) { seen.insert(BoundPoint(pos,m->vertCtrlPoint[i])); continue; }
                ++added;
                if (i >= (int)m->vertCtrlPoint.size() || !weighted.count(m->vertCtrlPoint[i])) {
                    err="un vértice nuevo perdió los pesos de la pieza"; return false;
                }
            }
            if (!added || seen != originalBindings) { err="el corte alteró los vértices originales"; return false; }
        }
        UndoUndo();
        if (m->vertexSize != originalVerts || m->vertexGroups[group]->verts.size()!=cps.size()) {
            err="deshacer no restauró la malla y sus pesos"; return false;
        }
        UndoRedo();
        return true;
    }
    // ---- loopcutui <editEdge> : el loop cut por el MISMO camino que la UI de escritorio (menu Edge >
    //      Loop Cut sobre la arista activa + clicks del modal), que deja el panel redo abierto ----
    if (cmd == "loopcutui") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        if (InteractionMode != EditMode) { err = "loopcutui necesita Edit Mode"; return false; }
        int eg = -1; ss >> eg; m->EnsureEdit(); if (!m->edit || eg < 0 || eg >= m->edit->NumEdges()) { err = "loopcutui: arista fuera de rango"; return false; }
        EditSelectMode = SelEdge; m->edit->edgeSel.assign((size_t)m->edit->NumEdges(), 0); m->edit->edgeSel[(size_t)eg] = 1; m->edit->activeIdx = eg;
        LayoutLoopCutFromActive();
        int clicks = 0; while (LoopCutActive() && clicks < 3) { LoopCutClickLeft(0, 0); clicks++; }
        printf("      [loopcutui] arista %d: clicks=%d, modal activo=%d, panel redo=%s\n", eg, clicks, LoopCutActive() ? 1 : 0, RedoMeshPanelActive() ? "si" : "no");
        return true;
    }
    // ---- loopcutredo <cortes> <factor> <correctUV 0|1> <edge 1..N> : el panel redo del loop cut ----
    if (cmd == "loopcutredo") {
        int cuts = 1, cuv = 1, edge = 1; float factor = 0.0f; ss >> cuts >> factor >> cuv >> edge;
        LoopCutRedoApply(cuts, factor, cuv != 0, edge - 1);
        printf("      [loopcutredo] cortes=%d factor=%.2f correctUV=%d edge=%d/%d (arista %d; candidatas %d %d %d %d)\n", LoopCutGetCuts(), LoopCutGetFactor(), LoopCutGetCorrectUV() ? 1 : 0, LoopCutGetCandSel() + 1, LoopCutGetCandN(), LoopCutGetEdge(), LoopCutGetCand(0), LoopCutGetCand(1), LoopCutGetCand(2), LoopCutGetCand(3));
        return true;
    }
    // ---- loopcutpanel : el panel redo del loop cut de punta a punta (arista, factor, correct UV) y el undo ----
    if (cmd == "loopcutpanel") {
        bool ok = true; std::string e2;
        struct LP {
            // posiciones de los verts que NO son esquinas del cubo (= los del corte), ordenadas para comparar
            // (como claves de texto ordenadas: comparar coordenadas sueltas ordenadas confundia dos cortes distintos)
            static std::vector<std::string> Cut(const Mesh* m) { std::vector<std::string> v; std::map<std::string,int> seen;
                for (int i = 0; i < m->vertexSize; i++) { const float* q = m->vertex + i*3;
                    if (fabsf(fabsf(q[0])-1.0f) < 1e-3f && fabsf(fabsf(q[1])-1.0f) < 1e-3f && fabsf(fabsf(q[2])-1.0f) < 1e-3f) continue;
                    char b[64]; sprintf(b, "%.2f,%.2f,%.2f", q[0], q[1], q[2]); if (seen.insert(std::make_pair(std::string(b), 1)).second) v.push_back(b); }
                std::sort(v.begin(), v.end()); return v; }
            static bool Equal(const std::vector<std::string>& a, const std::vector<std::string>& b) { return a == b; }
            static bool EqualF(const std::vector<float>& a, const std::vector<float>& b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) if (fabsf(a[i]-b[i]) > 1e-3f) return false; return true; }
            // uv de los corners de los verts del corte
            static std::vector<float> UVCut(const Mesh* m) { std::vector<float> v; const UVMap* um = (m->uvActiveMap >= 0 && m->uvActiveMap < (int)m->uvMaps.size()) ? m->uvMaps[m->uvActiveMap] : NULL; if (!um) return v;
                int L = 0; for (size_t f = 0; f < m->faces3d.size(); f++) for (size_t c = 0; c < m->faces3d[f].idx.size(); c++, L++) { const float* q = m->vertex + m->faces3d[f].idx[c]*3;
                    if (fabsf(fabsf(q[0])-1.0f) < 1e-3f && fabsf(fabsf(q[1])-1.0f) < 1e-3f && fabsf(fabsf(q[2])-1.0f) < 1e-3f) continue;
                    if (L*2+1 < (int)um->uv.size()) { v.push_back(um->uv[L*2]); v.push_back(um->uv[L*2+1]); } }
                std::sort(v.begin(), v.end()); return v; }
        };
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); if (!o) { err = "loopcutpanel: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
        // uv DISTINTAS por corner (el cubo primitivo puede traerlas iguales): asi se nota interpolar vs copiar
        m->PopulateLayers();
        if (m->uvActiveMap >= 0 && m->uvActiveMap < (int)m->uvMaps.size()) { UVMap* um = m->uvMaps[m->uvActiveMap];
            for (size_t L = 0; L*2+1 < um->uv.size(); L++) { um->uv[L*2] = 0.01f * (float)L; um->uv[L*2+1] = 0.02f * (float)L; } m->ApplyLayersToRender(); }
        W3dRunCommand("mode edit", e2);
        if (!W3dRunCommand("loopcutui 0", e2)) { err = "loopcutpanel: " + e2; return false; }
        const bool panel = RedoMeshPanelActive(); const int candN = LoopCutGetCandN(), sel = LoopCutGetCandSel();
        const std::vector<std::string> A = LP::Cut(m); const std::vector<float> uvA = LP::UVCut(m);
        printf("      [loopcutpanel] tras el corte: panel=%s, aristas candidatas=%d (elegida %d), verts del corte=%d, caras=%d (esp panel, 4, 4, 10) -> %s\n", panel ? "si" : "no", candN, sel + 1, (int)A.size(), (int)m->faces3d.size(), (panel && candN == 4 && A.size() == 4 && m->faces3d.size() == 10) ? "OK" : "MAL");
        if (!(panel && candN == 4 && A.size() == 4 && m->faces3d.size() == 10)) ok = false;
        // otra arista (perpendicular): el loop cambia de direccion -> otros verts
        const int edgePrev = LoopCutGetEdge();
        LoopCutRedoApply(1, 0.0f, true, (sel + 1) % candN);
        const std::vector<std::string> B = LP::Cut(m);
        printf("      [loopcutpanel]   (arista de entrada %d -> %d; candidatas %d %d %d %d)\n", edgePrev, LoopCutGetEdge(), LoopCutGetCand(0), LoopCutGetCand(1), LoopCutGetCand(2), LoopCutGetCand(3));
        { const bool good = !LP::Equal(A, B) && B.size() == 4 && m->faces3d.size() == 10;
          printf("      [loopcutpanel] arista %d: verts del corte distintos=%s, caras=%d (esp si, 10) -> %s\n", (sel + 1) % candN + 1, LP::Equal(A, B) ? "no" : "si", (int)m->faces3d.size(), good ? "OK" : "MAL"); if (!good) ok = false; }
        // vuelta a la arista original con factor 0.5: mismos verts corridos
        LoopCutRedoApply(1, 0.5f, true, sel);
        const std::vector<std::string> C = LP::Cut(m);
        { const bool good = !LP::Equal(A, C) && C.size() == 4;
          printf("      [loopcutpanel] factor 0.5: verts corridos=%s -> %s\n", LP::Equal(A, C) ? "no" : "si", good ? "OK" : "MAL"); if (!good) ok = false; }
        // Correct UVs apagado: los corners del corte copian un extremo (uv distintas a las interpoladas)
        LoopCutRedoApply(1, 0.0f, false, sel);
        const std::vector<float> uvB = LP::UVCut(m);
        { const bool good = LP::Equal(LP::Cut(m), A) && !uvA.empty() && !LP::EqualF(uvA, uvB);
          printf("      [loopcutpanel] Correct UVs off: misma geometria=%s, uv distintas=%s -> %s\n", LP::Equal(LP::Cut(m), A) ? "si" : "no", LP::EqualF(uvA, uvB) ? "no" : "si", good ? "OK" : "MAL"); if (!good) ok = false; }
        // Ctrl+Z: la malla vuelve al cubo, el panel se cierra, y la jaula se rehace en el proximo frame
        W3dRunCommand("undo", e2);
        const bool closed = !RedoMeshPanelActive();
        m->EnsureEdit();
        { const bool good = closed && m->vertexSize == 24 && m->faces3d.size() == 6 && m->edit && m->edit->NumVerts() == 8;
          printf("      [loopcutpanel] undo: panel cerrado=%s, verts=%d caras=%d, jaula=%d verts (esp si, 24, 6, 8) -> %s\n", closed ? "si" : "no", m->vertexSize, (int)m->faces3d.size(), m->edit ? m->edit->NumVerts() : -1, good ? "OK" : "MAL"); if (!good) ok = false; }
        W3dRunCommand("mode object", e2);
        UndoClear();
        if (!ok) { err = "loopcutpanel: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- cutverts : posiciones (unicas) de los verts que no son esquinas +-1 (los de un corte) + aristas del edit ----
    if (cmd == "cutverts") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::map<std::string,int> seen; printf("      [cutverts] %s:", m->name.c_str());
        for (int i = 0; i < m->vertexSize; i++) { const float* q = m->vertex + i*3;
            if (fabsf(fabsf(q[0])-1.0f) < 1e-3f && fabsf(fabsf(q[1])-1.0f) < 1e-3f && fabsf(fabsf(q[2])-1.0f) < 1e-3f) continue;
            char b[64]; sprintf(b, "(%.2f,%.2f,%.2f)", q[0], q[1], q[2]); if (seen.insert(std::make_pair(std::string(b), 1)).second) printf(" %s", b); }
        printf("\n");
        if (m->edit) { EditMesh* e = m->edit; printf("      [cutverts] aristas edit:"); for (int eg = 0; eg < e->NumEdges() && eg < 14; eg++) { int a = e->lineIdx[(size_t)eg*2], b = e->lineIdx[(size_t)eg*2+1];
            printf(" %d=(%.0f,%.0f,%.0f)-(%.0f,%.0f,%.0f)", eg, e->pos[(size_t)a*3], e->pos[(size_t)a*3+1], e->pos[(size_t)a*3+2], e->pos[(size_t)b*3], e->pos[(size_t)b*3+1], e->pos[(size_t)b*3+2]); } printf("\n"); }
        return true;
    }
    // ---- selectpos <x> <y> <z> : selecciona (solo ese) el vertice editable mas cercano a esa posicion ----
    if (cmd == "selectpos") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        float x = 0, y = 0, z = 0; ss >> x >> y >> z; m->EnsureEdit(); EditMesh* e = m->edit; if (!e) { err = "sin edit mesh"; return false; }
        int best = -1; float md = 1e30f;
        for (int k = 0; k < e->NumVerts(); k++) { float dx = e->pos[(size_t)k*3]-x, dy = e->pos[(size_t)k*3+1]-y, dz = e->pos[(size_t)k*3+2]-z; float d = dx*dx+dy*dy+dz*dz; if (d < md) { md = d; best = k; } }
        if (best < 0) { err = "selectpos: sin vertices"; return false; }
        UndoCaptureSelectionEdit(m); e->ToggleVert(best, true);
        printf("      [selectpos] vert %d en (%.2f,%.2f,%.2f)\n", best, e->pos[(size_t)best*3], e->pos[(size_t)best*3+1], e->pos[(size_t)best*3+2]);
        return true;
    }
    // ---- undoflow : loop cut (UI) + click en un vert del corte + mover hasta fusionar (auto merge) y
    //      DESHACER paso a paso: unmerge, move, seleccion, loop cut; cada paso con SU seleccion ----
    if (cmd == "undoflow") {
        bool ok = true; std::string e2;
        struct UF { static int Sel(Mesh* m) { m->EnsureEdit(); if (!m->edit) return -1; int n = 0; for (size_t k = 0; k < m->edit->vertSel.size(); k++) if (m->edit->vertSel[k]) n++; return n; }
                    static bool Has(Mesh* m, float x, float y, float z) { for (int i = 0; i < m->vertexSize; i++) if (fabsf(m->vertex[i*3]-x) < 1e-3f && fabsf(m->vertex[i*3+1]-y) < 1e-3f && fabsf(m->vertex[i*3+2]-z) < 1e-3f) return true; return false; } };
        Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); if (!o) { err = "undoflow: NewMesh fallo"; return false; }
        Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
        W3dRunCommand("mode edit", e2);
        const bool amPrev = g_autoMerge; const float thPrev = g_autoMergeThreshold; g_autoMerge = true; g_autoMergeThreshold = 0.001f;
        if (!W3dRunCommand("loopcutui 0", e2) || !W3dRunCommand("selmode vert", e2) || !W3dRunCommand("selectpos 0 -1 1", e2) || !W3dRunCommand("move 1", e2)) { g_autoMerge = amPrev; g_autoMergeThreshold = thPrev; err = "undoflow: " + e2; return false; }
        g_autoMerge = amPrev; g_autoMergeThreshold = thPrev;
        { const bool good = m->vertexSize < 32 && UF::Sel(m) == 1;
          printf("      [undoflow] tras mover y fusionar: verts=%d sel=%d (esp menos de 32: fusiono; 1) -> %s\n", m->vertexSize, UF::Sel(m), good ? "OK" : "MAL"); if (!good) ok = false; }
        // (el move y su Auto Merge son UN paso: el primer Ctrl+Z vuelve al vertice ANTES de moverlo, sin pasar por los
        //  vertices encimados sin fusionar -lo que se veia como "la malla rota"-; ver EditXformConfirm)
        W3dRunCommand("undo", e2);
        { const bool good = m->vertexSize == 32 && UF::Sel(m) == 1 && UF::Has(m, 0, -1, 1);
          printf("      [undoflow] undo 1 (mover y fusionar, juntos): verts=%d sel=%d, vert de vuelta en (0,-1,1)=%s (esp 32, 1, si) -> %s\n", m->vertexSize, UF::Sel(m), UF::Has(m, 0, -1, 1) ? "si" : "no", good ? "OK" : "MAL"); if (!good) ok = false; }
        W3dRunCommand("undo", e2);
        { const bool good = UF::Sel(m) == 4 && m->faces3d.size() == 10;
          printf("      [undoflow] undo 2 (click): sel=%d caras=%d (esp 4 = los verts del corte, 10) -> %s\n", UF::Sel(m), (int)m->faces3d.size(), good ? "OK" : "MAL"); if (!good) ok = false; }
        W3dRunCommand("undo", e2);
        { const bool good = m->vertexSize == 24 && m->faces3d.size() == 6;
          printf("      [undoflow] undo 3 (loop cut): verts=%d caras=%d (esp 24, 6) -> %s\n", m->vertexSize, (int)m->faces3d.size(), good ? "OK" : "MAL"); if (!good) ok = false; }
        W3dRunCommand("mode object", e2);
        UndoClear();
        if (!ok) { err = "undoflow: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- dissolvetest : Borrar > Loops de Aristas como disolucion general: la diagonal de dos triangulos
    //      da un quad, el loop entero deshace el loop cut, y dos aristas del loop dan ngons ----
    if (cmd == "dissolvetest") {
        bool ok = true; std::string e2;
        struct DT {
            static bool Corner(const float* q) { return fabsf(fabsf(q[0])-1.0f) < 1e-3f && fabsf(fabsf(q[1])-1.0f) < 1e-3f && fabsf(fabsf(q[2])-1.0f) < 1e-3f; }
            static int Sides(const Mesh* m, int n) { int c=0; for (size_t f=0;f<m->faces3d.size();f++) if ((int)m->faces3d[f].idx.size()==n) c++; return c; }
            static int Open(const Mesh* m) { const int nV=m->vertexSize; const bool hasRep=((int)m->posRep.size()==nV); std::map<std::pair<int,int>,int> cnt;
                for (size_t f=0;f<m->faces3d.size();f++){ const std::vector<int>& id=m->faces3d[f].idx; const int n=(int)id.size();
                    for (int i=0;i<n;i++){ int a=id[i], b=id[(i+1)%n]; a=hasRep?m->posRep[a]:a; b=hasRep?m->posRep[b]:b; if (a==b) continue; if (a>b){int t=a;a=b;b=t;} cnt[std::make_pair(a,b)]++; } }
                int ab=0; for (std::map<std::pair<int,int>,int>::iterator it=cnt.begin(); it!=cnt.end(); ++it) if (it->second==1) ab++; return ab; }
            // caras que pasan dos veces por el mismo lugar (la "explosion" del disolver en una cruz)
            static int Repeated(const Mesh* m) { const int nV=m->vertexSize; const bool hasRep=((int)m->posRep.size()==nV); int bad=0;
                for (size_t f=0;f<m->faces3d.size();f++){ std::set<int> seen; const std::vector<int>& id=m->faces3d[f].idx;
                    for (size_t c=0;c<id.size();c++){ const int r=hasRep?m->posRep[id[c]]:id[c]; if (!seen.insert(r).second) { bad++; break; } } }
                return bad; }
            // una arista de dos esquinas del cubo, en un eje distinto de 'ejeNo' (0/1/2): para el segundo loop cut
            static int CornerEdgeAxis(EditMesh* e, int ejeNo) { for (int eg=0; eg<e->NumEdges(); eg++){ const float* a=&e->pos[(size_t)e->lineIdx[(size_t)eg*2]*3]; const float* b=&e->pos[(size_t)e->lineIdx[(size_t)eg*2+1]*3];
                    if (!Corner(a) || !Corner(b)) continue; int ax=-1; for (int k=0;k<3;k++) if (fabsf(a[k]-b[k])>1.5f) ax=k; if (ax>=0 && ax!=ejeNo) return eg; } return -1; }
            static int EdgeAxis(EditMesh* e, int eg) { const float* a=&e->pos[(size_t)e->lineIdx[(size_t)eg*2]*3]; const float* b=&e->pos[(size_t)e->lineIdx[(size_t)eg*2+1]*3];
                for (int k=0;k<3;k++) if (fabsf(a[k]-b[k])>1e-3f) return k; return -1; }
            static int SelEdges(EditMesh* e, int mode) { int n=0; e->edgeSel.assign((size_t)e->NumEdges(), 0);
                for (int eg=0; eg<e->NumEdges(); eg++){ const float* a=&e->pos[(size_t)e->lineIdx[(size_t)eg*2]*3]; const float* b=&e->pos[(size_t)e->lineIdx[(size_t)eg*2+1]*3]; bool sel=false;
                    if (mode==0) sel = Corner(a) && Corner(b) && fabsf(a[1]-1.0f)<1e-3f && fabsf(b[1]-1.0f)<1e-3f && fabsf(a[0]-b[0])>1.5f && fabsf(a[2]-b[2])>1.5f;
                    else if (mode==1) sel = !Corner(a) && !Corner(b);
                    else if (mode==2) sel = !Corner(a) && !Corner(b) && ((fabsf(a[2]-1.0f)<1e-3f && fabsf(b[2]-1.0f)<1e-3f) || (fabsf(a[1]-1.0f)<1e-3f && fabsf(b[1]-1.0f)<1e-3f));   // la del frente (z=1) y la de la tapa (y=1): 2 seguidas
                    if (sel){ e->edgeSel[(size_t)eg]=1; n++; } } return n; }
        };
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); m->EnsureEdit(); W3dRunCommand("selmode face", e2);
          { EditMesh* e = m->edit; e->SelectAll(false); for (size_t f=0; f<e->faces.size(); f++){ bool cap=true; for (size_t c=0;c<e->faces[f].size();c++) if (fabsf(e->pos[(size_t)e->faces[f][c]*3+1]-1.0f)>1e-4f) cap=false; if (cap) e->ToggleFace((int)f, true); } m->TriangulateSelectionEdit(); }
          m->EnsureEdit(); W3dRunCommand("selmode edge", e2);
          const int nsel = DT::SelEdges(m->edit, 0);
          const bool r = m->DeleteEdgeLoopEdit();
          const bool good = nsel == 1 && r && m->faces3d.size() == 6 && DT::Sides(m,3) == 0 && DT::Sides(m,4) == 6 && DT::Open(m) == 0;
          printf("      [dissolvetest] diagonal de 2 triangulos: seleccionadas=%d, %s -> caras=%d tris=%d quads=%d abiertas=%d (esp 1, 6, 0, 6, 0) -> %s\n", nsel, r ? "disolvio" : "NO disolvio", (int)m->faces3d.size(), DT::Sides(m,3), DT::Sides(m,4), DT::Open(m), good ? "OK" : "MAL");
          if (!good) ok = false; W3dRunCommand("mode object", e2); }
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); W3dRunCommand("loopcut 0 1 0.5", e2); m->EnsureEdit(); W3dRunCommand("selmode edge", e2);
          const int nsel = DT::SelEdges(m->edit, 1);
          const bool r = m->DeleteEdgeLoopEdit(); m->EnsureEdit();
          const bool good = nsel == 4 && r && m->faces3d.size() == 6 && DT::Sides(m,4) == 6 && m->edit->NumVerts() == 8 && DT::Open(m) == 0;
          printf("      [dissolvetest] loop entero del corte: seleccionadas=%d, %s -> caras=%d quads=%d verts=%d abiertas=%d (esp 4, 6, 6, 8, 0) -> %s\n", nsel, r ? "disolvio" : "NO disolvio", (int)m->faces3d.size(), DT::Sides(m,4), m->edit->NumVerts(), DT::Open(m), good ? "OK" : "MAL");
          if (!good) ok = false; W3dRunCommand("mode object", e2); }
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); W3dRunCommand("loopcut 0 1 0.5", e2); m->EnsureEdit(); W3dRunCommand("selmode edge", e2);
          const int nsel = DT::SelEdges(m->edit, 2);
          const bool r = m->DeleteEdgeLoopEdit(); m->EnsureEdit();
          const bool good = nsel == 2 && r && m->faces3d.size() == 8 && m->edit->NumVerts() == 11 && DT::Open(m) == 0;
          printf("      [dissolvetest] 2 aristas del corte: seleccionadas=%d, %s -> caras=%d verts=%d abiertas=%d (esp 2, 8, 11, 0) -> %s\n", nsel, r ? "disolvio" : "NO disolvio", (int)m->faces3d.size(), m->edit->NumVerts(), DT::Open(m), good ? "OK" : "MAL");
          if (!good) ok = false; W3dRunCommand("mode object", e2); }
        // UNA CRUZ: dos loop cuts perpendiculares (se cruzan en dos caras) y los dos loops enteros elegidos. Las caras
        // alrededor de cada cruce comparten DOS aristas con lo ya fundido: el empalme de a pares dejaba poligonos que
        // pasaban dos veces por el cruce y la malla "explotaba". Tiene que volver al cubo
        { Object* o = NewMesh(MeshType(MeshType::cube), NULL, false); Mesh* m = (Mesh*)o; DeselectAll(); o->Select(); ActiveObj = m; m->GenerateRender();
          W3dRunCommand("mode edit", e2); m->EnsureEdit();
          const int ax0 = DT::EdgeAxis(m->edit, 0);
          W3dRunCommand("loopcut 0 1 0.5", e2); m->EnsureEdit();
          const int eg2 = DT::CornerEdgeAxis(m->edit, ax0);
          char lc[64]; snprintf(lc, sizeof lc, "loopcut %d 1 0.5", eg2); W3dRunCommand(lc, e2); m->EnsureEdit();
          W3dRunCommand("selmode edge", e2);
          const int nsel = DT::SelEdges(m->edit, 1);
          const bool r = m->DeleteEdgeLoopEdit(); m->EnsureEdit();
          const bool good = nsel == 12 && r && m->faces3d.size() == 6 && DT::Sides(m,4) == 6 && m->edit->NumVerts() == 8 &&
                            DT::Open(m) == 0 && DT::Repeated(m) == 0;
          printf("      [dissolvetest] cruz (dos loops que se cruzan): seleccionadas=%d, %s -> caras=%d quads=%d verts=%d abiertas=%d repetidas=%d (esp 12, 6, 6, 8, 0, 0) -> %s\n",
                 nsel, r ? "disolvio" : "NO disolvio", (int)m->faces3d.size(), DT::Sides(m,4), m->edit->NumVerts(), DT::Open(m), DT::Repeated(m), good ? "OK" : "MAL");
          if (!good) ok = false; W3dRunCommand("mode object", e2); }
        UndoClear();
        if (!ok) { err = "dissolvetest: ver los MAL de arriba"; return false; }
        return true;
    }
    // ---- booldel : borrar el target de un Boolean lo deja en "none" y el cubo vuelve a verse normal; el undo
    //      del borrado devuelve el target y el corte. (Vale para cualquier modificador con target.) ----
    if (cmd == "booldel") {
        bool ok = true; std::string e2;
        extern void UpdateActiveEditMesh();
        if (!W3dRunCommand("add cube", e2) || !W3dRunCommand("add cylinder", e2)) { err = "booldel: " + e2; return false; }
        if (!W3dRunCommand("selobj Cilindro.001", e2) && !W3dRunCommand("selobj Cilindro", e2)) { err = "booldel: no encuentro el cilindro"; return false; }
        Object* cil = ActiveObj;
        W3dRunCommand("objscale 0.5 2 0.5", e2);
        if (!W3dRunCommand("selobj Cubo.001", e2) && !W3dRunCommand("selobj Cubo", e2)) { err = "booldel: no encuentro el cubo"; return false; }
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "booldel: sin cubo"; return false; }
        W3dRunCommand("modadd boolean", e2);
        if (m->modifiers.empty()) { err = "booldel: sin modificador"; return false; }
        m->modifiers[0]->target = cil; m->GenerateMeshModified();
        const int trisWith = m->genValid ? m->genFacesSize / 3 : -1;
        // borrar el cilindro (como el usuario: seleccionarlo y X)
        DeselectAll(); cil->Select(); ActiveObj = cil;
        if (!W3dRunCommand("delete", e2)) { err = "booldel: " + e2; return false; }
        UpdateActiveEditMesh();   // lo que hace el frame: regenera lo que quedo invalido
        const bool none = (m->modifiers[0]->target == NULL);
        const int trisNo = m->genValid ? m->genFacesSize / 3 : -1;
        { const bool good = trisWith == 48 && none && trisNo == 12;
          printf("      [booldel] con target: %d tris | borrado el cilindro: target=%s, %d tris (esp 48, none, 12 = el cubo normal) -> %s\n", trisWith, none ? "none" : "SIGUE", trisNo, good ? "OK" : "MAL"); if (!good) ok = false; }
        W3dRunCommand("undo", e2); UpdateActiveEditMesh();
        const bool returns = (m->modifiers[0]->target == cil);
        const int trisUndo = m->genValid ? m->genFacesSize / 3 : -1;
        { const bool good = returns && trisUndo == 48;
          printf("      [booldel] undo del borrado: target vuelve=%s, %d tris (esp si, 48) -> %s\n", returns ? "si" : "no", trisUndo, good ? "OK" : "MAL"); if (!good) ok = false; }
        UndoClear();
        if (!ok) { err = "booldel: ver los MAL de arriba"; return false; }
        return true;
    }

    handled = false;
    return false;
}
