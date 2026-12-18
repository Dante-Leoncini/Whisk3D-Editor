#include "Helpers.h"
#include "io/lectura-escritura.h"
#include "test/W3dScript.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "importers/import_obj.h"
#include "io/W3dZip.h"
#include "io/W3dMesh.h"
#include "io/W3dText.h"
#include "io/W3dContainer.h"
#include <set>
#include "objects/ObjectMode.h"
#include "variables.h"
#include <chrono>
#include <cstdio>
#include "base/W3dNoNearFar.h"

// ---------------------------------------------------------------------------
//  helper de 'w3dm': el .w3dm referencia el material POR NOMBRE (el material vive
//  en la ESCENA, no en la malla), asi que resolver ese nombre a un Material* es
//  tarea DEL QUE LLAMA y no del Core. Este helper hace ese paso en el test,
//  buscando los materiales en la malla de origen.
// ---------------------------------------------------------------------------

static void W3dmResolveMaterials(Mesh* dst, const W3dMeshInfo& info, Mesh* src) {
    for (size_t i = 0; i < dst->materialsGroup.size() && i < info.materials.size(); i++) {
        if (info.materials[i].empty()) continue;
        for (size_t j = 0; j < src->materialsGroup.size(); j++)
            if (src->materialsGroup[j].material && src->materialsGroup[j].material->name == info.materials[i]) {
                dst->materialsGroup[i].material = src->materialsGroup[j].material;
                break;
            }
    }
}

bool ScriptMeshFormatCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "w3dm") {
        extern void RestartScene();
        bool ok = true;

        // =====================================================================
        //  T1.1 - FLOAT ROUND-TRIP BIT A BIT
        //  Es el test mas importante del formato entero: la clave de sharpEdges
        //  y seamEdges son los BYTES CRUDOS de la posicion (Mesh::SharpEdgeKey),
        //  asi que un escritor de floats descuidado ("%.6g") no da error: al
        //  reabrir las costuras simplemente NO ESTAN.
        // =====================================================================
        {
            int failed = 0, maxDigits = 0;
            double sumDigits = 0.0;
            unsigned int seed = 123456789u;
            const int N = 100000;
            for (int i = 0; i < N; i++) {
                seed = seed * 1664525u + 1013904223u;
                union { unsigned int u; float f; } c;
                c.u = seed;
                float v = c.f;
                if (v != v) continue;                       // NaN: se sanea a proposito
                if (v > 3.4028235e38f || v < -3.4028235e38f) continue; // inf: idem
                std::string s; W3dWriteFloat(s, v);
                float r = W3dTextToFloat(s.c_str(), s.size());
                union { unsigned int u; float f; } a, b;
                a.f = v; b.f = r;
                if (a.u != b.u) { if (failed < 3) printf("      [w3dm] float NO vuelve: %.9g -> '%s' -> %.9g\n", (double)v, s.c_str(), (double)r); failed++; }
                if ((int)s.size() > maxDigits) maxDigits = (int)s.size();
                sumDigits += (double)s.size();
            }
            // los casos que rompen a mano: cero negativo, denormal minimo, 1/3, 2/3, potencias
            const float esp[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1.0f/3.0f, 2.0f/3.0f,
                                  1.4012984643e-45f, 1.1754944e-38f, 3.4028235e38f, -3.4028235e38f,
                                  16777216.0f, 16777217.0f, 1e-7f, 123456.789f };
            for (int i = 0; i < 15; i++) {
                std::string s; W3dWriteFloat(s, esp[i]);
                float r = W3dTextToFloat(s.c_str(), s.size());
                union { unsigned int u; float f; } a, b; a.f = esp[i]; b.f = r;
                if (a.u != b.u) { printf("      [w3dm] especial NO vuelve: %.9g -> '%s'\n", (double)esp[i], s.c_str()); failed++; }
            }
            // el cero negativo TIENE que escribirse "-0": sus bytes no son los de +0
            std::string sneg; W3dWriteFloat(sneg, -0.0f);
            std::string spos; W3dWriteFloat(spos, 0.0f);
            printf("      [w3dm] T1.1 float round-trip: %d fallos en %d al azar + 15 especiales | -0.0 -> '%s' (+0.0 -> '%s') | largo medio %.2f max %d\n",
                   failed, N, sneg.c_str(), spos.c_str(), sumDigits / (double)N, maxDigits);
            if (failed != 0) ok = false;
            if (sneg != "-0" || spos != "0") { printf("      [w3dm] T1.1 FALLA: el cero negativo no se conserva\n"); ok = false; }
        }

        // =====================================================================
        //  T1.2 - UNA MALLA CON TODO ADENTRO, IDA Y VUELTA EXACTA
        // =====================================================================
        Mesh* m = W3dmMeshWithAll();

        // ---------- ESCRIBIR ----------
        std::string txt1;
        if (!W3dMeshWrite(m, txt1, 0)) { err = "w3dm: no pude escribir el .w3dm"; return false; }
        {
            std::string path = W3dDebugFile("w3dm") + "_cubo.w3dm";
            FILE* fp = fopen(path.c_str(), "wb");
            if (fp) { fwrite(txt1.data(), 1, txt1.size(), fp); fclose(fp); }
            int lines = 0; for (size_t i = 0; i < txt1.size(); i++) if (txt1[i] == '\n') lines++;
            printf("      [w3dm] escrito: %d bytes / %d lineas -> %s\n", (int)txt1.size(), lines, path.c_str());
        }

        // ---------- LEER SOBRE UNA MALLA NUEVA ----------
        Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        r->name = "Otra";
        W3dMeshInfo info;
        if (!W3dMeshRead(txt1.data(), txt1.size(), r, &info)) { err = "w3dm: no pude leer el .w3dm que acabo de escribir"; return false; }
        for (size_t i = 0; i < info.notices.size(); i++) printf("      [w3dm] aviso al leer: %s\n", info.notices[i].c_str());
        if (!info.notices.empty()) { printf("      [w3dm] T1.2 FALLA: leer lo recien escrito no puede dar avisos\n"); ok = false; }
        {
            // el vinculo malla -> material viaja POR NOMBRE en PARTMAT
            std::string wait = (m->materialsGroup[0].material ? m->materialsGroup[0].material->name : std::string());
            std::string came = info.materials.empty() ? std::string() : info.materials[0];
            printf("      [w3dm] T1.2 material del mesh part 0 por NOMBRE: '%s' -> '%s'\n", wait.c_str(), came.c_str());
            if (wait != came) ok = false;
        }
        W3dmResolveMaterials(r, info, m);

        // ---------- COMPARAR CAMPO POR CAMPO ----------
        {
            int bad = 0;
            #define W3DM_CHK(cond, txt) do { if (!(cond)) { printf("      [w3dm] PERDIDO: %s\n", txt); bad++; } } while (0)
            W3DM_CHK(r->name == m->name, "el nombre de la malla");
            W3DM_CHK(r->vertexSize == m->vertexSize, "la cantidad de vertices de render");
            bool posOk = (r->vertexSize == m->vertexSize);
            if (posOk) for (int i = 0; i < m->vertexSize*3 && posOk; i++) if (r->vertex[i] != m->vertex[i]) posOk = false;
            W3DM_CHK(posOk, "las POSICIONES bit a bit");
            bool norOk = (r->vertexSize == m->vertexSize);
            if (norOk) for (int i = 0; i < m->vertexSize*3 && norOk; i++) if (r->normals[i] != m->normals[i]) norOk = false;
            W3DM_CHK(norOk, "las normales de render");
            bool uvOk = (r->vertexSize == m->vertexSize);
            if (uvOk) for (int i = 0; i < m->vertexSize*2 && uvOk; i++) if (r->uv[i] != m->uv[i]) uvOk = false;
            W3DM_CHK(uvOk, "el uv de render");
            bool colOk = (r->vertexSize == m->vertexSize);
            if (colOk) for (int i = 0; i < m->vertexSize*4 && colOk; i++) if (r->vertexColor[i] != m->vertexColor[i]) colOk = false;
            W3DM_CHK(colOk, "el color de render");
            // caras: quads, ngons, mesh part por cara y smooth por cara
            W3DM_CHK(r->faces3d.size() == m->faces3d.size(), "la cantidad de caras");
            int quads = 0, tris = 0, ngons = 0;
            bool facesOk = (r->faces3d.size() == m->faces3d.size());
            if (facesOk) for (size_t f = 0; f < m->faces3d.size(); f++) {
                if (r->faces3d[f].idx != m->faces3d[f].idx) { facesOk = false; break; }
                if (r->faces3d[f].mat != m->faces3d[f].mat) { facesOk = false; break; }
                if (r->faces3d[f].smooth != m->faces3d[f].smooth) { facesOk = false; break; }
                size_t L = r->faces3d[f].idx.size();
                if (L == 3) tris++; else if (L == 4) quads++; else if (L > 4) ngons++;
            }
            W3DM_CHK(facesOk, "los QUADS/NGONS, el mesh part por cara o el smooth por cara");
            W3DM_CHK(r->meshSmooth == m->meshSmooth, "el smooth GLOBAL");
            W3DM_CHK(r->cornerNormal == m->cornerNormal, "las NORMALES POR CORNER");
            W3DM_CHK(r->uvMaps.size() == m->uvMaps.size(), "las capas UV extra");
            bool layerUvOk = (r->uvMaps.size() == m->uvMaps.size());
            if (layerUvOk) for (size_t l = 0; l < m->uvMaps.size(); l++)
                if (r->uvMaps[l]->name != m->uvMaps[l]->name || r->uvMaps[l]->uv != m->uvMaps[l]->uv) { layerUvOk = false; break; }
            W3DM_CHK(layerUvOk, "el contenido/nombre de alguna capa UV");
            W3DM_CHK(r->uvActiveMap == m->uvActiveMap, "la capa UV activa");
            W3DM_CHK(r->colorLayers.size() == m->colorLayers.size(), "las CAPAS DE COLOR");
            bool layerColOk = (r->colorLayers.size() == m->colorLayers.size());
            if (layerColOk) for (size_t l = 0; l < m->colorLayers.size(); l++)
                if (r->colorLayers[l]->name != m->colorLayers[l]->name ||
                    r->colorLayers[l]->perVertex != m->colorLayers[l]->perVertex ||
                    r->colorLayers[l]->color != m->colorLayers[l]->color) { layerColOk = false; break; }
            W3DM_CHK(layerColOk, "los COLORES POR VERTICE (contenido/nombre/flag porVertice)");
            W3DM_CHK(r->activeColor == m->activeColor, "la capa de color activa");
            W3DM_CHK(r->sharpEdges == m->sharpEdges, "los BORDES MARCADOS (sharp)");
            W3DM_CHK(r->seamEdges == m->seamEdges, "las COSTURAS UV (seam)");
            W3DM_CHK(r->looseEdges == m->looseEdges, "las ARISTAS SUELTAS");
            W3DM_CHK(r->looseVerts == m->looseVerts, "los VERTICES SUELTOS");
            W3DM_CHK(r->materialsGroup.size() == m->materialsGroup.size(), "la cantidad de mesh parts");
            bool partOk = (r->materialsGroup.size() == m->materialsGroup.size());
            if (partOk) for (size_t i = 0; i < m->materialsGroup.size(); i++)
                if (r->materialsGroup[i].name != m->materialsGroup[i].name) { partOk = false; break; }
            W3DM_CHK(partOk, "los NOMBRES DE MESH PART");
            W3DM_CHK(r->vertexGroups.size() == m->vertexGroups.size(), "la cantidad de vertex groups");
            bool vgOk = (r->vertexGroups.size() == m->vertexGroups.size());
            if (vgOk) for (size_t g = 0; g < m->vertexGroups.size(); g++)
                if (r->vertexGroups[g]->name != m->vertexGroups[g]->name ||
                    r->vertexGroups[g]->verts  != m->vertexGroups[g]->verts ||
                    r->vertexGroups[g]->weights  != m->vertexGroups[g]->weights) { vgOk = false; break; }
            W3DM_CHK(vgOk, "los VERTEX GROUPS (indices o pesos)");
            W3DM_CHK(r->uvGroups.size() == m->uvGroups.size(), "la cantidad de UV groups");
            bool ugOk = (r->uvGroups.size() == m->uvGroups.size());
            if (ugOk) for (size_t g = 0; g < m->uvGroups.size(); g++)
                if (r->uvGroups[g]->name != m->uvGroups[g]->name ||
                    r->uvGroups[g]->verts  != m->uvGroups[g]->verts ||
                    r->uvGroups[g]->weights  != m->uvGroups[g]->weights) { ugOk = false; break; }
            W3DM_CHK(ugOk, "los UV GROUPS (el binding del armature 2D)");
            W3DM_CHK(r->uv2dRest == m->uv2dRest, "el uv2dRest (base del skinning 2D)");
            W3DM_CHK(r->meshType == m->meshType && r->meshSize == m->meshSize && r->meshSize2 == m->meshSize2 &&
                     r->meshDepth == m->meshDepth && r->meshVerts == m->meshVerts && r->meshVerts2 == m->meshVerts2,
                     "los parametros de la PRIMITIVA (el panel redo)");
            #undef W3DM_CHK
            printf("      [w3dm] T1.2 malla con todo: verts=%d caras=%d (tri=%d quad=%d ngon=%d) capasUV=%d capasCol=%d sharp=%d seam=%d loose=%d/%d parts=%d vg=%d uvg=%d | %d cosas perdidas\n",
                   r->vertexSize, (int)r->faces3d.size(), tris, quads, ngons,
                   (int)r->uvMaps.size(), (int)r->colorLayers.size(),
                   (int)r->sharpEdges.size(), (int)r->seamEdges.size(),
                   (int)(r->looseEdges.size()/2), (int)r->looseVerts.size(),
                   (int)r->materialsGroup.size(), (int)r->vertexGroups.size(), (int)r->uvGroups.size(), bad);
            if (bad != 0) ok = false;
            if (quads < 6 || ngons < 1 || tris < 1) { printf("      [w3dm] T1.2 FALLA: se esperaban 6 quads + 1 ngon + 1 triangulo NATIVOS\n"); ok = false; }
        }

        // =====================================================================
        //  T1.3 - ROUND-TRIP BYTE A BYTE
        // =====================================================================
        {
            std::string txt2;
            W3dMeshWrite(r, txt2, 0);
            bool equal = (txt1 == txt2);
            printf("      [w3dm] T1.3 round-trip byte a byte: %s (%d vs %d bytes)\n",
                   equal ? "IDENTICOS" : "DIFIEREN", (int)txt1.size(), (int)txt2.size());
            if (!equal) {
                size_t i = 0; while (i < txt1.size() && i < txt2.size() && txt1[i] == txt2[i]) i++;
                size_t d = (i > 60) ? i - 60 : 0;
                printf("      [w3dm] 1: ...%s...\n      [w3dm] 2: ...%s...\n",
                       txt1.substr(d, 120).c_str(), txt2.substr(d, 120).c_str());
                ok = false;
            }
        }

        // =====================================================================
        //  T1.7 - COSTURAS Y BORDES MARCADOS BYTE A BYTE
        //  (separado del T1.2 a proposito: es el que atrapa una regresion en el
        //   escritor de floats seis meses despues, cuando alguien lo "simplifique")
        // =====================================================================
        {
            bool sOk = (r->sharpEdges == m->sharpEdges) && (r->seamEdges == m->seamEdges);
            // ademas: las claves tienen que ser CONSTRUIBLES desde la geometria releida
            int matches = 0;
            for (std::set<std::string>::const_iterator it = r->seamEdges.begin(); it != r->seamEdges.end(); ++it)
                if (it->size() == 24) matches++;
            printf("      [w3dm] T1.7 sharp/seam: sets %s (%d sharp, %d seam, %d claves de 24 bytes)\n",
                   sOk ? "IDENTICOS" : "DIFIEREN", (int)r->sharpEdges.size(), (int)r->seamEdges.size(), matches);
            if (!sOk || (int)r->seamEdges.size() != matches) ok = false;
        }

        // =====================================================================
        //  T1.4 - UN BLOQUE DE UNA VERSION FUTURA SOBREVIVE EL ROUND-TRIP
        //  Es EL test del requisito "retrocompatible en los dos sentidos":
        //  guardar con un editor viejo NO puede destruir datos del nuevo.
        // =====================================================================
        std::string withFuture;
        {
            withFuture = txt1;
            withFuture += "\n# bloques de una version mas nueva de Whisk3D\n";
            withFuture += "X.PC2.PLIEGUE 2 face peso=alto\n 0 0.25\n 1 0.75\nEND\n";
            withFuture += "X.PC2.NOTA 1 global\n hecho en 2029\nEND\n";

            Mesh* q = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo i2;
            if (!W3dMeshRead(withFuture.data(), withFuture.size(), q, &i2)) { err = "w3dm: no pude leer el .w3dm con bloques futuros"; return false; }
            W3dmResolveMaterials(q, i2, m);
            std::string turn;
            std::vector<std::string> av;
            W3dMeshWrite(q, turn, &av);
            bool equal = (withFuture == turn);
            printf("      [w3dm] T1.4 bloque desconocido: preservados=%d (dominios %s/%s) round-trip=%s\n",
                   (int)q->w3dmForeign.blocks.size(),
                   q->w3dmForeign.blocks.size() > 0 ? (q->w3dmForeign.blocks[0].domain == 2 ? "face" : "?") : "-",
                   q->w3dmForeign.blocks.size() > 1 ? (q->w3dmForeign.blocks[1].domain == 4 ? "global" : "?") : "-",
                   equal ? "IDENTICO" : "DIFIERE");
            if ((int)q->w3dmForeign.blocks.size() != 2 || !equal || !av.empty()) {
                if (!equal) {
                    size_t i = 0; while (i < withFuture.size() && i < turn.size() && withFuture[i] == turn[i]) i++;
                    size_t d = (i > 60) ? i - 60 : 0;
                    printf("      [w3dm] esperado: ...%s...\n      [w3dm] salio   : ...%s...\n",
                           withFuture.substr(d, 120).c_str(), turn.substr(d, 120).c_str());
                }
                ok = false;
            }

            // =================================================================
            //  T1.5 - EL GEMELO NEGATIVO: si cambia la topologia, el bloque
            //  indexado se DESCARTA Y SE AVISA. Es el test que casi nunca se
            //  escribe: re-escribir indices corridos seria PEOR que perderlos.
            // =================================================================
            q->faces3d.pop_back();   // cambia la cantidad de CARAS (y de aristas)
            std::string after;
            std::vector<std::string> av2;
            W3dMeshWrite(q, after, &av2);
            bool stillFace   = (after.find("X.PC2.PLIEGUE") != std::string::npos);
            bool stillGlobal = (after.find("X.PC2.NOTA")    != std::string::npos);
            // Sacar una cara deja TODAS las capas por-esquina de otro tamano: eso
            // tambien es una perdida y tambien se avisa (antes las capas se salteaban
            // en silencio). O sea: 1 aviso del bloque ajeno + 4 capas + las 2 activas.
            int avFold = 0, avLayers = 0, avActive = 0;
            for (size_t i = 0; i < av2.size(); i++) {
                if (av2[i].find("X.PC2.PLIEGUE") != std::string::npos) avFold++;
                else if (av2[i].find("ACTIVA") != std::string::npos)   avActive++;
                else if (av2[i].find("no pude guardar la capa") != std::string::npos) avLayers++;
            }
            printf("      [w3dm] T1.5 tras cambiar la topologia: bloque 'cara'=%s bloque 'global'=%s avisos=%d (ajeno=%d capas=%d activas=%d)\n",
                   stillFace ? "SE REESCRIBIO (MAL)" : "discarded", stillGlobal ? "kept" : "PERDIDO (MAL)",
                   (int)av2.size(), avFold, avLayers, avActive);
            for (size_t i = 0; i < av2.size(); i++) printf("      [w3dm]   -> %s\n", av2[i].c_str());
            if (stillFace || !stillGlobal || av2.size() != 7 ||
                avFold != 1 || avLayers != 4 || avActive != 2) ok = false;
        }

        // =====================================================================
        //  T1.6 - ARCHIVOS CORRUPTOS / TRUNCADOS / ADVERSARIALES
        //  El OOM de 13 GB no puede volver a pasar: NINGUNA cantidad leida del
        //  archivo se usa para reservar sin acotarla contra el tamano REAL del
        //  archivo. Y ningun caso puede colgar.
        // =====================================================================
        {
            struct Case { const char* name; std::string txt; };
            std::vector<Case> cases;
            Case c;
            c.name = "cantidad ABSURDA (V 2000000000)";
            c.txt = "W3DMESH 1\nV 2000000000 point\n 0 0 0\nEND\n"; cases.push_back(c);
            c.name = "cantidad NEGATIVA";
            c.txt = "W3DMESH 1\nV -5 point\n 0 0 0\nEND\nF -3 face\n 3 0 0 0\nEND\n"; cases.push_back(c);
            c.name = "indice de punto FUERA DE RANGO";
            c.txt = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF 1 face\n 3 0 1 99999\nEND\n"; cases.push_back(c);
            c.name = "cara con MENOS indices que lados";
            c.txt = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF 1 face\n 5 0 1 2\nEND\n"; cases.push_back(c);
            c.name = "lados NEGATIVOS";
            c.txt = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF 1 face\n -7 0 1 2\nEND\n"; cases.push_back(c);
            c.name = "bloque SIN END (truncado)";
            c.txt = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n"; cases.push_back(c);
            c.name = "bloque DESCONOCIDO sin END";
            c.txt = "W3DMESH 1\nX.RARO 9999999 corner\n 1 2 3\n"; cases.push_back(c);
            c.name = "truncado A LA MITAD del .w3dm bueno";
            c.txt = txt1.substr(0, txt1.size() / 2); cases.push_back(c);
            c.name = "cabecera de bloque MAL FORMADA";
            c.txt = "W3DMESH 1\nV punto\n 0 0 0\nEND\nF 1 loquesea\n 3 0 0 0\nEND\n"; cases.push_back(c);
            c.name = "dominio DESCONOCIDO en bloque desconocido";
            c.txt = "W3DMESH 1\nX.FUTURO 2 hiperplano\n 1\n 2\nEND\n"; cases.push_back(c);
            c.name = "version del LEXICO mas nueva";
            c.txt = "W3DMESH 99\nV 1 point\n 0 0 0\nEND\n"; cases.push_back(c);
            c.name = "no es un .w3dm";
            c.txt = "hola que tal\n"; cases.push_back(c);
            c.name = "vacio";
            c.txt = ""; cases.push_back(c);
            c.name = "UVG con esquina fuera de rango";
            c.txt = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF 1 face\n 3 0 1 2\nEND\nUVG 2 corner name=X\n 999 1\n 0 0.5\nEND\n"; cases.push_back(c);
            c.name = "RVMAP mentiroso";
            c.txt = "W3DMESH 1\nrverts 3\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF 1 face\n 3 0 1 2\nEND\nRVMAP 3 corner rverts=3\n 7 8 9\nEND\n"; cases.push_back(c);
            c.name = "PARTMAT / FPART / FSHADE fuera de rango";
            c.txt = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF 1 face\n 3 0 1 2\nEND\nFPART 1 face\n 77 5\nEND\nFSHADE 1 face\n 88 1\nEND\nPARTS 1 global\n A\nEND\nPARTMAT 1 global\n 44 Mat\nEND\n"; cases.push_back(c);
            c.name = "aristas sueltas fuera de rango";
            c.txt = "W3DMESH 1\nV 2 point\n 0 0 0\n 1 0 0\nEND\nEDGE 2 edge\n 0 99\n -3 1\nEND\nPOINT 2 point\n 55\n -1\nEND\nSHARP 1 edge\n 0 77\nEND\n"; cases.push_back(c);

            int attached = 0, crashes = 0;
            double worstPer = 0.0;
            for (size_t i = 0; i < cases.size(); i++) {
                Mesh* z = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                W3dMeshInfo zi;
                std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
                bool opened = W3dMeshRead(cases[i].txt.empty() ? "" : cases[i].txt.data(), cases[i].txt.size(), z, &zi);
                double seg  = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                if (seg > worstPer) worstPer = seg;
                if (seg > 1.0) attached++;
                printf("      [w3dm] T1.6 %-42s -> abre=%s verts=%d caras=%d avisos=%d %.3fs\n",
                       cases[i].name, opened ? "si" : "no", z->vertexSize, (int)z->faces3d.size(),
                       (int)zi.notices.size(), seg);
                // los dos ultimos casos "malos" tienen que dejar la malla USABLE, no rota
                for (size_t f = 0; f < z->faces3d.size(); f++)
                    for (size_t k = 0; k < z->faces3d[f].idx.size(); k++)
                        if (z->faces3d[f].idx[k] < 0 || z->faces3d[f].idx[k] >= z->vertexSize) crashes++;
                for (size_t k = 0; k < z->looseEdges.size(); k++)
                    if (z->looseEdges[k] < 0 || z->looseEdges[k] >= z->vertexSize) crashes++;
                for (size_t k = 0; k < z->looseVerts.size(); k++)
                    if (z->looseVerts[k] < 0 || z->looseVerts[k] >= z->vertexSize) crashes++;
                for (size_t f = 0; f < z->faces3d.size(); f++)
                    if (z->faces3d[f].mat < 0 || z->faces3d[f].mat >= (int)z->materialsGroup.size()) crashes++;
            }
            printf("      [w3dm] T1.6 %d archivos adversariales: %d se colgaron (>1s), %d dejaron indices FUERA DE RANGO, peor tiempo %.3fs\n",
                   (int)cases.size(), attached, crashes, worstPer);
            if (attached != 0 || crashes != 0) ok = false;
        }

        // =====================================================================
        //  T1.8 - VERTEX ANIMS: RVMAP ancla los indices de RENDER
        //  (hoy los keyframes hay que remapearlos ADIVINANDO por cercania de
        //   posicion, porque el GLB re-splitea los vertices)
        // =====================================================================
        {
            RestartScene();
            Mesh* a = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            a->name = "W3dmAnim";
            a->GenerateRender();
            VertexAnimation* va = new VertexAnimation();
            va->name = "Test";
            a->animations.push_back(va);
            std::string t;
            W3dMeshWrite(a, t, 0);
            bool hasRvmap  = (t.find("\nRVMAP ") != std::string::npos);
            bool hasRverts = (t.find("\nrverts ") != std::string::npos);
            Mesh* b = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo bi;
            W3dMeshRead(t.data(), t.size(), b, &bi);
            bool same = (b->vertexSize == a->vertexSize) && (b->faces3d.size() == a->faces3d.size());
            if (same) for (size_t f = 0; f < a->faces3d.size(); f++) if (b->faces3d[f].idx != a->faces3d[f].idx) { same = false; break; }
            printf("      [w3dm] T1.8 vertex anim: RVMAP=%s rverts=%s | render reconstruido igual=%s (%d verts, declarado %d, real %d)\n",
                   hasRvmap ? "si" : "NO", hasRverts ? "si" : "NO", same ? "si" : "NO",
                   b->vertexSize, bi.rverts, bi.realRverts);
            if (!hasRvmap || !hasRverts || !same || bi.rverts != bi.realRverts) ok = false;

            // y sin vertex anims el archivo queda LIMPIO (RVMAP es cache, no requisito)
            a->animations.clear(); delete va;
            std::string t2; W3dMeshWrite(a, t2, 0);
            bool clean = (t2.find("RVMAP") == std::string::npos);
            Mesh* c2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo ci;
            W3dMeshRead(t2.data(), t2.size(), c2, &ci);
            bool equal2 = (c2->vertexSize == a->vertexSize);
            if (equal2) for (int i = 0; i < a->vertexSize*3; i++) if (c2->vertex[i] != a->vertex[i]) { equal2 = false; break; }
            if (equal2) for (size_t f = 0; f < a->faces3d.size(); f++) if (c2->faces3d[f].idx != a->faces3d[f].idx) { equal2 = false; break; }
            printf("      [w3dm] T1.8 sin anim: archivo sin RVMAP=%s | el merge reproduce el render BIT A BIT=%s (%d verts)\n",
                   clean ? "si" : "NO", equal2 ? "si" : "NO", c2->vertexSize);
            if (!clean || !equal2) ok = false;
        }

        // =====================================================================
        //  T1.9 - CORPUS DE ORO + REGISTRO DE BLOQUES
        //  Sin corpus, "prometemos retrocompatibilidad" es una intencion; con
        //  corpus es un test que se pone ROJO. Y el registro (formato/bloques.tsv)
        //  deja de depender de la disciplina: si aparece en el corpus un nombre de
        //  bloque OFICIAL (sin punto) que no esta registrado, este test falla.
        // =====================================================================
        {
            // las mismas bases que W3dCorpusFile: desde Whisk3D/, platform/linux/build/ o
            // tools/pruebas/ (donde corre la suite y el resto de los tests de formato)
            std::string base;
            { std::string cube = W3dCorpusFile("cubo_v1.w3dm");
              if (!cube.empty()) base = cube.substr(0, cube.size() - std::string("/cubo_v1.w3dm").size()); }
            if (base.empty()) {
                if (!W3dSkipNoCorpus("w3dm", "T1.9 (corpus de oro + registro de bloques)")) {
                    printf("      [w3dm] T1.9 FALLA: no encuentro formato/corpus/cubo_v1.w3dm (corre el test desde Whisk3D o tools/pruebas)\n");
                    ok = false;
                }
            }
            else {
                // el registro, para cruzar los nombres
                std::set<std::string> registry;
                { std::vector<unsigned char> b;
                  if (w3dFileSystem::ReadFileBytes(base + "/../bloques.tsv", b) && !b.empty()) {
                      std::string t((const char*)&b[0], b.size());
                      size_t i = 0;
                      while (i < t.size()) {
                          size_t j = t.find('\n', i); if (j == std::string::npos) j = t.size();
                          std::string ln = t.substr(i, j - i);
                          if (!ln.empty() && ln[0] != '#') { size_t tb = ln.find('\t'); if (tb != std::string::npos) registry.insert(ln.substr(0, tb)); }
                          i = j + 1;
                      }
                  } }
                if (registry.size() < 5) { printf("      [w3dm] T1.9 FALLA: no pude leer formato/bloques.tsv\n"); ok = false; }

                const char* files[2] = { "cubo_v1.w3dm", "futuro_v1.w3dm" };
                for (int k = 0; k < 2; k++) {
                    std::string path = base + "/" + files[k];
                    std::vector<unsigned char> b;
                    if (!w3dFileSystem::ReadFileBytes(path, b) || b.empty()) { printf("      [w3dm] T1.9 FALLA: no pude leer %s\n", path.c_str()); ok = false; continue; }
                    std::string orig((const char*)&b[0], b.size());
                    Mesh* z = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
                    W3dMeshInfo zi;
                    bool opened = W3dMeshRead(orig.data(), orig.size(), z, &zi);
                    std::string turn;
                    std::vector<std::string> av;
                    if (opened) W3dMeshWrite(z, turn, &av);
                    bool equal = opened && (orig == turn);
                    // cruce con el registro: todo bloque OFICIAL (sin punto) tiene que estar
                    int noRegister = 0;
                    { size_t i = 0;
                      while (i < orig.size()) {
                          size_t j = orig.find('\n', i); if (j == std::string::npos) j = orig.size();
                          if (j > i && orig[i] >= 'A' && orig[i] <= 'Z') {
                              size_t e = i; while (e < j && orig[e] != ' ') e++;
                              std::string nb = orig.substr(i, e - i);
                              if (nb != "END" && nb != "W3DMESH" && nb.find(46) == std::string::npos && registry.find(nb) == registry.end()) {
                                  printf("      [w3dm] T1.9 el bloque '%s' NO esta en formato/bloques.tsv\n", nb.c_str());
                                  noRegister++;
                              }
                          }
                          i = j + 1;
                      } }
                    printf("      [w3dm] T1.9 corpus %-16s -> abre=%s round-trip=%s avisos=%d ajenos=%d bloques sin registrar=%d\n",
                           files[k], opened ? "si" : "NO", equal ? "IDENTICO" : "DIFIERE",
                           (int)zi.notices.size(), (int)z->w3dmForeign.blocks.size(), noRegister);
                    for (size_t i = 0; i < zi.notices.size(); i++) printf("      [w3dm]   -> %s\n", zi.notices[i].c_str());
                    if (!equal || noRegister != 0 || !zi.notices.empty() || !av.empty()) ok = false;
                }
            }
        }

        if (!ok) { err = "w3dm: el formato de geometria NO cumple (ver arriba)"; return false; }
        printf("      [w3dm] OK (el .w3dm guarda y devuelve EXACTO todo lo que hoy se pierde, preserva lo desconocido y falla limpio)\n");
        return true;
    }

    // ---- lost [prefijo] : LOS 8 CAMINOS DE PERDIDA SILENCIOSA del .w3dm y del
    //      contenedor. No es un test de "anda o no anda": cada seccion es el REPRO
    //      concreto, y cada una VUELVE A ROJO si se le saca su arreglo (comprobado
    //      saboteando el codigo, compilando y corriendo, uno por uno).
    //
    //        F1  un .w3dm sin bloque F VACIABA la malla y devolvia true sin avisos
    //        F2  un espacio invisible despues de un END se tragaba el resto del archivo
    //        F3  los NOMBRES se recortaban (y un \n partia el archivo en dos)
    //        F4  geometria SUELTA coincidente se soldaba sola
    //        F5  una capa UV/COL descartada corria el indice de la capa ACTIVA
    //        F6  un peso de vertex group se perdia por control-points coincidentes
    //        F7  la lista de avisos no tenia techo (200.001 avisos por un archivo roto)
    //        F8  el dedup del contenedor confiaba en CRC32 sin comparar los bytes
    if (cmd == "lost") {
        extern void RestartScene();
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("lost");
        bool ok = true;

        // =====================================================================
        //  F1 - EL ARCHIVO CORTADO JUSTO EN UN END NO PUEDE VACIAR LA MALLA
        //  Repro: se copia un .w3d a medias (o se llena el disco) y el .w3dm
        //  queda con su bloque V entero y sin F. Ningun bloque queda ABIERTO, asi
        //  que 'truncado' no se prendia: la lectura "salia bien" con 0 vertices.
        // =====================================================================
        {
            const std::string cut = "W3DMESH 1\nname Cortada\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\n";
            RestartScene(); PlayAnimation = false;
            Mesh* z = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            z->GenerateRender();
            const int vPrev = z->vertexSize, fPrev = (int)z->faces3d.size();
            W3dMeshInfo zi;
            bool opened = W3dMeshRead(cut.data(), cut.size(), z, &zi);
            bool intact = (z->vertexSize == vPrev && (int)z->faces3d.size() == fPrev);
            printf("      [perdida] F1 .w3dm sin bloque F: abre=%s | la malla que ya estaba quedo %s (%d verts, %d caras) | avisos=%d truncado=%s\n",
                   opened ? "si <-- MAL" : "no", intact ? "INTACTA" : "VACIADA <-- MAL",
                   z->vertexSize, (int)z->faces3d.size(), (int)zi.notices.size(), zi.truncated ? "si" : "NO");
            for (size_t i = 0; i < zi.notices.size(); i++) printf("      [perdida]   -> %s\n", zi.notices[i].c_str());
            if (opened || !intact || zi.notices.empty() || !zi.truncated) ok = false;
            // el gemelo POSITIVO: una malla legitimamente vacia SI se abre (escribe
            // sus bloques "V 0 point" y "F 0 face"), o sea que el chequeo no miente
            const std::string empty = "W3DMESH 1\nname Vacia\nV 0 point\nEND\nF 0 face\nEND\n";
            Mesh* z2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo zi2;
            bool opened2 = W3dMeshRead(empty.data(), empty.size(), z2, &zi2);
            printf("      [perdida] F1 gemelo positivo (malla vacia de verdad): abre=%s avisos=%d\n",
                   opened2 ? "si" : "NO <-- MAL", (int)zi2.notices.size());
            if (!opened2 || !zi2.notices.empty()) ok = false;
        }

        // =====================================================================
        //  F2 - "END " CON UN ESPACIO INVISIBLE
        //  Repro del que edita el .w3dm a mano (o del editor de texto que recorta
        //  al guardar): el bloque desconocido no cerraba nunca y se tragaba el
        //  bloque V adentro suyo. La malla volvia sin un solo vertice.
        // =====================================================================
        {
            std::string t = "W3DMESH 1\n"
                            "X.PC9.NOTA 1 global\n hola\nEND \n"     // <-- END con un espacio atras
                            "V 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\n"
                            "F 1 face\n 3 0 1 2\nEND\n";
            Mesh* z = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo zi;
            bool opened = W3dMeshRead(t.data(), t.size(), z, &zi);
            bool foreignClean = (z->w3dmForeign.blocks.size() == 1) &&
                               (z->w3dmForeign.blocks[0].text.find("V 3 point") == std::string::npos);
            printf("      [perdida] F2 'END ' con espacio: abre=%s verts=%d caras=%d ajenos=%d (sin tragarse el V=%s)\n",
                   opened ? "si" : "NO", z->vertexSize, (int)z->faces3d.size(),
                   (int)z->w3dmForeign.blocks.size(), foreignClean ? "si" : "NO <-- MAL");
            if (!opened || z->vertexSize != 3 || z->faces3d.size() != 1 || !foreignClean) ok = false;
            // ...y en cualquier caja: "end" tambien cierra
            std::string t2 = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nend\nF 1 face\n 3 0 1 2\nEND\n";
            Mesh* z2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo zi2;
            bool opened2 = W3dMeshRead(t2.data(), t2.size(), z2, &zi2);
            printf("      [perdida] F2 'end' en minuscula: abre=%s verts=%d faces=%d\n",
                   opened2 ? "si" : "NO", z2->vertexSize, (int)z2->faces3d.size());
            if (!opened2 || z2->vertexSize != 3 || z2->faces3d.size() != 1) ok = false;
        }

        // =====================================================================
        //  F3 - LOS NOMBRES SON VINCULOS: VUELVEN EXACTOS O SE ROMPE EL BINDING
        //  Repro: un UV group llamado "Hueso " (con el espacio que quedo de un
        //  copiar/pegar). El project.json guarda "Hueso " y el .w3dm devolvia
        //  "Hueso": el hueso 2D dejaba de encontrar su grupo AL GUARDAR.
        // =====================================================================
        {
            Mesh* m = W3dmMeshWithAll();
            m->name = "Cubo Raro ";
            m->uvMaps[0]->name      = " UVMap ";
            m->colorLayers[0]->name = "Col ";
            m->vertexGroups[0]->name = "Hueso ";
            m->uvGroups[0]->name     = " Hueso ";
            if (m->materialsGroup.size() > 1) m->materialsGroup[1].name = " Tapa ";
            std::string txt; std::vector<std::string> av;
            W3dMeshWrite(m, txt, &av);
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo ri;
            bool opened = W3dMeshRead(txt.data(), txt.size(), r, &ri);
            bool namesOk = opened && r->name == "Cubo Raro " &&
                             !r->uvMaps.empty()      && r->uvMaps[0]->name == " UVMap " &&
                             !r->colorLayers.empty() && r->colorLayers[0]->name == "Col " &&
                             !r->vertexGroups.empty()&& r->vertexGroups[0]->name == "Hueso " &&
                             !r->uvGroups.empty()    && r->uvGroups[0]->name == " Hueso " &&
                             r->materialsGroup.size() > 1 && r->materialsGroup[1].name == " Tapa ";
            printf("      [perdida] F3 nombres con blancos en los bordes: malla='%s' uv='%s' col='%s' vg='%s' uvg='%s' part='%s' -> %s\n",
                   r->name.c_str(),
                   r->uvMaps.empty() ? "-" : r->uvMaps[0]->name.c_str(),
                   r->colorLayers.empty() ? "-" : r->colorLayers[0]->name.c_str(),
                   r->vertexGroups.empty() ? "-" : r->vertexGroups[0]->name.c_str(),
                   r->uvGroups.empty() ? "-" : r->uvGroups[0]->name.c_str(),
                   r->materialsGroup.size() > 1 ? r->materialsGroup[1].name.c_str() : "-",
                   namesOk ? "EXACTOS" : "RECORTADOS <-- MAL");
            if (!namesOk || !av.empty()) ok = false;
            // round-trip byte a byte con esos nombres (el archivo tiene que ser estable).
            // El material del mesh part lo resuelve el que llama (el .w3dm lo nombra, no
            // lo guarda), asi que hay que reengancharlo antes de volver a escribir.
            W3dmResolveMaterials(r, ri, m);
            std::string txt2; W3dMeshWrite(r, txt2, 0);
            if (txt != txt2) { printf("      [perdida] F3 el round-trip con nombres raros DIFIERE (%d vs %d bytes) <-- MAL\n", (int)txt.size(), (int)txt2.size()); ok = false; }
            // ...y un nombre con SALTO DE LINEA no puede partir el archivo en dos
            const int facesPrev = (int)m->faces3d.size();
            m->name = "Cubo\nJa";
            std::string txt3; std::vector<std::string> av3;
            W3dMeshWrite(m, txt3, &av3);
            Mesh* r3 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo ri3;
            bool opened3 = W3dMeshRead(txt3.data(), txt3.size(), r3, &ri3);
            bool integer = opened3 && (int)r3->faces3d.size() == facesPrev && r3->name == "Cubo Ja";
            printf("      [perdida] F3 nombre con \\n: avisos del escritor=%d | el archivo sigue entero=%s (caras %d de %d, nombre '%s')\n",
                   (int)av3.size(), integer ? "si" : "NO <-- MAL",
                   (int)r3->faces3d.size(), facesPrev, r3->name.c_str());
            if (!integer || av3.size() != 1) ok = false;
        }

        // =====================================================================
        //  F4 - LA GEOMETRIA SUELTA NO SE SUELDA SOLA: agregar un vertice, Shift+D, Esc -> hay DOS vertices
        //  sueltos, uno encima del otro. Guardar y reabrir devolvia UNO. Idem dos
        //  aristas sueltas con los extremos en el mismo lugar.
        // =====================================================================
        {
            RestartScene(); PlayAnimation = false;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
            m->name = "Sueltos";
            m->GenerateRender();
            DeselectAll(); ActiveObj = NULL;
            const int old = m->vertexSize, newValue = old + 6;
            // EL ORDEN es el que deja GenerateRender: primero los extremos de las
            // aristas sueltas y despues los vertices sueltos (el lector lo reproduce).
            const float extra[18] = {
                 0.0f, 5.0f, 0.0f,   1.0f, 5.0f, 0.0f,   // arista suelta 1
                 0.0f, 5.0f, 0.0f,   1.0f, 5.0f, 0.0f,   // arista suelta 2: MISMOS extremos
                 5.0f, 0.0f, 0.0f,   5.0f, 0.0f, 0.0f    // dos VERTICES sueltos, misma posicion
            };
            {
                GLfloat* vp = new GLfloat[(size_t)newValue*3]; GLbyte*  vn = new GLbyte[(size_t)newValue*3];
                GLfloat* vu = new GLfloat[(size_t)newValue*2]; GLubyte* vc = new GLubyte[(size_t)newValue*4];
                for (int i = 0; i < old*3; i++) { vp[i] = m->vertex[i]; vn[i] = m->normals[i]; }
                for (int i = 0; i < old*2; i++) vu[i] = m->uv[i];
                for (int i = 0; i < old*4; i++) vc[i] = m->vertexColor[i];
                for (int k = 0; k < 6; k++) {
                    vp[(old+k)*3] = extra[k*3]; vp[(old+k)*3+1] = extra[k*3+1]; vp[(old+k)*3+2] = extra[k*3+2];
                    vn[(old+k)*3] = 0; vn[(old+k)*3+1] = 127; vn[(old+k)*3+2] = 0;
                    vu[(old+k)*2] = 0.0f; vu[(old+k)*2+1] = 0.0f;
                    for (int c = 0; c < 4; c++) vc[(old+k)*4+c] = 255;
                }
                delete[] m->vertex; delete[] m->normals; delete[] m->uv; delete[] m->vertexColor;
                m->vertex = vp; m->normals = vn; m->uv = vu; m->vertexColor = vc; m->vertexSize = newValue;
            }
            m->looseEdges.clear();
            m->looseEdges.push_back(old);   m->looseEdges.push_back(old+1);
            m->looseEdges.push_back(old+2); m->looseEdges.push_back(old+3);
            m->looseVerts.clear(); m->looseVerts.push_back(old+4); m->looseVerts.push_back(old+5);
            std::string txt; std::vector<std::string> av;
            W3dMeshWrite(m, txt, &av);
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo ri;
            bool opened = W3dMeshRead(txt.data(), txt.size(), r, &ri);
            bool vertsOk = opened && r->looseVerts.size() == 2 && r->looseVerts[0] != r->looseVerts[1];
            bool edgesOk = opened && r->looseEdges.size() == 4 &&
                             r->looseEdges[0] != r->looseEdges[2] && r->looseEdges[1] != r->looseEdges[3];
            // ...y siguen parados donde estaban
            bool posOk = vertsOk;
            for (size_t i = 0; posOk && i < r->looseVerts.size(); i++) {
                int v = r->looseVerts[i];
                if (v < 0 || v >= r->vertexSize) { posOk = false; break; }
                if (r->vertex[v*3] != 5.0f || r->vertex[v*3+1] != 0.0f || r->vertex[v*3+2] != 0.0f) posOk = false;
            }
            if (opened) W3dmResolveMaterials(r, ri, m);   // el material lo engancha el que llama
            std::string txt2; if (opened) W3dMeshWrite(r, txt2, 0);
            printf("      [perdida] F4 geometria suelta coincidente: verts sueltos=%d (esperados 2) aristas=%d (esperadas 2) posiciones=%s round-trip=%s avisos=%d\n",
                   (int)r->looseVerts.size(), (int)(r->looseEdges.size()/2),
                   posOk ? "OK" : "MAL", (txt == txt2) ? "IDENTICO" : "DIFIERE <-- MAL", (int)ri.notices.size());
            if (!vertsOk || !edgesOk || !posOk || txt != txt2 || !ri.notices.empty()) ok = false;
        }

        // =====================================================================
        //  F5 - UNA CAPA DESCARTADA NO PUEDE CORRER EL INDICE DE LA ACTIVA
        //  Repro: la capa 0 quedo de otro tamano (una edit-op que no la acarreo) y
        //  la activa es la 1. El escritor salteaba la 0 EN SILENCIO pero escribia
        //  "uvactiva 1", que en el archivo ya es OTRA capa: la malla volvia con el
        //  uv (y el color) de una capa que el usuario no eligio.
        // =====================================================================
        {
            RestartScene(); PlayAnimation = false;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            m->GenerateRender();
            m->PopulateLayers();
            DeselectAll(); ActiveObj = NULL;
            const int nC = m->CountCorners();
            m->uvMaps[0]->name = "Rota";
            m->uvMaps[0]->uv.resize((size_t)nC*2 - 2);          // ya no cubre las esquinas
            { UVMap* u = new UVMap("LaBuena"); u->uv.assign((size_t)nC*2, 0.5f);  m->uvMaps.push_back(u); }
            { UVMap* u = new UVMap("Otra");    u->uv.assign((size_t)nC*2, 0.25f); m->uvMaps.push_back(u); }
            m->uvActiveMap = 1;
            m->colorLayers[0]->name = "ColRota";
            m->colorLayers[0]->color.resize((size_t)nC*4 - 4);
            { ColorLayer* c = new ColorLayer("ColBuena"); c->color.assign((size_t)nC*4, 7);  m->colorLayers.push_back(c); }
            { ColorLayer* c = new ColorLayer("ColOtra");  c->color.assign((size_t)nC*4, 9);  m->colorLayers.push_back(c); }
            m->activeColor = 1;
            std::string txt; std::vector<std::string> av;
            W3dMeshWrite(m, txt, &av);
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo ri;
            bool opened = W3dMeshRead(txt.data(), txt.size(), r, &ri);
            std::string uvAct  = (opened && r->uvActiveMap >= 0 && r->uvActiveMap < (int)r->uvMaps.size())
                                 ? r->uvMaps[r->uvActiveMap]->name : std::string("-");
            std::string colAct = (opened && r->activeColor >= 0 && r->activeColor < (int)r->colorLayers.size())
                                 ? r->colorLayers[r->activeColor]->name : std::string("-");
            printf("      [perdida] F5 capa rota salteada: capas UV=%d activa='%s' | capas COL=%d activa='%s' | avisos del escritor=%d\n",
                   (int)r->uvMaps.size(), uvAct.c_str(), (int)r->colorLayers.size(), colAct.c_str(), (int)av.size());
            for (size_t i = 0; i < av.size(); i++) printf("      [perdida]   -> %s\n", av[i].c_str());
            if (!opened || uvAct != "LaBuena" || colAct != "ColBuena" || av.size() != 2) ok = false;
        }

        // =====================================================================
        //  F6 - DOS CONTROL-POINTS EN LA MISMA POSICION NO PIERDEN SU PESO
        //  Repro: malla IMPORTADA (glTF/FBX) donde el importador dejo dos
        //  control-points distintos en la MISMA posicion, con pesos distintos.
        //  Antes en el .w3dm eran UN punto (ganaba el primero) y el test exigia
        //  al menos el aviso. Ahora el escritor identifica el punto por posicion
        //  + sus DATOS (pesos / shape keys): "guardar nunca suelda lo que la malla
        //  no tiene soldado". Asi que ya no hay perdida que avisar: los DOS pesos
        //  tienen que volver, sin avisos, y el re-guardado dar los mismos bytes.
        // =====================================================================
        {
            RestartScene(); PlayAnimation = false;
            Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            m->GenerateRender();
            DeselectAll(); ActiveObj = NULL;
            m->vertCtrlPoint.assign((size_t)m->vertexSize, -1);
            for (int i = 0; i < m->vertexSize; i++) m->vertCtrlPoint[(size_t)i] = i;   // como lo deja un importador
            int a = -1, b = -1;
            for (int i = 0; i < m->vertexSize && b < 0; i++)
                for (int j = i + 1; j < m->vertexSize; j++)
                    if (m->vertex[i*3] == m->vertex[j*3] && m->vertex[i*3+1] == m->vertex[j*3+1] &&
                        m->vertex[i*3+2] == m->vertex[j*3+2]) { a = i; b = j; break; }
            VertexGroup* vg = new VertexGroup("Brazo");
            vg->verts.push_back(a); vg->weights.push_back(0.25f);
            vg->verts.push_back(b); vg->weights.push_back(0.75f);
            m->vertexGroups.push_back(vg);
            m->activeGroup = (int)m->vertexGroups.size() - 1;
            std::string txt; std::vector<std::string> av;
            W3dMeshWrite(m, txt, &av);
            // releer: cada entrada del grupo tiene que caer en ESA posicion y con uno de
            // los dos pesos; y tienen que estar LOS DOS (el de 'a' y el de 'b')
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo ri;
            const bool opened = (a >= 0) && W3dMeshRead(txt.data(), txt.size(), r, &ri);
            bool has25 = false, has75 = false, other = false;
            if (opened && !r->vertexGroups.empty() && r->vertexGroups[0]) {
                const VertexGroup* rg = r->vertexGroups[0];
                for (size_t k = 0; k < rg->verts.size() && k < rg->weights.size(); k++) {
                    const int v = rg->verts[k];
                    if (v < 0 || v >= r->vertexSize) { other = true; continue; }
                    if (r->vertex[v*3] != m->vertex[a*3] || r->vertex[v*3+1] != m->vertex[a*3+1] ||
                        r->vertex[v*3+2] != m->vertex[a*3+2]) { other = true; continue; }
                    if (rg->weights[k] == 0.25f) has25 = true;
                    else if (rg->weights[k] == 0.75f) has75 = true;
                    else other = true;
                }
            }
            if (opened) W3dmResolveMaterials(r, ri, m);   // el material lo engancha el que llama
            std::string txt2; if (opened) W3dMeshWrite(r, txt2, 0);
            printf("      [perdida] F6 dos control-points en la misma posicion (render %d y %d, pesos 0.25/0.75): "
                   "vuelve 0.25=%s 0.75=%s pesos ajenos=%s avisos=%d round-trip=%s\n",
                   a, b, has25 ? "si" : "NO <-- MAL", has75 ? "si" : "NO <-- MAL", other ? "SI <-- MAL" : "no",
                   (int)av.size(), (txt == txt2) ? "IDENTICO" : "DIFIERE <-- MAL");
            for (size_t i = 0; i < av.size(); i++) printf("      [perdida]   -> %s\n", av[i].c_str());
            if (a < 0 || b < 0 || !opened || !has25 || !has75 || other || !av.empty() || txt != txt2) ok = false;
        }

        // =====================================================================
        //  F7 - LA LISTA DE AVISOS TIENE TECHO
        //  Repro: un .w3dm roto con miles de lineas malas. Era lo UNICO del lector
        //  sin acotar: un aviso por linea (decenas de MB de RSS por un archivo que
        //  ya sabemos que esta mal). Ahora se guardan los primeros y se CUENTAN
        //  los demas; el ultimo renglon lo dice, asi que el techo no esconde nada.
        //  Las lineas dicen "99999 lados" a proposito: esa era ademas la unica
        //  reserva del lector que no pasaba por la cota (400 KB por linea mala).
        // =====================================================================
        {
            const int N = 5000;
            std::string t = "W3DMESH 1\nV 3 point\n 0 0 0\n 1 0 0\n 0 1 0\nEND\nF ";
            { char b[16]; snprintf(b, sizeof(b), "%d", N); t += b; }
            t += " face\n";
            for (int i = 0; i < N; i++) t += " 99999 0\n";
            t += "END\n";
            Mesh* z = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo zi;
            std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
            bool opened = W3dMeshRead(t.data(), t.size(), z, &zi);
            double seg  = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            bool dice = !zi.notices.empty() &&
                        zi.notices[zi.notices.size()-1].find("que no muestro") != std::string::npos;
            printf("      [perdida] F7 %d lineas malas (%d KB): abre=%s avisos guardados=%d (techo %d) omitidos=%d el ultimo lo dice=%s %.3fs\n",
                   N, (int)(t.size()/1024), opened ? "si" : "no", (int)zi.notices.size(),
                   (int)kW3dmMaxNotices, zi.noticesOfMore, dice ? "si" : "NO <-- MAL", seg);
            if (!opened || (int)zi.notices.size() > (int)kW3dmMaxNotices + 1 ||
                zi.noticesOfMore <= 0 || !dice || seg > 1.0) ok = false;
        }

        // =====================================================================
        //  F8 - EL DEDUP DEL CONTENEDOR COMPARA LOS BYTES, NO EL CRC
        //  Los dos archivos de abajo miden lo MISMO y tienen el MISMO CRC32 (esta
        //  fabricado: el CRC es lineal, no hace falta suerte). Con el dedup por
        //  huella, el segundo se aliasaba al primero y una textura se convertia en
        //  otra adentro del .w3d, sin un solo aviso.
        // =====================================================================
        {
            static const unsigned char A[25] = {
                80,78,71,45,68,69,45,77,69,78,84,73,82,65,45, 233,132,7,28,131, 45,99,111,108,97 };
            static const unsigned char B[25] = {
                80,78,71,45,68,69,45,77,69,78,84,73,82,65,45, 244,93,107,26,224, 45,99,111,108,97 };
            // el CRC32 del zip, calculado aca mismo: si algun dia dejaran de
            // chocar, este test se estaria auto-enganando y hay que saberlo
            struct C { static unsigned Crc(const unsigned char* d, size_t n) {
                unsigned c = 0xFFFFFFFFu;
                for (size_t i = 0; i < n; i++) {
                    c ^= d[i];
                    for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                }
                return c ^ 0xFFFFFFFFu;
            } };
            const unsigned crcA = C::Crc(A, 25), crcB = C::Crc(B, 25);
            std::error_code ec;
            const std::string dir = pref + "_crc";
            std::filesystem::remove_all(dir, ec);
            std::filesystem::create_directories(dir, ec);
            const std::string ra = dir + "/uno.png", rb = dir + "/dos.png";
            { FILE* f = fopen(ra.c_str(), "wb"); if (f) { fwrite(A, 1, 25, f); fclose(f); } }
            { FILE* f = fopen(rb.c_str(), "wb"); if (f) { fwrite(B, 1, 25, f); fclose(f); } }
            std::string na, nb;
            const std::string zipTmp = dir + "/proyecto.w3d";
            {
                W3dContainerWriter esc;
                esc.Start(zipTmp, NULL);
                std::string p1 = ra, p2 = rb;
                na = esc.Ingest(p1, "textures", "la primera");
                nb = esc.Ingest(p2, "textures", "la segunda");
                esc.AddBytes("project.json", "{ \"version\": 4 }");
                esc.WriteHeaderOdf();
                if (!esc.Write(zipTmp)) { err = "lost: no pude escribir el contenedor de prueba"; return false; }
                esc.ClearTemp();
            }
            std::vector<W3dZipEntry> z;
            W3dZipRead(zipTmp, &z);
            std::vector<unsigned char> dA, dB;
            for (size_t i = 0; i < z.size(); i++) {
                if (z[i].name == na) dA = z[i].data;
                if (z[i].name == nb) dB = z[i].data;
            }
            bool distinct = (na != nb);
            bool bytesOk = (dA.size() == 25 && dB.size() == 25) &&
                           (memcmp(&dA[0], A, 25) == 0) && (memcmp(&dB[0], B, 25) == 0);
            printf("      [perdida] F8 dos archivos DISTINTOS con el mismo CRC32 (%08x == %08x, %d bytes cada uno): entradas '%s' y '%s' -> %s | los bytes de adentro %s\n",
                   crcA, crcB, 25, na.c_str(), nb.c_str(),
                   distinct ? "DOS entradas" : "UNA SOLA <-- MAL", bytesOk ? "OK" : "MAL");
            if (crcA != crcB) { printf("      [perdida] F8 FALLA: el par de prueba ya no choca (el test no probaria nada)\n"); ok = false; }
            if (!distinct || !bytesOk) ok = false;
            // ...y el dedup DE VERDAD sigue funcionando: el mismo archivo dos veces
            // es UNA entrada (si no, el arreglo habria roto lo que si andaba)
            {
                const std::string rc = dir + "/tres.png";
                { FILE* f = fopen(rc.c_str(), "wb"); if (f) { fwrite(A, 1, 25, f); fclose(f); } }
                W3dContainerWriter esc2;
                esc2.Start(dir + "/otro.w3d", NULL);
                std::string p1 = ra, p3 = rc;
                std::string n1 = esc2.Ingest(p1, "textures", "la primera");
                std::string n3 = esc2.Ingest(p3, "textures", "la copia");
                printf("      [perdida] F8 el mismo contenido dos veces: '%s' y '%s' -> %s\n",
                       n1.c_str(), n3.c_str(), (n1 == n3) ? "UNA entrada OK" : "DOS <-- MAL");
                if (n1 != n3) ok = false;
                esc2.ClearTemp();
            }
            if (ok) std::filesystem::remove_all(dir, ec);
        }

        if (!ok) { err = "lost: sigue habiendo un camino de perdida SILENCIOSA (ver arriba)"; return false; }
        printf("      [perdida] OK (los 8 caminos cerrados: o no se pierde, o se avisa; nunca en silencio)\n");
        return true;
    }

    // ========================================================================
    //  LOS SIETE FALLOS DE LA REVISION ADVERSARIAL DEL .w3dm, UNO POR TEST.
    //  Cada caso reproduce el fallo a traves del flujo normal y
    //  falla si se saca el arreglo (verificado saboteando cada fix, compilando y
    //  corriendo). No comparten estado: cada uno reinicia la escena.
    // ========================================================================

    // ---- w3dmf1: una capa de color Per-Vertex NO se borra al editar topologia ----: capa "Mascara" con por=vertice -> extrude -> guardar.
    //  Las otras capas crecian con la topologia y la Per-Vertex se quedaba con la
    //  cantidad de corners VIEJA, asi que el escritor la tiraba entera (una linea
    //  en el log) y esa capa no volvia nunca mas.
    if (cmd == "w3dmf1") {
        extern void RestartScene();
        RestartScene(); PlayAnimation = false;
        std::string e2;
        if (!W3dRunCommand("add cube", e2)) { err = "w3dmf1: " + e2; return false; }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "w3dmf1: no hay malla activa"; return false; }
        m->PopulateLayers();
        int nC0 = 0; for (size_t f = 0; f < m->faces3d.size(); f++) nC0 += (int)m->faces3d[f].idx.size();
        // la capa del repro: Per-Vertex, con un patron reconocible por corner
        ColorLayer* mask = new ColorLayer("Mascara");
        mask->perVertex  = true;
        mask->color.assign((size_t)nC0 * 4, 0);
        for (int i = 0; i < nC0; i++) {
            mask->color[(size_t)i*4]     = (unsigned char)((i * 9) & 255);
            mask->color[(size_t)i*4 + 1] = 7;
            mask->color[(size_t)i*4 + 2] = (unsigned char)((i * 5) & 255);
            mask->color[(size_t)i*4 + 3] = 255;
        }
        m->colorLayers.push_back(mask);
        const size_t idxMask = m->colorLayers.size() - 1;
        const int layersPrev = (int)m->colorLayers.size();

        if (!W3dRunCommand("mode edit", e2))    { err = "w3dmf1: " + e2; return false; }
        if (!W3dRunCommand("selmode face", e2)) { err = "w3dmf1: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))  { err = "w3dmf1: " + e2; return false; }
        if (!W3dRunCommand("select face 0", e2)){ err = "w3dmf1: " + e2; return false; }
        if (!W3dRunCommand("extrude 1", e2))    { err = "w3dmf1: " + e2; return false; }

        int nC1 = 0; for (size_t f = 0; f < m->faces3d.size(); f++) nC1 += (int)m->faces3d[f].idx.size();
        bool ok = true;
        if (nC1 <= nC0) { printf("      [w3dmf1] el extrude no cambio la topologia (%d -> %d corners)\n", nC0, nC1); ok = false; }
        const int maskCorners = (idxMask < m->colorLayers.size()) ? (int)(m->colorLayers[idxMask]->color.size() / 4) : -1;
        printf("      [w3dmf1] corners %d -> %d | capa Per-Vertex 'Mascara': %d corners -> %s\n",
               nC0, nC1, maskCorners, (maskCorners == nC1) ? "ACARREADA OK" : "STALE <-- MAL");
        if (maskCorners != nC1) ok = false;

        // y el guardado: la capa tiene que SALIR, y sin un solo aviso de perdida
        std::string txt; std::vector<std::string> av;
        if (!W3dMeshWrite(m, txt, &av)) { err = "w3dmf1: no pude escribir el .w3dm"; return false; }
        for (size_t i = 0; i < av.size(); i++) printf("      [w3dmf1] aviso del escritor: %s\n", av[i].c_str());
        const bool exited = (txt.find("name=Mascara") != std::string::npos) &&
                           (txt.find("by=vertex") != std::string::npos);
        printf("      [w3dmf1] guardado: la capa 'Mascara' %s | avisos de perdida: %d\n",
               exited ? "ESTA en el archivo" : "NO esta <-- MAL", (int)av.size());
        if (!exited || !av.empty()) ok = false;

        // ida y vuelta: vuelve con su flag y su contenido
        Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        W3dMeshInfo info;
        if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "w3dmf1: no pude releer el .w3dm"; return false; }
        bool returnsEqual = ((int)r->colorLayers.size() == layersPrev);
        int kMask = -1;
        for (size_t k = 0; k < r->colorLayers.size(); k++) if (r->colorLayers[k]->name == "Mascara") kMask = (int)k;
        if (kMask < 0 || !r->colorLayers[(size_t)kMask]->perVertex ||
            r->colorLayers[(size_t)kMask]->color != m->colorLayers[idxMask]->color) returnsEqual = false;
        printf("      [w3dmf1] round-trip: %d capa(s) de color, 'Mascara' %s\n",
               (int)r->colorLayers.size(), returnsEqual ? "identica OK" : "DIFIERE <-- MAL");
        if (!returnsEqual) ok = false;

        // el gemelo negativo: si de verdad NO se puede guardar una capa, TIENE que avisar
        {
            m->colorLayers[idxMask]->color.resize((size_t)(nC1 - 1) * 4);
            std::string t2; std::vector<std::string> av2;
            W3dMeshWrite(m, t2, &av2);
            printf("      [w3dmf1] capa rota a proposito -> avisos: %d (%s)\n",
                   (int)av2.size(), av2.empty() ? "SILENCIO <-- MAL" : av2[0].c_str());
            if (av2.empty()) ok = false;
        }
        if (!ok) { err = "w3dmf1: la capa de color Per-Vertex sigue perdiendose al editar topologia"; return false; }
        printf("      [w3dmf1] OK\n");
        return true;
    }

    // ---- w3dmf2: los TRES importadores del menu setean Mesh::origen ----
    //  Solo lo hacia import_wobj (el camino legacy). Sin origen no hay
    //  "reimportar del original", no hay renglon en EXTERNALS.txt y el aviso de
    //  "el archivo de origen no esta" no se podia disparar nunca.
    //
    //  SOBRE LA ESCENA POR DEFECTO, A PROPOSITO. Antes este test llamaba
    //  RestartScene primero, y en ESA escena CollectionActive queda ==
    //  SceneCollection: o sea compartia la MISMA suposicion equivocada que el fix
    //  que probaba (que lo importado cuelga de la raiz) y pasaba en verde sobre una
    //  estructura distinta de la escena predeterminada. En la escena por defecto
    //  CollectionActive es la "Coleccion" HIJA de Scene Collection, que es de donde
    //  cuelgan los tres importadores: por eso se busca en el ARBOL ENTERO.
    if (cmd == "w3dmf2") {
        std::string dir = W3dDebugFile("w3dmf2") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::string obj = dir + "/piramide.obj";
        {
            FILE* fp = fopen(obj.c_str(), "wb");
            if (!fp) { err = "w3dmf2: no pude escribir el .obj de prueba"; return false; }
            fputs("o Piramide\n"
                  "v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nv 0 2 0\n"
                  "f 1 2 3\nf 1 3 4\nf 1 5 2\nf 2 5 3\nf 3 5 4\nf 4 5 1\n", fp);
            fclose(fp);
        }
        PlayAnimation = false;
        bool ok = true;
        // la escena por defecto TIENE que ser la del usuario: coleccion activa != raiz.
        // Si esto dejara de ser cierto el test perderia el sentido, asi que se chequea.
        printf("      [w3dmf2] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA, no es la del usuario) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija: la escena del usuario) OK");
        if (CollectionActive == SceneCollection) {
            printf("      [w3dmf2] el test no esta corriendo sobre la escena por defecto <-- MAL\n"); ok = false;
        }
        std::vector<Object*> before; W3dAllObjects(SceneCollection, before);
        ImportModelByExtension(obj);
        std::vector<Object*> after; W3dAllObjects(SceneCollection, after);
        int meshes = 0, withOrigin = 0;
        std::string seen;
        for (size_t i = 0; i < after.size(); i++) {
            Object* o = after[i];
            if (!o || o->getType() != ObjectType::mesh) continue;
            bool was = false;
            for (size_t k = 0; k < before.size(); k++) if (before[k] == o) { was = true; break; }
            if (was) continue;                       // la malla que ya venia en la escena default
            meshes++;
            Mesh* mm = (Mesh*)o;
            if (!mm->origin.empty()) { withOrigin++; seen = mm->origin; }
        }
        printf("      [w3dmf2] importadas %d malla(s) del .obj | con 'origen': %d | origen='%s'\n",
               meshes, withOrigin, seen.c_str());
        if (meshes <= 0)          { printf("      [w3dmf2] el import no creo ninguna malla\n"); ok = false; }
        if (withOrigin != meshes)  { printf("      [w3dmf2] hay mallas SIN origen <-- MAL\n"); ok = false; }
        if (seen != obj)         { printf("      [w3dmf2] el origen no es el archivo importado <-- MAL\n"); ok = false; }
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "w3dmf2: el importador del menu no deja constancia del archivo de origen"; return false; }
        printf("      [w3dmf2] OK\n");
        return true;
    }

    // ---- w3dmf3: el freno de mano "requiere" NI se auto-borra NI deja guardar ----
    //  Es la unica pieza de la spec que no se puede agregar mas tarde (seccion 17):
    //  si el primer Whisk3D viejo que abre y guarda deja el archivo sin la valvula,
    //  el siguiente degrada en silencio. Antes pasaba exactamente eso: la linea
    //  salia siempre como "requiere V F" y readOnly solo se logueaba.
    if (cmd == "w3dmf3") {
        extern void RestartScene();
        RestartScene(); PlayAnimation = false;
        Mesh* base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        base->GenerateRender();
        std::string plane;
        if (!W3dMeshWrite(base, plane, 0)) { err = "w3dmf3: no pude escribir el cubo base"; return false; }
        bool ok = true;

        // --- A) un bloque que ESTA version NO conoce: se abre en solo lectura,
        //        la linea vuelve entera y el guardado se FRENA.
        {
            std::string txt = plane;
            size_t p = txt.find("requires V F\n");
            if (p == std::string::npos) { err = "w3dmf3: el escritor no emitio la linea 'requiere'"; return false; }
            txt.replace(p, 13, "requires V F CREASE\n");
            txt += "\nCREASE 12 edge\n";
            for (int i = 0; i < 12; i++) txt += " 0 1 0.5\n";
            txt += "END\n";

            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo info;
            if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "w3dmf3: no pude leer el .w3dm con CREASE"; return false; }
            std::string list;
            for (size_t i = 0; i < r->w3dmForeign.requiresValue.size(); i++) { if (i) list += " "; list += r->w3dmForeign.requiresValue[i]; }
            const std::string missing = W3dMeshMissingBlock(r);
            std::string turn; std::vector<std::string> av;
            const bool wrote = W3dMeshWrite(r, turn, &av);
            printf("      [w3dmf3] A) requiere='%s' | soloLectura=%s | falta='%s' | guardar: %s\n",
                   list.c_str(), info.readOnly ? "si" : "NO <-- MAL", missing.c_str(),
                   wrote ? "SE COMPLETO <-- MAL" : "FRENADO OK");
            if (list != "V F CREASE") { printf("      [w3dmf3] la lista 'requiere' no volvio entera <-- MAL\n"); ok = false; }
            if (!info.readOnly) ok = false;
            if (missing != "CREASE")  { printf("      [w3dmf3] el freno no dice cual es el bloque <-- MAL\n"); ok = false; }
            if (wrote)           ok = false;
            if (av.empty())         { printf("      [w3dmf3] el freno no explica por que <-- MAL\n"); ok = false; }
            if (r->w3dmForeign.blocks.size() != 1) { printf("      [w3dmf3] el bloque CREASE no se preservo <-- MAL\n"); ok = false; }
        }

        // --- B) 'requiere' con bloques que SI conocemos: se guarda, y la linea
        //        vuelve TAL CUAL vino (no reescrita a mano como "requiere V F").
        {
            std::string txt = plane;
            size_t p = txt.find("requires V F\n");
            txt.replace(p, 13, "requires V F NRM UV\n");
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo info;
            if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "w3dmf3: no pude leer el .w3dm con requiere conocido"; return false; }
            std::string turn;
            const bool wrote = W3dMeshWrite(r, turn, 0);
            const bool intact = wrote && turn.find("\nrequires V F NRM UV\n") != std::string::npos;
            printf("      [w3dmf3] B) 'requiere V F NRM UV' | soloLectura=%s | guardar=%s | la linea vuelve %s\n",
                   info.readOnly ? "si <-- MAL" : "no", wrote ? "OK" : "FALLO <-- MAL",
                   intact ? "TAL CUAL OK" : "REESCRITA <-- MAL");
            if (info.readOnly || !wrote || !intact) ok = false;
            // y es ESTABLE: guardar dos veces no la va cambiando de a poco
            Mesh* r2 = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo i2; std::string v2;
            if (W3dMeshRead(turn.data(), turn.size(), r2, &i2)) W3dMeshWrite(r2, v2, 0);
            printf("      [w3dmf3] B) segundo ciclo: %s\n", (v2 == turn) ? "identico OK" : "DERIVA <-- MAL");
            if (v2 != turn) ok = false;
        }

        // --- C) una malla NUEVA del editor lleva el default
        {
            std::string t; W3dMeshWrite(base, t, 0);
            const bool def = t.find("\nrequires V F\n") != std::string::npos;
            printf("      [w3dmf3] C) malla nueva -> 'requiere V F': %s\n", def ? "OK" : "NO <-- MAL");
            if (!def) ok = false;
        }
        if (!ok) { err = "w3dmf3: el freno de mano 'requiere' sigue sin frenar (o se auto-borra)"; return false; }
        printf("      [w3dmf3] OK\n");
        return true;
    }

    // ---- w3dmf4: mover un vertice NO pierde los sharp/seam marcados ----
    //  Las claves de sharpEdges/seamEdges son los BYTES de la posicion: al mover
    //  un vertice quedaban stale (la marca se seguia VIENDO) y al guardar
    //  desaparecian sin una palabra. Se arregla en la raiz (re-anclaje en
    //  PushPositions) y ademas el escritor ya no puede perderlas en silencio.
    if (cmd == "w3dmf4") {
        extern void RestartScene();
        RestartScene(); PlayAnimation = false;
        std::string e2;
        if (!W3dRunCommand("add cube", e2))     { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("mode edit", e2))    { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2)) { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))  { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("select edge 0", e2)){ err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))    { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))   { err = "w3dmf4: " + e2; return false; }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "w3dmf4: no hay malla activa"; return false; }
        const int shPrev = (int)m->sharpEdges.size(), prev = (int)m->seamEdges.size();
        if (shPrev < 1 || prev < 1) { err = "w3dmf4: no se marco ningun borde"; return false; }

        if (!W3dRunCommand("selmode vertex", e2)) { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("select all", e2))     { err = "w3dmf4: " + e2; return false; }
        if (!W3dRunCommand("move 0.5", e2))       { err = "w3dmf4: " + e2; return false; }

        bool ok = true;
        std::string txt; std::vector<std::string> av;
        if (!W3dMeshWrite(m, txt, &av)) { err = "w3dmf4: no pude escribir el .w3dm"; return false; }
        const bool hasSharp = txt.find("\nSHARP ") != std::string::npos;
        const bool hasSeam  = txt.find("\nSEAM ")  != std::string::npos;
        for (size_t i = 0; i < av.size(); i++) printf("      [w3dmf4] aviso: %s\n", av[i].c_str());
        printf("      [w3dmf4] tras mover TODOS los verts: sharp=%d seam=%d en memoria | bloque SHARP %s | bloque SEAM %s | avisos=%d\n",
               (int)m->sharpEdges.size(), (int)m->seamEdges.size(),
               hasSharp ? "escrito OK" : "AUSENTE <-- MAL", hasSeam ? "escrito OK" : "AUSENTE <-- MAL", (int)av.size());
        if ((int)m->sharpEdges.size() != shPrev || (int)m->seamEdges.size() != prev) {
            printf("      [w3dmf4] el re-anclaje perdio marcas en memoria <-- MAL\n"); ok = false;
        }
        if (!hasSharp || !hasSeam || !av.empty()) ok = false;

        // y vuelven: releer tiene que dar los MISMOS sets
        Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        W3dMeshInfo info;
        if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "w3dmf4: no pude releer el .w3dm"; return false; }
        const bool equal = (r->sharpEdges == m->sharpEdges) && (r->seamEdges == m->seamEdges);
        printf("      [w3dmf4] round-trip de las marcas: %s\n", equal ? "IDENTICAS OK" : "DIFIEREN <-- MAL");
        if (!equal) ok = false;

        // el gemelo negativo: una clave que de verdad no resuelve NO se puede
        // perder callado (ese 'continue' del escritor no avisaba nada).
        {
            float fake[6] = { 1234.5f, -987.25f, 42.125f, -1.5f, 2.5f, -3.5f };
            std::string ka((const char*)&fake[0], 12), kb((const char*)&fake[3], 12);
            m->sharpEdges.insert((ka < kb) ? (ka + kb) : (kb + ka));
            std::string t2; std::vector<std::string> av2;
            W3dMeshWrite(m, t2, &av2);
            printf("      [w3dmf4] clave stale a proposito -> avisos: %d (%s)\n",
                   (int)av2.size(), av2.empty() ? "SILENCIO <-- MAL" : av2[0].c_str());
            if (av2.empty()) ok = false;
        }
        if (!ok) { err = "w3dmf4: los sharp/seam se siguen perdiendo al mover un vertice"; return false; }
        printf("      [w3dmf4] OK\n");
        return true;
    }

    // ---- w3dmf5: UN indice de cara mal tipeado NO borra todas las capas ----
    //  El lector ya sabe EXACTAMENTE que esquinas se fueron (construye lados2/idx2):
    //  se recortan las capas con esa mascara en vez de vaciarlas. Para un formato
    //  editable a mano, un typo en una linea F no puede costar el texturizado entero
    //  (y encima dejaba una UV "UVMap" DERIVADA de ceros que PARECE dato).
    if (cmd == "w3dmf5") {
        extern void RestartScene();
        Mesh* m = W3dmMeshWithAll();       // cubo con 2 capas UV, 2 de color, normales, grupos...
        std::string txt;
        if (!W3dMeshWrite(m, txt, 0)) { err = "w3dmf5: no pude escribir la malla con todo"; return false; }
        const int uvPrev = (int)m->uvMaps.size(), colPrev = (int)m->colorLayers.size();
        std::string nameUV0 = uvPrev > 0 ? m->uvMaps[0]->name : std::string();

        // corromper UN SOLO indice de UNA linea del bloque F (lo que haria un typo)
        size_t pF = txt.find("\nF ");
        if (pF == std::string::npos) { err = "w3dmf5: no encontre el bloque F"; return false; }
        size_t l1 = txt.find('\n', pF + 1);                 // fin de la cabecera
        size_t l2 = txt.find('\n', l1 + 1);                 // fin de la 1a linea de datos
        if (l1 == std::string::npos || l2 == std::string::npos) { err = "w3dmf5: bloque F raro"; return false; }
        std::string first = txt.substr(l1 + 1, l2 - l1 - 1);
        // " 4 a b c d" -> le cambio el ULTIMO indice por uno fuera de rango
        size_t last = first.find_last_of(' ');
        std::string broken = first.substr(0, last) + " 99999";
        std::string bad    = txt.substr(0, l1 + 1) + broken + txt.substr(l2);

        Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        W3dMeshInfo info;
        bool ok = true;
        if (!W3dMeshRead(bad.data(), bad.size(), r, &info)) { err = "w3dmf5: el archivo con una cara rota tendria que abrir igual"; return false; }
        for (size_t i = 0; i < info.notices.size(); i++) printf("      [w3dmf5] aviso: %s\n", info.notices[i].c_str());
        int nC = 0; for (size_t f = 0; f < r->faces3d.size(); f++) nC += (int)r->faces3d[f].idx.size();
        int uvOk = 0, colOk = 0;
        for (size_t k = 0; k < r->uvMaps.size(); k++)      if ((int)r->uvMaps[k]->uv.size() == nC * 2)    uvOk++;
        for (size_t k = 0; k < r->colorLayers.size(); k++) if ((int)r->colorLayers[k]->color.size() == nC * 4) colOk++;
        printf("      [w3dmf5] 1 cara descartada | capas UV %d -> %d (bien dimensionadas %d) | color %d -> %d (%d) | avisos=%d\n",
               uvPrev, (int)r->uvMaps.size(), uvOk, colPrev, (int)r->colorLayers.size(), colOk, (int)info.notices.size());
        if ((int)r->uvMaps.size() != uvPrev || uvOk != uvPrev)      { printf("      [w3dmf5] se perdieron capas UV <-- MAL\n"); ok = false; }
        if ((int)r->colorLayers.size() != colPrev || colOk != colPrev) { printf("      [w3dmf5] se perdieron capas de color <-- MAL\n"); ok = false; }
        if (info.notices.empty()) { printf("      [w3dmf5] la cara descartada no se aviso <-- MAL\n"); ok = false; }
        // los NOMBRES de las capas siguen siendo los del usuario, no una "UVMap" derivada de ceros
        if (!r->uvMaps.empty() && r->uvMaps[0]->name != nameUV0) {
            printf("      [w3dmf5] la capa UV 0 se llama '%s' y deberia ser '%s' (es la DERIVADA de ceros) <-- MAL\n",
                   r->uvMaps[0]->name.c_str(), nameUV0.c_str());
            ok = false;
        }
        // las normales por esquina tambien se recortan (no se tiran)
        printf("      [w3dmf5] cornerNormal: %d valores para %d esquinas -> %s\n",
               (int)r->cornerNormal.size(), nC,
               ((int)r->cornerNormal.size() == nC * 3) ? "OK" : "PERDIDAS <-- MAL");
        if ((int)r->cornerNormal.size() != nC * 3) ok = false;
        if (!ok) { err = "w3dmf5: un indice de cara invalido sigue borrando las capas por esquina"; return false; }
        printf("      [w3dmf5] OK\n");
        return true;
    }

    // ---- w3dmf6: un mesh part llamado "END" no parte el archivo ----
    //  PARTS es el UNICO bloque con un nombre PELADO en el payload: la linea
    //  " END" la recortaba el END tolerante, el bloque se cerraba de mas y el
    //  "END" verdadero se comia el bloque PARTMAT entero (la malla perdia las
    //  partes Y el vinculo a sus materiales).
    if (cmd == "w3dmf6") {
        extern void RestartScene();
        RestartScene(); PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->GenerateRender();
        Material* mat = new Material("MatDeLaTapa");
        m->materialsGroup.clear();
        { MaterialGroup g0; g0.name = "Cuerpo"; m->materialsGroup.push_back(g0); }
        { MaterialGroup g1; g1.name = "END";    g1.material = mat; m->materialsGroup.push_back(g1); }
        { MaterialGroup g2; g2.name = " end ";  m->materialsGroup.push_back(g2); }   // con blancos: el END recorta
        { MaterialGroup g3; g3.name = "\\raro"; m->materialsGroup.push_back(g3); }   // ya empieza con el escape
        if (m->faces3d.size() >= 2) m->faces3d[1].mat = 1;

        std::string txt;
        if (!W3dMeshWrite(m, txt, 0)) { err = "w3dmf6: no pude escribir el .w3dm"; return false; }
        Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        W3dMeshInfo info;
        bool ok = true;
        if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "w3dmf6: no pude leer el .w3dm con un part llamado END"; return false; }
        for (size_t i = 0; i < info.notices.size(); i++) printf("      [w3dmf6] aviso: %s\n", info.notices[i].c_str());
        std::string names;
        for (size_t i = 0; i < r->materialsGroup.size(); i++) { names += "["; names += r->materialsGroup[i].name; names += "]"; }
        const bool partsOk = (r->materialsGroup.size() == 4) &&
                              r->materialsGroup[0].name == "Cuerpo" &&
                              r->materialsGroup[1].name == "END" &&
                              r->materialsGroup[2].name == " end " &&
                              r->materialsGroup[3].name == "\\raro";
        const bool matOk = (info.materials.size() > 1 && info.materials[1] == "MatDeLaTapa");
        printf("      [w3dmf6] partes: %s -> %s | PARTMAT de la parte 1: '%s' -> %s | avisos=%d\n",
               names.c_str(), partsOk ? "OK" : "MAL",
               (info.materials.size() > 1 ? info.materials[1].c_str() : "(nada)"),
               matOk ? "OK" : "PERDIDO <-- MAL", (int)info.notices.size());
        if (!partsOk || !matOk || !info.notices.empty()) ok = false;
        // round-trip byte a byte (el escape no puede ir creciendo en cada guardado)
        std::string t2;
        for (size_t i = 0; i < r->materialsGroup.size(); i++)
            if (r->materialsGroup[i].name == "END") r->materialsGroup[i].material = mat;
        W3dMeshWrite(r, t2, 0);
        printf("      [w3dmf6] segundo guardado: %s\n", (t2 == txt) ? "identico OK" : "DERIVA <-- MAL");
        if (t2 != txt) ok = false;
        if (!ok) { err = "w3dmf6: un mesh part llamado 'END' sigue partiendo el archivo"; return false; }
        printf("      [w3dmf6] OK\n");
        return true;
    }

    // ---- w3dmf7: guardar con la cola de texturas SIN vaciar no duplica materiales ----
    //  MatTextureBase le pasaba a Asset() una COPIA de la ruta encolada, asi que la
    //  reescritura al nombre de entrada se perdia; al reabrir, W3dSameMaterial
    //  comparaba la ruta de DISCO contra "textures/piso.png" y creaba un ".001".
    //  Es lo que pasa SIEMPRE al guardar apenas se importa un modelo con texturas.
    if (cmd == "w3dmf7") {
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::string w3dPath;
        std::string dir = W3dDebugFile("w3dmf7") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::string png = dir + "/piso.png";
        { FILE* fp = fopen(png.c_str(), "wb");
          if (!fp) { err = "w3dmf7: no pude escribir la textura de prueba"; return false; }
          fputs("PNG-DE-MENTIRA", fp); fclose(fp); }

        RestartScene(); PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->GenerateRender();
        m->name = "Piso";
        Material* mat = new Material("MatPiso");
        const std::string matName = mat->name;
        mat->textureOn = true;
        EnqueueTexture(mat, png);            // carga DIFERIDA: mat->texture sigue NULL
        if (m->materialsGroup.empty()) m->materialsGroup.push_back(MaterialGroup());
        m->materialsGroup[0].material = mat;
        DeselectAll(); ActiveObj = NULL;

        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        if (!SaveW3D(proj)) { err = "w3dmf7: fallo el guardado"; return false; }

        bool ok = true;
        // 1) la ENTRADA DE LA COLA quedo con el nombre de entrada del contenedor,
        //    no con la ruta de disco (esto es exactamente lo que se perdia)
        const std::string afterSave = PendingTextureOf(mat);
        const bool queueOk = (afterSave.find("textures/") != std::string::npos);
        printf("      [w3dmf7] la cola diferida tras guardar: '%s' -> %s\n",
               afterSave.c_str(), queueOk ? "nombre de entrada OK" : "quedo la RUTA DE DISCO <-- MAL");
        if (!queueOk) ok = false;

        // 2) y por eso al reabrir el material NO se duplica en ".001"
        const int matsPrev = (int)Materials.size();
        OpenProjectNow(proj);
        int duplicate = 0;
        std::string listDup;
        for (size_t i = 0; i < Materials.size(); i++) {
            if (!Materials[i]) continue;
            const std::string& n = Materials[i]->name;
            if (n.size() > matName.size() && n.compare(0, matName.size(), matName) == 0 &&
                n[matName.size()] == '.') { duplicate++; listDup += " " + n; }
        }
        printf("      [w3dmf7] materiales %d -> %d | duplicados '.NNN':%s -> %s\n",
               matsPrev, (int)Materials.size(), duplicate ? listDup.c_str() : " (ninguno)",
               duplicate ? "MAL" : "OK");
        if (duplicate != 0) ok = false;
        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "w3dmf7: guardar antes de que se vacie la cola de texturas sigue renombrando los materiales a .001"; return false; }
        printf("      [w3dmf7] OK\n");
        return true;
    }

    // ========================================================================
    //  w3dmf8: "Apply Location/Rotation/Scale" NO puede tirar los sharp/seam
    // ------------------------------------------------------------------------
    //  w3dmf4 ya cubria MOVER un vertice en Edit Mode, pero esa era UNA puerta y
    //  no LA puerta: Mesh::ApplyMatrix escribe vertex[] directo y no re-anclaba
    //  nada, asi que el flujo mas normal del mundo -marcar las costuras y despues
    //  Apply Scale antes de desplegar UV- se llevaba puestas TODAS las marcas de
    //  la malla, sharp Y seam. En pantalla se seguian dibujando; el .w3dm salia
    //  sin un solo bloque SHARP ni SEAM. Se prueba SOBRE LA ESCENA POR DEFECTO y
    //  por el camino real (el comando 'apply', el mismo que el boton del menu).
    //  El gemelo: el merge de vertices (MergeVertsEdit) tenia el mismo agujero.
    // ========================================================================
    if (cmd == "w3dmf8") {
        PlayAnimation = false;
        std::string e2;
        if (!W3dRunCommand("add cube", e2))      { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("mode edit", e2))     { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("selmode edge", e2))  { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("select none", e2))   { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("select edge 0", e2)) { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("seam mark", e2))     { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("sharp mark", e2))    { err = "w3dmf8: " + e2; return false; }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "w3dmf8: no hay malla activa"; return false; }
        const int shPrev = (int)m->sharpEdges.size(), prev = (int)m->seamEdges.size();
        if (shPrev < 1 || prev < 1) { err = "w3dmf8: no se marco ningun borde"; return false; }
        if (!W3dRunCommand("mode object", e2))   { err = "w3dmf8: " + e2; return false; }

        bool ok = true;
        // --- A) APPLY SCALE (el) --------------------------------
        if (!W3dRunCommand("objscale 2", e2))     { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("apply scale", e2))    { err = "w3dmf8: " + e2; return false; }
        {
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "w3dmf8: no pude escribir el .w3dm tras el apply"; return false; }
            const bool hasSharp = txt.find("\nSHARP ") != std::string::npos;
            const bool hasSeam  = txt.find("\nSEAM ")  != std::string::npos;
            for (size_t i = 0; i < av.size(); i++) printf("      [w3dmf8] aviso del escritor: %s\n", av[i].c_str());
            printf("      [w3dmf8] A) apply scale: en memoria sharp=%d seam=%d (eran %d/%d) | .w3dm: SHARP %s, SEAM %s | avisos=%d\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(), shPrev, prev,
                   hasSharp ? "OK" : "AUSENTE <-- MAL", hasSeam ? "OK" : "AUSENTE <-- MAL", (int)av.size());
            if ((int)m->sharpEdges.size() != shPrev || (int)m->seamEdges.size() != prev) ok = false;
            if (!hasSharp || !hasSeam || !av.empty()) ok = false;
            // y las marcas tienen que apuntar a los MISMOS bordes (no a cualquiera):
            // releer el archivo tiene que dar sets identicos a los de memoria.
            Mesh* r = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            W3dMeshInfo info;
            if (!W3dMeshRead(txt.data(), txt.size(), r, &info)) { err = "w3dmf8: no pude releer el .w3dm"; return false; }
            const bool equal = (r->sharpEdges == m->sharpEdges) && (r->seamEdges == m->seamEdges);
            printf("      [w3dmf8] A) round-trip de las marcas: %s\n", equal ? "IDENTICAS OK" : "DIFIEREN <-- MAL");
            if (!equal) ok = false;
            // NewMesh dejo a 'r' como objeto ACTIVO y SELECCIONADO: sin devolverle el foco a
            // la malla del test, los 'apply' de abajo se aplicarian al cubo del round-trip.
            DeselectAll(); ActiveObj = m; m->Select();
            ObjSelects.clear(); ObjSelects.push_back(m);
        }
        // --- B) APPLY ROTATION + LOCATION: la misma puerta, los otros dos botones -
        std::vector<GLfloat> geoPrevB(m->vertex, m->vertex + (size_t)m->vertexSize * 3);
        if (!W3dRunCommand("objrot 45", e2))     { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("apply rotation", e2)){ err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("objpos 1 2 3", e2))  { err = "w3dmf8: " + e2; return false; }
        if (!W3dRunCommand("apply location", e2)){ err = "w3dmf8: " + e2; return false; }
        {
            // si el apply no movio la geometria, el caso B no estaria probando nada
            const bool didMove = ((int)geoPrevB.size() != m->vertexSize * 3) ||
                               memcmp(&geoPrevB[0], m->vertex, geoPrevB.size() * sizeof(GLfloat)) != 0;
            printf("      [w3dmf8] B) el apply movio la geometria: %s\n",
                   didMove ? "si OK" : "NO (el caso no prueba nada) <-- MAL");
            if (!didMove) ok = false;
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "w3dmf8: no pude escribir el .w3dm tras rot+loc"; return false; }
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            printf("      [w3dmf8] B) apply rotation + location: sharp=%d seam=%d | bloques en el .w3dm: %s | avisos=%d\n",
                   (int)m->sharpEdges.size(), (int)m->seamEdges.size(), has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            if ((int)m->sharpEdges.size() != shPrev || (int)m->seamEdges.size() != prev || !has || !av.empty()) ok = false;
        }
        // --- C) el GEMELO: MergeVertsEdit escribe vertex[] por su cuenta --------
        //  Se suelda UNO de los dos extremos de la arista marcada con el vertice mas
        //  LEJANO (la esquina opuesta del cubo, que no comparte ninguna cara con el:
        //  asi ninguna cara colapsa). La arista marcada SIGUE existiendo, pero con un
        //  extremo en otro lado: si el merge no re-ancla, la clave queda apuntando a
        //  donde ya no hay nada y la marca se pierde en el guardado.
        {
            if (!W3dRunCommand("mode edit", e2))      { err = "w3dmf8: " + e2; return false; }
            if (!W3dRunCommand("selmode vertex", e2)) { err = "w3dmf8: " + e2; return false; }
            if (!W3dRunCommand("select none", e2))    { err = "w3dmf8: " + e2; return false; }
            m->EnsureEdit();
            EditMesh* e = m->edit;
            if (!e || e->lineIdx.size() < 4 || e->pos.size() < 6) { err = "w3dmf8: la malla de edicion no sirve"; return false; }
            // CUAL es la arista marcada AHORA: las marcas son por POSICION y la malla de
            // edicion se rehizo despues de los apply, asi que "la arista 0" ya no sirve.
            int a0 = -1, b0 = -1;
            for (size_t eg = 0; eg + 1 < e->lineIdx.size() && a0 < 0; eg += 2) {
                const int ka = e->lineIdx[eg], kb = e->lineIdx[eg + 1];
                if (ka < 0 || kb < 0 || ka >= (int)e->editVerts.size() || kb >= (int)e->editVerts.size()) continue;
                const int ga = e->editVerts[ka], gb = e->editVerts[kb];
                if (ga < 0 || gb < 0 || ga >= m->vertexSize || gb >= m->vertexSize) continue;
                if (m->seamEdges.count(Mesh::SharpEdgeKey(&m->vertex[ga*3], &m->vertex[gb*3]))) { a0 = ka; b0 = kb; }
            }
            if (a0 < 0) { err = "w3dmf8: no encontre la arista marcada en la malla de edicion"; return false; }
            int far = -1; float best = -1.0f;
            for (size_t k = 0; k < e->editVerts.size(); k++) {
                if ((int)k == a0 || (int)k == b0) continue;
                if (k * 3 + 2 >= e->pos.size()) continue;
                const float dx = e->pos[k*3]   - e->pos[(size_t)a0*3];
                const float dy = e->pos[k*3+1] - e->pos[(size_t)a0*3+1];
                const float dz = e->pos[k*3+2] - e->pos[(size_t)a0*3+2];
                const float d2 = dx*dx + dy*dy + dz*dz;
                if (d2 > best) { best = d2; far = (int)k; }
            }
            if (far < 0) { err = "w3dmf8: no encontre un vert lejano para soldar"; return false; }
            // los DOS a la vez: el comando 'select vertex N' del harness REEMPLAZA la
            // seleccion (onlyThis=true), asi que se marcan directo sobre la malla de edicion.
            e->vertSel.assign(e->editVerts.size(), 0);
            e->vertSel[(size_t)a0] = 1; e->vertSel[(size_t)far] = 1;
            e->Recolor();
            const int shPre = (int)m->sharpEdges.size(), sePre = (int)m->seamEdges.size();
            // la POSICION que va a moverse (el extremo de la arista marcada): si el merge no la
            // moviera, el test no estaria probando nada, asi que se verifica.
            const int gA = e->editVerts[a0];
            float prevP[3] = { m->vertex[gA*3], m->vertex[gA*3+1], m->vertex[gA*3+2] };
            if (!W3dRunCommand("merge center", e2)) { err = "w3dmf8: " + e2; return false; }  // el mismo camino que el menu
            {   // esa posicion ya no tiene que existir en la malla (se fue al centro del merge)
                bool still = false;
                for (int i = 0; i < m->vertexSize && !still; i++)
                    if (memcmp(&m->vertex[i*3], prevP, 12) == 0) still = true;
                printf("      [w3dmf8] C) la posicion del extremo marcado (%.3f %.3f %.3f) %s\n",
                       prevP[0], prevP[1], prevP[2],
                       still ? "SIGUE en la malla (el merge no la movio) <-- el test no prueba nada" : "se movio OK");
                if (still) ok = false;
            }
            std::string txt; std::vector<std::string> av;
            if (!W3dMeshWrite(m, txt, &av)) { err = "w3dmf8: no pude escribir el .w3dm tras el merge"; return false; }
            const bool has = txt.find("\nSHARP ") != std::string::npos && txt.find("\nSEAM ") != std::string::npos;
            printf("      [w3dmf8] C) merge del vert %d con el %d (opuesto): sharp %d->%d seam %d->%d | bloques en el .w3dm: %s | avisos=%d\n",
                   a0, far, shPre, (int)m->sharpEdges.size(), sePre, (int)m->seamEdges.size(),
                   has ? "OK" : "AUSENTES <-- MAL", (int)av.size());
            if (!has || (int)m->sharpEdges.size() != shPre || (int)m->seamEdges.size() != sePre) ok = false;
            for (size_t i = 0; i < av.size(); i++) printf("      [w3dmf8] aviso del escritor: %s\n", av[i].c_str());
            if (!av.empty()) ok = false;
        }
        if (!ok) { err = "w3dmf8: Apply / merge siguen tirando los sharp y las costuras"; return false; }
        printf("      [w3dmf8] OK\n");
        return true;
    }

    // ========================================================================
    //  w3dmf9: un .w3dm que el lector RECHAZA no se puede HORNEAR al guardar
    // ------------------------------------------------------------------------
    //  W3dMeshRead se niega en tres casos (no es W3DMESH, lexico de una version
    //  MAS NUEVA, falta V o F) y el editor ya tenia creado un Mesh NUEVO y VACIO.
    //  Antes eso solo salia por el log: la escena mostraba el objeto (con su
    //  nombre y su transform) sin geometria, el guardado decia OK y el .w3dm
    //  quedaba con 0 puntos / 0 caras. La geometria del usuario desaparecia para
    //  siempre, en el caso estrella: un .w3d escrito por un Whisk3D MAS NUEVO.
    //  El repro es de punta a punta: guardar, tocar la cabecera del .w3dm de
    //  adentro del .w3d, reabrir, intentar guardar.
    // ========================================================================
    if (cmd == "w3dmf9") {
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        extern std::string w3dPath;
        std::string dir = W3dDebugFile("w3dmf9") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        PlayAnimation = false;

        std::string e2;
        if (!W3dRunCommand("add cube", e2)) { err = "w3dmf9: " + e2; return false; }
        Mesh* m0 = ScriptActiveMesh();
        if (!m0) { err = "w3dmf9: no hay malla activa"; return false; }
        m0->name = "PiezaImportante";
        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        if (!SaveW3D(proj)) { err = "w3dmf9: fallo el guardado base"; return false; }

        bool ok = true;
        // --- fabricar el .w3d "del futuro": misma escena, el .w3dm con lexico 2 ---
        std::string nameGeo; size_t bytesGeo = 0;
        {
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(proj, &ents)) { err = "w3dmf9: no pude leer el .w3d guardado"; return false; }
            W3dZipWriter w;
            for (size_t i = 0; i < ents.size(); i++)                       // mimetype PRIMERO (estilo ODF)
                if (ents[i].name == "mimetype") w.Add(ents[i].name, ents[i].data);
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "mimetype") continue;
                const std::string& n = ents[i].name;
                const bool isMesh = n.size() > 5 && n.compare(n.size() - 5, 5, ".w3dm") == 0;
                if (!isMesh) { w.Add(n, ents[i].data); continue; }
                std::string txt(ents[i].data.empty() ? "" : (const char*)&ents[i].data[0], ents[i].data.size());
                size_t p = txt.find("W3DMESH 1");
                if (p == std::string::npos) { err = "w3dmf9: el .w3dm no arranca con 'W3DMESH 1'"; return false; }
                txt.replace(p, 9, "W3DMESH 2");   // <- lo escribio un Whisk3D MAS NUEVO
                nameGeo = n; bytesGeo = txt.size();
                w.AddText(n, txt);
            }
            if (nameGeo.empty()) { err = "w3dmf9: el .w3d guardado no trae ninguna malla"; return false; }
            if (!w.Save(proj)) { err = "w3dmf9: no pude re-armar el .w3d"; return false; }
        }

        // --- abrirlo: la malla NO carga -> tiene que quedar marcada -------------
        OpenProjectNow(proj);
        Mesh* m = NULL;
        {
            std::vector<Object*> all; W3dAllObjects(SceneCollection, all);
            for (size_t i = 0; i < all.size(); i++)
                if (all[i] && all[i]->getType() == ObjectType::mesh &&
                    all[i]->name.compare(0, 15, "PiezaImportante") == 0) { m = (Mesh*)all[i]; break; }
        }
        if (!m) { err = "w3dmf9: el objeto no volvio a la escena"; return false; }
        printf("      [w3dmf9] tras abrir el .w3d 'del futuro': '%s' verts=%d caras=%d | marcada como 'no cargo': %s\n",
               m->name.c_str(), m->vertexSize, (int)m->faces3d.size(),
               m->w3dmForeign.notLoaded ? "SI OK" : "NO <-- MAL");
        if (m->vertexSize != 0) { printf("      [w3dmf9] (la malla cargo: el lector deberia haberla rechazado)\n"); ok = false; }
        if (!m->w3dmForeign.notLoaded) ok = false;

        // --- y guardar encima TIENE que negarse, sin tocar el archivo ----------
        const std::string proj2 = dir + "/proy2.w3d";
        const bool saved = SaveW3D(proj2);
        printf("      [w3dmf9] guardar la escena degradada: %s\n", saved ? "SE COMPLETO <-- MAL" : "FRENADO OK");
        if (saved) ok = false;

        // --- el .w3d original sigue entero (la geometria del usuario esta) -----
        {
            std::vector<W3dZipEntry> ents;
            size_t now = 0; bool is = false;
            if (W3dZipRead(proj, &ents))
                for (size_t i = 0; i < ents.size(); i++)
                    if (ents[i].name == nameGeo) { is = true; now = ents[i].data.size(); }
            printf("      [w3dmf9] el .w3d de origen: '%s' %s (%d bytes, eran %d)\n",
                   nameGeo.c_str(), is ? "intact" : "DESAPARECIO <-- MAL", (int)now, (int)bytesGeo);
            if (!is || now != bytesGeo) ok = false;
        }
        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "w3dmf9: un .w3dm que no se pudo leer se sigue horneando vacio al guardar"; return false; }
        printf("      [w3dmf9] OK\n");
        return true;
    }

    // ========================================================================
    //  w3dmf10: importar por el MENU en la ESCENA POR DEFECTO deja 'origin'
    //           y el .w3d guardado sale con su EXTERNALS.txt
    // ------------------------------------------------------------------------
    //  Es w3dmf2 llevado hasta el final (el archivo en el disco). La marca de
    //  'origin' se hacia recorriendo SOLO los hijos DIRECTOS de Scene Collection,
    //  pero los tres importadores cuelgan de CollectionActive, que en la escena
    //  por defecto es la "Coleccion" HIJA: la malla quedaba sin origen y el .w3d
    //  salia sin EXTERNALS.txt. NADA de RestartScene aca: en la escena
    //  reiniciada CollectionActive == SceneCollection y el bug no aparece.
    // ========================================================================
    if (cmd == "w3dmf10") {
        extern bool SaveW3D(const std::string&);
        extern std::string w3dPath;
        std::string dir = W3dDebugFile("w3dmf10") + "_dir";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::string obj = dir + "/piramide.obj";
        {
            FILE* fp = fopen(obj.c_str(), "wb");
            if (!fp) { err = "w3dmf10: no pude escribir el .obj de prueba"; return false; }
            fputs("o Piramide\n"
                  "v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nv 0 2 0\n"
                  "f 1 2 3\nf 1 3 4\nf 1 5 2\nf 2 5 3\nf 3 5 4\nf 4 5 1\n", fp);
            fclose(fp);
        }
        PlayAnimation = false;
        bool ok = true;
        printf("      [w3dmf10] escena por defecto: CollectionActive %s\n",
               (CollectionActive == SceneCollection) ? "== Scene Collection (escena REINICIADA: el test perderia sentido) <-- MAL"
                                                     : "!= Scene Collection (la Coleccion hija: la escena del usuario) OK");
        if (CollectionActive == SceneCollection) ok = false;

        if (!ImportModelByExtension(obj)) { err = "w3dmf10: el import fallo"; return false; }

        // la malla importada quedo colgada de la COLECCION, no de la raiz
        Mesh* imp = NULL; bool underRootDirect = false;
        {
            std::vector<Object*> all; W3dAllObjects(SceneCollection, all);
            for (size_t i = 0; i < all.size(); i++) {
                if (!all[i] || all[i]->getType() != ObjectType::mesh) continue;
                if (((Mesh*)all[i])->origin == obj) { imp = (Mesh*)all[i]; break; }
            }
            if (imp) for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
                if (SceneCollection->Childrens[i] == (Object*)imp) underRootDirect = true;
        }
        printf("      [w3dmf10] malla con origen='%s': %s | colgada del top level de Scene Collection: %s\n",
               obj.c_str(), imp ? "ENCONTRADA OK" : "NINGUNA <-- MAL", underRootDirect ? "si" : "no (cuelga de la Coleccion)");
        if (!imp) ok = false;

        // y el guardado lo tiene que contar: EXTERNALS.txt con el renglon del .obj
        const std::string proj = dir + "/proy.w3d";
        w3dPath = "";
        if (!SaveW3D(proj)) { err = "w3dmf10: fallo el guardado"; return false; }
        {
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(proj, &ents)) { err = "w3dmf10: no pude leer el .w3d guardado"; return false; }
            std::string ext;
            for (size_t i = 0; i < ents.size(); i++)
                if (ents[i].name == "EXTERNALS.txt")
                    ext.assign(ents[i].data.empty() ? "" : (const char*)&ents[i].data[0], ents[i].data.size());
            const bool names = !ext.empty() && ext.find("piramide.obj") != std::string::npos;
            printf("      [w3dmf10] EXTERNALS.txt en el .w3d: %s (%d bytes) | nombra el .obj: %s\n",
                   ext.empty() ? "NO ESTA <-- MAL" : "is", (int)ext.size(), names ? "OK" : "NO <-- MAL");
            if (!names) ok = false;
        }
        w3dPath = "";
        std::filesystem::remove_all(dir, ec);
        if (!ok) { err = "w3dmf10: importar por el menu en la escena por defecto sigue sin dejar constancia del origen"; return false; }
        printf("      [w3dmf10] OK\n");
        return true;
    }

    handled = false;
    return false;
}
