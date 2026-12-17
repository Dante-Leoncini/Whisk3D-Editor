#include "Helpers.h"
#include <filesystem>
#include "w3dFilesystem.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Timeline.h"
#include "ViewPorts/ViewPort3D.h"
#include "WhiskUI/objects/UI.h"
#include "WhiskUI/objects/Image2D.h"
#include "io/SaveVersion.h"
#include "io/W3dZip.h"
#include "io/W3dMesh.h"
#include "io/W3dContainer.h"
#include <set>
#include <algorithm>
#include "WhiskUI/io/UI2DFormat.h"
#include "objects/Instance.h"
#include "objects/Mirror.h"
#include "objects/Curve.h"
#include "objects/Camera.h"
#include "WhiskUI/objects/Rect2D.h"
#include "objects/Empty.h"
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "objects/Armature.h"
#include "animation/SkeletalAnimation.h"
#include "variables.h"
#include <cstdio>

// puntos de control de una malla = POSICIONES UNICAS (bytes exactos, la misma clave que usa el
// .w3dm). Es lo que el usuario cuenta como "vertices": un cubo tiene 8, no 24.
static int QsUniquePoints(const Mesh* m) {
    if (!m || !m->vertex || m->vertexSize <= 0) return -1;
    std::set<std::string> u;
    for (int i = 0; i < m->vertexSize; i++) u.insert(std::string((const char*)&m->vertex[i*3], 12));
    return (int)u.size();
}

// fabrica un .w3d "VIEJO": el mismo proyecto SIN los bloques "topologia" (asi abrian los
// proyectos guardados antes de esta version). Se escribe en la MISMA carpeta para que las
// rutas relativas a models/*.glb sigan resolviendo.
static bool QsRemoveTopology(const std::string& src, const std::string& dst) {
    std::string s; if (!QsReadText(src, s)) return false;
    for (;;) {
        size_t p = s.find("\"topology\""); if (p == std::string::npos) break;
        size_t ab = s.find('{', p); if (ab == std::string::npos) break;
        int prof = 0; size_t q = ab;
        for (; q < s.size(); q++) { if (s[q] == '{') prof++; else if (s[q] == '}') { prof--; if (prof == 0) break; } }
        if (q >= s.size()) break;
        size_t start = p;
        while (start > 0 && s[start-1] != ',') start--;   // atras hasta la coma que lo separa del campo anterior
        if (start > 0) start--;                          // ... y comersela
        s.erase(start, q + 1 - start);
    }
    return QsWriteText(dst, s);
}
// fabrica un .w3d con la topologia INCONSISTENTE: duplica la primera cara -> sobran triangulos
// respecto del .glb. Tiene que caer al fallback (malla triangulada) sin romper nada.
static bool QsBreakTopology(const std::string& src, const std::string& dst) {
    std::string s; if (!QsReadText(src, s)) return false;
    size_t p = s.find("\"faces\":"); if (p == std::string::npos) return false;
    size_t ab = s.find('[', p); if (ab == std::string::npos) return false;
    size_t c0 = s.find('[', ab + 1); if (c0 == std::string::npos) return false;
    size_t c1 = s.find(']', c0);     if (c1 == std::string::npos) return false;
    std::string face = s.substr(c0, c1 + 1 - c0);
    s.insert(c1 + 1, ", " + face);
    return QsWriteText(dst, s);
}

bool ScriptSerializationCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // ---- armsave [prefijo]: ROUND-TRIP del .w3d con ARMATURE (Fase 3). Escena sintetica: armature
    //      autorado (3 huesos: cadena conectada + 1 suelto) + clip con keyframes + cubo con vertex
    //      groups y modificador Armature. Guarda -> reabre -> verifica TODO -> re-guarda -> compara
    //      BYTE A BYTE los dos .w3d. Retrocompat: un .w3d sin armature abre igual (no se testea aca:
    //      lo cubren los proyectos existentes). ----
    // ---- quadsave [prefijo]: PERSISTENCIA DE LA GEOMETRIA (guardar el .w3d y
    //      reabrirlo). El resultado esperado es modelar con poligonos, guardar y que al reabrir
    //      la geometria siga teniendo LOS MISMOS poligonos... y ahora tambien las capas UV, los
    //      colores, las costuras, los bordes marcados y la geometria suelta.
    //      Desde la etapa 3 la geometria viaja en meshes/*.w3dm (los poligonos son NATIVOS) y el
    //      GLB quedo SOLO para importar/exportar. Cubre:
    //        1) cubo del editor: 24 render-verts / 6 quads / 12 aristas
    //        2) round-trip BYTE A BYTE del .w3d
    //        3) malla MIXTA: 6 quads + 1 ngon de 5 corners en un SEGUNDO mesh part
    //        4) MIGRACION: un .w3d del corpus con la geometria en GLB + bloque "topologia" abre
    //           con sus poligonos y al guardar queda convertido a .w3dm
    //        5) el mismo .w3d SIN "topologia" y con "topologia" ROTA: abren triangulados (lo ya
    //           perdido no se resucita) pero abren, y tambien migran
    //        6) vertex anim: los render-verts quedan 1:1 y los keyframes entran DIRECTO
    //        7) LA MALLA CON TODO (T3.1): dos capas UV, dos de color, seams, sharps, normales
    //           propias, geometria suelta, mesh parts, vertex groups y UV groups sobreviven el
    //           guardar/reabrir del EDITOR (no solo el round-trip del formato, que lo mide 'w3dm')
    if (cmd == "quadsave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("quadsave");
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        bool ok = true;

        // ================= 1) CUBO: 6 quads =================
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        RestartScene();
        PlayAnimation = false;
        { Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
          m->name = "QuadCubo"; m->GenerateRender(); }
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(f1)) { err = "quadsave: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);
        Mesh* r1 = QsFindMesh("QuadCubo");
        if (!r1) { err = "quadsave: la malla no volvio del .w3d"; return false; }
        int quads = 0, bad = 0;
        for (size_t f = 0; f < r1->faces3d.size(); f++) {
            const MeshFace& F = r1->faces3d[f];
            if (F.idx.size() != 4) { bad++; continue; }
            bool dist = true; // los 4 indices distintos
            for (int a = 0; a < 4 && dist; a++) for (int b = a + 1; b < 4; b++) if (F.idx[a] == F.idx[b]) { dist = false; break; }
            if (!dist) bad++; else quads++;
        }
        printf("      [quadsave] cubo reabierto: verts=%d (esperado 24) faces3d=%d (esperado 6) quads=%d caras-malas=%d edges=%d (esperado 12)\n",
               r1->vertexSize, (int)r1->faces3d.size(), quads, bad, (int)(r1->edges.size()/2));
        if (r1->vertexSize != 24 || (int)r1->faces3d.size() != 6 || quads != 6 || bad != 0 || (int)(r1->edges.size()/2) != 12) ok = false;

        // ================= 2) round-trip BYTE A BYTE =================
        if (!SaveW3D(f2)) { err = "quadsave: fallo el guardado 2"; return false; }
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "quadsave: no pude releer los .w3d"; return false; }
          W3dNormalizeProj(d2, f1, f2);   // la carpeta de assets generados lleva el nombre del proyecto
          bool equal = (d1.size() == d2.size()); size_t dif = 0;
          if (equal) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { equal = false; dif = i; break; }
          printf("      [quadsave] round-trip byte a byte: %s (%d vs %d bytes)\n", equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
          if (!equal && d1.size() == d2.size()) {
              size_t from = (dif > 40) ? dif - 40 : 0;
              std::string c1((const char*)&d1[from], (std::min)(d1.size() - from, (size_t)80));
              std::string c2((const char*)&d2[from], (std::min)(d2.size() - from, (size_t)80));
              printf("      [quadsave] 1: ...%s...\n      [quadsave] 2: ...%s...\n", c1.c_str(), c2.c_str());
          }
          if (!equal) ok = false; }

        // ============= 4/5) MIGRACION: los .w3d que traen la geometria en GLB =============
        //  Estos archivos YA NO SE PUEDEN FABRICAR guardando (hoy sale .w3dm), asi que viven
        //  versionados en el CORPUS DE ORO (Whisk3D/formato/corpus). Sin corpus la
        //  retrocompatibilidad seria una intencion; con corpus es un test que se pone rojo.
        if (!W3dSkipNoCorpus("quadsave", "4/5 (migracion de los .w3d con la geometria en GLB)")) {
            std::string corpus = W3dCorpusFile("v4_glb_quads.w3d");
            if (corpus.empty()) { err = "quadsave: falta formato/corpus/v4_glb_quads.w3d (corpus de oro)"; return false; }
            // -- 4) GLB + "topologia": abre con sus POLIGONOS y al guardar QUEDA EN .w3dm --
            OpenProjectNow(corpus);
            { Mesh* rc = QsFindMesh("Mixta");
              int nq = 0, ng = 0;
              if (rc) for (size_t f = 0; f < rc->faces3d.size(); f++) {
                  size_t n = rc->faces3d[f].idx.size(); if (n == 4) nq++; else if (n == 5) ng++; }
              printf("      [quadsave] corpus GLB+topologia: abre=%s verts=%d faces3d=%d quads=%d ngons=%d parts=%d\n",
                     rc?"OK":"MAL", rc?rc->vertexSize:-1, rc?(int)rc->faces3d.size():-1, nq, ng,
                     rc?(int)rc->materialsGroup.size():-1);
              if (!rc || nq != 6 || ng != 1 || (int)rc->materialsGroup.size() != 2) ok = false; }
            std::string fm = pref + "_migrado.w3d";
            if (!SaveW3D(fm)) { err = "quadsave: fallo el guardado del proyecto migrado"; return false; }
            { // el .glb NO viaja (meshes/ es carpeta EXCLUSIVA del editor: lo no referenciado se descarta)
              W3dZipReader z; bool hasW3dm = false, hasGlb = false;
              std::vector<std::string> ents;
              if (z.Open(fm)) z.List(ents);
              for (size_t i = 0; i < ents.size(); i++) {
                  const std::string& n = ents[i];
                  if (n.size() > 5 && n.compare(n.size()-5, 5, ".w3dm") == 0) hasW3dm = true;
                  if (n.size() > 4 && n.compare(n.size()-4, 4, ".glb")  == 0) hasGlb  = true; }
              printf("      [quadsave] tras guardar el migrado: mallas/*.w3dm=%s mallas/*.glb=%s\n",
                     hasW3dm?"si":"NO", hasGlb?"SI (mal)":"no");
              if (!hasW3dm || hasGlb) ok = false; }
            OpenProjectNow(fm);
            { Mesh* rc = QsFindMesh("Mixta");
              int nq = 0, ng = 0;
              if (rc) for (size_t f = 0; f < rc->faces3d.size(); f++) {
                  size_t n = rc->faces3d[f].idx.size(); if (n == 4) nq++; else if (n == 5) ng++; }
              printf("      [quadsave] migrado reabierto desde .w3dm: quads=%d ngons=%d parts=%d\n",
                     nq, ng, rc?(int)rc->materialsGroup.size():-1);
              if (!rc || nq != 6 || ng != 1 || (int)rc->materialsGroup.size() != 2) ok = false; }

            // -- 5) el MISMO .w3d sin "topologia" y con "topologia" ROTA: abren TRIANGULADOS --
            //     Lo que ya se habia perdido no se resucita (en el .glb no queda ningun registro de
            //     que dos triangulos eran un quad): la migracion corta la perdida hacia adelante.
            {
                const char* names[2] = { "sin topologia", "topology INCONSISTENTE" };
                std::string dsts[2] = { pref + "_viejo.w3d", pref + "_roto.w3d" };
                for (int c = 0; c < 2; c++) {
                    bool done = (c == 0) ? QsRemoveTopology(corpus, dsts[c]) : QsBreakTopology(corpus, dsts[c]);
                    if (!done) { err = "quadsave: no pude fabricar el .w3d de migracion"; return false; }
                    OpenProjectNow(dsts[c]);
                    Mesh* rv = QsFindMesh("Mixta");
                    int tri = 0, other = 0;
                    if (rv) for (size_t f = 0; f < rv->faces3d.size(); f++) {
                        if (rv->faces3d[f].idx.size() == 3) tri++; else other++; }
                    printf("      [quadsave] corpus %-24s -> abre=%s verts=%d tris=%d otras=%d (esperado TODO triangulado)\n",
                           names[c], rv?"OK":"MAL", rv?rv->vertexSize:-1, tri, other);
                    if (!rv || tri <= 0 || other != 0) ok = false;
                }
            }
        }

        // ================= 3) malla MIXTA: 6 quads + 1 NGON en un 2do mesh part =================
        std::string g1 = pref + "_mix1.w3d", g2 = pref + "_mix2.w3d";
        RestartScene();
        Mesh* mx = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        mx->name = "Mixta"; mx->GenerateRender();
        const int baseV = mx->vertexSize, NP = 5;   // pentagono (ngon de 5 corners)
        { const int nN = baseV + NP;
          GLfloat* v = new GLfloat[nN*3]; GLbyte* n = new GLbyte[nN*3];
          GLfloat* u = new GLfloat[nN*2]; GLubyte* c = new GLubyte[nN*4];
          for (int i = 0; i < baseV*3; i++) { v[i] = mx->vertex[i]; n[i] = mx->normals ? mx->normals[i] : (GLbyte)0; }
          for (int i = 0; i < baseV*2; i++) u[i] = mx->uv ? mx->uv[i] : 0.0f;
          for (int i = 0; i < baseV*4; i++) c[i] = mx->vertexColor ? mx->vertexColor[i] : (GLubyte)255;
          for (int k = 0; k < NP; k++) {
              float ang = 6.2831853f * (float)k / (float)NP;
              v[(baseV+k)*3+0] = cosf(ang); v[(baseV+k)*3+1] = 3.0f; v[(baseV+k)*3+2] = sinf(ang);
              n[(baseV+k)*3+0] = 0; n[(baseV+k)*3+1] = 127; n[(baseV+k)*3+2] = 0;
              u[(baseV+k)*2+0] = 0.5f + 0.5f*cosf(ang); u[(baseV+k)*2+1] = 0.5f + 0.5f*sinf(ang);
              for (int q = 0; q < 4; q++) c[(baseV+k)*4+q] = 255;
          }
          delete[] mx->vertex;      mx->vertex = v;
          delete[] mx->normals;     mx->normals = n;
          delete[] mx->uv;          mx->uv = u;
          delete[] mx->vertexColor; mx->vertexColor = c;
          mx->vertexSize = nN; }
        { MaterialGroup mg; mg.name = "Part2"; mg.material = mx->materialsGroup.empty() ? NULL : mx->materialsGroup[0].material;
          mx->materialsGroup.push_back(mg); }
        { MeshFace mf; mf.mat = 1; for (int k = 0; k < NP; k++) mf.idx.push_back(baseV + k);
          mf.smooth = 1;   // override de shading POR CARA (bloque "shade" del .w3d)
          mx->faces3d.push_back(mf); }
        mx->RegroupMeshParts(); mx->ComputeBorders(); mx->SyncCornerNormal();
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(g1)) { err = "quadsave: fallo el guardado de la malla mixta"; return false; }
        OpenProjectNow(g1);
        Mesh* rm = QsFindMesh("Mixta");
        if (!rm) { err = "quadsave: la malla mixta no volvio del .w3d"; return false; }
        { int nq = 0, ng = 0, other = 0, matNgon = -1, shNgon = -2;
          for (size_t f = 0; f < rm->faces3d.size(); f++) { size_t n = rm->faces3d[f].idx.size();
              if (n == 4) nq++; else if (n == 5) { ng++; matNgon = rm->faces3d[f].mat; shNgon = rm->faces3d[f].smooth; } else other++; }
          printf("      [quadsave] mixta reabierta: verts=%d (esperado %d) faces3d=%d quads=%d ngons=%d otras=%d meshParts=%d ngon.mat=%d ngon.shade=%d edges=%d (esperado 17)\n",
                 rm->vertexSize, baseV + NP, (int)rm->faces3d.size(), nq, ng, other, (int)rm->materialsGroup.size(), matNgon, shNgon, (int)(rm->edges.size()/2));
          if (rm->vertexSize != baseV + NP || (int)rm->faces3d.size() != 7 || nq != 6 || ng != 1 || other != 0 ||
              (int)rm->materialsGroup.size() != 2 || matNgon != 1 || shNgon != 1 || (int)(rm->edges.size()/2) != 17) ok = false; }
        if (!SaveW3D(g2)) { err = "quadsave: fallo el re-guardado de la malla mixta"; return false; }
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(g1, d1) || !w3dFileSystem::ReadFileBytes(g2, d2)) { err = "quadsave: no pude releer los .w3d de la mixta"; return false; }
          W3dNormalizeProj(d2, g1, g2);
          bool equal = (d1.size() == d2.size());
          if (equal) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { equal = false; break; }
          printf("      [quadsave] mixta round-trip byte a byte: %s (%d vs %d bytes)\n", equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
          if (!equal) ok = false; }

        // ================= 6) VERTEX ANIM: el orden de los render-verts tiene que quedar 1:1 ==========
        //  Antes vcount (24) nunca coincidia con vertexSize (36) y la anim se remapeaba POR POSICION en
        //  cada apertura. Ahora coinciden y el remapeo NO se dispara: si el orden reconstruido no fuera
        //  el del guardado, la anim quedaria mal EN SILENCIO. Por eso se compara frame a frame.
        std::string h1 = pref + "_va1.w3d";
        RestartScene();
        { extern void NewActiveVertexAnimation(Mesh*, VertexAnimation*);
          extern void AnimSelVertex(Mesh*, int);
          extern void VertexAnimInsertKeyframe();
          Mesh* va = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
          va->name = "AnimCubo"; va->GenerateRender();
          DeselectAll(); va->Select();
          VertexAnimation* an = new VertexAnimation(va, "VA"); an->target = va;
          NewActiveVertexAnimation(va, an);
          AnimSelVertex(va, (int)va->animations.size() - 1);
          std::vector<GLfloat> base(va->vertex, va->vertex + (size_t)va->vertexSize * 3);
          CurrentFrame = 1;  VertexAnimInsertKeyframe();
          for (int i = 0; i < va->vertexSize*3; i++) va->vertex[i] = base[i] * 2.0f;   // frame 10 = el doble
          CurrentFrame = 10; VertexAnimInsertKeyframe();
          for (int i = 0; i < va->vertexSize*3; i++) va->vertex[i] = base[i];
          CurrentFrame = 1; }
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(h1)) { err = "quadsave: fallo el guardado con vertex anim"; return false; }
        OpenProjectNow(h1);
        { Mesh* ra = QsFindMesh("AnimCubo");
          int vc = -1, fr = -1; float dBase = -1.0f, dDouble = -1.0f;
          if (ra && !ra->animations.empty() && ra->animations[0]) {
              VertexAnimation* an = ra->animations[0];
              vc = an->vcount; fr = (int)an->frames.size();
              if (fr >= 2 && an->frames[0]->positions && an->frames[1]->positions && vc == ra->vertexSize) {
                  dBase = 0.0f; dDouble = 0.0f;
                  const GLfloat* f1 = an->frames[0]->positions;
                  const GLfloat* f2 = an->frames[1]->positions;
                  for (int i = 0; i < ra->vertexSize*3; i++) {
                      float d1 = fabsf(f1[i] - ra->vertex[i]);            if (d1 > dBase)  dBase  = d1;    // pose base == geometria
                      float d2 = fabsf(f2[i] - 2.0f*f1[i]);               if (d2 > dDouble) dDouble = d2;  // frame 10 == 2x
                  }
              }
          }
          printf("      [quadsave] vertex anim: verts=%d (esperado 24) faces3d=%d (esperado 6) vcount=%d frames=%d maxDif(base)=%.5f maxDif(x2)=%.5f\n",
                 ra?ra->vertexSize:-1, ra?(int)ra->faces3d.size():-1, vc, fr, dBase, dDouble);
          if (!ra || ra->vertexSize != 24 || (int)ra->faces3d.size() != 6 || vc != 24 || fr != 2 ||
              dBase < 0.0f || dBase > 1e-4f || dDouble < 0.0f || dDouble > 1e-4f) ok = false; }

        // el remapeo POR CERCANIA (VertexAnimRemapByPosition) existia porque el GLB re-splitteaba
        // los verts. Con el .w3dm el split se reproduce exacto: los keyframes entran DIRECTO y el
        // remapeo NO se dispara. Si algun dia vuelve a dispararse, la anim quedaria "casi bien" y
        // nadie se enteraria: por eso se cuenta y se exige CERO.
        { extern int g_w3dVaRemaps;
          printf("      [quadsave] remapeos por cercania de posicion al abrir: %d (esperado 0)\n", g_w3dVaRemaps);
          if (g_w3dVaRemaps != 0) ok = false;
          if (!W3dSkipNoCorpus("quadsave", "6 (vertex anim vieja en GLB: el remapeo por cercania)")) {
            // ...y el gemelo: un .w3d VIEJO de verdad (vertex anim + GLB SIN el bloque "topologia").
            // Antes el import del GLB re-splitteaba los verts (24 -> 45) y solo el remapeo por cercania
            // salvaba la animacion; con el import indexado (las esquinas de un mismo vertice del glTF
            // comparten su vertice de render) el GLB vuelve con sus 24 verts y la animacion entra
            // DIRECTO. Lo que se exige: que abra con la animacion ALINEADA (por cualquiera de los dos
            // caminos) y que despues de migrar el remapeo no vuelva a hacer falta.
            std::string cva = W3dCorpusFile("v4_glb_vertexanim.w3d");
            if (cva.empty()) { err = "quadsave: falta formato/corpus/v4_glb_vertexanim.w3d (corpus de oro)"; return false; }
            std::string oldCva = pref + "_va_viejo.w3d";
            if (!QsRemoveTopology(cva, oldCva)) { err = "quadsave: no pude fabricar el .w3d de vertex anim viejo"; return false; }
            g_w3dVaRemaps = 0;
            OpenProjectNow(oldCva);
            int old = g_w3dVaRemaps;
            Mesh* rOld = QsFindMesh("AnimCubo");
            const bool alignedOld = rOld && !rOld->animations.empty() && rOld->animations[0] &&
                                       rOld->animations[0]->vcount == rOld->vertexSize;
            std::string hm = pref + "_va_migrada.w3d";
            if (!SaveW3D(hm)) { err = "quadsave: fallo el guardado de la vertex anim migrada"; return false; }
            g_w3dVaRemaps = 0;
            OpenProjectNow(hm);
            Mesh* rv = QsFindMesh("AnimCubo");
            int vc = (rv && !rv->animations.empty() && rv->animations[0]) ? rv->animations[0]->vcount : -1;
            printf("      [quadsave] corpus vertex anim en GLB: remapeos al abrirlo=%d, alineada al abrir=%s | ya migrado=%d (esperado 0) vcount=%d/%d\n",
                   old, alignedOld ? "si" : "NO", g_w3dVaRemaps, vc, rv?rv->vertexSize:-1);
            if (!alignedOld || g_w3dVaRemaps != 0 || !rv || vc != rv->vertexSize) ok = false; }
        }

        // ============== 7) LA MALLA CON TODO, POR EL FLUJO REAL DEL EDITOR (T3.1) ==============
        //  'w3dm' ya prueba que el FORMATO va y vuelve exacto. Esta prueba guarda el proyecto completo y lo vuelve a abrir. La comparacion es el .w3dm de la
        //  malla ANTES de guardar contra el de la malla RECARGADA: si algo se perdio en el camino
        //  (el guardado, el zip, el lector, el cierre del editor) los bytes no dan.
        {
            std::string t1 = pref + "_todo1.w3d", t2 = pref + "_todo2.w3d";
            Mesh* orig = W3dmMeshWithAll();     // hace RestartScene por dentro
            std::string name = orig->name;
            std::string before;
            W3dMeshWrite(orig, before, 0);
            const int nUV = (int)orig->uvMaps.size(), nCol = (int)orig->colorLayers.size();
            const int nSh = (int)orig->sharpEdges.size(), nSe = (int)orig->seamEdges.size();
            const int nLE = (int)(orig->looseEdges.size()/2), nLV = (int)orig->looseVerts.size();
            const int nPa = (int)orig->materialsGroup.size(), nVG = (int)orig->vertexGroups.size();
            const int nUG = (int)orig->uvGroups.size();
            DeselectAll(); ActiveObj = NULL;
            if (!SaveW3D(t1)) { err = "quadsave: fallo el guardado de la malla con todo"; return false; }
            OpenProjectNow(t1);
            Mesh* rt = QsFindMesh(name);
            if (!rt) { err = "quadsave: la malla con todo no volvio del .w3d"; return false; }
            std::string after;
            W3dMeshWrite(rt, after, 0);
            bool equal = (before == after);
            printf("      [quadsave] malla con TODO: capasUV=%d/%d capasCol=%d/%d sharp=%d/%d seam=%d/%d loose=%d/%d y %d/%d parts=%d/%d vg=%d/%d uvg=%d/%d\n",
                   (int)rt->uvMaps.size(), nUV, (int)rt->colorLayers.size(), nCol,
                   (int)rt->sharpEdges.size(), nSh, (int)rt->seamEdges.size(), nSe,
                   (int)(rt->looseEdges.size()/2), nLE, (int)rt->looseVerts.size(), nLV,
                   (int)rt->materialsGroup.size(), nPa, (int)rt->vertexGroups.size(), nVG,
                   (int)rt->uvGroups.size(), nUG);
            printf("      [quadsave] malla con TODO, geometria antes/despues del .w3d: %s (%d vs %d bytes)\n",
                   equal ? "IDENTICA" : "DIFIERE", (int)before.size(), (int)after.size());
            if (!equal) {
                size_t i = 0; while (i < before.size() && i < after.size() && before[i] == after[i]) i++;
                size_t d = (i > 60) ? i - 60 : 0;
                printf("      [quadsave] antes  : ...%s...\n      [quadsave] despues: ...%s...\n",
                       before.substr(d, 120).c_str(), after.substr(d, 120).c_str());
                ok = false;
            }
            if ((int)rt->uvMaps.size() != nUV || (int)rt->colorLayers.size() != nCol ||
                (int)rt->sharpEdges.size() != nSh || (int)rt->seamEdges.size() != nSe ||
                (int)(rt->looseEdges.size()/2) != nLE || (int)rt->looseVerts.size() != nLV ||
                (int)rt->materialsGroup.size() != nPa || (int)rt->vertexGroups.size() != nVG ||
                (int)rt->uvGroups.size() != nUG) ok = false;
            // y el .w3d entero re-guardado tiene que dar los MISMOS bytes
            if (!SaveW3D(t2)) { err = "quadsave: fallo el re-guardado de la malla con todo"; return false; }
            { std::vector<unsigned char> d1, d2;
              if (!w3dFileSystem::ReadFileBytes(t1, d1) || !w3dFileSystem::ReadFileBytes(t2, d2)) { err = "quadsave: no pude releer los .w3d de la malla con todo"; return false; }
              W3dNormalizeProj(d2, t1, t2);
              bool ig = (d1.size() == d2.size());
              if (ig) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { ig = false; break; }
              printf("      [quadsave] malla con TODO round-trip byte a byte: %s (%d vs %d bytes)\n",
                     ig?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
              if (!ig) ok = false; }
        }

        // ====== 8) MALLA IMPORTADA: la geometria SE HORNEA y el origen es solo informativo ======
        //  Era el agujero mas grande que quedaba: una malla traida de un .obj/.wobj guardaba SOLO
        //  "archivo": "ext:/donde/estaba.obj". Mover ese archivo (o mandarle el .w3d a otro) dejaba
        //  la malla VACIA: el proyecto NO era autocontenido. Ahora la malla carga SIEMPRE de
        //  "geometria" (interna) y "origen" queda para reimportar del original; si falta, se avisa
        //  y no pasa nada.
        if (!W3dSkipNoCorpus("quadsave", "8 (malla importada de un .w3d viejo con origen externo)")) {
            std::string legacy = W3dCorpusFile("v4_modelo_externo.w3d");
            if (legacy.empty()) { err = "quadsave: falta formato/corpus/v4_modelo_externo.w3d (corpus de oro)"; return false; }
            OpenProjectNow(legacy);
            Mesh* mi = QsFindMesh("Piramide");
            // se cuentan PUNTOS DE CONTROL (posiciones unicas) y caras, no render-verts: el
            // vertice de render es un detalle de la GPU y su cantidad cambia a proposito al
            // rehacerse el merge (que es justo lo que el .w3dm reproduce en vez de guardar).
            int v0 = QsUniquePoints(mi), f0 = mi ? (int)mi->faces3d.size() : -1;
            std::string fi = pref + "_importada.w3d";
            if (!mi || !SaveW3D(fi)) { err = "quadsave: no pude migrar la malla importada"; return false; }
            // el .w3dm esta adentro y el origen quedo como referencia EXTERNA
            bool hasW3dm = false, hasOrigin = false;
            { W3dZipReader z; std::vector<std::string> ents;
              if (z.Open(fi)) z.List(ents);
              for (size_t i = 0; i < ents.size(); i++)
                  if (ents[i].size() > 5 && ents[i].compare(ents[i].size()-5, 5, ".w3dm") == 0) hasW3dm = true;
              std::vector<unsigned char> pj;
              if (z.IsOpen() && z.Read("project.json", pj) && !pj.empty()) {
                  std::string t((const char*)&pj[0], pj.size());
                  hasOrigin = (t.find("\"origin\": \"ext:") != std::string::npos); } }
            // y ahora el caso que importa: el archivo de origen YA NO ESTA
            std::string fx = pref + "_importada_sin_origen.w3d";
            { std::string t;
              if (!QsReadText(fi, t)) { err = "quadsave: no pude releer el .w3d de la malla importada"; return false; }
              size_t p = t.find("\"origin\": \"ext:");
              if (p == std::string::npos) { err = "quadsave: el .w3d migrado no trae 'origen'"; return false; }
              size_t a = t.find(':', p + 12) + 1, b = t.find('"', a);
              t.replace(a, b - a, "/no/existe/piramide.wobj");
              if (!QsWriteText(fx, t)) { err = "quadsave: no pude fabricar el .w3d sin origen"; return false; } }
            OpenProjectNow(fx);
            Mesh* mx2 = QsFindMesh("Piramide");
            int v1 = QsUniquePoints(mx2), f1b = mx2 ? (int)mx2->faces3d.size() : -1;
            printf("      [quadsave] malla importada: al migrar hay .w3dm=%s y 'origen' externo=%s | con el origen BORRADO: puntos=%d/%d caras=%d/%d\n",
                   hasW3dm?"si":"NO", hasOrigin?"si":"NO", v1, v0, f1b, f0);
            if (!hasW3dm || !hasOrigin || v0 <= 0 || v1 != v0 || f1b != f0) ok = false;
        }

        if (!ok) { err = "quadsave: la geometria NO sobrevive entera al guardar/reabrir el .w3d"; return false; }
        printf("      [quadsave] OK (poligonos, capas, costuras y geometria suelta sobreviven el .w3d; los .w3d con GLB migran a .w3dm al guardar)\n");
        return true;
    }
    if (cmd == "armsave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("armsave");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        RestartScene(); // escena limpia y deterministica
        PlayAnimation = false;
        // --- armature autorado: root->child conectados + "suelto" sin padre ---
        Armature* a = new Armature(NULL, Vector3(0,0,0)); a->name = "Rig";
        { W3dBone r; r.name = "root";   r.parent = -1; r.head = Vector3(0,0,0);       r.tail = Vector3(0,1,0);       a->bones.push_back(r); }
        { W3dBone c; c.name = "child";  c.parent = 0;  c.head = Vector3(0,1,0);       c.tail = Vector3(0,2,0);       a->bones.push_back(c); }
        { W3dBone s2; s2.name = "suelto"; s2.parent = -1; s2.head = Vector3(0.5f,0.25f,0); s2.tail = Vector3(1,0.25f,0); a->bones.push_back(s2); }
        // --- clip con keyframes de rotacion en el child ---
        CreateAnimation(a);
        SkeletalAnimation* an = a->animations[a->activeAnim];
        an->name = "Wave"; an->FrameRate = 24; an->startFrame = 1; an->endFrame = 20;
        { BoneTrack& tr = an->TrackOf(1);
          { AnimProperty& ap = tr.PropertyOf(AnimRotation, AnimZ); SetKeyCurve(ap, 1, 0.0f); SetKeyCurve(ap, 10, 45.0f); SetKeyCurve(ap, 20, 0.0f); } }
        PrepareAuthoredSkin(a);
        // --- cubo con grupos por nombre + modificador Armature ---
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Cuerpo";
        m->GenerateRender();
        WeightPaintEnsureMap(m);
        VertexGroup* vgr = new VertexGroup("root");
        VertexGroup* vgc = new VertexGroup("child");
        { std::vector<char> done(m->vertexSize, 0);
          for (int i = 0; i < m->vertexSize; i++) {
              int cp = (i < (int)m->vertCtrlPoint.size()) ? m->vertCtrlPoint[i] : -1;
              if (cp < 0 || cp >= (int)done.size() || done[cp]) continue;
              done[cp] = 1;
              if (m->vertex[i*3+1] > 0.0f) { vgc->verts.push_back(cp); vgc->weights.push_back(1.0f); }
              else                          { vgr->verts.push_back(cp); vgr->weights.push_back(0.75f); }
          } }
        m->vertexGroups.push_back(vgr); m->vertexGroups.push_back(vgc);
        { Modifier* md = new Modifier(ModifierType::Armature, ModifierTypeName(ModifierType::Armature));
          md->target = (Object*)a; m->modifiers.push_back(md); }
        m->skinArmature = a;
        int nCPr = (int)vgr->verts.size(), nCPc = (int)vgc->verts.size();
        DeselectAll(); ActiveObj = NULL;
        // --- guardar 1 ---
        extern bool SaveW3D(const std::string&);
        if (!SaveW3D(f1)) { err = "armsave: fallo el guardado 1"; return false; }
        // --- reabrir ---
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(f1);
        // --- verificar lo recargado ---
        bool ok = true;
        Armature* a2 = NULL; Mesh* m2 = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::armature && o->name == "Rig") a2 = (Armature*)o;
              if (o->getType() == ObjectType::mesh && o->name == "Cuerpo") m2 = (Mesh*)o;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!a2 || !m2) { err = "armsave: no se recargaron el armature y/o la malla"; return false; }
        bool bonesOk = (a2->bones.size() == 3 && a2->bones[0].name == "root" && a2->bones[1].name == "child" &&
                        a2->bones[2].name == "suelto" && a2->bones[1].parent == 0 && a2->bones[2].parent == -1 &&
                        fabsf(a2->bones[1].head.y - 1.0f) < 1e-6f && fabsf(a2->bones[2].tail.x - 1.0f) < 1e-6f);
        bool skinOk = a2->skinAuthored && a2->bones[1].hasSkin;
        bool animOk = (a2->animations.size() == 1 && a2->animations[0]->name == "Wave" &&
                       a2->animations[0]->endFrame == 20 && !a2->animations[0]->tracks.empty() &&
                       a2->animations[0]->tracks[0].bone == 1);
        int keys = 0;
        if (animOk) for (size_t p = 0; p < a2->animations[0]->tracks[0].Properties.size(); p++)
            keys += (int)a2->animations[0]->tracks[0].Properties[p].keyframes.size();
        bool modOk = (m2->skinArmature == a2) && !m2->modifiers.empty();
        int g2r = -1, g2c = -1;
        for (size_t g = 0; g < m2->vertexGroups.size(); g++) {
            if (m2->vertexGroups[g]->name == "root") g2r = (int)g;
            if (m2->vertexGroups[g]->name == "child") g2c = (int)g;
        }
        bool vgOk = (g2r >= 0 && g2c >= 0 &&
                     (int)m2->vertexGroups[g2r]->verts.size() == nCPr &&
                     (int)m2->vertexGroups[g2c]->verts.size() == nCPc &&
                     !m2->vertexGroups[g2r]->weights.empty() && fabsf(m2->vertexGroups[g2r]->weights[0] - 0.75f) < 1e-5f);
        printf("      [armsave] recarga: bones=%s skinAutorado=%s anim=%s (keys=%d, esperado 3) mod/skinArm=%s vgroups=%s (%d+%d CPs)\n",
               bonesOk?"OK":"MAL", skinOk?"OK":"MAL", animOk?"OK":"MAL", keys, modOk?"OK":"MAL", vgOk?"OK":"MAL", nCPr, nCPc);
        if (!bonesOk || !skinOk || !animOk || keys != 3 || !modOk || !vgOk) ok = false;
        // el rig recargado DEFORMA (posando el child, como rigtest pero liviano)
        CurrentFrame = 1; m2->lastSkinFrame = -999999; a2->lastPoseFrame = -999999;
        SkinMesh(m2);
        EvaluatePoseSkeleton(a2, CurrentFrame);
        a2->bones[1].poseR = Vector3(0, 0, 90); a2->poseDirty = true; m2->lastSkinFrame = -999999;
        SkinMesh(m2);
        float maxDef = 0;
        if (m2->skinVertex) for (int i = 0; i < m2->vertexSize*3; i++) { float d = fabsf(m2->skinVertex[i] - m2->vertex[i]); if (d > maxDef) maxDef = d; }
        printf("      [armsave] el rig recargado deforma: maxDelta=%.3f (esperado > 0.5)\n", maxDef);
        if (maxDef < 0.5f) ok = false;
        // --- guardar 2 y comparar BYTE A BYTE ---
        if (!SaveW3D(f2)) { err = "armsave: fallo el guardado 2"; return false; }
        std::vector<unsigned char> d1, d2;
        if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "armsave: no pude releer los .w3d"; return false; }
        W3dNormalizeProj(d2, f1, f2);   // la carpeta de assets generados lleva el nombre del proyecto
        bool equal = (d1.size() == d2.size());
        size_t dif = 0;
        if (equal) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { equal = false; dif = i; break; }
        printf("      [armsave] round-trip byte a byte: %s (%d vs %d bytes%s)\n",
               equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size(),
               equal?"":" -> ver contexto abajo");
        if (!equal && d1.size() == d2.size()) {
            size_t from = (dif > 40) ? dif - 40 : 0;
            std::string c1((const char*)&d1[from], (std::min)(d1.size() - from, (size_t)80));
            std::string c2((const char*)&d2[from], (std::min)(d2.size() - from, (size_t)80));
            printf("      [armsave] 1: ...%s...\n      [armsave] 2: ...%s...\n", c1.c_str(), c2.c_str());
        }
        if (!equal) ok = false;
        if (!ok) { err = "armsave: el round-trip del armature fallo"; return false; }
        printf("      [armsave] OK (armature + clip + modificador + pesos: guardan, reabren y re-guardan identico)\n");
        return true;
    }
    // =======================================================================
    //  LAS CURVAS DE ANIMACION DE OBJETO (lo que)
    //
    //  NO ERA UNA REGRESION: "AnimationObjects" y "SceneAnimations" no aparecian
    //  NI UNA VEZ en el guardado, y el lector solo las LIMPIABA. O sea que el
    //  camino POR DEFECTO del timeline (ActiveAnimKind 0, animacion de ESCENA)
    //  nunca se persistio. Estos tests fijan eso para que no vuelva a pasar.
    // =======================================================================

    // ---- animsave [prefijo] : ROUND-TRIP EXACTO de las curvas de un objeto.
    //      Anima pos (X/Y/Z), rotacion y escala con keyframes de los TRES tipos de
    //      interpolacion (constante/lineal/bezier), los CINCO tipos de handle y los
    //      cuatro offsets movidos a mano. Guarda, reabre y compara CADA keyframe
    //      campo por campo con IGUALDAD EXACTA de float (no epsilon): los valores
    //      estan elegidos para que el "%g" de 6 cifras NO los pueda representar, asi
    //      que si la precision del JSON se rompe, este test se pone rojo.
    if (cmd == "animsave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("animsave");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Animado"; m->GenerateRender();
        DeselectAll(); ActiveObj = NULL;
        InitSceneAnimations();
        SceneAnimations[0]->startFrame = 3; SceneAnimations[0]->endFrame = 77; SceneAnimations[0]->fps = 24;
        AnimLoadActiveRange();

        struct KDef { int prop, comp, frame, interp, htype; float v, inDF, inDV, outDF, outDV; };
        static const KDef kdefs[] = {
            // pos X: los tres tipos de interpolacion en la misma curva
            { AnimPosition, AnimX,  3, KfBezier,   HFree,        3.14159265f,  -2.3456789f,  0.987654321f, 1.75e-3f,  -7.1234567f },
            { AnimPosition, AnimX, 40, KfLinear,   HAligned,     2.71828183f,  -1.1111111f, -1.23456e-5f,  4.4444444f, 9.87654321f },
            { AnimPosition, AnimX, 77, KfConstant, HAuto,        1.41421356f,   0.0f,        0.0f,         0.0f,       0.0f },
            // pos Y / Z: cada componente con sus PROPIOS frames (curvas independientes)
            { AnimPosition, AnimY,  3, KfBezier,   HAutoClamped, -1.23456789e-4f, -1.0f, 2.0f, 3.0f, -4.0f },
            { AnimPosition, AnimZ, 12, KfBezier,   HVector,      1234.56789f,   5.5f, -6.25f, 7.125f, 8.0625f },
            // rotacion Z (grados) y escala X
            { AnimRotation, AnimZ,  3, KfLinear,   HFree,        359.999969f,  -3.0f,  1.5f,  3.0f, -1.5f },
            { AnimRotation, AnimZ, 50, KfBezier,   HAligned,    -180.111115f,  -2.5f,  0.25f, 2.5f, -0.25f },
            { AnimScale,    AnimX,  3, KfConstant, HAuto,         0.333333343f, 0.0f, 0.0f, 0.0f, 0.0f },
            { AnimScale,    AnimX, 60, KfBezier,   HFree,         2.66666675f, -1.0e-7f, 1.0e7f, 1.0e-7f, -1.0e7f },
        };
        const int nK = (int)(sizeof(kdefs) / sizeof(kdefs[0]));
        {
            AnimationObject ao; ao.obj = (Object*)m; ao.FirstKeyFrame = 0; ao.LastKeyFrame = 0;
            for (int i = 0; i < nK; i++) {
                AnimProperty& ap = ListProperty(ao.Properties, kdefs[i].prop, kdefs[i].comp);
                keyFrame kf;
                kf.frame = kdefs[i].frame; kf.value = kdefs[i].v;
                kf.Interpolation = kdefs[i].interp; kf.handleType = kdefs[i].htype;
                kf.inDF = kdefs[i].inDF; kf.inDV = kdefs[i].inDV;
                kf.outDF = kdefs[i].outDF; kf.outDV = kdefs[i].outDV;
                ap.keyframes.push_back(kf);
            }
            for (size_t p = 0; p < ao.Properties.size(); p++) ao.Properties[p].SortKeyFrames();
            ao.UpdateFirstLastFrame();
            AnimationObjects.push_back(ao);
        }
        if (!SaveW3D(f1)) { err = "animsave: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);

        bool ok = true;
        // las curvas de la escena ACTIVA vuelven al global AnimationObjects (invariante del swap)
        AnimationObject* r = NULL;
        for (size_t i = 0; i < AnimationObjects.size(); i++)
            if (AnimationObjects[i].obj && AnimationObjects[i].obj->name == "Animado") r = &AnimationObjects[i];
        if (!r) {
            printf("      [animsave] el objeto animado NO volvio con curvas (AnimationObjects=%d)\n",
                   (int)AnimationObjects.size());
            err = "animsave: la animacion de objeto no se guardo (es EL bug reportado)";
            return false;
        }
        int compared = 0, bad = 0;
        for (int i = 0; i < nK; i++) {
            const AnimProperty* ap = NULL;
            for (size_t p = 0; p < r->Properties.size(); p++)
                if (r->Properties[p].Property == kdefs[i].prop && r->Properties[p].component == kdefs[i].comp)
                    ap = &r->Properties[p];
            const keyFrame* kf = NULL;
            if (ap) for (size_t k = 0; k < ap->keyframes.size(); k++)
                if (ap->keyframes[k].frame == kdefs[i].frame) kf = &ap->keyframes[k];
            if (!kf) {
                printf("      [animsave] FALTA el keyframe prop=%d comp=%d frame=%d\n",
                       kdefs[i].prop, kdefs[i].comp, kdefs[i].frame);
                bad++; continue;
            }
            compared++;
            // IGUALDAD EXACTA (==), no epsilon: el requisito es round-trip bit a bit
            bool good = kf->value == kdefs[i].v && kf->Interpolation == kdefs[i].interp &&
                        kf->handleType == kdefs[i].htype &&
                        kf->inDF == kdefs[i].inDF && kf->inDV == kdefs[i].inDV &&
                        kf->outDF == kdefs[i].outDF && kf->outDV == kdefs[i].outDV;
            if (!good) {
                bad++;
                printf("      [animsave] DIFIERE prop=%d comp=%d frame=%d: v=%.9g (esperado %.9g) interp=%d/%d htype=%d/%d "
                       "in=(%.9g,%.9g)/(%.9g,%.9g) out=(%.9g,%.9g)/(%.9g,%.9g)\n",
                       kdefs[i].prop, kdefs[i].comp, kdefs[i].frame,
                       kf->value, kdefs[i].v, kf->Interpolation, kdefs[i].interp, kf->handleType, kdefs[i].htype,
                       kf->inDF, kf->inDV, kdefs[i].inDF, kdefs[i].inDV,
                       kf->outDF, kf->outDV, kdefs[i].outDF, kdefs[i].outDV);
            }
        }
        printf("      [animsave] keyframes comparados=%d (esperado %d) distintos=%d\n", compared, nK, bad);
        if (compared != nK || bad != 0) ok = false;
        // el rango y el fps PROPIOS de la escena tambien vuelven
        bool rangeOk = !SceneAnimations.empty() && SceneAnimations[ActiveSceneAnim]->startFrame == 3 &&
                       SceneAnimations[ActiveSceneAnim]->endFrame == 77 && SceneAnimations[ActiveSceneAnim]->fps == 24 &&
                       StartFrame == 3 && EndFrame == 77 && AnimFPS == 24;
        printf("      [animsave] rango/fps de la escena: %d..%d @%d (esperado 3..77 @24) globales %d..%d @%d -> %s\n",
               SceneAnimations.empty()?0:SceneAnimations[ActiveSceneAnim]->startFrame,
               SceneAnimations.empty()?0:SceneAnimations[ActiveSceneAnim]->endFrame,
               SceneAnimations.empty()?0:SceneAnimations[ActiveSceneAnim]->fps,
               StartFrame, EndFrame, AnimFPS, rangeOk?"OK":"MAL");
        if (!rangeOk) ok = false;
        // --- re-guardar y comparar BYTE A BYTE ---
        if (!SaveW3D(f2)) { err = "animsave: fallo el guardado 2"; return false; }
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "animsave: no pude releer los .w3d"; return false; }
          W3dNormalizeProj(d2, f1, f2);
          W3dRemoveSession(d1); W3dRemoveSession(d2);   // el frame actual difiere A PROPOSITO
          bool equal = (d1.size() == d2.size()); size_t dif = 0;
          if (equal) for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) { equal = false; dif = i; break; }
          printf("      [animsave] round-trip byte a byte: %s (%d vs %d bytes)\n", equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
          if (!equal && d1.size() == d2.size()) {
              size_t from = (dif > 40) ? dif - 40 : 0;
              std::string c1((const char*)&d1[from], (std::min)(d1.size() - from, (size_t)90));
              std::string c2((const char*)&d2[from], (std::min)(d2.size() - from, (size_t)90));
              printf("      [animsave] 1: ...%s...\n      [animsave] 2: ...%s...\n", c1.c_str(), c2.c_str());
          }
          if (!equal) ok = false; }
        if (!ok) { err = "animsave: el round-trip de las curvas de objeto fallo"; return false; }
        printf("      [animsave] OK (curvas de pos/rot/escala con los 3 tipos de interpolacion, los 5 de handle y sus 4 offsets: exactos)\n");
        return true;
    }

    // ---- animscenesave [prefijo] : VARIAS ANIMACIONES DE ESCENA, con la ACTIVA teniendo
    //      curvas. Es el invariante del SWAP (Animation.h): las curvas de la escena activa
    //      NO viven en su SceneAnimation sino en el global AnimationObjects, asi que un
    //      guardado que lea esc->objects a secas pierde JUSTO la escena que el usuario esta
    //      viendo. Cada escena tiene ademas su propio rango/fps. Se verifica que cada curva
    //      vuelva A SU escena y que la activa siga siendo la que era.
    if (cmd == "animscenesave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("animscenesave");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        Mesh* mA = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); mA->name = "Caja";  mA->GenerateRender();
        Mesh* mB = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); mB->name = "Pelota"; mB->GenerateRender();
        DeselectAll(); ActiveObj = NULL;
        InitSceneAnimations();
        // helper: mete una curva de posicion X en la lista de curvas VIVAS
        struct H { static void Key(Object* o, int frame, float v) {
            AnimationObject* ao = NULL;
            for (size_t i = 0; i < AnimationObjects.size(); i++) if (AnimationObjects[i].obj == o) ao = &AnimationObjects[i];
            if (!ao) { AnimationObject n; n.obj = o; n.FirstKeyFrame = 0; n.LastKeyFrame = 0; AnimationObjects.push_back(n); ao = &AnimationObjects.back(); }
            SetKeyCurve(ListProperty(ao->Properties, AnimPosition, AnimX), frame, v);
            ao->UpdateFirstLastFrame();
        } };
        // escena 0 "Scene": Caja en 1..40 @25
        SceneAnimations[0]->startFrame = 1; SceneAnimations[0]->endFrame = 40; SceneAnimations[0]->fps = 25;
        H::Key((Object*)mA, 1, 0.5f); H::Key((Object*)mA, 40, 11.25f);
        // escena 1 "Corre": Pelota en 5..90 @12
        int e1 = NewScene();
        RenameActiveScene("Corre");
        SceneAnimations[e1]->startFrame = 5; SceneAnimations[e1]->endFrame = 90; SceneAnimations[e1]->fps = 12;
        H::Key((Object*)mB, 5, -2.5f); H::Key((Object*)mB, 90, 6.75f);
        // escena 2 "Salta": las DOS
        int e2 = NewScene();
        RenameActiveScene("Salta");
        SceneAnimations[e2]->startFrame = 2; SceneAnimations[e2]->endFrame = 33; SceneAnimations[e2]->fps = 60;
        H::Key((Object*)mA, 2, 1.5f); H::Key((Object*)mB, 33, -9.125f);
        // LA ACTIVA ES LA DEL MEDIO (sus curvas quedan en el global: es el caso que se perdia)
        SetActiveScene(e1);
        AnimLoadActiveRange();
        if (!SaveW3D(f1)) { err = "animscenesave: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);

        bool ok = true;
        // lector generico: curvas de la escena 'si' (global si es la activa)
        struct L { static const std::vector<AnimationObject>& Of(int yes) {
            return (yes == ActiveSceneAnim) ? (const std::vector<AnimationObject>&)AnimationObjects
                                           : (const std::vector<AnimationObject>&)SceneAnimations[yes]->objects; } };
        struct V { static float Key(int yes, const char* name, int frame) {
            const std::vector<AnimationObject>& L2 = L::Of(yes);
            for (size_t i = 0; i < L2.size(); i++) {
                if (!L2[i].obj || L2[i].obj->name != name) continue;
                for (size_t p = 0; p < L2[i].Properties.size(); p++)
                    if (L2[i].Properties[p].Property == AnimPosition && L2[i].Properties[p].component == AnimX)
                        for (size_t k = 0; k < L2[i].Properties[p].keyframes.size(); k++)
                            if (L2[i].Properties[p].keyframes[k].frame == frame) return L2[i].Properties[p].keyframes[k].value;
            }
            return -12345.0f; } };
        bool nEsc = (SceneAnimations.size() == 3);
        printf("      [animescsave] escenas=%d (esperado 3) activa=%d (esperado 1) nombres: %s / %s / %s\n",
               (int)SceneAnimations.size(), ActiveSceneAnim,
               SceneAnimations.size() > 0 ? SceneAnimations[0]->name.c_str() : "-",
               SceneAnimations.size() > 1 ? SceneAnimations[1]->name.c_str() : "-",
               SceneAnimations.size() > 2 ? SceneAnimations[2]->name.c_str() : "-");
        if (!nEsc || ActiveSceneAnim != 1) ok = false;
        if (nEsc) {
            bool namesOk = SceneAnimations[0]->name == "Scene" && SceneAnimations[1]->name == "Corre" &&
                             SceneAnimations[2]->name == "Salta";
            bool rangesOk = SceneAnimations[0]->startFrame == 1 && SceneAnimations[0]->endFrame == 40 && SceneAnimations[0]->fps == 25 &&
                            SceneAnimations[1]->startFrame == 5 && SceneAnimations[1]->endFrame == 90 && SceneAnimations[1]->fps == 12 &&
                            SceneAnimations[2]->startFrame == 2 && SceneAnimations[2]->endFrame == 33 && SceneAnimations[2]->fps == 60;
            printf("      [animescsave] nombres=%s rangos/fps propios=%s | globales de la activa: %d..%d @%d (esperado 5..90 @12)\n",
                   namesOk?"OK":"MAL", rangesOk?"OK":"MAL", StartFrame, EndFrame, AnimFPS);
            if (!namesOk || !rangesOk) ok = false;
            if (!(StartFrame == 5 && EndFrame == 90 && AnimFPS == 12)) ok = false;
            // cada curva EN SU escena (y ninguna en la que no es)
            float s0 = V::Key(0, "Caja", 40), s1 = V::Key(1, "Pelota", 90);
            float s2a = V::Key(2, "Caja", 2), s2b = V::Key(2, "Pelota", 33);
            float cross = V::Key(0, "Pelota", 90);   // NO tiene que estar
            printf("      [animescsave] Scene/Caja@40=%.6g (11.25) Corre/Pelota@90=%.6g (6.75) Salta/Caja@2=%.6g (1.5) "
                   "Salta/Pelota@33=%.6g (-9.125) | cruce Scene/Pelota=%.6g (esperado ausente)\n",
                   s0, s1, s2a, s2b, cross);
            if (s0 != 11.25f || s1 != 6.75f || s2a != 1.5f || s2b != -9.125f || cross != -12345.0f) ok = false;
        }
        // re-guardar: byte a byte estable
        if (!SaveW3D(f2)) { err = "animscenesave: fallo el guardado 2"; return false; }
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "animscenesave: no pude releer los .w3d"; return false; }
          W3dNormalizeProj(d2, f1, f2);
          bool equal = (d1 == d2);
          printf("      [animescsave] round-trip byte a byte: %s (%d vs %d bytes)\n", equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
          if (!equal) ok = false; }
        if (!ok) { err = "animscenesave: las animaciones de escena no volvieron enteras"; return false; }
        printf("      [animescsave] OK (3 escenas con curvas propias, la ACTIVA incluida, con su rango y su fps)\n");
        return true;
    }

    // ---- uifloat [prefijo] : PRECISION DE LOS FLOAT DEL .w3dui. Hermano exacto del
    //      jsonfloat, del otro lado del arbol: el escritor de las escenas UI seguia con
    //      "%g" pelado (6 cifras significativas), asi que posiciones, tamanos, margenes y
    //      colores de los widgets del Editor 2D se REDONDEABAN al guardar. Y el .w3dui es
    //      el formato que lee el JUEGO COMPILADO, o sea que el redondeo viajaba al runtime.
    //      Se guardan valores que 6 cifras NO pueden representar y se exige igualdad EXACTA.
    if (cmd == "uifloat") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("uifloat");
        std::string path = pref + ".w3dui";
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        const float px = 3.14159265f, py = -2.71828183f, pz = 1.41421356e-3f;
        const float an = 0.333333343f, to = 1.23456789f, ro = 98765.4297f;
        const float op = 0.987654328f, pe = 0.123456791f, mg = -0.246913582f;
        const float c0 = 0.123456791f, c1 = 0.987654328f, c2 = 0.555555582f, c3 = 0.333333343f;
        const float vw = 1234.56787f, vh = 0.765432119f;
        UI* u = new UI(NULL);
        W3dRenameObject(u, "Precisa", false);
        u->width = vw; u->height = vh;
        Rect2D* r = new Rect2D(u);
        W3dRenameObject(r, "Caja", false);
        r->pos = Vector3(px, py, pz);
        r->width = an; r->height = to; r->rot2d = ro; r->opacity = op; r->weight = pe;
        r->marginLeft = mg;
        r->color[0] = c0; r->color[1] = c1; r->color[2] = c2; r->color[3] = c3;
        DeselectAll(); ActiveObj = NULL;
        if (!UI2DSave(u, path)) { err = "uifloat: no pude guardar el .w3dui"; return false; }
        UI* u2 = UI2DLoad(path);
        if (!u2) { err = "uifloat: no pude releer el .w3dui"; return false; }
        Rect2D* r2 = NULL;
        for (size_t i = 0; i < u2->Childrens.size(); i++)
            if (u2->Childrens[i]->getType() == ObjectType::rect2d) r2 = (Rect2D*)u2->Childrens[i];
        if (!r2) { err = "uifloat: no volvio el widget"; return false; }
        bool posOk  = (r2->pos.x == px && r2->pos.y == py && r2->pos.z == pz);
        bool sizeOk = (r2->width == an && r2->height == to && r2->rot2d == ro);
        bool myOk   = (r2->opacity == op && r2->weight == pe && r2->marginLeft == mg);
        bool colOk  = (r2->color[0] == c0 && r2->color[1] == c1 && r2->color[2] == c2 && r2->color[3] == c3);
        bool showOk = (u2->width == vw && u2->height == vh);
        printf("      [uifloat] pos  esperado (%.9g, %.9g, %.9g) volvio (%.9g, %.9g, %.9g) -> %s\n",
               px, py, pz, r2->pos.x, r2->pos.y, r2->pos.z, posOk?"EXACTO":"REDONDEADO");
        printf("      [uifloat] tam  esperado (%.9g, %.9g) rot %.9g volvio (%.9g, %.9g) rot %.9g -> %s\n",
               an, to, ro, r2->width, r2->height, r2->rot2d, sizeOk?"EXACTO":"REDONDEADO");
        printf("      [uifloat] opacidad/peso/margen -> %s | color rgba -> %s | ventana del UI -> %s\n",
               myOk?"EXACTO":"REDONDEADO", colOk?"EXACTO":"REDONDEADO", showOk?"EXACTO":"REDONDEADO");
        bool ok = posOk && sizeOk && myOk && colOk && showOk;
        // y el round-trip es ESTABLE: re-guardar lo releido da los MISMOS bytes
        std::string path2 = pref + "2.w3dui";
        if (!UI2DSave(u2, path2)) { err = "uifloat: no pude re-guardar el .w3dui"; return false; }
        { std::string t1, t2;
          if (!QsReadText(path, t1) || !QsReadText(path2, t2)) { err = "uifloat: no pude releer los .w3dui"; return false; }
          bool equal = (t1 == t2);
          printf("      [uifloat] round-trip byte a byte del .w3dui: %s (%d vs %d bytes)\n",
                 equal?"OK":"MAL", (int)t1.size(), (int)t2.size());
          if (!equal) ok = false; }
        if (!ok) { err = "uifloat: el .w3dui redondea los floats de los widgets"; return false; }
        printf("      [uifloat] OK (los floats de la escena UI vuelven bit a bit, y el archivo es estable)\n");
        return true;
    }

    // ---- jsonfloat [prefijo] : PRECISION DE LOS FLOAT DEL project.json. El escritor
    //      usaba "%g" = 6 cifras significativas, o sea que NINGUN float del proyecto hacia
    //      round-trip: 3.14159265 volvia 3.14159 (error 2.7e-6) y nadie se enteraba. Afecta
    //      a todo: transform de cada objeto, colores, valores de keyframe y handles. Este
    //      test guarda valores que 6 cifras NO pueden representar y exige igualdad EXACTA.
    if (cmd == "jsonfloat") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("jsonfloat");
        std::string f1 = pref + "1.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        m->name = "Preciso"; m->GenerateRender();
        const float px = 3.14159265f, py = -2.71828183f, pz = 1.41421356e-3f;
        const float sx = 0.333333343f, sy = 1.23456789f, sz = 98765.4297f;
        m->pos = Vector3(px, py, pz);
        m->scale = Vector3(sx, sy, sz);
        Light* light = Light::Create(NULL);
        light->name = "LuzPrecisa";
        light->diffuse[0] = 0.123456791f; light->diffuse[1] = 0.987654328f; light->diffuse[2] = 0.555555582f;
        DeselectAll(); ActiveObj = NULL;
        if (!SaveW3D(f1)) { err = "jsonfloat: fallo el guardado"; return false; }
        OpenProjectNow(f1);
        Object* r = NULL; Light* l2 = NULL;
        { std::vector<Object*> all; if (SceneCollection) W3dAllObjects(SceneCollection, all);
          for (size_t i = 0; i < all.size(); i++) {
              if (all[i]->name == "Preciso") r = all[i];
              if (all[i]->name == "LuzPrecisa" && all[i]->getType() == ObjectType::light) l2 = (Light*)all[i]; } }
        if (!r || !l2) { err = "jsonfloat: no volvieron los objetos"; return false; }
        bool posOk = (r->pos.x == px && r->pos.y == py && r->pos.z == pz);
        bool escOk = (r->scale.x == sx && r->scale.y == sy && r->scale.z == sz);
        bool colOk = (l2->diffuse[0] == 0.123456791f && l2->diffuse[1] == 0.987654328f && l2->diffuse[2] == 0.555555582f);
        printf("      [jsonfloat] pos  esperado (%.9g, %.9g, %.9g) volvio (%.9g, %.9g, %.9g) -> %s\n",
               px, py, pz, r->pos.x, r->pos.y, r->pos.z, posOk?"EXACTO":"REDONDEADO");
        printf("      [jsonfloat] esc  esperado (%.9g, %.9g, %.9g) volvio (%.9g, %.9g, %.9g) -> %s\n",
               sx, sy, sz, r->scale.x, r->scale.y, r->scale.z, escOk?"EXACTO":"REDONDEADO");
        printf("      [jsonfloat] color de la luz -> %s\n", colOk?"EXACTO":"REDONDEADO");
        if (!posOk || !escOk || !colOk) { err = "jsonfloat: los float del project.json no hacen round-trip exacto"; return false; }
        printf("      [jsonfloat] OK (todo float del project.json vuelve al MISMO float32)\n");
        return true;
    }

    // ---- viewsave [prefijo]: LA VISTA DE CADA VIEWPORT 3D VIAJA CON EL PROYECTO.
    //      El bloque
    //      "layout" guardaba la ESTRUCTURA pero nada del estado de camara (pivot,
    //      orbitDistance, rotacion), asi que al reabrir la vista volvia al default. Con dos
    //      viewports 3D en el layout, cada uno tiene que traer LA SUYA. Ademas: un layout
    //      con valores basura NO puede colgar el editor.
    if (cmd == "viewsave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("viewsave");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        { Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); m->name = "Ref"; m->GenerateRender(); }
        DeselectAll(); ActiveObj = NULL;
        // layout con DOS viewports 3D, cada uno con su encuadre
        Viewport3D* vA = new Viewport3D();
        Viewport3D* vB = new Viewport3D();
        vA->pivot = Vector3(1.23456789f, -2.71828183f, 0.5f);   vA->orbitDistance = 7.65432119f;
        vA->viewRot = Quaternion::FromAxisAngle(0.0f, 1.0f, 0.0f, 37.5f);
        vB->pivot = Vector3(-9.87654305f, 4.5f, 3.14159265f);   vB->orbitDistance = 123.456787f;
        vB->viewRot = Quaternion::FromAxisAngle(1.0f, 0.0f, 0.0f, -62.25f);
        vA->RecalcOrbitPosition(); vB->RecalcOrbitPosition();
        rootViewport = new ViewportRow(vA, vB, 0.375f);
        Vector3 pA = vA->pivot, pB = vB->pivot;
        float dA = vA->orbitDistance, dB = vB->orbitDistance;
        Quaternion qA = vA->viewRot, qB = vB->viewRot;
        if (!SaveW3D(f1)) { err = "viewsave: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);
        bool ok = true;
        // recuperar las dos hojas 3D EN ORDEN
        std::vector<Viewport3D*> leaves;
        { std::vector<ViewportBase*> stack; if (rootViewport) stack.push_back(rootViewport);
          // recorrido en orden A,B (pila LIFO -> se apila B primero)
          struct R { static void Rec(ViewportBase* v, std::vector<Viewport3D*>& out) {
              if (!v) return;
              int ck = v->ContainerKind();
              if (ck == 1) { ViewportRow* r = (ViewportRow*)v; Rec(r->childA, out); Rec(r->childB, out); return; }
              if (ck == 2) { ViewportColumn* c = (ViewportColumn*)v; Rec(c->childA, out); Rec(c->childB, out); return; }
              if (v->ViewportKind() == 1) out.push_back((Viewport3D*)v); } };
          R::Rec(rootViewport, leaves); }
        printf("      [vistasave] viewports 3D en el layout reabierto: %d (esperado 2)\n", (int)leaves.size());
        if (leaves.size() != 2) {
            err = "viewsave: el layout no volvio con sus dos viewports 3D";
            return false;
        }
        struct Cmp { static bool Equal(Viewport3D* v, const Vector3& p, float d, const Quaternion& q) {
            return v->pivot.x == p.x && v->pivot.y == p.y && v->pivot.z == p.z &&
                   v->orbitDistance == d &&
                   v->viewRot.w == q.w && v->viewRot.x == q.x && v->viewRot.y == q.y && v->viewRot.z == q.z; } };
        bool aOk = Cmp::Equal(leaves[0], pA, dA, qA), bOk = Cmp::Equal(leaves[1], pB, dB, qB);
        printf("      [vistasave] A: pivot(%.9g,%.9g,%.9g) dist=%.9g rot(%.9g,%.9g,%.9g,%.9g) -> %s\n",
               leaves[0]->pivot.x, leaves[0]->pivot.y, leaves[0]->pivot.z, leaves[0]->orbitDistance,
               leaves[0]->viewRot.w, leaves[0]->viewRot.x, leaves[0]->viewRot.y, leaves[0]->viewRot.z, aOk?"OK":"MAL");
        printf("      [vistasave] B: pivot(%.9g,%.9g,%.9g) dist=%.9g rot(%.9g,%.9g,%.9g,%.9g) -> %s\n",
               leaves[1]->pivot.x, leaves[1]->pivot.y, leaves[1]->pivot.z, leaves[1]->orbitDistance,
               leaves[1]->viewRot.w, leaves[1]->viewRot.x, leaves[1]->viewRot.y, leaves[1]->viewRot.z, bOk?"OK":"MAL");
        if (!aOk || !bOk) ok = false;
        // re-guardar: byte a byte estable
        if (!SaveW3D(f2)) { err = "viewsave: fallo el guardado 2"; return false; }
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "viewsave: no pude releer los .w3d"; return false; }
          W3dNormalizeProj(d2, f1, f2);
          bool equal = (d1 == d2);
          printf("      [vistasave] round-trip byte a byte: %s\n", equal?"IDENTICOS":"DIFIEREN");
          if (!equal) ok = false; }
        // --- LAYOUT CORRUPTO: valores que no son numeros. Antes esto era std::stof
        //     directo y la excepcion se llevaba puesto el editor al abrir el proyecto.
        {
            std::string f3 = pref + "3.w3d";
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(f2, &ents)) { err = "viewsave: no pude leer el .w3d como zip"; return false; }
            W3dZipWriter w; bool patched = false;
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "project.json") {
                    std::string txt((const char*)(ents[i].data.empty() ? (const unsigned char*)"" : &ents[i].data[0]), ents[i].data.size());
                    size_t p = txt.find("posX: ");
                    if (p != std::string::npos) {
                        size_t end = txt.find("\\n", p);
                        if (end != std::string::npos) { txt.replace(p, end - p, "posX: no-es-un-numero"); patched = true; }
                    }
                    w.AddText(ents[i].name, txt);
                } else w.Add(ents[i].name, ents[i].data);
            }
            if (!patched) { err = "viewsave: no encontre el layout para corromperlo"; return false; }
            if (!w.Save(f3)) { err = "viewsave: no pude escribir el .w3d corrupto"; return false; }
            OpenProjectNow(f3);   // si esto tira, el test muere aca (que es el punto)
            printf("      [vistasave] layout con un valor basura: abrio sin colgarse (rootViewport=%s)\n",
                   rootViewport ? "OK" : "NULL");
            if (!rootViewport) ok = false;
        }
        if (!ok) { err = "viewsave: la vista del viewport 3D no se guarda bien"; return false; }
        printf("      [vistasave] OK (cada viewport 3D se lleva su pivot, su zoom y su rotacion; un layout roto no cuelga)\n");
        return true;
    }

    // ---- tlview [prefijo]: LA VISTA DEL TIMELINE VIAJA CON EL PROYECTO.
    //      El zoom/desplazamiento se perdian al reabrir en LOS DOS modos. Ahora
    //      van como props de la hoja "Timeline" del bloque "layout", al lado del 'modemenu' que ya
    //      viajaba ahi (ver LayoutWriteNode en SaveW3D.cpp: por que la hoja y no "sesion").
    //      Con DOS timelines en el layout, uno en dope y otro en curvas, se comprueba:
    //       (1) cada uno vuelve con LA SUYA, bit a bit (los float pasan por JsonNumText);
    //       (2) el eje VERTICAL (zoomValor/centroValor) es SOLO de curvas: el timeline en dope no
    //           lo escribe y vuelve con el default del constructor -- no se mezclan los dos modos;
    //       (3) re-guardar da el MISMO archivo (round-trip estable);
    //       (4) valores CORRUPTOS (zoom 0, zoom negativo, infinito, nan, un desplazamiento absurdo)
    //           no cuelgan el editor NI dejan el timeline invisible: caen al encuadre por defecto.
    if (cmd == "tlview") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("tlview");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d", f3 = pref + "3.w3d";
        extern void RestartScene();
        extern bool SaveW3D(const std::string&);
        extern void OpenProjectNow(const std::string&);
        RestartScene();
        PlayAnimation = false;
        { Mesh* mm = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false); mm->name = "Ref"; mm->GenerateRender(); }
        DeselectAll(); ActiveObj = NULL;
        // dos timelines: A en DOPE SHEET (solo eje horizontal), B en CURVAS (horizontal + vertical)
        Timeline* tA = new Timeline();
        Timeline* tB = new Timeline();
        const float defZoom = tA->pxPerUnit;    // el default del constructor (para el chequeo (2))
        tA->mode = Timeline::TL_MODE_DOPE;
        tA->pxPerFrame = 3.5f;    tA->viewStartF = -17.25f;
        tA->pxPerUnit  = 99.5f;   tA->viewCenterV = 42.25f;   // en DOPE esto NO se guarda: se pierde a proposito
        tB->mode = Timeline::TL_MODE_CURVES;
        tB->pxPerFrame = 12.75f;  tB->viewStartF = 123.5f;
        tB->pxPerUnit  = 0.625f;  tB->viewCenterV = -8.125f;
        rootViewport = new ViewportRow(tA, tB, 0.5f);
        if (!SaveW3D(f1)) { err = "tlview: fallo el guardado 1"; return false; }
        OpenProjectNow(f1);
        bool ok = true;
        // las hojas Timeline del layout reabierto, EN ORDEN
        struct R { static void Rec(ViewportBase* v, std::vector<Timeline*>& out) {
            if (!v) return;
            int ck = v->ContainerKind();
            if (ck == 1) { ViewportRow* r = (ViewportRow*)v; Rec(r->childA, out); Rec(r->childB, out); return; }
            if (ck == 2) { ViewportColumn* c = (ViewportColumn*)v; Rec(c->childA, out); Rec(c->childB, out); return; }
            if (v->ViewportKind() == 5) out.push_back((Timeline*)v); } };
        std::vector<Timeline*> leaves; R::Rec(rootViewport, leaves);
        printf("      [tlvista] timelines en el layout reabierto: %d (esperado 2)\n", (int)leaves.size());
        if (leaves.size() != 2) { err = "tlview: el layout no volvio con sus dos timelines"; return false; }
        {   Timeline* a = leaves[0]; Timeline* b = leaves[1];
            bool aOk = a->mode == Timeline::TL_MODE_DOPE &&
                       a->pxPerFrame == 3.5f && a->viewStartF == -17.25f &&
                       a->pxPerUnit == defZoom && a->viewCenterV == 0.0f;   // (2) el vertical NO viaja en dope
            bool bOk = b->mode == Timeline::TL_MODE_CURVES &&
                       b->pxPerFrame == 12.75f && b->viewStartF == 123.5f &&
                       b->pxPerUnit == 0.625f && b->viewCenterV == -8.125f;
            printf("      [tlvista] A (dope):   zoom=%.9g izq=%.9g | zoomV=%.9g centroV=%.9g (esperado el default %.9g / 0) -> %s\n",
                   a->pxPerFrame, a->viewStartF, a->pxPerUnit, a->viewCenterV, defZoom, aOk?"OK":"MAL");
            printf("      [tlvista] B (curvas): zoom=%.9g izq=%.9g | zoomV=%.9g centroV=%.9g -> %s\n",
                   b->pxPerFrame, b->viewStartF, b->pxPerUnit, b->viewCenterV, bOk?"OK":"MAL");
            if (!aOk || !bOk) ok = false;
        }
        // (3) re-guardar: byte a byte estable
        if (!SaveW3D(f2)) { err = "tlview: fallo el guardado 2"; return false; }
        { std::vector<unsigned char> d1, d2;
          if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "tlview: no pude releer los .w3d"; return false; }
          W3dNormalizeProj(d2, f1, f2);
          bool equal = (d1 == d2);
          printf("      [tlvista] round-trip byte a byte: %s\n", equal?"IDENTICOS":"DIFIEREN");
          if (!equal) ok = false; }
        // (4) LAYOUT CON LA VISTA CORRUPTA: zoom 0, zoom negativo, infinito, nan y un frame absurdo.
        //     Ninguno puede colgar el editor ni dejar un timeline sin encuadre usable.
        {
            std::vector<W3dZipEntry> ents;
            if (!W3dZipRead(f2, &ents)) { err = "tlview: no pude leer el .w3d como zip"; return false; }
            W3dZipWriter w; int patches = 0;
            for (size_t i = 0; i < ents.size(); i++) {
                if (ents[i].name == "project.json") {
                    std::string txt((const char*)(ents[i].data.empty() ? (const unsigned char*)"" : &ents[i].data[0]), ents[i].data.size());
                    // cada prop se reemplaza hasta el "\n" ESCAPADO (el layout viaja como string JSON)
                    const char* keys[5]    = { "zoomFrame: ", "frameLeft: ", "zoomFrame: ", "zoomValue: ", "centerValue: " };
                    const char* garbage[5] = { "0",           "1e30",       "-4",          "inf",         "nan"           };
                    size_t from = 0;
                    for (int k = 0; k < 5; k++) {
                        size_t p = txt.find(keys[k], from);
                        if (p == std::string::npos) continue;
                        size_t end = txt.find("\\n", p);
                        if (end == std::string::npos) continue;
                        txt.replace(p, end - p, std::string(keys[k]) + garbage[k]);
                        from = p + 1; patches++;
                    }
                    w.AddText(ents[i].name, txt);
                } else w.Add(ents[i].name, ents[i].data);
            }
            printf("      [tlvista] props de vista corrompidas en el layout: %d\n", patches);
            if (patches < 4) { err = "tlview: no encontre las props de la vista para corromperlas"; return false; }
            if (!w.Save(f3)) { err = "tlview: no pude escribir el .w3d corrupto"; return false; }
            OpenProjectNow(f3);   // si esto tira o se cuelga, el test muere aca (que es el punto)
            std::vector<Timeline*> broken; R::Rec(rootViewport, broken);
            bool sane = rootViewport != NULL && broken.size() == 2;
            for (size_t i = 0; i < broken.size(); i++) {
                Timeline* t = broken[i];
                bool good = t->pxPerFrame > 0.0f && t->pxPerFrame < 1e6f &&
                            t->pxPerUnit  > 0.0f && t->pxPerUnit  < 1e9f &&
                            t->viewStartF > -1e6f && t->viewStartF < 1e6f &&
                            t->viewCenterV > -1e13f && t->viewCenterV < 1e13f;
                printf("      [tlvista] corrupto[%d]: zoom=%.9g izq=%.9g zoomV=%.9g centroV=%.9g -> %s\n",
                       (int)i, t->pxPerFrame, t->viewStartF, t->pxPerUnit, t->viewCenterV, good?"USABLE":"INSERVIBLE");
                if (!good) sane = false;
            }
            if (!sane) ok = false;
        }
        if (!ok) { err = "tlview: la vista del timeline no se guarda bien"; return false; }
        printf("      [tlvista] OK (cada timeline se lleva su zoom y su desplazamiento; el eje de valor solo en curvas; un layout roto no cuelga)\n");
        return true;
    }

    // ---- versionsave <proyecto origen> <carpeta scratch>: GUARDADO POR VERSIONES.
    //      UNA VERSION ES UNA COPIA DEL ARCHIVO, AGRUPADA EN versions/:
    //          whiskpaddle.w3d
    //          versions/whiskpaddle_v01.w3d versions/whiskpaddle_v02.w3d
    //      Copia el proyecto v3 (estructura content/) a una carpeta scratch, lo abre
    //      y guarda DOS versiones. Verifica: el LABEL dice v1 ANTES del primer click
    //      (con o sin .w3d previo); el primer click MIGRA el proyecto a contenedor v4 y
    //      deja SOLO versions/_v01.w3d (ningun _vNN suelto al lado, ningun assets.zip);
    //      el .w3d resultante tiene el arbol adentro (scenes/, scripts/, textures/,
    //      project/); el segundo click deja SOLO _v02 y el label pasa a v3; el
    //      re-guardado es byte a byte estable (v01 == v02 == proyecto); y una version
    //      vieja se RESTAURA ABRIENDO SU ARCHIVO, sin descomprimir nada.
    //
    //      DOS CAMBIOS DE CONDUCTA DELIBERADOS, ninguno es una regresion:
    //      (1) este test ANTES exigia una carpeta versions/vN/ con un assets.zip
    //          adentro. Eso se fue: con el formato v4 el .w3d ES el proyecto entero,
    //          asi que una version es UNA COPIA DEL ARCHIVO y la maquinaria vieja de
    //          "adivina que string es un asset" (que perdia en silencio las texturas
    //          con ruta absoluta) no tiene razon de existir.
    //      (2) los _vNN.w3d dejaron de quedar SUELTOS al lado del proyecto y pasaron a
    //          agruparse en versions/. OJO: NO es
    //          la vuelta al (1) -- no hay carpeta por version ni assets.zip: sigue
    //          siendo UN archivo autocontenido con su sufijo _vNN, solo que en su
    //          carpeta. La numeracion sale de mirar ADENTRO de versions/.
    //      Si este test se pone rojo pidiendo _vNN sueltos al lado, o pidiendo
    //      versions/vN/ con assets.zip, es el test el que esta viejo.
    if (cmd == "versionsave") {
        std::string ori, dst; ss >> ori >> dst;
        if (ori.empty() || dst.empty()) { err = "versionsave: uso: versionsave <proyecto origen> <carpeta scratch>"; return false; }
        // --- copia scratch LIMPIA del proyecto (solo lo que el proyecto usa) ---
        std::error_code ec;
        std::filesystem::remove_all(dst, ec);
        std::filesystem::create_directories(dst, ec);
        for (const auto& it : std::filesystem::directory_iterator(ori, ec)) {
            if (!it.is_regular_file()) continue;
            std::string x = it.path().extension().string();
            if (x == ".w3d" || x == ".w3dui" || x == ".lua" || x == ".png")
                std::filesystem::copy_file(it.path(), std::filesystem::path(dst) / it.path().filename(), ec);
        }
        for (const char* sub : { "content", "assets" })   // estructura nueva y vieja
            if (std::filesystem::exists(std::filesystem::path(ori) / sub))
                std::filesystem::copy(std::filesystem::path(ori) / sub, std::filesystem::path(dst) / sub,
                                      std::filesystem::copy_options::recursive, ec);
        std::string w3d = dst + "/whiskpaddle.w3d";
        if (!w3dFileSystem::FileExists(w3d)) { err = "versionsave: la copia scratch no tiene whiskpaddle.w3d"; return false; }
        bool ok = true;
        // --- LABEL en proyecto VIRGEN (w3dPath apunta a un .w3d que no existe): v1 ---
        {
            w3dPath = dst + "/nuevo-virgen.w3d";
            int nV = SaveNextVersionN();
            printf("      [versave] label proyecto virgen: N=%d (esperado 1) '%s'\n",
                   nV, SaveVersionLabel().c_str());
            if (nV != 1) ok = false;
        }
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(w3d);
        // --- LABEL con .w3d previo y sin versiones: el boton dice v1 igual (modelo
        //     secuencial: la primera version SIEMPRE es v1, haya o no .w3d viejo) ---
        {
            int nL = SaveNextVersionN();
            printf("      [versave] label con .w3d previo sin versiones: N=%d (esperado 1) '%s'\n",
                   nL, SaveVersionLabel().c_str());
            if (nL != 1) ok = false;
        }
        // --- primer "Guardar version": guarda (migrando a v4) y deja UN archivo al lado ---
        if (!SaveVersionRun()) { err = "versionsave: fallo el primer guardar version"; return false; }
        const std::string v01 = dst + "/versions/whiskpaddle_v01.w3d";
        const std::string v02 = dst + "/versions/whiskpaddle_v02.w3d";
        {
            // exactamente UN archivo adentro de versions/, y NINGUN _vNN suelto al lado
            int loose = 0;
            for (const auto& it : std::filesystem::directory_iterator(dst, ec))
                if (it.is_regular_file() && it.path().filename().string().find("_v0") != std::string::npos) loose++;
            bool exact = w3dFileSystem::FileExists(v01) &&
                           !w3dFileSystem::FileExists(v02) &&
                           std::filesystem::is_directory(dst + "/versions") &&
                           loose == 0;
            printf("      [versave] archivos exactos al label (versiones/_v01, sin _v02, %d sueltos al lado): %s\n",
                   loose, exact ? "OK" : "MAL");
            if (!exact) ok = false;
        }
        // NO puede quedar un assets.zip al lado: eso es exactamente lo
        {
            int zips = 0;
            for (const auto& it : std::filesystem::directory_iterator(dst, ec))
                if (it.is_regular_file() && it.path().extension() == ".zip") zips++;
            printf("      [versave] assets.zip al lado del proyecto: %d (esperado 0) %s\n",
                   zips, zips == 0 ? "OK" : "<-- MAL");
            if (zips != 0) ok = false;
        }
        // la version ES una copia byte a byte del .w3d recien guardado
        std::vector<unsigned char> now, v1w;
        bool v1Equal = w3dFileSystem::ReadFileBytes(w3d, now) &&
                       w3dFileSystem::ReadFileBytes(v01, v1w) &&
                       !now.empty() && now == v1w;
        printf("      [versave] _v01 es copia byte a byte del proyecto: %s\n", v1Equal ? "OK" : "MAL");
        if (!v1Equal) ok = false;
        // EL ENTREGABLE: el .w3d es un ZIP con el proyecto ADENTRO
        {
            std::vector<W3dZipEntry> zents;
            bool zipOk = W3dZipRead(w3d, &zents);
            int nUi = 0, nLua = 0, nPng = 0, absolute = 0, loose = 0;
            // estilo OpenDocument: mimetype PRIMERA, project.json SEGUNDA
            bool orderOdf = zents.size() > 1 && zents[0].name == "mimetype" &&
                            zents[1].name == "project.json";
            for (size_t i = 0; i < zents.size(); i++) {
                const std::string& n = zents[i].name;
                printf("      [versave]   .w3d: %8d  %s\n", (int)zents[i].data.size(), n.c_str());
                if (!n.empty() && (n[0] == '/' || n[0] == '\\')) absolute++;
                if (n.compare(0, 7, "scenes/") == 0) nUi++;
                else if (n.compare(0, 8, "scripts/") == 0) nLua++;
                else if (n.compare(0, 9, "textures/") == 0) nPng++;
                else if (n.find('/') == std::string::npos && !W3dIsServiceEntry(n)) loose++;
            }
            printf("      [versave] contenedor: zip=%s mimetype+project.json primeros=%s | %d escenas + %d scripts "
                   "+ %d texturas (absolutas=%d sueltas=%d)\n",
                   zipOk ? "OK" : "MAL", orderOdf ? "OK" : "MAL", nUi, nLua, nPng, absolute, loose);
            if (!zipOk || !orderOdf || nUi != 3 || nLua < 4 || nPng < 4 || absolute || loose) ok = false;
        }
        // --- LABEL tras el primer click: pasa a v2 ---
        {
            int nL = SaveNextVersionN();
            printf("      [versave] label tras v1: N=%d (esperado 2) '%s'\n",
                   nL, SaveVersionLabel().c_str());
            if (nL != 2) ok = false;
        }
        // --- segundo "Guardar version": crea SOLO _v02, y el label pasa a v3 ---
        if (!SaveVersionRun()) { err = "versionsave: fallo el segundo guardar version"; return false; }
        bool v2ok = w3dFileSystem::FileExists(v02) &&
                    !w3dFileSystem::FileExists(dst + "/versions/whiskpaddle_v03.w3d");
        int next = SaveNextVersionN();
        printf("      [versave] _v02: %s (sin _v03) | proximo N=%d (esperado 3) | label '%s'\n",
               v2ok ? "OK" : "MAL", next, SaveVersionLabel().c_str());
        if (!v2ok || next != 3) ok = false;
        // ROUND-TRIP: guardar dos veces sin cambios da BYTES IDENTICOS (fecha fija +
        // orden determinista + STORE). Si esto se rompe, se rompe el diff en git.
        {
            std::vector<unsigned char> v2w, now2;
            bool stable = w3dFileSystem::ReadFileBytes(v02, v2w) &&
                           w3dFileSystem::ReadFileBytes(w3d, now2) &&
                           !v2w.empty() && v2w == now2 && v2w == v1w;
            printf("      [versave] round-trip byte a byte (v01 == v02 == proyecto): %s\n",
                   stable ? "OK" : "MAL");
            if (!stable) ok = false;
        }
        // --- RESTAURAR una version vieja: ABRIR SU ARCHIVO. Nada de descomprimir. ---
        OpenProjectNow(v01);
        int uis = 0;
        if (SceneCollection)
            for (size_t i = 0; i < SceneCollection->Childrens.size(); i++)
                if (SceneCollection->Childrens[i]->getType() == ObjectType::ui) uis++;
        printf("      [versave] restaurar v01 (abrir el archivo, sin descomprimir nada): %d escena(s) UI (esperado 3) %s\n",
               uis, (uis == 3) ? "OK" : "MAL");
        if (uis != 3) ok = false;
        if (!ok) { err = "versionsave: el guardado por versiones fallo (ver arriba)"; return false; }
        printf("      [versave] OK (versiones/_v01 y _v02, sin assets.zip, restaurar = abrir el archivo)\n");
        return true;
    }
    // ============================================================================
    //  assetimport <carpeta scratch> : IMPORTAR UN ASSET = COPIARLO ADENTRO.
    //
    //  La regla que fija este test (ver io/W3dContainer.h): lo que el usuario
    //  importa pasa a ser DEL PROYECTO en el acto, no al guardar. Verifica las
    //  cuatro puntas de la misma decision:
    //    1) importar devuelve un NOMBRE DE ENTRADA ("textures/textura.png") y esos
    //       bytes ya se leen por ReadFileBytes (o sea, el editor lo ve enseguida);
    //    2) importar DOS archivos con el mismo contenido da UNA sola entrada
    //       (dedup por contenido: si no, cada "Cargar textura" engorda el .w3d);
    //    3) una ref marcada como EXTERNA A PROPOSITO no se copia: se escribe
    //       "ext:..." y aparece en el EXTERNALS.txt;
    //    4) EXTRAER una entrada deja el archivo en el disco byte a byte igual, para
    //       editarlo con otro programa.
    // ============================================================================
    if (cmd == "assetimport") {
        extern std::string w3dPath;
        extern bool SaveW3D(const std::string&);
        extern void RestartScene();
        std::string dst; ss >> dst;
        if (dst.empty()) { err = "assetimport: uso: assetimport <carpeta scratch>"; return false; }
        std::error_code ec;
        std::filesystem::remove_all(dst, ec);
        std::filesystem::create_directories(dst + "/afuera", ec);
        // tres archivos de disco: dos con el MISMO contenido (dedup) y uno que el
        // usuario va a querer dejar afuera a proposito
        const char* kBytes = "PNG-DE-MENTIRA-CONTENIDO-A";
        struct { const char* rel; const char* data; } arch[3] = {
            { "/afuera/textura.png",  kBytes },
            { "/afuera/copia.png",    kBytes },                 // MISMOS bytes
            { "/afuera/compartida.png", "PNG-DE-MENTIRA-CONTENIDO-B" } };
        for (int i = 0; i < 3; i++) {
            FILE* fp = fopen((dst + arch[i].rel).c_str(), "wb");
            if (!fp) { err = "assetimport: no pude escribir el asset de prueba"; return false; }
            fputs(arch[i].data, fp); fclose(fp);
        }
        RestartScene();
        PlayAnimation = false;
        UI* u = new UI(NULL);
        W3dRenameObject(u, "Pantalla", false);
        Image2D* img  = new Image2D(u);
        Image2D* img2 = new Image2D(u);
        DeselectAll(); ActiveObj = NULL;

        // el proyecto tiene que EXISTIR como contenedor para poder importarle nada
        w3dPath = "";
        const std::string proj = dst + "/proy.w3d";
        if (!SaveW3D(proj)) { err = "assetimport: fallo el guardado inicial"; return false; }
        w3dPath = proj;
        bool ok = true;
        if (!W3dContainerHasMounted()) {
            err = "assetimport: el guardado no dejo el contenedor montado"; return false;
        }

        // 1) IMPORTAR = COPIAR ADENTRO, AHORA
        std::string e1 = W3dImportAsset(dst + "/afuera/textura.png");
        std::vector<unsigned char> read;
        bool internal = W3dIsEntryName(e1);
        bool seLee    = w3dFileSystem::ReadFileBytes(e1, read) &&
                       std::string(read.begin(), read.end()) == kBytes;
        printf("      [assetimport] importar -> '%s' interno=%d se lee ya=%d %s\n",
               e1.c_str(), internal ? 1 : 0, seLee ? 1 : 0, (internal && seLee) ? "OK" : "<-- MAL");
        if (!internal || !seLee) ok = false;

        // 2) DEDUP POR CONTENIDO: el mismo archivo con otro nombre = LA MISMA entrada
        std::string e2 = W3dImportAsset(dst + "/afuera/copia.png");
        printf("      [assetimport] mismo contenido con otro nombre -> '%s' (esperado '%s') %s\n",
               e2.c_str(), e1.c_str(), (e2 == e1) ? "OK" : "<-- MAL (el .w3d engorda por cada import)");
        if (e2 != e1) ok = false;

        // 3) EXTERNA A PROPOSITO: se marca y NO se copia (queda la ruta de disco)
        const std::string ext = dst + "/afuera/compartida.png";
        W3dExternalRefMark(ext);
        std::string e3 = W3dImportAsset(ext);
        printf("      [assetimport] externa a proposito -> '%s' (no se copia) %s\n",
               e3.c_str(), (e3 == ext) ? "OK" : "<-- MAL");
        if (e3 != ext) ok = false;

        img->texture  = e1;
        img2->texture = e3;
        if (!SaveW3D(proj)) { err = "assetimport: fallo el guardado con los assets"; return false; }

        // el .w3d resultante: la importada ADENTRO con sus bytes, la externa AFUERA
        // pero LISTADA (nunca se pierde en silencio)
        {
            std::vector<W3dZipEntry> z;
            bool zipOk = W3dZipRead(proj, &z);
            bool hasImported = false, hasExternal = false, externalTxt = false;
            for (size_t i = 0; i < z.size(); i++) {
                if (z[i].name == e1)
                    hasImported = (std::string(z[i].data.begin(), z[i].data.end()) == kBytes);
                if (z[i].name == "EXTERNALS.txt") {
                    externalTxt = true;
                    std::string t(z[i].data.begin(), z[i].data.end());
                    if (t.find("compartida.png") != std::string::npos) hasExternal = true;
                }
                // la externa NO puede haber entrado como entrada de textura
                if (z[i].name != e1 && z[i].name.compare(0, 9, "textures/") == 0 &&
                    std::string(z[i].data.begin(), z[i].data.end()) == "PNG-DE-MENTIRA-CONTENIDO-B")
                    ok = false;
            }
            printf("      [assetimport] en el .w3d: importada adentro=%d | EXTERNALS.txt=%d nombra la externa=%d %s\n",
                   hasImported ? 1 : 0, externalTxt ? 1 : 0, hasExternal ? 1 : 0,
                   (zipOk && hasImported && externalTxt && hasExternal) ? "OK" : "<-- MAL");
            if (!zipOk || !hasImported || !externalTxt || !hasExternal) ok = false;
        }

        // 4) EXTRAER para editar afuera: byte a byte igual, y el .w3d no cambia
        {
            const std::string outside = dst + "/extraido.png";
            bool removedOk = W3dContainerExtract(e1, outside);
            std::vector<unsigned char> d;
            bool equal = removedOk && w3dFileSystem::ReadFileBytes(outside, d) &&
                         std::string(d.begin(), d.end()) == kBytes;
            printf("      [assetimport] extraer '%s' -> disco byte a byte: %s\n",
                   e1.c_str(), equal ? "OK" : "<-- MAL");
            if (!equal) ok = false;
        }
        w3dPath = "";
        W3dExternalRefClear();
        if (!ok) { err = "assetimport: importar/extraer/externo no cumplen la regla"; return false; }
        printf("      [assetimport] OK (importar copia adentro, dedup, externo a proposito, extraer)\n");
        return true;
    }

    // ---- modsave [prefijo] : AUDIT del guardado (versiones): el STACK de modificadores
    //      (Mirror con target/params + SubSurf + Screw), los objetos espejo/instancia/curva,
    //      el stack de CONSTRAINTS de un objeto y el riel de camara ahora VIAJAN en el .w3d. Guarda -> reabre ->
    //      verifica params -> re-guarda -> byte a byte (como armsave). ----
    if (cmd == "modsave") {
        std::string pref; ss >> pref;
        if (pref.empty()) pref = W3dDebugFile("modsave");
        std::string f1 = pref + "1.w3d", f2 = pref + "2.w3d";
        extern void RestartScene();
        RestartScene();
        PlayAnimation = false;
        // --- pivot (target del Mirror) + malla con stack de 3 modificadores ---
        Mesh* piv = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        piv->name = "Pivote"; piv->pos = Vector3(2, 0, 0);
        Mesh* base = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
        base->name = "Base";
        base->AddModifier(ModifierType::Mirror);
        { Modifier* md = base->modifiers.back();
          md->axisX = false; md->axisY = true; md->target = piv;
          md->merge = false; md->mergeDist = 0.25f; md->clipping = false; md->showEdit = false; }
        base->AddModifier(ModifierType::SubdivisionSurface);
        { Modifier* md = base->modifiers.back();
          md->subLevel = 2.0f; md->subRenderLevel = 3.0f; md->subSimple = true; md->showViewport = false; }
        base->AddModifier(ModifierType::Screw);
        { Modifier* md = base->modifiers.back();
          md->screwAngle = 180.0f; md->screwHeight = 0.5f; md->screwSteps = 8.0f; md->screwRenderSteps = 12.0f;
          md->screwAxis = 2; md->screwStretchU = false; md->screwSmooth = false; md->screwMerge = false; md->screwFlip = true; }
        base->GenerateMeshModified();
        // --- objetos que antes se PERDIAN al guardar: instancia, constraint, espejo, curva ---
        Instance* in = new Instance(NULL, base);
        in->name = "Copia"; in->count = 3; in->mirror = true; in->mirrorAxis = 2; in->pos = Vector3(0, 0, 4);
        // el objeto Constraint viejo se dio de baja: lo que antes era un nodo "Atado" con
        // copyPos(X,-,Z) hacia "Base" ahora es un Empty con un CONSTRAINT encima, que es la
        // misma referencia por nombre vista desde el modelo nuevo (la fuente, no el destino).
        Empty* cn = new Empty(NULL);
        cn->name = "Atado";
        { W3dConstraint* c = new W3dConstraint(W3dConstraintType::CopyLocation);
          c->axisX = true; c->axisY = false; c->axisZ = true; c->sourceName = "Base";
          cn->constraints.push_back(c); }
        Mirror* eo = new Mirror(NULL);
        eo->name = "Espejo"; eo->mirrorX = true; eo->mirrorZ = false; eo->SetTarget("Base");
        // curva desde archivo (formato "count/p x y z") + camara con riel sobre ella
        std::string curvePath = pref + "curva.txt";
        { FILE* fc = fopen(curvePath.c_str(), "w");
          if (!fc) { err = "modsave: no pude escribir " + curvePath; return false; }
          fputs("count 3\np 0 0 0\np 1 0 0\np 2 1 0\n", fc); fclose(fc); }
        Curve* cv = new Curve(NULL);
        if (!cv->LoadFromFile(curvePath)) { err = "modsave: no cargo la curva de prueba"; return false; }
        cv->name = "RielCurva";
        Camera* cam = new Camera(NULL, Vector3(0, 0, 5), Vector3(0, 0, 0));
        cam->name = "Cam"; cam->SetRail("RielCurva"); cam->offsetRail = 7;
        DeselectAll(); ActiveObj = NULL;
        // --- guardar 1 / reabrir / verificar ---
        extern bool SaveW3D(const std::string&);
        if (!SaveW3D(f1)) { err = "modsave: fallo el guardado 1"; return false; }
        extern void OpenProjectNow(const std::string&);
        OpenProjectNow(f1);
        Mesh* base2 = NULL; Instance* in2 = NULL; Object* cn2 = NULL;
        Mirror* eo2 = NULL; Curve* cv2 = NULL; Camera* cam2 = NULL;
        { std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
          while (!st.empty()) { Object* o = st.back(); st.pop_back();
              if (o->getType() == ObjectType::mesh && o->name == "Base") base2 = (Mesh*)o;
              if (o->getType() == ObjectType::instance && o->name == "Copia") in2 = (Instance*)o;
              if (o->name == "Atado") cn2 = o;
              if (o->getType() == ObjectType::mirror && o->name == "Espejo") eo2 = (Mirror*)o;
              if (o->getType() == ObjectType::curve && o->name == "RielCurva") cv2 = (Curve*)o;
              if (o->getType() == ObjectType::camera && o->name == "Cam") cam2 = (Camera*)o;
              for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); } }
        if (!base2 || !in2 || !cn2 || !eo2 || !cv2 || !cam2) {
            err = "modsave: falta algun objeto recargado (mesh/instancia/'Atado'/espejo/curva/camara)"; return false; }
        bool ok = true;
        // el stack recargado: mirror(params+target) -> subsurf -> screw (el orden importa)
        bool stackOk = base2->modifiers.size() == 3 &&
                       base2->modifiers[0]->type == ModifierType::Mirror &&
                       base2->modifiers[1]->type == ModifierType::SubdivisionSurface &&
                       base2->modifiers[2]->type == ModifierType::Screw;
        bool mirOk = false, subOk = false, scrOk = false;
        if (stackOk) {
            Modifier* m0 = base2->modifiers[0];
            mirOk = !m0->axisX && m0->axisY && !m0->axisZ && !m0->merge && !m0->clipping &&
                    fabsf(m0->mergeDist - 0.25f) < 1e-6f && !m0->showEdit &&
                    m0->target && m0->target->name == "Pivote";
            Modifier* m1 = base2->modifiers[1];
            subOk = fabsf(m1->subLevel - 2.0f) < 1e-6f && fabsf(m1->subRenderLevel - 3.0f) < 1e-6f &&
                    m1->subSimple && !m1->showViewport;
            Modifier* m2 = base2->modifiers[2];
            scrOk = fabsf(m2->screwAngle - 180.0f) < 1e-4f && fabsf(m2->screwHeight - 0.5f) < 1e-6f &&
                    fabsf(m2->screwSteps - 8.0f) < 1e-6f && fabsf(m2->screwRenderSteps - 12.0f) < 1e-6f &&
                    m2->screwAxis == 2 && !m2->screwStretchU && !m2->screwSmooth && !m2->screwMerge && m2->screwFlip;
        }
        printf("      [modsave] stack=%s mirror=%s subsurf=%s screw=%s genValido=%s\n",
               stackOk?"OK":"MAL", mirOk?"OK":"MAL", subOk?"OK":"MAL", scrOk?"OK":"MAL",
               base2->genValid?"OK":"MAL (no se regenero la malla)");
        if (!stackOk || !mirOk || !subOk || !scrOk || !base2->genValid) ok = false;
        // los objetos sueltos con sus params/targets
        bool inOk = in2->count == 3 && in2->mirror && in2->mirrorAxis == 2 &&
                    in2->target && in2->target->name == "Base";
        // el stack de constraints del Empty: mismo tipo, mismos ejes y la fuente RELIGADA por
        // nombre (W3dConstraintsResolveNames corre al final de la carga)
        bool cnOk = cn2->constraints.size() == 1 &&
                    cn2->constraints[0]->type == W3dConstraintType::CopyLocation &&
                    cn2->constraints[0]->axisX && !cn2->constraints[0]->axisY && cn2->constraints[0]->axisZ &&
                    cn2->constraints[0]->sourceName == "Base" &&
                    cn2->constraints[0]->sourceObj == (Object*)base2;
        bool eoOk = eo2->mirrorX && !eo2->mirrorY && !eo2->mirrorZ && eo2->target && eo2->target->name == "Base";
        bool cvOk = cv2->vertexSize == 3 && !cv2->origin.empty();
        bool camOk = cam2->Rail == cv2 && cam2->offsetRail == 7;
        printf("      [modsave] instancia=%s stack-constraints=%s espejo=%s curva=%s riel-camara=%s\n",
               inOk?"OK":"MAL", cnOk?"OK":"MAL", eoOk?"OK":"MAL", cvOk?"OK":"MAL", camOk?"OK":"MAL");
        if (!inOk || !cnOk || !eoOk || !cvOk || !camOk) ok = false;
        // --- guardar 2 y comparar BYTE A BYTE (round-trip estable) ---
        if (!SaveW3D(f2)) { err = "modsave: fallo el guardado 2"; return false; }
        std::vector<unsigned char> d1, d2;
        if (!w3dFileSystem::ReadFileBytes(f1, d1) || !w3dFileSystem::ReadFileBytes(f2, d2)) { err = "modsave: no pude releer los .w3d"; return false; }
        W3dNormalizeProj(d2, f1, f2);   // la carpeta de assets generados lleva el nombre del proyecto
        bool equal = (d1 == d2);
        printf("      [modsave] round-trip byte a byte: %s (%d vs %d bytes)\n",
               equal?"IDENTICOS":"DIFIEREN", (int)d1.size(), (int)d2.size());
        if (!equal && d1.size() == d2.size())
            for (size_t i = 0; i < d1.size(); i++) if (d1[i] != d2[i]) {
                size_t from = (i > 40) ? i - 40 : 0;
                printf("      [modsave] 1: ...%s...\n      [modsave] 2: ...%s...\n",
                       std::string((const char*)&d1[from], (std::min)(d1.size() - from, (size_t)80)).c_str(),
                       std::string((const char*)&d2[from], (std::min)(d2.size() - from, (size_t)80)).c_str());
                break;
            }
        if (!equal) ok = false;
        if (!ok) { err = "modsave: el audit de serializacion fallo (ver arriba)"; return false; }
        printf("      [modsave] OK (stack de modificadores + espejo/instancia/curva + constraints + riel: guardan, reabren y re-guardan identico)\n");
        return true;
    }

    handled = false;
    return false;
}
