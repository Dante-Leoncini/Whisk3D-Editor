#include "edit/NormalEdit.h"
#include "Helpers.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/Modifier.h"
#include "edit/MeshEdit.h"
#include "render/RayTracer.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/Pick3D.h"
#include "ViewPorts/ViewPort3D.h"
#include "importers/import_obj.h"
#include "io/W3dMesh.h"
#include "io/W3dMeshBin.h"
#include <set>
#include "ViewPorts/PopUp/RedoMeshPanel.h"
#include "objects/ObjectMode.h"
#include "objects/Light.h"
#include "objects/Armature.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

bool ScriptModelingCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    // Comparar por esquina, porque el render puede separar vertices en una costura.
    if (cmd == "normalcheck") {
        Mesh* mesh = ScriptActiveMesh();
        std::string op;
        ss >> op;
        if (!mesh || !mesh->normals) { err = "normalcheck: se necesita una malla"; return false; }
        if (op == "mode") {
            LayoutModePick(NormalEditModeItem);
            if (!NormalEditActive()) { err = "no entro en edicion de normales"; return false; }
            return true;
        }
        if (op == "pick") {
            int i; std::string modifier;
            std::vector<NormalGuide> guides;
            NormalEditGuides(guides);
            if (!(ss >> i) || i < 0 || i >= (int)guides.size()) { err = "indice de guia incorrecto"; return false; }
            ss >> modifier;
            Viewport3D* vp = Viewport3DActive;
            const NormalGuide& guide = guides[i];
            float x, y;
            if (!vp || !vp->ProjectPoint(guide.start + (guide.end-guide.start)*(modifier == "origin" ? 0.0f : 0.8f), x, y)) {
                err = "guia fuera de la vista"; return false;
            }
            const int mx = vp->x + (int)(x+0.5f), my = vp->y + (int)(y+0.5f);
            extern int W3dScreenHeight;
            extern bool LShiftPressed;
            const bool shift = LShiftPressed;
            LShiftPressed = modifier == "shift";
            ScenePick3D(mx, my, vp->x, vp->y, vp->width, vp->height, W3dScreenHeight);
            LShiftPressed = shift;
            NormalEditGuides(guides);
            if (i >= (int)guides.size() || !guides[i].selected) { err = "el click no selecciono la normal esperada"; return false; }
            if (modifier != "shift") {
                Vector3 center;
                if (!NormalEditCenter(center) || (center-guides[i].start).Length() > 0.0001f) {
                    err = "el gizmo no esta en la normal que se eligio"; return false;
                }
            }
            return true;
        }
        if (op == "lines") {
            int expected = 0;
            ss >> expected;
            std::vector<NormalGuide> guides;
            NormalEditGuides(guides);
            if ((int)guides.size() != expected) { err = "cantidad incorrecta de normales visibles"; return false; }
            return true;
        }
        mesh->EnsureEdit();
        static std::vector<float> savedPositions;
        static std::vector<GLbyte> savedNormals;
        std::vector<float> positions;
        std::vector<GLbyte> normals;
        for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
            const std::vector<int>& ring = mesh->faces3d[f].idx;
            for (size_t i = 0; i < ring.size(); ++i) {
                const int start = 3*ring[i];
                positions.insert(positions.end(), mesh->vertex+start, mesh->vertex+start+3);
                normals.insert(normals.end(), mesh->normals+start, mesh->normals+start+3);
            }
        }
        if (op == "save") {
            savedPositions.swap(positions);
            savedNormals.swap(normals);
            return true;
        }
        if (op == "move") {
            std::string lock; ss >> lock;
            if (savedPositions.size() != positions.size() || savedNormals.size() != normals.size()) {
                err = "cambio la topologia de las caras"; return false;
            }
            bool moved = false, changed = false;
            size_t start = 0;
            for (size_t f = 0; f < mesh->faces3d.size(); ++f) {
                const size_t end = start + 3 * mesh->faces3d[f].idx.size();
                const bool sameFace = std::equal(positions.begin()+start, positions.begin()+end, savedPositions.begin()+start);
                const bool sameNormals = std::equal(normals.begin()+start, normals.begin()+end, savedNormals.begin()+start);
                if ((sameFace || lock == "locked") && !sameNormals) { err = "se perdieron normales protegidas"; return false; }
                moved |= !sameFace;
                changed |= !sameNormals;
                start = end;
            }
            if (!moved || (lock != "locked" && !changed)) { err = "el movimiento no se aplico"; return false; }
            return true;
        }
        int expected = 0;
        if (op != "changed" || !(ss >> expected)) { err = "normalcheck changed <esquinas>"; return false; }
        if (positions != savedPositions || normals.size() != savedNormals.size()) {
            err = "editar normales altero la geometria"; return false;
        }
        int changed = 0;
        for (size_t i = 0; i < normals.size(); i+=3)
            if (normals[i]!=savedNormals[i] || normals[i+1]!=savedNormals[i+1] || normals[i+2]!=savedNormals[i+2]) ++changed;
        printf("      [normalcheck] %d esquinas cambiaron, esperadas %d\n", changed, expected);
        if (changed != expected) { err = "cambiaron normales incorrectas"; return false; }
        return true;
    }

    // ---- vertinfo <objeto> : los GRUPOS DE VERTICES de una malla (sidecar
    //      <modelo>.groups.json -> VertexGroup) con su mapeo a RENDER + la pos y el
    //      color del primer vert de cada grupo (para que la prueba de los binds lua
    //      vertexGroup/setVertices/setVertexColor pueda verificar el efecto).
    //      FALLA si el objeto no existe o no es una malla. ----
    // ---- vertrender <malla> <i> [ex ey ez tol] : el vertice i (desde 1, como en lua) del array de RENDER de la malla, en
    //      coordenadas del motor (y arriba). Sin esperado lo imprime. Lo usa el deshacer de los scripts (setVertexPos) ----
    if (cmd == "vertrender") {
        std::string name; int i = 0;
        if (!(ss >> name >> i)) { err = "vertrender: <malla> <i> [ex ey ez tol]"; return false; }
        Object* o = SceneCollection ? FindObjectByName(SceneCollection, name) : NULL;
        if (!o || o->getType() != ObjectType::mesh) { err = "vertrender: no hay una malla '" + name + "'"; return false; }
        Mesh* m = (Mesh*)o;
        if (!m->vertex || i < 1 || i > m->vertexSize) { err = "vertrender: indice fuera de la malla"; return false; }
        const GLfloat* v = m->vertex + (size_t)(i - 1) * 3;
        float ex, ey, ez, tol;
        if (ss >> ex >> ey >> ez >> tol) {
            if (fabsf(v[0]-ex) > tol || fabsf(v[1]-ey) > tol || fabsf(v[2]-ez) > tol) {
                char b[200]; sprintf(b, "vertrender: el vertice %d de '%s' esta en (%.4f,%.4f,%.4f), se esperaba (%.4f,%.4f,%.4f)", i, name.c_str(), v[0], v[1], v[2], ex, ey, ez); err = b; return false;
            }
        } else printf("      [vertrender] '%s' %d en (%.4f,%.4f,%.4f)\n", name.c_str(), i, v[0], v[1], v[2]);
        return true;
    }
    // ---- undohas <0|1> [redo 0|1] : hay (o no) algo para deshacer (y para rehacer) ----
    if (cmd == "undohas") {
        int esp = -1, espRedo = -1; std::string r; ss >> esp; if (ss >> r >> espRedo) {}
        if (esp >= 0 && (UndoHasSomething() ? 1 : 0) != esp) { err = esp ? "undohas: no hay nada para deshacer" : "undohas: hay algo para deshacer"; return false; }
        if (espRedo >= 0 && (UndoHasRedo() ? 1 : 0) != espRedo) { err = espRedo ? "undohas: no hay nada para rehacer" : "undohas: hay algo para rehacer"; return false; }
        return true;
    }
    if (cmd == "vertinfo") {
        // vertinfo <malla> [grupo [cps [render]]]: el nombre de la malla es UN token
        // (los demas argumentos son asserts opcionales, ver abajo). Un nombre con
        // espacios se pasa entrecomillado.
        std::string name;
        if (!(ss >> name) || name.empty()) { err = "vertinfo: falta el nombre del objeto"; return false; }
        if (name.size() > 1 && name[0] == '"') {
            name.erase(0, 1);
            while (name.empty() || name[name.size()-1] != '"') { std::string t; if (!(ss >> t)) break; name += " " + t; }
            if (!name.empty() && name[name.size()-1] == '"') name.erase(name.size()-1);
        }
        Mesh* m = NULL;
        std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
        while (!st.empty() && !m) { Object* o = st.back(); st.pop_back();
            if (o->name == name && o->getType() == ObjectType::mesh) { m = (Mesh*)o; break; }
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
        if (!m) { err = "vertinfo: no hay una malla '" + name + "'"; return false; }
        std::string groupEsp; int cpsEsp = -1, renderEsp = -1;
        ss >> groupEsp; if (!(ss >> cpsEsp)) cpsEsp = -1; if (!(ss >> renderEsp)) renderEsp = -1;
        bool seenGroup = false;
        printf("      [vertinfo] '%s' verts=%d grupos=%d ctrlMap=%d\n", m->name.c_str(),
               m->vertexSize, (int)m->vertexGroups.size(), (int)m->vertCtrlPoint.size());
        for (size_t g = 0; g < m->vertexGroups.size(); g++) {
            VertexGroup* vg = m->vertexGroups[g];
            if (!vg) continue;
            // el mapeo control-point -> render: los MISMOS pasos que el bind lua
            // vertexGroup() (via vertCtrlPoint; sin mapa los indices ya son de render)
            int nRender = 0, first = -1;
            if (!m->vertCtrlPoint.empty()) {
                size_t limit = m->vertCtrlPoint.size();
                if ((size_t)m->vertexSize < limit) limit = (size_t)m->vertexSize;
                for (size_t i = 0; i < limit; i++) {
                    int cp = m->vertCtrlPoint[i];
                    for (size_t k = 0; k < vg->verts.size(); k++)
                        if (vg->verts[k] == cp) { nRender++; if (first < 0) first = (int)i; break; }
                }
            } else {
                for (size_t k = 0; k < vg->verts.size(); k++)
                    if (vg->verts[k] >= 0 && vg->verts[k] < m->vertexSize) {
                        nRender++; if (first < 0) first = vg->verts[k];
                    }
            }
            printf("         grupo '%s' cps=%d render=%d", vg->name.c_str(),
                   (int)vg->verts.size(), nRender);
            // ASSERT opcional: vertinfo <malla> <grupo> <cps> [render]. 'cps' es
            // cuantos control-points nombra el grupo -- lo que de verdad se guarda
            // y se relee. Un grupo que cruza una COSTURA (varios control-points en
            // la MISMA posicion) tiene que volver del archivo con TODOS: el peso se
            // guarda por posicion, asi que al cargar se reparte a cada uno.
            if (!groupEsp.empty() && vg->name == groupEsp) {
                seenGroup = true;
                if (cpsEsp >= 0 && (int)vg->verts.size() != cpsEsp) {
                    char b[190];
                    snprintf(b, sizeof(b), "vertinfo: el grupo '%s' tiene %d control-point(s) y se esperaban %d",
                             groupEsp.c_str(), (int)vg->verts.size(), cpsEsp);
                    err = b; printf("\n"); return false;
                }
                if (renderEsp >= 0 && nRender != renderEsp) {
                    char b[190];
                    snprintf(b, sizeof(b), "vertinfo: el grupo '%s' cubre %d render-vert(s) y se esperaban %d",
                             groupEsp.c_str(), nRender, renderEsp);
                    err = b; printf("\n"); return false;
                }
            }
            if (first >= 0 && m->vertex)
                printf(" v0=%d pos=(%g,%g,%g)", first,
                       (double)m->vertex[first*3], (double)m->vertex[first*3+1],
                       (double)m->vertex[first*3+2]);
            if (first >= 0 && m->vertexColor)
                printf(" color=(%d,%d,%d,%d)", (int)m->vertexColor[first*4],
                       (int)m->vertexColor[first*4+1], (int)m->vertexColor[first*4+2],
                       (int)m->vertexColor[first*4+3]);
            printf("\n");
        }
        if (!groupEsp.empty() && !seenGroup) {
            err = "vertinfo: la malla '" + name + "' no tiene el grupo '" + groupEsp + "'";
            return false;
        }
        return true;
    }
    // ---- meshinfo : lista las mallas de la escena con sus MESH PARTS (materiales) -> verificar el import multi-material. ----
    // ---- meshesnoedit : marca TODAS las mallas de la escena como NO-EDITABLES (descarta datos de edicion;
    //      conserva grupos/formas/skinning). Al guardar, el .w3db sale COMPACTO (skinning agrupado horneado) y
    //      sin caras/bordes -> mas liviano y sin recalculos al abrir en el telefono. Para preparar demos de juego. ----
    if (cmd == "meshesnoedit") {
        int n = 0;
        std::vector<Object*> st; if (SceneCollection) st.push_back(SceneCollection);
        while (!st.empty()) { Object* o = st.back(); st.pop_back();
            if (o->getType() == ObjectType::mesh) { Mesh* m = (Mesh*)o;
                if (!m->noEditable) { m->InvalidateEdit(); m->ComputeAABBOnly(); m->noEditable = true; n++; }
            }
            for (size_t i = 0; i < o->Childrens.size(); i++) st.push_back(o->Childrens[i]); }
        // forzar que el proximo guardado RE-HORNEE los .w3db (sino copia la entrada vieja del contenedor
        // sin tocar, y el skinning compacto no se escribe). Ver W3dMeshesSavePrepare.
        extern bool g_w3dRebakeMeshes; g_w3dRebakeMeshes = true;
        printf("      [mallasnoedit] %d malla(s) marcadas no-editables + re-horneado activado (el .w3db saldra compacto)\n", n);
        return true;
    }
    // ---- meshpolys [tris quads ngons] : las CARAS LOGICAS (faces3d) de la malla activa por cantidad de lados. Con los
    //      tres numeros, ademas verifica (falla si no coinciden). La malla de un recurso con la edicion pendiente se
    //      lee primero (como el export) ----
    if (cmd == "meshpolys") {
        int et = -1, eq = -1, en = -1; ss >> et >> eq >> en;
        if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) { err = "meshpolys: el activo no es una malla"; return false; }
        Mesh* m = (Mesh*)ActiveObj;
        if (!m->pendingEdit.empty()) W3dMeshBinMaterializeEdit(m);
        int t = 0, q = 0, n = 0, maxSides = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const int s = (int)m->faces3d[f].idx.size();
            if (s == 3) t++; else if (s == 4) q++; else if (s > 4) n++;
            if (s > maxSides) maxSides = s;
        }
        printf("      [meshpolys] '%s' tris=%d quads=%d ngons=%d (max %d lados) render=%d triangulos\n",
               m->name.c_str(), t, q, n, maxSides, m->facesSize / 3);
        if (et >= 0 && (t != et || q != eq || n != en)) {
            char b[200]; snprintf(b, sizeof b, "meshpolys: tris=%d quads=%d ngons=%d, se esperaba %d %d %d", t, q, n, et, eq, en);
            err = b; return false;
        }
        return true;
    }
    // ---- edithide <hide|hideunselected|reveal> : H / Shift+H / Alt+H en Edit Mode (LayoutEditHide) ----
    // ---- edithidden <vertices> <aristas> <caras> : ASSERT de lo oculto en la jaula (y de lo que dibuja la malla) ----
    if (cmd == "edithide") {
        std::string q; ss >> q;
        extern bool LayoutEditHide(int what);
        const int w = (q == "reveal") ? 2 : (q == "hideunselected") ? 1 : 0;
        if (!LayoutEditHide(w)) { err = "edithide: no hay malla en Edit Mode"; return false; }
        return true;
    }
    if (cmd == "edithidden") {
        int ev = -1, ee = -1, ef = -1; ss >> ev >> ee >> ef;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "edithidden: no hay malla activa"; return false; }
        m->EnsureEdit();
        EditMesh* e = m->edit; if (!e) { err = "edithidden: sin jaula"; return false; }
        int v = 0, ed = 0, f = 0, sel = 0;
        for (size_t k = 0; k < e->vertHid.size(); k++) v += e->vertHid[k];
        for (size_t k = 0; k < e->edgeHid.size(); k++) ed += e->edgeHid[k];
        for (size_t k = 0; k < e->faceHid.size(); k++) f += e->faceHid[k];
        for (size_t k = 0; k < e->vertSel.size(); k++) sel += e->vertSel[k];
        printf("      [edithidden] '%s': %d vertices, %d aristas, %d caras ocultas (de %d/%d/%d); %d vertices elegidos; "
               "la malla dibuja %d indices\n", m->name.c_str(), v, ed, f, e->NumVerts(), e->NumEdges(), e->NumFaces(), sel,
               e->numHidden > 0 ? (int)e->visTris.size() : m->facesSize);
        if (ev >= 0 && (v != ev || ed != ee || f != ef)) {
            char b[160]; snprintf(b, sizeof b, "edithidden: %d/%d/%d ocultos, se esperaba %d/%d/%d", v, ed, f, ev, ee, ef);
            err = b; return false;
        }
        return true;
    }
    if (cmd == "meshinfo") {
        std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
        int nm=0;
        while(!st.empty()){ Object* o=st.back(); st.pop_back();
            if (o->getType()==ObjectType::mesh){ Mesh* m=(Mesh*)o; nm++;
                printf("      [mesh] '%s' verts=%d faces3d=%d tris(idx/3)=%d edges=%d meshParts=%d\n", m->name.c_str(), m->vertexSize, (int)m->faces3d.size(), m->facesSize/3, (int)(m->edges.size()/2), (int)m->materialsGroup.size());
                // DIAGNOSTICO AGRUPACION: posiciones UNICAS (puntos) vs render-verts, y el nCtrl vigente.
                // Si nP << verts hay redundancia que el skinning por control-point puede aprovechar (calcular
                // la pose 1 vez por punto y copiarla a sus render-verts); si nCtrl == verts el CSR NO esta
                // agrupando (el .w3db se guardo con ctrl=identidad) y se pierde ese ahorro.
                if (m->vertexSize > 0) {
                    W3dMeshPoints P; W3dMeshComputePoints(m, P);
                    printf("         puntos(pos+pesos unicos)=%d  nCtrl(CSR)=%d  %s\n", P.nP, m->skinNCtrl,
                           (P.nP > 0 && P.nP < m->vertexSize*9/10) ? "<-- REDUNDANCIA: hay para agrupar" : "(sin agrupar posible o ya agrupado)");
                }
                if (!m->uvMaps.empty() || !m->uvExtra.empty()) {   // capas UV: las del editor + las que estan en el render
                    printf("         uvMaps=%d activa=%d uvExtra=[", (int)m->uvMaps.size(), m->uvActiveMap);
                    for (size_t k = 0; k < m->uvExtra.size(); k++) printf("%s%d", k ? "," : "", (int)(m->uvExtra[k].size() / 2));
                    printf("]\n");
                }
                if (m->flipbook)   // animacion UV = flipbook del Core (para verificar texto/v4 en los tests)
                    printf("         uvanim frames=%d fps=%g eje=%s desfase=%d\n", m->flipbook->frames, (double)m->flipbook->fps, m->flipbook->rows > 1 ? "v" : "u", m->flipPlay.offset);
                for (size_t g=0; g<m->materialsGroup.size(); g++){ MaterialGroup& mg=m->materialsGroup[g];
                    printf("         part[%d] mat='%s' tris=%d\n", (int)g, mg.material?mg.material->name.c_str():"(none)", mg.indicesDrawnCount/3); }
            }
            for(size_t i=0;i<o->Childrens.size();i++) st.push_back(o->Childrens[i]); }
        printf("      [meshinfo] %d malla(s)\n", nm);
        return true;
    }

    // ---- geninfo : estado de la malla generada por modificadores de la malla activa ----
    if (cmd == "geninfo") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        printf("      [geninfo] %s: genValido=%d genTris=%d | faces3d=%d tris propios=%d | modificadores=%d | edit=%d\n",
               m->name.c_str(), m->genValid ? 1 : 0, m->genValid ? m->genFacesSize / 3 : 0, (int)m->faces3d.size(), m->facesSize / 3,
               (int)m->modifiers.size(), ((Object*)m == g_editMesh) ? 1 : 0);
        return true;
    }
    // ---- tricheck : cada cara de faces3d triangulada (W3dTriangulateFace) cubre exactamente su area? ----
    if (cmd == "tricheck") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        int bad = 0, ngons = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) {
            const std::vector<int>& id = m->faces3d[f].idx; const int nn = (int)id.size(); if (nn < 3) continue;
            if (nn > 4) ngons++;
            Vector3 nrm(0, 0, 0), av(0, 0, 0);
            for (int i = 0; i < nn; i++) { const float* a = m->vertex + id[i] * 3; const float* b = m->vertex + id[(i + 1) % nn] * 3;
                Vector3 p0(a[0], a[1], a[2]), p1(b[0], b[1], b[2]);
                nrm.x += (p0.y - p1.y) * (p0.z + p1.z); nrm.y += (p0.z - p1.z) * (p0.x + p1.x); nrm.z += (p0.x - p1.x) * (p0.y + p1.y);
                av += Vector3::Cross(p0, p1); }
            if (nrm.Length() < 1e-9f) continue;
            nrm = nrm.Normalized();
            const float areaPoly = 0.5f * av.Dot(nrm);
            std::vector<MeshIndex> tri; W3dTriangulateFace(m->vertex, id, tri);
            float areaTris = 0.0f; bool neg = false;
            for (size_t t = 0; t + 2 < tri.size(); t += 3) {
                const float* a = m->vertex + tri[t] * 3; const float* b = m->vertex + tri[t + 1] * 3; const float* c = m->vertex + tri[t + 2] * 3;
                Vector3 p0(a[0], a[1], a[2]), p1(b[0], b[1], b[2]), p2(c[0], c[1], c[2]);
                const float at = 0.5f * Vector3::Cross(p1 - p0, p2 - p0).Dot(nrm);
                if (at < -1e-5f) neg = true; areaTris += at; }
            if (neg || fabsf(areaTris - areaPoly) > 1e-3f * (areaPoly > 1.0f ? areaPoly : 1.0f)) {
                bad++;
                printf("      [tricheck] MAL cara %d (%d corners) area poly %.4f tris %.4f%s | corners:", (int)f, nn, areaPoly, areaTris, neg ? " (dado vuelta)" : "");
                for (int k = 0; k < nn; k++) { const float* q = m->vertex + id[k] * 3; printf(" %d(%.2f,%.2f,%.2f)", id[k], q[0], q[1], q[2]); }
                printf("\n");
            }
        }
        printf("      [tricheck] %s: %d caras (%d ngons), %d con triangulacion mal\n", m->name.c_str(), (int)m->faces3d.size(), ngons, bad);
        if (bad) { err = "tricheck: hay caras mal trianguladas"; return false; }
        return true;
    }
    // ---- xray <0|1> : el toggle X-Ray del menu Overlays, para pruebas y capturas ----
    if (cmd == "xray") { int v = 0; ss >> v; g_xray = (v != 0); g_redraw = true; return true; }

    // ---- editinfo : imprime la malla EDITABLE (verts + faces3d) con histograma de lados (tris/quads/ngons) ----
    if (cmd == "editinfo") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        int tri=0,quad=0,ngon=0; for(size_t f=0;f<m->faces3d.size();f++){ int s=(int)m->faces3d[f].idx.size(); if(s==3)tri++; else if(s==4)quad++; else if(s>4)ngon++; }
        printf("      [edit] verts=%d faces3d=%d (tris=%d quads=%d ngons=%d) render tris=%d looseE=%d looseV=%d\n",
               m->vertexSize, (int)m->faces3d.size(), tri, quad, ngon, m->facesSize/3,
               (int)(m->looseEdges.size()/2), (int)m->looseVerts.size());
        return true;
    }
    // ---- editbbox : bounding box de la malla EDITABLE (vertex[]) ----
    if (cmd == "editbbox") {
        Mesh* m = ScriptActiveMesh(); if(!m||!m->vertex||m->vertexSize<=0){err="sin malla editable";return false;}
        float mn[3]={1e30f,1e30f,1e30f},mx[3]={-1e30f,-1e30f,-1e30f};
        for(int i=0;i<m->vertexSize;i++) for(int k=0;k<3;k++){ float p=m->vertex[i*3+k]; if(p<mn[k])mn[k]=p; if(p>mx[k])mx[k]=p; }
        printf("      [editbbox] x[%.3f..%.3f] y[%.3f..%.3f] z[%.3f..%.3f]\n",mn[0],mx[0],mn[1],mx[1],mn[2],mx[2]);
        return true;
    }
    // ---- triangulate : triangula las caras SELECCIONADAS (Edit Mode) de la malla activa ----
    if (cmd == "triangulate") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (InteractionMode != EditMode) { err="triangulate necesita Edit Mode"; return false; }
        if (!m->TriangulateSelectionEdit()) { err="no se triangulo nada (sin caras >3 lados seleccionadas)"; return false; }
        return true;
    }
    // ---- modaxis <x|y|z> <0|1> / modmerge <0|1> [dist] : cambia params del modificador activo (Mirror) + regenera ----
    if (cmd == "modaxis" || cmd == "modmerge") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (m->activeModifier<0 || m->activeModifier>=(int)m->modifiers.size()){err="sin modificador activo";return false;}
        Modifier* mod = m->modifiers[m->activeModifier];
        if (cmd == "modaxis"){ std::string e; int on=1; ss>>e>>on; if(e=="x")mod->axisX=on; else if(e=="y")mod->axisY=on; else if(e=="z")mod->axisZ=on; }
        else { int on=1; float dist=-1; ss>>on>>dist; mod->merge=on; if(dist>=0) mod->mergeDist=dist; }
        m->GenerateMeshModified(); return true;
    }
    // ---- modclip <0|1> : activa/desactiva el clipping del modificador activo (Mirror) ----
    if (cmd == "modclip") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (m->activeModifier<0 || m->activeModifier>=(int)m->modifiers.size()){err="sin modificador activo";return false;}
        int on=1; ss>>on; m->modifiers[m->activeModifier]->clipping=on; return true;
    }
    // ---- modsub <level> <simple 0|1> : setea el nivel viewport + modo (Simple/Catmull) del subsurf activo + regenera ----
    if (cmd == "modsub") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (m->activeModifier<0 || m->activeModifier>=(int)m->modifiers.size()){err="sin modificador activo";return false;}
        Modifier* mod = m->modifiers[m->activeModifier];
        int lvl=1, simple=0; ss>>lvl>>simple; mod->subLevel=lvl; mod->subSimple=(simple!=0);
        m->GenerateMeshModified(); return true;
    }
    // ---- modscrew <angle> <height> <steps> <axis 0|1|2> : setea el screw activo + regenera ----
    if (cmd == "modscrew") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (m->activeModifier<0 || m->activeModifier>=(int)m->modifiers.size()){err="sin modificador activo";return false;}
        Modifier* mod = m->modifiers[m->activeModifier];
        float ang=360, hei=0, st=16; int ax=1; ss>>ang>>hei>>st>>ax;
        mod->screwAngle=ang; mod->screwHeight=hei; mod->screwSteps=st; mod->screwAxis=ax;
        int sm, mg, fl; // opcionales: smooth / merge / flip (solo se aplican si vienen)
        if (ss>>sm) mod->screwSmooth=(sm!=0);
        if (ss>>mg) mod->screwMerge=(mg!=0);
        if (ss>>fl) mod->screwFlip=(fl!=0);
        m->GenerateMeshModified(); return true;
    }
    // ---- rendermode <0|1> : setea g_modRenderMode (Subdivision usa subRenderLevel) + regenera la malla activa ----
    if (cmd == "rendermode") {
        extern bool g_modRenderMode; Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        int on=0; ss>>on; g_modRenderMode=(on!=0); m->GenerateMeshModified(); return true;
    }
    // ---- modshow <viewport|edit> <0|1> : toggle de visibilidad del modificador activo + regenera ----
    if (cmd == "modshow") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (m->activeModifier<0 || m->activeModifier>=(int)m->modifiers.size()){err="sin modificador activo";return false;}
        Modifier* mod = m->modifiers[m->activeModifier];
        std::string q; int on=1; ss>>q>>on;
        if (q=="viewport") mod->showViewport=on; else if (q=="edit") mod->showEdit=on; else {err="viewport|edit";return false;}
        m->GenerateMeshModified(); return true;
    }
    // ---- modremove : borra el modificador activo ----
    if (cmd == "modremove") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;} UndoModRemove(m); return true; } // puerta unica (boton Remove)
    // ---- modmove <up|down> : reordena el modificador activo (el orden importa) ----
    if (cmd == "modmove") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;} std::string d; ss>>d; UndoModMove(m, d=="up"?-1:1); return true; }
    // ---- partnew : agrega un mesh part vacio ----
    if (cmd == "partnew") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;} NewMeshPart(m); return true; }
    // ---- partassign <idx> : asigna las caras SELECCIONADAS (edit) al mesh part idx ----
    if (cmd == "partassign") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;} int idx=-1; ss>>idx; m->AssignFacesToMeshPart(idx); return true; }
    // ---- partmove <idx> <up|down> : reordena el mesh part idx (orden de dibujado) ----
    if (cmd == "partmove") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;} int idx=-1; std::string d; ss>>idx>>d; MoveMeshPart(m, idx, d=="up"?-1:1); return true; }
    // ---- separate : Separate (P) -> mueve las caras SELECCIONADAS (edit) a un mesh NUEVO ----
    if (cmd == "separate") { Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        extern bool SeparateSelectionEdit(Mesh*); if(!SeparateSelectionEdit(m)){err="separate: nada que separar (seleccion vacia o total)";return false;} return true; }
    // ---- partcount : imprime la cantidad de mesh parts + los rangos de dibujado (start/count por parte) ----
    if (cmd == "partcount") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        std::string s = "[parts] n="; { char b[32]; sprintf(b,"%d |",(int)m->materialsGroup.size()); s+=b; }
        for (size_t g=0;g<m->materialsGroup.size();g++){ char b[48]; sprintf(b," [%d:start%d cnt%d]",(int)g,m->materialsGroup[g].startDrawn,m->materialsGroup[g].indicesDrawnCount); s+=b; }
        printf("      %s\n", s.c_str());
        return true;
    }
    // ---- modlist : imprime el stack (nombres en orden + el activo) ----
    if (cmd == "modlist") {
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        std::string s = "[mods] activo="; { char b[16]; sprintf(b,"%d",m->activeModifier); s+=b; } s += " |";
        for (int i=0;i<(int)m->modifiers.size();i++) s += " " + m->ModifierName(i);
        printf("      %s\n", s.c_str());
        return true;
    }
    // ---- worldbbox : bbox en MUNDO de la malla activa (GetWorldMatrix*verts). Prueba la matematica del Join:
    //       tras el join, el bbox-mundo del activo = UNION de los bbox-mundo previos (la geo queda visualmente igual) ----
    if (cmd == "worldbbox") {
        Mesh* m = ScriptActiveMesh();
        if (!m || !m->vertex || m->vertexSize<=0) { err="no hay malla activa con geometria"; return false; }
        Matrix4 W; ActiveObj->GetWorldMatrix(W);
        float mn[3]={1e30f,1e30f,1e30f}, mx[3]={-1e30f,-1e30f,-1e30f};
        for (int i=0;i<m->vertexSize;i++){
            Vector3 w = W * Vector3(m->vertex[i*3], m->vertex[i*3+1], m->vertex[i*3+2]);
            float p[3]={w.x,w.y,w.z};
            for (int k=0;k<3;k++){ if(p[k]<mn[k])mn[k]=p[k]; if(p[k]>mx[k])mx[k]=p[k]; }
        }
        printf("      [worldbbox] x[%.2f..%.2f] y[%.2f..%.2f] z[%.2f..%.2f] verts=%d\n",
               mn[0],mx[0],mn[1],mx[1],mn[2],mx[2], m->vertexSize);
        return true;
    }

    // ---- inset <grosor> [prof] [individual|noborde|riel|relativo|afuera|selafuera|nointerp|noparejo]... : Inset Faces
    //      sobre las caras seleccionadas (la op de malla directo, sin el modal). Verifica que la malla quede sana: los
    //      indices de faces3d dentro de rango, las capas por corner del tamano de los corners, y lo imprime ----
    //      inset modal <dx> : el MODAL por la puerta del teclado/mouse (I, mover hacia el centro, click) + el panel ----
    //      inset begin : arranca el MODAL y lo deja abierto (para manejarlo con el dedo, la barra o el teclado)
    //      inset state 0|1 [min] [max] : el modal abierto (1) o no; abierto, el grosor entre min y max ----
    if (cmd == "inset") {
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        std::string a; ss >> a;
        if (a == "begin") {
            InsetStart(60, 60);   // (lejos del centro, como 'inset modal')
            if (!InsetActive()) { err = "inset begin: el modal no arranco"; return false; }
            return true;
        }
        if (a == "state") {
            int on = 1; float lo = -1e30f, hi = 1e30f; ss >> on; if (ss >> lo) { if (!(ss >> hi)) hi = 1e30f; }
            const float g = InsetCurrentOptions().thickness;
            float cx = 0, cy = 0, ppu = 0; InsetScreenCenter(cx, cy, ppu);
            printf("      [inset] %s, grosor %.4f, profundidad %.4f (centro en pantalla %.0f, %.0f)\n", InsetActive() ? "abierto" : "cerrado",
                   (double)g, (double)InsetCurrentOptions().depth, (double)cx, (double)cy);
            if (InsetActive() != (on != 0)) { err = on ? "inset state: el modal no sigue abierto" : "inset state: el modal sigue abierto"; return false; }
            if (on && (g < lo || g > hi)) { err = "inset state: el grosor no es el esperado"; return false; }
            return true;
        }
        if (a == "modal") {
            int dx = 50; ss >> dx;
            lastMouseX = 60.0f; lastMouseY = 60.0f;   // (lejos del centro: hay lugar para acercarse)
            InsetStart(lastMouseX, lastMouseY);
            if (!InsetActive()) { err = "el modal del inset no arranco"; return false; }
            float cx, cy, ppu; InsetScreenCenter(cx, cy, ppu);
            printf("      [inset] modal: centro en pantalla (%.0f, %.0f), %.1f px por unidad, mouse en (%.0f, %.0f)\n",
                   (double)cx, (double)cy, (double)ppu, (double)lastMouseX, (double)lastMouseY);
            // acercarse 'dx' pixeles al centro (desde donde arranco el mouse)
            const float vx = cx - lastMouseX, vy = cy - lastMouseY, dl = sqrtf(vx*vx + vy*vy);
            if (dl > 1.0f) InsetMotion((int)(lastMouseX + vx * (float)dx / dl), (int)(lastMouseY + vy * (float)dx / dl));
            if (InsetCurrentOptions().thickness <= 0.0f) { err = "inset modal: acercarse al centro no dio grosor"; return false; }
            InsetConfirm();
            if (InsetActive()) { err = "el modal del inset no termino"; return false; }
            if (!RedoMeshPanelActive()) { err = "inset modal: no se abrio el panel"; return false; }
            const int vModal = m->vertexSize;
            InsetCurrentOptions().individual = true; InsetRedoApply();   // (lo que hace una tilde del panel)
            printf("      [inset] modal: grosor=%.4f verts=%d, con Individual desde el panel=%d\n",
                   (double)InsetCurrentOptions().thickness, vModal, m->vertexSize);
            InsetCurrentOptions().individual = false;
        } else {
            InsetOptions o; o.thickness = (float)atof(a.c_str());
            std::string t; bool ensuperficie = false;
            while (ss >> t) {
                if (t == "corner") {   // las caras que comparten el vertice 0 de la edicion (3 en un cubo)
                    m->EnsureEdit(); EditMesh* e = m->edit; if (!e) { err = "inset: sin edicion"; return false; }
                    e->faceSel.assign(e->faces.size(), 0);
                    for (size_t f = 0; f < e->faces.size(); f++)
                        for (size_t k = 0; k < e->faces[f].size(); k++) if (e->faces[f][k] == 0) e->faceSel[f] = 1;
                    continue;
                }
                if (t == "onsurface") { ensuperficie = true; continue; }
                if (t == "individual") o.individual = true; else if (t == "noborder") o.border = false;
                else if (t == "rail") o.rail = true; else if (t == "relative") o.relative = true;
                else if (t == "outside") o.outside = true; else if (t == "seloutside") o.selOutside = true;
                else if (t == "nointerp") o.interpolate = false; else if (t == "nouniform") o.even = false;
                else o.depth = (float)atof(t.c_str());
            }
            std::vector<char> sel;
            if (!m->SelectedFaces3d(sel)) { err = "inset: no hay caras seleccionadas"; return false; }
            UndoCaptureMeshGeo(m);
            float side = 0.0f;   // (el cubo: el mayor |coordenada| de ANTES; todo vertice tiene que seguir en esa superficie)
            for (int i = 0; i < m->vertexSize*3; i++) if (fabsf(m->vertex[i]) > side) side = fabsf(m->vertex[i]);
            if (!m->InsetEdit(o, sel)) { err = "inset: la op no hizo nada"; return false; }
            if (ensuperficie)
                for (int i = 0; i < m->vertexSize; i++) {
                    const float* v = &m->vertex[i*3];
                    const float mx = fabsf(v[0]) > fabsf(v[1]) ? (fabsf(v[0]) > fabsf(v[2]) ? fabsf(v[0]) : fabsf(v[2])) : (fabsf(v[1]) > fabsf(v[2]) ? fabsf(v[1]) : fabsf(v[2]));
                    if (mx < side - 1e-4f) { char b2[160]; sprintf(b2, "inset: el vertice %d (%.3f %.3f %.3f) quedo ADENTRO del cubo (la V)", i, v[0], v[1], v[2]); err = b2; return false; }
                }
        }
        int corners = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) { corners += (int)m->faces3d[f].idx.size();
            for (size_t k = 0; k < m->faces3d[f].idx.size(); k++)
                if (m->faces3d[f].idx[k] < 0 || m->faces3d[f].idx[k] >= m->vertexSize) { err = "inset: indice de faces3d fuera de rango"; return false; } }
        for (size_t k = 0; k < m->uvMaps.size(); k++)
            if ((int)m->uvMaps[k]->uv.size() != corners*2) { err = "inset: la capa UV no tiene un valor por corner"; return false; }
        for (size_t k = 0; k < m->colorLayers.size(); k++)
            if ((int)m->colorLayers[k]->color.size() != corners*4) { err = "inset: la capa de color no tiene un valor por corner"; return false; }
        // en una malla CONVEXA cerrada (el cubo) toda cara tiene que mirar hacia afuera del centro: un anillo al reves
        // (orden de las esquinas dado vuelta) se ve aca
        int toReverse = 0;
        { float c[3] = {0,0,0}; for (int i = 0; i < m->vertexSize; i++) for (int q = 0; q < 3; q++) c[q] += m->vertex[i*3+q] / (float)m->vertexSize;
          for (size_t f = 0; f < m->faces3d.size(); f++) { const std::vector<int>& p = m->faces3d[f].idx; float n[3] = {0,0,0}, fc[3] = {0,0,0};
              for (size_t k = 0; k < p.size(); k++) { const float* a = &m->vertex[p[k]*3]; const float* b = &m->vertex[p[(k+1) % p.size()]*3];
                  n[0] += (a[1]-b[1])*(a[2]+b[2]); n[1] += (a[2]-b[2])*(a[0]+b[0]); n[2] += (a[0]-b[0])*(a[1]+b[1]);
                  for (int q = 0; q < 3; q++) fc[q] += a[q] / (float)p.size(); }
              const float d = n[0]*(fc[0]-c[0]) + n[1]*(fc[1]-c[1]) + n[2]*(fc[2]-c[2]);
              if (d < -1e-6f) toReverse++; } }
        m->EnsureEdit();
        int nSel = 0; if (m->edit) for (size_t f = 0; f < m->edit->faceSel.size(); f++) nSel += m->edit->faceSel[f] ? 1 : 0;
        printf("      [inset] verts=%d faces3d=%d corners=%d caras seleccionadas=%d caras hacia adentro=%d\n", m->vertexSize, (int)m->faces3d.size(), corners, nSel, toReverse);
        return true;
    }

    // ---- bevel <ancho> [segs N] [perfil P] [tipo T] [vertices] [cutoff] [noslide] [clamp] [espera V C] : el BEVEL de la
    //      seleccion (la op de malla directo). Verifica que la malla quede sana (indices, capas por corner) y, en una malla
    //      convexa, que ninguna cara mire para adentro; con 'espera' ERROR si no quedan V vertices y C caras ----
    //      bevel modal <dx> : el MODAL (Ctrl+B, alejarse 'dx' px del centro, la rueda +1, click) + el panel ----
    // ---- normalsbevel : la tira de un bevel SUAVE se engancha con las caras originales. En cada lugar donde se
    //      juntan vertices de render, sus normales son IGUALES o forman un angulo de verdad (las caras planas del cubo:
    //      90 grados). Un angulo intermedio (entre 1 y 60 grados) es el quiebre de sombreado entre la tira y su cara ----
    if (cmd == "normalsbevel") {
        Mesh* m = ScriptActiveMesh();
        if (!m || !m->normals){ err = "normalsbevel: sin malla / normales"; return false; }
        std::map<std::string, std::vector<int> > byPos;
        for (int v = 0; v < m->vertexSize; v++) byPos[std::string((const char*)&m->vertex[v*3], 12)].push_back(v);
        int bad = 0; float worstPer = 0.0f;
        for (std::map<std::string, std::vector<int> >::iterator it = byPos.begin(); it != byPos.end(); ++it)
            for (size_t i = 0; i < it->second.size(); i++) for (size_t j = i + 1; j < it->second.size(); j++) {
                const GLbyte* a = &m->normals[it->second[i]*3]; const GLbyte* b = &m->normals[it->second[j]*3];
                float c = (a[0]*b[0] + a[1]*b[1] + a[2]*b[2]) /
                          (sqrtf((float)(a[0]*a[0] + a[1]*a[1] + a[2]*a[2])) * sqrtf((float)(b[0]*b[0] + b[1]*b[1] + b[2]*b[2])) + 1e-6f);
                if (c > 1.0f) c = 1.0f; if (c < -1.0f) c = -1.0f;
                const float ang = acosf(c) * 57.29578f;
                if (ang > 1.5f && ang < 60.0f){ bad++; if (ang > worstPer) worstPer = ang; }
            }
        printf("      [normalesbevel] %d vertices de render | quiebres de sombreado: %d (el peor %.1f grados)\n", m->vertexSize, bad, worstPer);
        if (bad){ err = "normalsbevel: la tira no se engancha con las caras (quiebre de sombreado)"; return false; }
        return true;
    }
    // ---- bevel begin [vertices] : arranca el MODAL y lo deja abierto; bevel state 0|1 [min] [max] : abierto (1) o no
    //      y, abierto, el ancho entre min y max (imprime tambien los segmentos) ----
    if (cmd == "bevel") {
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        std::string a; ss >> a;
        if (a == "begin") {
            std::string v; ss >> v;
            BevelStart(640, 360, v == "vertices" ? 0 : 1);
            if (!BevelActive()) { err = "bevel begin: el modal no arranco"; return false; }
            return true;
        }
        // LAS FLECHAS MANTENIDAS del telefono: N frames de 1 px cada uno (MeshModalArrowPx). Con 'snap' el IMAN prendido:
        // el ancho tiene que ir de paso redondo en paso redondo (pocos valores distintos), sin el, uno por frame
        if (a == "cancel") { BevelCancel(); return true; }
        if (a == "arrows") {
            extern void MeshModalArrowPx(float);
            int n = 30; std::string t; ss >> n; const bool snap = (ss >> t) && t == "snap";
            if (!BevelActive()) { err = "bevel arrows: el modal no esta abierto"; return false; }
            const bool was = g_snap.enabled; g_snap.enabled = snap;
            std::set<float> vals;
            for (int i = 0; i < n; i++) { MeshModalArrowPx(1.0f); vals.insert(BevelCurrentOptions().width); }
            g_snap.enabled = was;
            printf("      [bevel] flechas %d px %s: ancho %.4f, %d valores distintos\n", n, snap ? "con iman" : "sin iman",
                   (double)BevelCurrentOptions().width, (int)vals.size());
            if (BevelCurrentOptions().width <= 0.0f) { err = "bevel arrows: las flechas no dieron ancho"; return false; }
            if (snap && (int)vals.size() > n / 4) { err = "bevel arrows: con el iman el ancho no va de a pasos redondos"; return false; }
            if (!snap && (int)vals.size() < n / 2) { err = "bevel arrows: sin el iman el ancho no se mueve de a poco"; return false; }
            return true;
        }
        if (a == "state") {
            int on = 1; float lo = -1e30f, hi = 1e30f; ss >> on; if (ss >> lo) { if (!(ss >> hi)) hi = 1e30f; }
            const float w = BevelCurrentOptions().width;
            printf("      [bevel] %s, ancho %.4f, %d segmentos, %s\n", BevelActive() ? "abierto" : "cerrado", (double)w,
                   BevelCurrentOptions().segments, BevelCurrentOptions().affects ? "aristas" : "vertices");
            if (BevelActive() != (on != 0)) { err = on ? "bevel state: el modal no sigue abierto" : "bevel state: el modal sigue abierto"; return false; }
            if (on && (w < lo || w > hi)) { err = "bevel state: el ancho no es el esperado"; return false; }
            return true;
        }
        int espV = -1, espC = -1;
        if (a == "modal") {
            int dx = 40; ss >> dx;
            lastMouseX = 0.0f; lastMouseY = 0.0f;
            float cx, cy, ppu;
            // (el mouse arranca EN el centro de lo elegido: alejarse da ancho)
            BevelStart(0, 0, 1);
            if (!BevelActive()) { err = "el modal del bevel no arranco"; return false; }
            BevelScreenCenter(cx, cy, ppu);
            BevelCancel();
            lastMouseX = cx; lastMouseY = cy;
            BevelStart((int)cx, (int)cy, 1);
            if (!BevelActive()) { err = "el modal del bevel no arranco (2)"; return false; }
            BevelMotion((int)cx + dx, (int)cy);
            BevelWheel(+1);
            if (BevelCurrentOptions().width <= 0.0f) { err = "bevel modal: alejarse del centro no dio ancho"; return false; }
            BevelConfirm();
            if (BevelActive()) { err = "el modal del bevel no termino"; return false; }
            if (!RedoMeshPanelActive()) { err = "bevel modal: no se abrio el panel"; return false; }
            const int vModal = m->vertexSize;
            BevelCurrentOptions().segments = 4; BevelRedoApply();   // (lo que hace el panel)
            printf("      [bevel] modal: ancho=%.4f verts=%d, con 4 segmentos desde el panel=%d\n",
                   (double)BevelCurrentOptions().width, vModal, m->vertexSize);
        } else {
            BevelOptions o; o.width = (float)atof(a.c_str());
            std::string t;
            while (ss >> t) {
                if (t == "segs") ss >> o.segments; else if (t == "profile") ss >> o.profile; else if (t == "type") ss >> o.widthType;
                else if (t == "vertices") o.affects = 0; else if (t == "cutoff") o.intersection = 1;
                else if (t == "noslide") o.slide = false; else if (t == "clamp") o.limitOverlap = true;
                else if (t == "wait") ss >> espV >> espC;
            }
            std::vector<char> selRep; std::vector<std::pair<int,int> > edges;
            if (!m->BevelSelection(selRep, edges)) { err = "bevel: no hay nada seleccionado"; return false; }
            UndoCaptureMeshGeo(m);
            if (!m->BevelEdit(o, selRep, edges)) { err = "bevel: la op no hizo nada"; return false; }
        }
        int corners = 0;
        for (size_t f = 0; f < m->faces3d.size(); f++) { corners += (int)m->faces3d[f].idx.size();
            for (size_t k = 0; k < m->faces3d[f].idx.size(); k++)
                if (m->faces3d[f].idx[k] < 0 || m->faces3d[f].idx[k] >= m->vertexSize) { err = "bevel: indice de faces3d fuera de rango"; return false; } }
        for (size_t k = 0; k < m->uvMaps.size(); k++)
            if ((int)m->uvMaps[k]->uv.size() != corners*2) { err = "bevel: la capa UV no tiene un valor por corner"; return false; }
        for (size_t k = 0; k < m->colorLayers.size(); k++)
            if ((int)m->colorLayers[k]->color.size() != corners*4) { err = "bevel: la capa de color no tiene un valor por corner"; return false; }
        int toReverse = 0;
        { float c[3] = {0,0,0}; for (int i = 0; i < m->vertexSize; i++) for (int q = 0; q < 3; q++) c[q] += m->vertex[i*3+q] / (float)m->vertexSize;
          for (size_t f = 0; f < m->faces3d.size(); f++) { const std::vector<int>& p = m->faces3d[f].idx; float n[3] = {0,0,0}, fc[3] = {0,0,0};
              for (size_t k = 0; k < p.size(); k++) { const float* pa = &m->vertex[p[k]*3]; const float* pb = &m->vertex[p[(k+1) % p.size()]*3];
                  n[0] += (pa[1]-pb[1])*(pa[2]+pb[2]); n[1] += (pa[2]-pb[2])*(pa[0]+pb[0]); n[2] += (pa[0]-pb[0])*(pa[1]+pb[1]);
                  for (int q = 0; q < 3; q++) fc[q] += pa[q] / (float)p.size(); }
              const float d = n[0]*(fc[0]-c[0]) + n[1]*(fc[1]-c[1]) + n[2]*(fc[2]-c[2]);
              if (d < -1e-6f) toReverse++; } }
        // los vertices DISTINTOS (por posicion: los partidos por UV cuentan una vez)
        std::set<std::string> pos; for (int i = 0; i < m->vertexSize; i++) pos.insert(std::string((const char*)&m->vertex[i*3], 12));
        printf("      [bevel] vertices=%d caras=%d corners=%d caras hacia adentro=%d\n", (int)pos.size(), (int)m->faces3d.size(), corners, toReverse);
        if (toReverse) { err = "bevel: hay caras mirando para adentro"; return false; }
        if (espV >= 0 && ((int)pos.size() != espV || (int)m->faces3d.size() != espC)) {
            char b[120]; sprintf(b, "bevel: quedaron %d vertices y %d caras, se esperaban %d y %d", (int)pos.size(), (int)m->faces3d.size(), espV, espC);
            err = b; return false;
        }
        return true;
    }
    // ---- extrude <dist> (caras/aristas/verts seleccionados, a lo largo de la normal) ----
    if (cmd == "extrude") {
        float dist = 0.0f; ss >> dist;
        LayoutExtrudeFaces();
        if (!EditXformActive()) { err = "el extrude no arranco (hay algo seleccionado? estas en Edit Mode?)"; return false; }
        EditXformNumValue(dist);
        EditXformConfirm();
        return true;
    }

    // ---- automerge <on|off> [threshold] : Auto Merge (menu Mesh). Al confirmar un move suelda lo movido <= threshold ----
    if (cmd == "automerge") {
        extern bool g_autoMerge; extern float g_autoMergeThreshold;
        std::string on; ss >> on; g_autoMerge = (on == "on" || on == "1" || on == "true");
        float th; if (ss >> th) g_autoMergeThreshold = th;
        return true;
    }

    // ---- merge <center|cursor|collapse|bydistance> (suelda la seleccion; bydistance usa g_mergeDist) ----
    if (cmd == "merge") {
        extern float g_mergeDist;
        std::string what; ss >> what;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        int mode = 3;
        if      (what == "center")   mode = 0;
        else if (what == "cursor")   mode = 1;
        else if (what == "collapse") mode = 2;
        else if (what == "bydistance" || what == "distance") mode = 3;
        else { err = "merge desconocido: '" + what + "' (center|cursor|collapse|bydistance)"; return false; }
        MergeVertsEdit(m, mode, g_mergeDist, Vector3(0,0,0));
        return true;
    }

    // ---- createface : crea cara/borde desde los verts seleccionados (tecla F). Para testear el anti-duplicado. ----
    if (cmd == "createface") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        bool ok = m->CreateFaceEdit();
        printf("      [crearcara] ok=%d faces3d=%d\n", (int)ok, (int)m->faces3d.size());
        return true;
    }
    // ---- shade <smooth|flat> ----
    if (cmd == "shade") {
        std::string s; ss >> s;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if      (s == "smooth") { m->meshSmooth = true;  m->RecalculateNormals(); } // promedia por posicion
        else if (s == "flat")   { m->meshSmooth = false; }                          // GenerateRender hace por-cara
        else { err = "shade desconocido: '" + s + "' (smooth|flat)"; return false; }
        m->GenerateRender();
        return true;
    }

    // ---- shadesel <smooth|flat> : Shade POR CARA (menu Face) sobre la seleccion (ShadeEdit); NO afecta toda la malla ----
    if (cmd == "shadesel") {
        std::string s; ss >> s;
        Mesh* m = ScriptActiveMesh(); if(!m){err="no hay malla activa";return false;}
        if (InteractionMode != EditMode) { err="shadesel necesita Edit Mode"; return false; }
        bool sm = (s=="smooth"); if (s!="smooth" && s!="flat"){ err="shadesel: smooth|flat"; return false; }
        if (!m->ShadeEdit(sm)) { err="shadesel no afecto nada (sin caras seleccionadas)"; return false; }
        return true;
    }

    // ---- export <ruta.obj> [applyMods 0|1] [applyXform 0|1] : def ambos ON ----
    if (cmd == "export") {
        std::string path; ss >> path;
        if (path.empty()) { err = "falta la ruta del export"; return false; }
        int aMods=1, aXf=1; { int t; if (ss>>t) aMods=t; if (ss>>t) aXf=t; } // opcionales (si faltan, quedan 1=ON)
        if (!ExportOBJ(path, false, aMods!=0, aXf!=0)) { err = "ExportOBJ fallo (ruta: " + path + ")"; return false; }
        return true;
    }

    // ---- import <ruta.obj|.fbx|.gltf|.glb> ----
    //  POR LA PUERTA UNICA (ImportModelByExtension), igual que el menu Add > Import:
    //  llamando a ImportOBJ/ImportFBX directo el harness se salteaba la marca de
    //  Mesh::origen, que si se asigna al importar desde el menu.
    if (cmd == "import") {
        std::string path; ss >> path;
        if (path.empty()) { err = "falta la ruta del import"; return false; }
        // (declarada en io/lectura-escritura.h)
        if (!ImportModelByExtension(path)) { err = "import fallo (ruta: " + path + ")"; return false; }
        return true;
    }

    // ---- duplicate (Shift+D en Edit Mode: duplica la seleccion -> caras/bordes indirectos + verts) ----
    if (cmd == "duplicate") {
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if (!m->DuplicateSelectionEdit()) { err = "DuplicarSeleccionEdit fallo (hay seleccion en Edit Mode?)"; return false; }
        return true;
    }

    // ---- rip (V en Edit Mode: separa la malla a lo largo de la seleccion) ----
    if (cmd == "rip") {
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if (!m->RipSelectionEdit()) { err = "RipSeleccionEdit fallo (la seleccion no separa la malla?)"; return false; }
        return true;
    }

    // ---- delloop (Delete > Edge Loops: disuelve el edge loop seleccionado) ----
    if (cmd == "delloop") {
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if (!m->DeleteEdgeLoopEdit()) { err = "BorrarEdgeLoopEdit fallo (la seleccion no es un loop disolvible?)"; return false; }
        return true;
    }

    // ---- expect <verts|faces|edges|tris> <N> (assert sobre la malla activa) ----
    if (cmd == "expect") {
        std::string what; ss >> what;
        // material del mesh activo: matr = diffuse rojo (float); matchrome = checkbox chrome (0/1)
        if (what == "matr" || what == "matchrome") {
            Material* mat = ScriptActiveMaterial();
            if (!mat) { err = "no hay material activo"; return false; }
            char b[96];
            if (what == "matr") {
                float val=0; ss >> val; float d=mat->diffuse[0]-val; if (d<0) d=-d;
                if (d>0.01f) { sprintf(b,"esperaba matr=%.3f, hay %.3f", val, mat->diffuse[0]); err=b; return false; }
            } else {
                int val=-1; ss >> val; int got=mat->chrome?1:0;
                if (got!=val) { sprintf(b,"esperaba matchrome=%d, hay %d", val, got); err=b; return false; }
            }
            return true;
        }
        // NOMBRES: el nombre exacto de un hueso / vertex group / uv group / hueso 2D / mesh part.
        // Con esto un script verifica que el rename dejo LAS DOS PUNTAS del binding con el MISMO
        // nombre (y cual quedo), no solo que no haya duplicados.
        if (what == "bonename") {
            Armature* a = ScriptArmature(); if (!a) { err = "expect bonename: no hay armature"; return false; }
            int idx = -1; ss >> idx; std::string val = ScriptArgName(ss);
            if (idx < 0 || idx >= (int)a->bones.size()) { err = "expect bonename: indice fuera de rango"; return false; }
            if (a->bones[idx].name != val) { err = "esperaba bonename[" + val + "], hay '" + a->bones[idx].name + "'"; return false; }
            return true;
        }
        if (what == "vgname" || what == "uvgname" || what == "bone2dname" || what == "partname") {
            Mesh* mm = ScriptActiveMesh(); if (!mm) { err = "expect " + what + ": no hay malla activa"; return false; }
            int idx = -1; ss >> idx; std::string val = ScriptArgName(ss), got;
            if (what == "vgname") {
                if (idx < 0 || idx >= (int)mm->vertexGroups.size()) { err = "expect vgname: indice fuera de rango"; return false; }
                got = mm->vertexGroups[idx]->name;
            } else if (what == "uvgname") {
                if (idx < 0 || idx >= (int)mm->uvGroups.size()) { err = "expect uvgname: indice fuera de rango"; return false; }
                got = mm->uvGroups[idx]->name;
            } else if (what == "bone2dname") {
                if (idx < 0 || idx >= (int)mm->Arm2DBones().size()) { err = "expect bone2dname: indice fuera de rango"; return false; }
                got = mm->Arm2DBones()[idx].name;
            } else {
                if (idx < 0 || idx >= (int)mm->materialsGroup.size()) { err = "expect partname: indice fuera de rango"; return false; }
                got = mm->materialsGroup[idx].name;
            }
            if (got != val) { err = "esperaba " + what + "[" + val + "], hay '" + got + "'"; return false; }
            return true;
        }
        // scene-global (NO necesitan malla activa): objects = hijos top-level de la escena; lights = global Lights
        if (what == "objects" || what == "lights") {
            int n = -1; ss >> n;
            int got = (what == "objects") ? (SceneCollection ? (int)SceneCollection->Childrens.size() : 0)
                                          : (int)Lights.size();
            if (got != n) { char b[96]; snprintf(b, sizeof(b), "esperaba %s=%d, hay %d", what.c_str(), n, got); err = b; return false; }
            return true;
        }
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if (what == "vx" || what == "vy" || what == "vz") { // posicion (float) de un vertice del render
            int idx = -1; float val = 0.0f; ss >> idx >> val;
            if (!m->vertex || idx < 0 || idx >= m->vertexSize) { err = "expect vx/vy/vz: vert fuera de rango"; return false; }
            int comp = (what == "vx") ? 0 : (what == "vy") ? 1 : 2;
            float gv = m->vertex[idx*3 + comp];
            float d = gv - val; if (d < 0) d = -d;
            if (d > 0.01f) { char b[128]; snprintf(b, sizeof(b), "esperaba %s[%d]=%.3f, hay %.3f", what.c_str(), idx, val, gv); err = b; return false; }
            return true;
        }
        if (what == "minx" || what == "maxx") { // min/max de la coordenada X de la malla editable (para clipping)
            float val = 0.0f; ss >> val;
            if (!m->vertex || m->vertexSize<=0) { err = "expect minx/maxx: sin malla"; return false; }
            float ex = m->vertex[0]; for (int i=1;i<m->vertexSize;i++){ float x=m->vertex[i*3]; if (what=="minx"? x<ex : x>ex) ex=x; }
            float d = ex - val; if (d < 0) d = -d;
            if (d > 0.01f) { char b[128]; snprintf(b, sizeof(b), "esperaba %s=%.3f, hay %.3f", what.c_str(), val, ex); err = b; return false; }
            return true;
        }
        int n = -1; ss >> n;
        int got = -1;
        if (what == "verts" || what == "faces" || what == "edges") {
            m->EnsureEdit();
            EditMesh* e = m->edit;
            if (!e) { err = "la malla no tiene edit mesh"; return false; }
            if      (what == "verts") got = e->NumVerts();
            else if (what == "faces") got = e->NumFaces();
            else                      got = e->NumEdges();
        } else if (what == "tris") {
            got = m->facesSize / 3;
        } else if (what == "rverts") {
            got = m->vertexSize; // verts del RENDER (suben/bajan al split/merge por shading)
        } else if (what == "sel") {
            m->EnsureEdit(); EditMesh* e = m->edit;
            if (!e) { err = "la malla no tiene edit mesh"; return false; }
            int c = 0; // seleccionados en el sub-modo activo
            if      (EditSelectMode == SelFace) { for (size_t i=0;i<e->faceSel.size();i++) if (e->faceSel[i]) c++; }
            else if (EditSelectMode == SelEdge) { for (size_t i=0;i<e->edgeSel.size();i++) if (e->edgeSel[i]) c++; }
            else                                { for (size_t i=0;i<e->vertSel.size();i++) if (e->vertSel[i]) c++; }
            got = c;
        } else if (what == "seams") {
            got = (int)m->seamEdges.size(); // costuras UV marcadas (por posicion)
        } else if (what == "quads" || what == "ngons" || what == "tris3d") {
            int c=0; for(size_t f=0;f<m->faces3d.size();f++){ int s=(int)m->faces3d[f].idx.size();
                if((what=="quads"&&s==4)||(what=="ngons"&&s>4)||(what=="tris3d"&&s==3)) c++; }
            got = c; // caras LOGICAS de faces3d por cantidad de lados (verifica que Apply NO triangule los quads)
        } else { err = "expect desconocido: '" + what + "' (verts|faces|edges|tris|rverts|sel|seams|quads|ngons|tris3d)"; return false; }
        if (got != n) { char b[128]; snprintf(b, sizeof(b), "esperaba %s=%d, hay %d", what.c_str(), n, got); err = b; return false; }
        return true;
    }

    // ---- sharp <mark|clear> (bordes seleccionados; en malla smooth quedan flat) ----
    if (cmd == "sharp") {
        std::string s; ss >> s;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if      (s == "mark")  m->MarkSharpEdit(true);
        else if (s == "clear") m->MarkSharpEdit(false);
        else { err = "sharp desconocido: '" + s + "' (mark|clear)"; return false; }
        return true;
    }

    // ---- seam <mark|clear> (costuras UV de los bordes seleccionados; se ven magenta) ----
    if (cmd == "seam") {
        std::string s; ss >> s;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if      (s == "mark")  m->MarkSeamEdit(true);
        else if (s == "clear") m->MarkSeamEdit(false);
        else { err = "seam desconocido: '" + s + "' (mark|clear)"; return false; }
        return true;
    }

    handled = false;
    return false;
}
