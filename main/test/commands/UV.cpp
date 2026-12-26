#include "Helpers.h"
#include "ViewPorts/NumInput.h"
#include "WhiskUI/widgets/PopupMenu.h"
#include "W3dLang.h"
#include <cmath>
#include "objects/Objects.h"
#include "objects/Mesh.h"
#include "edit/MeshEdit.h"
#include "edit/UVUnwrap.h"
#include "edit/WeightPaint.h"
#include "render/RenderOptions.h"
#include "objects/EditMesh.h"
#include "ViewPorts/LayoutInput.h"
#include "ViewPorts/ViewPort3D.h"
#include "ViewPorts/UVEditor.h"
#include "ViewPorts/Editor2D.h"
#include <set>
#include <SDL2/SDL.h>
#include "objects/ObjectMode.h"
#include "Undo.h"
#include "variables.h"
#include <cstdio>

// ---------------------------------------------------------------------------
//  UVParse: mide los UV de las caras SELECCIONADAS de la malla (pruebas del menu U): cuantas islas
//  (caras que comparten un corner con el MISMO vertice y el MISMO uv), si todo esta en [0,1], cuantos
//  triangulos quedaron dados vuelta (orientacion en (u,-v) contra la del 3D), el desvio de angulos
//  (max y medio, en grados) y el area UV total. bbox = umin, vmin, umax, vmax.
// ---------------------------------------------------------------------------
static bool UVParse(Mesh* m, int& islands, bool& enrango, int& flips, double& angMax, double& angMed, double& area, double* bbox) {
    m->EnsureEdit(); EditMesh* e = m->edit; if (!e) return false;
    if (m->uvMaps.empty()) m->PopulateLayers();
    const int nC = m->CountCorners();
    UVMap* um = (m->uvActiveMap >= 0 && m->uvActiveMap < (int)m->uvMaps.size()) ? m->uvMaps[(size_t)m->uvActiveMap] : NULL;
    if (!um || (int)um->uv.size() != nC * 2) return false;
    const GLfloat* P = m->RestPositions(); if (!P) P = m->vertex;
    const int nV = m->vertexSize; const bool hasRep = ((int)m->posRep.size() == nV);
    std::vector<unsigned char> sel(m->faces3d.size(), 0);
    for (size_t f = 0; f < e->faceSel.size() && f < e->faceSrc.size(); f++)
        if (e->faceSel[f]) { const int f3 = e->faceSrc[f]; if (f3 >= 0 && f3 < (int)m->faces3d.size()) sel[(size_t)f3] = 1; }
    struct UFc { std::vector<int> p; int Find(int a) { while (p[(size_t)a] != a) { p[(size_t)a] = p[(size_t)p[(size_t)a]]; a = p[(size_t)a]; } return a; } void Join(int a, int b) { a = Find(a); b = Find(b); if (a != b) p[(size_t)a] = b; } } uf;
    uf.p.resize((size_t)nC); for (int i = 0; i < nC; i++) uf.p[(size_t)i] = i;
    std::map<std::pair<int, std::pair<long,long> >, int> seen;
    islands = 0; enrango = true; flips = 0; angMax = 0.0; angMed = 0.0; area = 0.0; int nAng = 0;
    bbox[0] = bbox[1] = 1e30; bbox[2] = bbox[3] = -1e30;
    int L = 0;
    for (size_t f = 0; f < m->faces3d.size(); f++) {
        const std::vector<int>& idx = m->faces3d[f].idx; const int cnt = (int)idx.size();
        if (sel[f]) {
            for (int c = 0; c < cnt; c++) {
                const int k = L + c; if (c > 0) uf.Join(L, k);
                const float u = um->uv[(size_t)k*2], v = um->uv[(size_t)k*2+1];
                const int rep = hasRep ? m->posRep[(size_t)idx[(size_t)c]] : idx[(size_t)c];
                std::pair<int, std::pair<long,long> > key(rep, std::make_pair((long)floor(u * 1e5 + 0.5), (long)floor(v * 1e5 + 0.5)));
                std::map<std::pair<int, std::pair<long,long> >, int>::iterator it = seen.find(key);
                if (it == seen.end()) seen[key] = k; else uf.Join(k, it->second);
                if (u < -1e-4f || u > 1.0f + 1e-4f || v < -1e-4f || v > 1.0f + 1e-4f) enrango = false;
                if (u < bbox[0]) bbox[0] = u; if (v < bbox[1]) bbox[1] = v; if (u > bbox[2]) bbox[2] = u; if (v > bbox[3]) bbox[3] = v;
            }
            std::vector<MeshIndex> tris; W3dTriangulateFace(P, idx, tris);
            for (size_t t = 0; t + 2 < tris.size(); t += 3) {
                int cs[3];
                for (int i = 0; i < 3; i++) { cs[i] = -1; for (int c = 0; c < cnt; c++) if (idx[(size_t)c] == (int)tris[t + (size_t)i]) { cs[i] = L + c; break; } }
                if (cs[0] < 0 || cs[1] < 0 || cs[2] < 0) continue;
                double U[3], V[3]; const float* Q[3];
                for (int i = 0; i < 3; i++) { U[i] = um->uv[(size_t)cs[i]*2]; V[i] = -um->uv[(size_t)cs[i]*2+1]; Q[i] = &P[(size_t)tris[t + (size_t)i]*3]; }
                const double a2 = (U[1]-U[0])*(V[2]-V[0]) - (U[2]-U[0])*(V[1]-V[0]);
                {   // un triangulo degenerado en 3D (dos esquinas en el mismo punto: polos) no cuenta ni como flip ni en los angulos
                    const double ex = Q[1][0]-Q[0][0], ey = Q[1][1]-Q[0][1], ez = Q[1][2]-Q[0][2], fx = Q[2][0]-Q[0][0], fy = Q[2][1]-Q[0][1], fz = Q[2][2]-Q[0][2];
                    const double nx = ey*fz - ez*fy, ny = ez*fx - ex*fz, nz = ex*fy - ey*fx;
                    const double gx = Q[2][0]-Q[1][0], gy = Q[2][1]-Q[1][1], gz = Q[2][2]-Q[1][2];
                    double lmax2 = ex*ex + ey*ey + ez*ez; const double lf = fx*fx + fy*fy + fz*fz, lg = gx*gx + gy*gy + gz*gz;
                    if (lf > lmax2) lmax2 = lf; if (lg > lmax2) lmax2 = lg;
                    if (sqrt(nx*nx + ny*ny + nz*nz) < 1e-4 * lmax2) continue;   // altura minima < 1e-4 del lado mas largo
                }
                if (a2 <= 1e-12) {
                    flips++;
                    if (getenv("W3D_UVDEBUG") && flips <= 6)
                        printf("      [uvcheck] flip cara %d (%d lados) corners %d,%d,%d uv=(%.3f,%.3f)(%.3f,%.3f)(%.3f,%.3f) p=(%.2f,%.2f,%.2f)(%.2f,%.2f,%.2f)(%.2f,%.2f,%.2f)\n",
                               (int)f, cnt, cs[0]-L, cs[1]-L, cs[2]-L, U[0], -V[0], U[1], -V[1], U[2], -V[2],
                               Q[0][0], Q[0][1], Q[0][2], Q[1][0], Q[1][1], Q[1][2], Q[2][0], Q[2][1], Q[2][2]);
                }
                area += 0.5 * fabs(a2);
                for (int i = 0; i < 3; i++) {
                    const int j = (i + 1) % 3, k2 = (i + 2) % 3;
                    const double ax = Q[j][0]-Q[i][0], ay = Q[j][1]-Q[i][1], az = Q[j][2]-Q[i][2], bx = Q[k2][0]-Q[i][0], by = Q[k2][1]-Q[i][1], bz = Q[k2][2]-Q[i][2];
                    const double cx = ay*bz - az*by, cy = az*bx - ax*bz, cz = ax*by - ay*bx;
                    const double a3 = atan2(sqrt(cx*cx + cy*cy + cz*cz), ax*bx + ay*by + az*bz);
                    const double ux = U[j]-U[i], uy = V[j]-V[i], wx = U[k2]-U[i], wy = V[k2]-V[i];
                    const double auv = atan2(fabs(ux*wy - uy*wx), ux*wx + uy*wy);
                    const double dev = fabs(a3 - auv) * 180.0 / 3.14159265358979;
                    if (dev > angMax) angMax = dev; angMed += dev; nAng++;
                }
            }
        }
        L += cnt;
    }
    if (nAng) angMed /= nAng;
    std::set<int> roots; L = 0;
    for (size_t f = 0; f < m->faces3d.size(); f++) { const int cnt = (int)m->faces3d[f].idx.size(); if (sel[f]) roots.insert(uf.Find(L)); L += cnt; }
    islands = (int)roots.size();
    return true;
}
// selecciona (en el edit mesh) la arista cuyos extremos son los vertices editables mas cercanos a a y b
static bool UVSelEdgePos(EditMesh* e, float ax, float ay, float az, float bx, float by, float bz, bool add) {
    int ka = -1, kb = -1; float da = 1e30f, db = 1e30f;
    for (int k = 0; k < e->NumVerts(); k++) {
        const float x = e->pos[(size_t)k*3], y = e->pos[(size_t)k*3+1], z = e->pos[(size_t)k*3+2];
        const float d1 = (x-ax)*(x-ax) + (y-ay)*(y-ay) + (z-az)*(z-az), d2 = (x-bx)*(x-bx) + (y-by)*(y-by) + (z-bz)*(z-bz);
        if (d1 < da) { da = d1; ka = k; } if (d2 < db) { db = d2; kb = k; }
    }
    if (ka < 0 || kb < 0 || ka == kb) return false;
    for (int eg = 0; eg < e->NumEdges(); eg++) {
        const int p = e->lineIdx[(size_t)eg*2], q = e->lineIdx[(size_t)eg*2+1];
        if ((p == ka && q == kb) || (p == kb && q == ka)) {
            if (!add) e->edgeSel.assign(e->edgeSel.size(), 0);
            if ((size_t)eg < e->edgeSel.size()) e->edgeSel[(size_t)eg] = 1;
            e->activeIdx = eg; e->Recolor(); return true;
        }
    }
    return false;
}

bool ScriptUVCmd(const std::string& cmd, std::istringstream& ss, std::string& err, bool& handled) {
    handled = true;
    if (cmd == "editor2dkeypad") {
        int expected = 0; ss >> expected;
        if (!viewPortActive || viewPortActive->ViewportKind() != 6 || expected < 2) {
            err = "editor2dkeypad: expected a 2D viewport and at least two visible elements"; return false;
        }
        Editor2D* ed = static_cast<Editor2D*>(viewPortActive);
        ed->Render();
        ed->SelectVisible(true);
        if ((int)ObjSelects.size() != expected) { err = "editor2dkeypad: visible selection count"; return false; }
        ed->SelectVisible(false);
        if (!ObjSelects.empty() || ActiveObj) { err = "editor2dkeypad: deselect"; return false; }
        ed->CycleVisibleSelection(1);
        Object* first = ActiveObj;
        ed->CycleVisibleSelection(1);
        if (!first || !ActiveObj || ActiveObj == first || ObjSelects.size() != 1) {
            err = "editor2dkeypad: cycle"; return false;
        }
        ed->CycleVisibleSelection(-1);
        if (ActiveObj != first) { err = "editor2dkeypad: reverse cycle"; return false; }
        LayoutToggleBarActiveViewport();
        const int focus = ed->barFocusIndex;
        if (!LayoutMenuOpen() || focus < 0) { err = "editor2dkeypad: open header"; return false; }
        LayoutKeyUI(LayoutKey::Right, 0, 0);
        if (ed->barFocusIndex == focus || !LayoutDismissEditor2DHeader() || LayoutMenuOpen() ||
            viewPortActive != ed || ed->barFocusIndex >= 0 || ed->toolFocus >= 0) {
            err = "editor2dkeypad: header navigation and dismissal"; return false;
        }
        const Vector3 original = first->pos;
        const float rotation = *UI2D_Rot2dOf(first);
        float *w, *h;
        if (!UI2D_ElemSize(first, &w, &h)) { err = "editor2dkeypad: expected a resizable element"; return false; }
        const float width = *w, height = *h;
        ed->orientation = Orient2DGlobal;
        ed->snap = false;
        ed->StartXform2D(1);
        ed->XformArrow(1, -1, 8);
        if (first->pos.x <= original.x || first->pos.y >= original.y) { err = "editor2dkeypad: move"; return false; }
        ed->XformToggleAxis(1);
        if (fabsf(first->pos.y - original.y) > 1e-6f) { err = "editor2dkeypad: lock X"; return false; }
        NumInputBegin(); NumInputChar('2'); NumInputChar('0');
        const float moved = first->pos.x;
        const float exact = original.x + 20.0f * ed->lastEsc / ed->resolvedXform.front().refW;
        ed->XformConfirm();
        if (ed->XformInProgress() || fabsf(moved - exact) > 1e-6f || NumInputActive()) { err = "editor2dkeypad: exact move"; return false; }
        UndoUndo();
        ed->Render();
        if (fabsf(first->pos.x - original.x) > 1e-6f) { err = "editor2dkeypad: undo"; return false; }
        ed->StartXform2D(2); ed->XformArrow(1, 0, 10);
        if (fabsf(*UI2D_Rot2dOf(first) - rotation - 10.0f) > 0.001f) { err = "editor2dkeypad: rotate"; return false; }
        NumInputBegin(); NumInputChar('9'); NumInputChar('0');
        if (fabsf(*UI2D_Rot2dOf(first) - rotation - 90.0f) > 0.001f) { err = "editor2dkeypad: exact rotate"; return false; }
        ed->XformCancel();
        if (*UI2D_Rot2dOf(first) != rotation) { err = "editor2dkeypad: cancel rotate"; return false; }
        ed->StartXform2D(3); ed->XformToggleAxis(2); ed->XformArrow(0, -1, 10);
        if (*w != width || *h <= height) { err = "editor2dkeypad: scale Y"; return false; }
        NumInputBegin(); NumInputChar('2');
        if (*w != width || fabsf(*h - height * 2.0f) > 0.001f) { err = "editor2dkeypad: exact scale"; return false; }
        ed->XformCancel();
        if (*w != width || *h != height) { err = "editor2dkeypad: cancel scale"; return false; }
        printf("      [editor2dkeypad] visible selection, header, move, numeric input, undo, rotate and scale OK\n");
        return true;
    }
    // ---- vpfocus : el fin de un transform 3D DEBE liberar ViewPortClickDown. El motion del
    //      transform lo pone en true para congelar el foco; si al confirmar/cancelar por
    //      ESC/ENTER/button (sin mouse-up) NO se libera, viewPortActive queda clavado en el
    //      viewport 3D y el editor UV no recibe clicks (bug de los viewports). ----
    if (cmd == "vpfocus") {
        extern bool ViewPortClickDown;
        extern void EditXformConfirm();
        extern void EditXformCancel();
        ViewPortClickDown = true;  EditXformConfirm();  bool okConf = !ViewPortClickDown;
        ViewPortClickDown = true;  EditXformCancel();   bool okCancel = !ViewPortClickDown;
        printf("      [vpfocus] confirmar libera=%d cancelar libera=%d\n", okConf?1:0, okCancel?1:0);
        bool ok = okConf && okCancel;
        printf("      [vpfocus] %s (fin de transform libera el foco del viewport)\n", ok?"OK":"FALLO");
        return ok;
    }
    // ---- uvsync: MODELO DE SELECCION del editor UV.
    //      1) VertsSelByMode refleja la seleccion 3D por RENDER-vert (la base del modo ESPEJO:
    //         Sync Selection ON) y EXPANDE por posRep (todas las copias de la costura).
    //      2) CASO DE REGRESION (el default, Sync Selection OFF): con una costura donde UN
    //         vertice 3D tiene 3 copias UV, seleccionar una cara en el 3D FILTRA lo que se ve, y
    //         un click en UNA copia deja seleccionada EXACTAMENTE esa (las otras 2 no); moverla
    //         mueve solo esa copia. Con sync ON vuelve el espejo (las 3). ----
    if (cmd == "uvsync") {
        Mesh* m = ScriptActiveMesh(); if(!m || m->vertexSize<=0){ err="sin malla"; return false; }
        extern bool LayoutToggleEditMode();
        if (InteractionMode != EditMode) LayoutToggleEditMode();
        m->EnsureEdit(); if(!m->edit){ err="sin edit"; return false; }
        EditMesh* e = m->edit;
        // FACE MODE: seleccionar la cara edit 0 -> sus render-verts (y copias por costura) marcados
        EditSelectMode = SelFace; e->SelectAll(false); e->ToggleFace(0, true);
        std::vector<char> sv; m->VertsSelByMode(sv);
        int nSel=0; for(size_t i=0;i<sv.size();i++) if(sv[i]) nSel++;
        int f3 = (!e->faceSrc.empty()) ? e->faceSrc[0] : 0;
        bool faceOK = (f3>=0 && f3<(int)m->faces3d.size());
        if (faceOK){ const std::vector<int>& id=m->faces3d[f3].idx;
            for(size_t c=0;c<id.size();c++){ int k=id[c]; if(k<0||k>=m->vertexSize||!sv[k]){ faceOK=false; break; } } }
        printf("      [uvsync] face: render-verts sel=%d/%d cara corners marcados=%d\n", nSel, m->vertexSize, faceOK?1:0);
        // VERTEX MODE: 1 edit-vert -> solo el (y sus copias por posicion)
        EditSelectMode = SelVertex; e->SelectAll(false); e->ToggleVert(0, true);
        std::vector<char> sv2; m->VertsSelByMode(sv2);
        int nSel2=0; for(size_t i=0;i<sv2.size();i++) if(sv2[i]) nSel2++;
        printf("      [uvsync] vertex: 1 edit-vert -> %d render-vert(s) marcados\n", nSel2);
        // sin seleccion -> 0 marcados
        e->SelectAll(false);
        std::vector<char> sv3; m->VertsSelByMode(sv3);
        int nSel3=0; for(size_t i=0;i<sv3.size();i++) if(sv3[i]) nSel3++;
        bool ok = faceOK && nSel>0 && nSel<m->vertexSize && nSel2>0 && nSel2<=nSel && nSel3==0;
        printf("      [uvsync] sin sel=%d %s (VertsSelPorModo refleja la seleccion 3D)\n", nSel3, ok?"OK":"FALLO");

        // ============================================================================
        //  Eso es el modo ESPEJO (sync ON). El default ahora
        //  es sync OFF: el 3D FILTRA que caras se ven y la seleccion del UV es PROPIA y
        //  POR RENDER-VERT (una copia de la costura NO contagia a sus hermanas).
        // ============================================================================
        {
            // malla PROPIA del sub-test (deterministica, no depende de lo que haya en la escena):
            // un CUBO tiene 3 render-verts por esquina (3 caras con normales/UV distintas en la
            // misma posicion 3D) = exactamente la COSTURA del caso reportado.
            Mesh* mc = (Mesh*)NewMesh(MeshType(MeshType::cube), NULL, false);
            mc->name = "CuboUVCostura";
            mc->GenerateRender();
            DeselectAll(); mc->Select(); ActiveObj = mc;
            InteractionMode = EditMode; UpdateActiveEditMesh();
            mc->EnsureEdit();
            if (!mc->edit || !mc->uv) { err = "uvsync: el cubo del sub-test no armo edit mesh/UVs"; return false; }
            m = mc; e = mc->edit;
            const int nV = m->vertexSize;
            const bool hasRep = ((int)m->posRep.size() == nV);
            // 1) PRECONDICION: un vertice 3D con 3+ copias de render (sin esto no se prueba nada)
            int repObj = -1;
            for (int i = 0; i < nV && repObj < 0; i++) {
                int r = hasRep ? m->posRep[i] : i, n = 0;
                for (int j = 0; j < nV; j++) if ((hasRep ? m->posRep[j] : j) == r) n++;
                if (n >= 3) repObj = r;
            }
            if (repObj < 0) { err = "uvsync: el cubo no dejo un vertice 3D con 3+ copias UV (precondicion)"; return false; }
            std::vector<int> copies;
            for (int j = 0; j < nV; j++) if ((hasRep ? m->posRep[j] : j) == repObj) copies.push_back(j);
            // 2) LAYOUT UV determinista: 1 posicion UNICA por render-vert, en una grilla bien
            //    separada -> el pick no tiene ambiguedad y las 3 copias caen en 3 partes
            //    DISTINTAS del mapa UV.
            std::vector<float> uvOrig(m->uv, m->uv + nV * 2);
            int side = 1; while (side * side < nV) side++;
            const float step = 1.0f / (float)side;
            for (int i = 0; i < nV; i++) {
                m->uv[i*2]   = ((float)(i % side) + 0.5f) * step;
                m->uv[i*2+1] = ((float)(i / side) + 0.5f) * step;
            }
            // 3) la CARA (logica) que usa la copia 0 -> es la que se selecciona en el 3D
            int faceObj = -1;
            for (size_t f = 0; f < m->faces3d.size() && faceObj < 0; f++)
                for (size_t c = 0; c < m->faces3d[f].idx.size(); c++)
                    if (m->faces3d[f].idx[c] == copies[0]) { faceObj = (int)f; break; }
            int feObj = -1;
            for (size_t k = 0; k < e->faceSrc.size() && feObj < 0; k++) if (e->faceSrc[k] == faceObj) feObj = (int)k;
            if (faceObj < 0 || feObj < 0) { err = "uvsync: no encontre la cara de la copia 0"; return false; }
            EditSelectMode = SelFace;
            e->SelectAll(false);
            e->ToggleFace(feObj, true);          // "selecciono UNA cara en el viewport 3D"

            UVEditor* uv = new UVEditor();
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
            uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
            uv->x = 0; uv->y = 0; uv->Resize(900, 600);
            bool defOff = !uv->syncSelection;      // DEFAULT del editor UV = sync OFF
            uv->uvSelMode = SelVertex;
            // el frame del UV: inicializa la seleccion propia con lo VISIBLE (las esquinas de la
            // cara del filtro). Lo que no pasa el filtro no queda seleccionado.
            uv->SyncFilter3D(m);
            int nStart = 0; for (int i = 0; i < nV; i++) if (m->uvSelVert[i]) nStart++;
            bool filterOk = (nStart == (int)m->faces3d[faceObj].idx.size()) &&
                            m->uvSelVert[copies[0]] && !m->uvSelVert[copies[1]] && !m->uvSelVert[copies[2]];
            printf("      [uvsync] costura: el vertice 3D rep=%d tiene %d copias UV | filtro (1 cara sel en 3D): %d verts visibles/seleccionados %s\n",
                   repObj, (int)copies.size(), nStart, filterOk?"OK":"MAL");
            if (!defOff || !filterOk) ok = false;

            // 4) CLICK en UNA copia -> queda seleccionada EXACTAMENTE ESA
            float ccx, ccy, cs; uv->ParamsUV(ccx, ccy, cs); // sin textura el aspecto es 1:1
            int px = (int)(ccx + (m->uv[copies[0]*2]   - 0.5f) * cs);
            int py = (int)(ccy + (m->uv[copies[0]*2+1] - 0.5f) * cs);
            uv->PickUV(m, px, py, false);
            int nPick = 0; for (int i = 0; i < nV; i++) if (m->uvSelVert[i]) nPick++;
            bool uniqueOk = (nPick == 1) && m->uvSelVert[copies[0]] &&
                           !m->uvSelVert[copies[1]] && !m->uvSelVert[copies[2]];
            printf("      [uvsync] click en UNA copia UV (sync OFF): seleccionados=%d (esperado 1) | las otras %d copias sin tocar: %s\n",
                   nPick, (int)copies.size()-1, uniqueOk?"OK":"MAL");
            if (!uniqueOk) ok = false;

            // 5) MOVER esa seleccion mueve SOLO esa copia (las hermanas byte-identicas)
            std::vector<float> before(m->uv, m->uv + nV * 2);
            uv->lastMx = px; uv->lastMy = py;
            uv->StartXform(m, 1);
            uv->ApplyXformValues(m, 0.05f, -0.03f, 0.0f, 1.0f);
            uv->ConfirmXform();
            bool movedOnly = (fabsf(m->uv[copies[0]*2]   - (before[copies[0]*2]   + 0.05f)) < 1e-6f) &&
                             (fabsf(m->uv[copies[0]*2+1] - (before[copies[0]*2+1] - 0.03f)) < 1e-6f);
            int nMoved = 0;
            for (int i = 0; i < nV; i++)
                if (m->uv[i*2] != before[i*2] || m->uv[i*2+1] != before[i*2+1]) nMoved++;
            bool onlyOne = movedOnly && (nMoved == 1);
            printf("      [uvsync] mover la seleccion: verts con UV cambiado=%d (esperado 1) delta exacto=%s %s\n",
                   nMoved, movedOnly?"OK":"MAL", onlyOne?"OK":"MAL");
            if (!onlyOne) ok = false;

            // 6) SYNC ON: vuelve el ESPEJO (el mismo click agarra las 3 copias del vertice 3D).
            //    En espejo el modo de seleccion es el del 3D -> vertice.
            uv->syncSelection = true;
            EditSelectMode = SelVertex;
            e->SelectAll(false);
            int px2 = (int)(ccx + (m->uv[copies[0]*2]   - 0.5f) * cs);
            int py2 = (int)(ccy + (m->uv[copies[0]*2+1] - 0.5f) * cs);
            uv->PickUV(m, px2, py2, false);
            int nEsp = 0; for (int i = 0; i < nV; i++) if (m->uvSelVert[i]) nEsp++;
            bool mirrorOk = (nEsp == (int)copies.size());
            for (size_t c = 0; c < copies.size(); c++) if (!m->uvSelVert[copies[c]]) mirrorOk = false;
            printf("      [uvsync] sync ON (espejo): el MISMO click selecciona %d copias (esperado %d, es lo esperado en este modo) %s\n",
                   nEsp, (int)copies.size(), mirrorOk?"OK":"MAL");
            if (!mirrorOk) ok = false;

            // dejar la escena sana: UVs originales del cubo, sin seleccion UV colgando y fuera
            // de Edit Mode (mismo cierre que uvface)
            for (int i = 0; i < nV * 2; i++) m->uv[i] = uvOrig[i];
            m->uvSelVert.clear();
            EditSelectMode = SelVertex; e->SelectAll(false);
            UndoClear();
            delete uv;
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
        }

        // ============================================================================
        //  MENU SELECT del UV editor (calcado del 3D): las DOS acciones con logica propia.
        //   a) INVERT respeta el FILTRO del 3D: lo invisible NUNCA queda seleccionado.
        //   b) SELECT LINKED va por ISLAS UV: la adyacencia es POR BORDE UV (mismo borde 3D +
        //      MISMAS UV en las dos caras), NO por posicion 3D -> dos islas que comparten
        //      vertices 3D en una COSTURA siguen siendo islas DISTINTAS.
        //   c) en HUESOS, "linked" es la CADENA del arbol (no las otras cadenas) e Invert
        //      da vuelta la seleccion de huesos.
        //  Reusa el MISMO cubo del sub-test anterior (no ensucia la escena con otro objeto):
        //  le escribe un layout UV de DOS ISLAS y al final le devuelve el suyo.
        // ============================================================================
        if (m && e && m->uv && m->vertexSize > 0 && !m->faces3d.empty()) {
            InteractionMode = EditMode; UpdateActiveEditMesh();
            const int nV = m->vertexSize;
            const int nF = (int)m->faces3d.size();
            const bool hasRep = ((int)m->posRep.size() == nV);
            std::vector<float> uvPrevious(m->uv, m->uv + nV * 2);
            // ISLA A = la cara 0 + la primera cara que comparte un BORDE 3D con ella (2 vertices
            // 3D en comun). ISLA B = todas las demas. Asi las dos islas SE TOCAN en 3D.
            std::vector<char> islandB((size_t)nF, 1); islandB[0] = 0;
            int neighborFace = -1;
            for (int f = 1; f < nF && neighborFace < 0; f++) {
                int common = 0;
                for (size_t a = 0; a < m->faces3d[0].idx.size(); a++)
                    for (size_t b2 = 0; b2 < m->faces3d[f].idx.size(); b2++) {
                        int ka = m->faces3d[0].idx[a], kb = m->faces3d[f].idx[b2];
                        if (ka < 0 || ka >= nV || kb < 0 || kb >= nV) continue;
                        int ra = hasRep ? m->posRep[ka] : ka, rb = hasRep ? m->posRep[kb] : kb;
                        if (ra == rb) common++;
                    }
                if (common >= 2) neighborFace = f;
            }
            if (neighborFace < 0) { err = "uvsync: no encontre una cara vecina de la cara 0"; return false; }
            islandB[neighborFace] = 0;
            // UV = funcion PURA de la posicion 3D (normalizada al bbox): adentro de cada isla las
            // caras que comparten un borde tienen las MISMAS UV ahi (borde COSIDO). La isla B va
            // corrida +0.5: en el borde entre A y B las UV NO coinciden -> COSTURA.
            float mnb[3] = { 1e9f, 1e9f, 1e9f }, mxb[3] = { -1e9f, -1e9f, -1e9f };
            for (int k = 0; k < nV; k++) for (int a = 0; a < 3; a++) {
                float vv = m->vertex[k*3+a];
                if (vv < mnb[a]) mnb[a] = vv;
                if (vv > mxb[a]) mxb[a] = vv; }
            for (int f = 0; f < nF; f++) {
                const std::vector<int>& id = m->faces3d[f].idx;
                for (size_t c = 0; c < id.size(); c++) {
                    int k = id[c]; if (k < 0 || k >= nV) continue;
                    float fx = (mxb[0] > mnb[0]) ? (m->vertex[k*3+0]-mnb[0])/(mxb[0]-mnb[0]) : 0.0f;
                    float fy = (mxb[1] > mnb[1]) ? (m->vertex[k*3+1]-mnb[1])/(mxb[1]-mnb[1]) : 0.0f;
                    float fz = (mxb[2] > mnb[2]) ? (m->vertex[k*3+2]-mnb[2])/(mxb[2]-mnb[2]) : 0.0f;
                    float uu = 0.05f + 0.28f*fx + 0.08f*fz;
                    float vv2 = 0.05f + 0.28f*fy + 0.08f*fz;
                    if (islandB[f]) { uu += 0.5f; vv2 += 0.5f; }
                    m->uv[k*2] = uu; m->uv[k*2+1] = vv2;
                }
            }
            // los render-verts que TIENE que dar cada isla + cuantos vertices 3D comparten
            std::vector<unsigned char> espA((size_t)nV, 0), espB((size_t)nV, 0);
            for (int f = 0; f < nF; f++) {
                const std::vector<int>& id = m->faces3d[f].idx;
                for (size_t c = 0; c < id.size(); c++) { int k = id[c]; if (k < 0 || k >= nV) continue;
                    if (islandB[f]) espB[k] = 1; else espA[k] = 1; } }
            int nA = 0, nB = 0; for (int k = 0; k < nV; k++) { if (espA[k]) nA++; if (espB[k]) nB++; }
            int shared3d = 0;
            if (hasRep) for (int k = 0; k < nV; k++) { if (!espA[k]) continue;
                for (int j = 0; j < nV; j++) if (espB[j] && m->posRep[j] == m->posRep[k]) { shared3d++; break; } }

            EditSelectMode = SelFace; e->SelectAll(true);   // el 3D deja ver TODO el mapa
            UVEditor* uvi = new UVEditor();
            uvi->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
            uvi->x = 0; uvi->y = 0; uvi->Resize(900, 600);
            uvi->syncSelection = false;
            uvi->SyncFilter3D(m);

            // (b) SELECT LINKED desde un vert de la isla A -> EXACTAMENTE la isla A
            bool didA = uvi->UVSelectLinked(m, m->faces3d[0].idx[0], false);
            int selA = 0; bool onlyA = true;
            for (int k = 0; k < nV; k++) { if (m->uvSelVert[k]) selA++;
                if ((m->uvSelVert[k] != 0) != (espA[k] != 0)) onlyA = false; }
            // ... y desde un vert de la isla B -> EXACTAMENTE la isla B
            int semB = -1;
            for (int f = 0; f < nF && semB < 0; f++) if (islandB[f]) semB = m->faces3d[f].idx[0];
            bool didB = uvi->UVSelectLinked(m, semB, false);
            int selB = 0; bool onlyB = true;
            for (int k = 0; k < nV; k++) { if (m->uvSelVert[k]) selB++;
                if ((m->uvSelVert[k] != 0) != (espB[k] != 0)) onlyB = false; }
            printf("      [uvsync] select linked: isla A=%d verts (esperado %d, exacta=%s) | isla B=%d (esperado %d, exacta=%s) | las dos comparten %d vertices 3D y AUN ASI no se contagian %s\n",
                   selA, nA, onlyA?"OK":"MAL", selB, nB, onlyB?"OK":"MAL", shared3d,
                   (didA && didB && onlyA && onlyB && selA == nA && selB == nB && shared3d > 0) ? "OK" : "MAL");
            if (!didA || !didB || !onlyA || !onlyB || selA != nA || selB != nB || shared3d <= 0) ok = false;

            // la TECLA L: la semilla no la pone el menu, sale de LO QUE HAY BAJO EL CURSOR
            // (VertUnderCursorUV), igual que la L del viewport 3D
            float qcx, qcy, qs; uvi->ParamsUV(qcx, qcy, qs);
            uvi->lastMx = (int)(qcx + (m->uv[semB*2]   - 0.5f) * qs);
            uvi->lastMy = (int)(qcy + (m->uv[semB*2+1] - 0.5f) * qs);
            int underCursor = uvi->VertUnderCursorUV(m);
            uvi->UVSelectLinked(m, underCursor, false);
            int selL = 0; bool onlyL = true;
            for (int k = 0; k < nV; k++) { if (m->uvSelVert[k]) selL++;
                if ((m->uvSelVert[k] != 0) != (espB[k] != 0)) onlyL = false; }
            bool keyLOk = (underCursor >= 0 && espB[underCursor] && onlyL && selL == nB);
            printf("      [uvsync] tecla L (semilla bajo el cursor): vert=%d de la isla B=%s -> selecciona %d (esperado %d, exacta=%s) %s\n",
                   underCursor, (underCursor >= 0 && espB[underCursor])?"si":"no", selL, nB,
                   onlyL?"OK":"MAL", keyLOk?"OK":"MAL");
            if (!keyLOk) ok = false;

            // (a) INVERT dentro del FILTRO: el 3D deja ver UNA sola cara -> invertir toca SOLO sus
            //     esquinas y no selecciona ni una de las invisibles.
            int fe1 = -1;
            for (size_t k = 0; k < e->faceSrc.size() && fe1 < 0; k++) if (e->faceSrc[k] == 0) fe1 = (int)k;
            if (fe1 < 0) { err = "uvsync: no encontre la cara edit de faces3d[0]"; delete uvi; return false; }
            e->SelectAll(false); e->ToggleFace(fe1, true);
            uvi->uvOnlySel = true;
            uvi->SyncFilter3D(m);                    // filtro nuevo: solo esa cara
            const std::vector<int>& idVis = m->faces3d[0].idx;
            std::vector<unsigned char> visible((size_t)nV, 0);
            for (size_t c = 0; c < idVis.size(); c++) if (idVis[c] >= 0 && idVis[c] < nV) visible[idVis[c]] = 1;
            int nVis = 0; for (int k = 0; k < nV; k++) if (visible[k]) nVis++;
            for (int k = 0; k < nV; k++) m->uvSelVert[k] = 0;     // dejar UNA esquina seleccionada
            m->uvSelVert[idVis[0]] = 1;
            uvi->InvertSelectionUV(m);
            int selInv = 0, outside = 0;
            for (int k = 0; k < nV; k++) if (m->uvSelVert[k]) { selInv++; if (!visible[k]) outside++; }
            bool invOk = (selInv == nVis - 1) && outside == 0 && !m->uvSelVert[idVis[0]];
            printf("      [uvsync] invert con filtro (1 cara visible de %d): seleccionados=%d (esperado %d) | invisibles tocados=%d (esperado 0) %s\n",
                   nF, selInv, nVis - 1, outside, invOk?"OK":"MAL");
            if (!invOk) ok = false;

            // (c) HUESOS 2D: dos CADENAS sueltas (0-1-2 y 3-4) armadas a mano (sin tocar vertex
            //     groups). Linked desde una toma su cadena entera y NADA de la otra; Invert da vuelta.
            m->Arm2DEnsure();   // los huesos viven DENTRO de un armature 2D
            m->Arm2DBones().clear();
            for (int i = 0; i < 5; i++) {
                W3dBone2D b; b.name = "B"; b.connected = false;
                b.parent = (i == 0 || i == 3) ? -1 : i - 1;      // cadenas: 0->1->2 y 3->4
                b.headU  = 0.2f + 0.1f*i; b.headV = 0.5f; b.tailU = b.headU; b.tailV = 0.4f;
                m->Arm2DBones().push_back(b);
            }
            Bone2DSelClear(m); m->Arm2DActiveBone() = 0;
            Bone2DSelBone(m, 0, true);
            bool didC = uvi->Bone2DSelectLinked(m, false);
            int selC = 0; bool chainOk = true;
            for (int i = 0; i < 5; i++) { bool s = m->Arm2DBones()[i].select; if (s) selC++;
                if (s != (i <= 2)) chainOk = false; }               // 0,1,2 si; 3,4 no
            // desde la OTRA cadena
            Bone2DSelClear(m); m->Arm2DActiveBone() = 4; Bone2DSelBone(m, 4, true);
            uvi->Bone2DSelectLinked(m, false);
            int selD = 0; bool chain2Ok = true;
            for (int i = 0; i < 5; i++) { bool s = m->Arm2DBones()[i].select; if (s) selD++;
                if (s != (i >= 3)) chain2Ok = false; }
            // Invert de huesos: queda seleccionado EXACTAMENTE el complemento
            Bone2DSelClear(m); m->Arm2DActiveBone() = 0; Bone2DSelBone(m, 0, true);
            uvi->Bone2DInvertSelection(m);
            bool invBoneOk = !m->Arm2DBones()[0].select;
            for (int i = 1; i < 5; i++) if (!m->Arm2DBones()[i].select) invBoneOk = false;
            printf("      [uvsync] huesos 2D: linked desde la cadena 0-1-2 selecciona %d (esperado 3, exacta=%s) | desde 3-4 selecciona %d (esperado 2, exacta=%s) | invert deja el complemento %s\n",
                   selC, chainOk?"OK":"MAL", selD, chain2Ok?"OK":"MAL", invBoneOk?"OK":"MAL");
            if (!didC || !chainOk || !chain2Ok || selC != 3 || selD != 2 || !invBoneOk) ok = false;

            // dejar la escena sana otra vez (UVs propios, sin huesos ni seleccion colgando)
            m->Arm2DBones().clear(); m->Arm2DActiveBone() = -1;
            for (int i = 0; i < nV * 2; i++) m->uv[i] = uvPrevious[i];
            m->uvSelVert.clear();
            EditSelectMode = SelVertex; e->SelectAll(false);
            UndoClear();
            delete uvi;
            InteractionMode = ObjectMode; UpdateActiveEditMesh();
        }
        printf("      [uvsync] %s (3D = filtro; la seleccion del UV es propia y POR COPIA; sync ON = espejo)\n", ok?"OK":"FALLO");
        return ok;
    }

    // ---- uvbar : la barra del UV editor por ROLES + el menu Animation + los MODOS (edicion/pintura)
    //      con su toolbar CONTEXTUAL, y las toolbars nuevas del UV/2D sin romper la del 3D.
    //      Headless: usa SyncBar/ToolbarSync (estado puro) + el camino REAL del click
    //      (LayoutClickBarUV con las coords del boton). Correr despues de 'add cube' (y de
    //      'objanimnew' si se quiere ejercitar el insert/delete/clear de keyframes de verdad). ----
    if (cmd == "uvbar") {
        extern PopupMenu* OpenMenu;
        // la malla del test
        Mesh* m = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !m){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) m=(Mesh*)n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!m){ err="uvbar: sin malla (corre 'add cube' antes)"; return false; }
        DeselectAll(); ActiveObj=m; m->Select(); ObjSelects.clear(); ObjSelects.push_back(m);

        UVEditor* uv = new UVEditor();
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
        uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        bool ok = true;

        // 1) fuera de Edit Mode los botones propios (Animation / Modo) NO se ven
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        uv->SyncBar();
        Button* bAnim = BarRoleBtn(uv->BarButtons, BRUV_Animation);
        Button* bMode = BarRoleBtn(uv->BarButtons, BRUV_Mode);
        if (!bAnim || !bMode){ err="uvbar: faltan los botones Animation/Modo en la barra"; delete uv; return false; }
        // El selector de modo sigue visible en Object Mode si hay una malla seleccionada.
        printf("      [uvbar] barra UV por rol: Animation(rol=%d) Modo(rol=%d) | en Object Mode visibles=%d/%d (esperado 0/1)\n",
               bAnim->role, bMode->role, bAnim->visible?1:0, bMode->visible?1:0);
        if (bAnim->visible || !bMode->visible) ok = false;

        // 2) en Edit Mode aparecen; el click REAL en el boton Animation abre SU menu (3 items)
        InteractionMode = EditMode; UpdateActiveEditMesh();
        uv->SyncBar();
        printf("      [uvbar] en Edit Mode: Animation visible=%d Modo visible=%d texto Modo='%s' (esperado 1/1/Edit Mode)\n",
               bAnim->visible?1:0, bMode->visible?1:0, bMode->text.c_str());
        if (!bAnim->visible || !bMode->visible) ok = false;
        if (OpenMenu) OpenMenu->Close();
        uv->UpdateBar(); // posiciones reales de la barra (sin GL)
        bool opened = LayoutClickBarUV(uv, bAnim->sx + bAnim->width/2, bAnim->sy + bAnim->height/2);
        PopupMenu* menuAnim = OpenMenu;
        printf("      [uvbar] click en Animation -> abrio=%s items=%d (esperado 4: Insert/Capa/Delete/Clear)\n",
               opened?"true":"false", menuAnim ? (int)menuAnim->items.size() : -1);
        if (!opened || !menuAnim || menuAnim->items.size() != 4) ok = false;
        else for (size_t i=0;i<menuAnim->items.size();i++)
            printf("         id=%d %s\n", menuAnim->items[i]->id, menuAnim->items[i]->text.c_str());

        // 2b) si hay una VERTEX ANIM ACTIVA de esta malla (correr 'objanimnew' antes), ejercitar
        //     las acciones de verdad: insertar 2 keyframes, borrar 1, limpiar.
        if (menuAnim && ActiveAnimKind == 3 && (Mesh*)ActiveAnimMesh == m && !m->animations.empty()){
            VertexAnimation* an = m->animations[m->animations.size()-1];
            int n0 = (int)an->frames.size();
            CurrentFrame = 3; menuAnim->action(0);   // Insert Keyframe
            CurrentFrame = 7; menuAnim->action(0);   // Insert Keyframe
            int nIns = (int)an->frames.size();
            menuAnim->action(1);                     // Delete Keyframe (frame actual = 7)
            int nDel = (int)an->frames.size();
            menuAnim->action(2);                     // Clear Keyframe (deja 1)
            int nClr = (int)an->frames.size();
            printf("      [uvbar] vertex anim: frames %d -> insert x2 = %d -> delete = %d -> clear = %d (esperado +2 / -1 / 1)\n",
                   n0, nIns, nDel, nClr);
            if (nIns != n0+2 || nDel != nIns-1 || nClr != 1) ok = false;
        } else {
            printf("      [uvbar] (sin vertex anim activa: el insert/delete/clear no se ejercita; corre 'objanimnew' antes)\n");
        }
        if (OpenMenu) OpenMenu->Close();

        // 2c) menu SELECT de la barra (CALCADO del menu Select del viewport 3D): existe por ROL,
        //     se ve en todos los modos con seleccion (edicion de UVs / Edit Bones / Pose), se
        //     OCULTA en pintura de pesos (ahi se pinta, no se selecciona) y el click REAL abre un
        //     menu con los MISMOS 4 items, ids y atajos que el del 3D.
        Button* bSelMenu = BarRoleBtn(uv->BarButtons, BRUV_Select);
        if (!bSelMenu){ err="uvbar: falta el boton Select (rol BRUV_Select) en la barra del UV"; delete uv; return false; }
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        uv->SyncBar();
        bool selObjOcu = !bSelMenu->visible;             // fuera de Edit Mode no se ve
        InteractionMode = EditMode; UpdateActiveEditMesh();
        const int uvModePrev = uv->uvMode;
        uv->uvMode = UVModeEdit; uv->SyncBar(); bool selEd = bSelMenu->visible;
        uv->uvMode = UVModeBones;  uv->SyncBar(); bool selHu = bSelMenu->visible;
        uv->uvMode = UVModePose;    uv->SyncBar(); bool selPo = bSelMenu->visible;
        uv->uvMode = UVModeWeights;   uv->SyncBar(); bool selPiOcu = !bSelMenu->visible;
        printf("      [uvbar] boton Select (rol=%d): objeto=oculto %s | edicion=%d huesos=%d pose=%d (esperado 1/1/1) | pintura=oculto %s\n",
               bSelMenu->role, selObjOcu?"OK":"MAL", selEd?1:0, selHu?1:0, selPo?1:0, selPiOcu?"OK":"MAL");
        if (!selObjOcu || !selEd || !selHu || !selPo || !selPiOcu) ok = false;
        // los items, por el camino REAL del click, en EDICION y en HUESOS (los mismos en los dos:
        // lo que cambia es sobre QUE operan, no el menu)
        const int   idsSel[4]       = { 0, 1, 2, 15 };
        const char* shortcutsSel[4] = { "A", "Alt A", "Ctrl I", "L" };
        bool itemsSelOk = true;
        for (int step = 0; step < 2 && itemsSelOk; step++) {
            uv->uvMode = step ? UVModeBones : UVModeEdit;
            uv->SyncBar();
            if (OpenMenu) OpenMenu->Close();
            uv->UpdateBar();
            bool openedSel = LayoutClickBarUV(uv, bSelMenu->sx + bSelMenu->width/2, bSelMenu->sy + bSelMenu->height/2);
            PopupMenu* menuSel = OpenMenu;
            itemsSelOk = openedSel && menuSel && (int)menuSel->items.size() == 4;
            if (itemsSelOk)
                for (int i = 0; i < 4; i++)
                    if (menuSel->items[i]->id != idsSel[i] || menuSel->items[i]->shortcut != shortcutsSel[i]) itemsSelOk = false;
            printf("      [uvbar] menu Select en modo %s: abrio=%s items=%d (esperado 4: All/None/Invert/Select Linked) %s\n",
                   step?"bones":"edit", openedSel?"true":"false",
                   menuSel ? (int)menuSel->items.size() : -1, itemsSelOk?"OK":"MAL");
            if (itemsSelOk && !step)
                for (int i = 0; i < 4; i++)
                    printf("         id=%d %s [%s]\n", menuSel->items[i]->id,
                           menuSel->items[i]->text.c_str(), menuSel->items[i]->shortcut.c_str());
        }
        if (!itemsSelOk) ok = false;
        uv->uvMode = uvModePrev;
        uv->SyncBar();
        if (OpenMenu) OpenMenu->Close();

        // 3) TOOLBAR del UV: Undo/Redo SIEMPRE (roles TBR_Undo/TBR_Redo como el 3D) + modo EDICION
        //    -> Move/Rotate/Scale; modo PINTURA -> los 4 controles del PINCEL; modo HUESOS ->
        //    M/R/S + las acciones de hueso (Extrude/Duplicate/Delete/Disconnect)
        uv->uvMode = UVModeEdit;
        uv->ToolbarSync();
        int visEd = 0; for (size_t i=0;i<uv->ToolButtons.size();i++) if (uv->ToolButtons[i]->visible) visEd++;
        std::string labels;
        for (size_t i=0;i<uv->ToolButtons.size();i++) if (uv->ToolButtons[i]->visible){ labels += uv->ToolButtons[i]->text; labels += " "; }
        uv->uvMode = UVModeWeights;
        uv->ToolbarSync();
        int visPin = 0; std::string labelsPin;
        for (size_t i=0;i<uv->ToolButtons.size();i++) if (uv->ToolButtons[i]->visible){ visPin++; labelsPin += uv->ToolButtons[i]->text; labelsPin += " "; }
        bool rolesBrush = BarRoleBtn(uv->ToolButtons, TBR_BrushSize) && BarRoleBtn(uv->ToolButtons, TBR_BrushForce) &&
                           BarRoleBtn(uv->ToolButtons, TBR_BrushMode) && BarRoleBtn(uv->ToolButtons, TBR_Group) &&
                           BarRoleBtn(uv->ToolButtons, TBR_OnlySel); // toggle "solo lo seleccionado" (mascara)
        bool rolesUndo = BarRoleBtn(uv->ToolButtons, TBR_Undo) && BarRoleBtn(uv->ToolButtons, TBR_Redo);
        uv->uvMode = UVModeBones;
        uv->ToolbarSync();
        int visHue = 0; for (size_t i=0;i<uv->ToolButtons.size();i++) if (uv->ToolButtons[i]->visible) visHue++;
        bool rolesBone = BarRoleBtn(uv->ToolButtons, TBR_BoneExtrude) && BarRoleBtn(uv->ToolButtons, TBR_BoneDup) &&
                          BarRoleBtn(uv->ToolButtons, TBR_BoneDel) && BarRoleBtn(uv->ToolButtons, TBR_BoneDesc);
        printf("      [uvbar] toolbar UV: edicion=%d botones (%s) | pintura=%d (%s) | huesos=%d (esperado 6 / 8 / 10) undo/redo=%s pincel=%s hueso=%s\n",
               visEd, labels.c_str(), visPin, labelsPin.c_str(), visHue,
               rolesUndo?"OK":"FALTAN", rolesBrush?"OK":"FALTAN", rolesBone?"OK":"FALTAN");
        // edicion = undo+redo+3 hist; pintura = undo+redo+4 pincel+SoloSel; huesos = undo+redo+3 hist+4 acciones; y en
        // los tres el MAPA UV (abajo, con una malla elegida)
        if (visEd != 6 || visPin != 8 || visHue != 10 || !rolesBrush || !rolesUndo || !rolesBone) ok = false;

        // 4) el transform G/R/S IGNORA el input en modo pintura (y si arranca en edicion)
        uv->syncSelection = false;                       // la seleccion propia del UV manda
        m->uvSelVert.assign(m->vertexSize, 1);           // todo seleccionado
        uv->uvMode = UVModeWeights;  uv->StartXform(m, 1);
        bool locked = (uv->uvXform == 0);
        uv->uvMode = UVModeEdit; uv->StartXform(m, 1);
        bool starts = (uv->uvXform == 1);
        uv->CancelXform(m);
        printf("      [uvbar] G en pintura NO arranca: %s | G en edicion arranca: %s\n",
               locked?"OK":"MAL", starts?"OK":"MAL");
        if (!locked || !starts) ok = false;

        // 5) TOOLBAR del Editor 2D presente (Move/Rotate/Scale de elementos)
        Editor2D* ed = new Editor2D();
        ed->x = 0; ed->y = 0; ed->Resize(800, 600);
        ed->ToolbarSync();
        int vis2d = 0; for (size_t i=0;i<ed->ToolButtons.size();i++) if (ed->ToolButtons[i]->visible) vis2d++;
        bool roles2d = BarRoleBtn(ed->BarButtons, BR2D_Select) && BarRoleBtn(ed->BarButtons, BR2D_Add) &&
                       BarRoleBtn(ed->BarButtons, BR2D_Object) && BarRoleBtn(ed->BarButtons, BR2D_View) &&
                       BarRoleBtn(ed->BarButtons, BR2D_Pivot);
        printf("      [uvbar] toolbar 2D: %d botones visibles (esperado 3) | barra 2D por roles: %s\n",
               vis2d, roles2d?"OK":"FALTAN");
        if (vis2d != 3 || !roles2d) ok = false;

        // 6) la TOOLBAR del 3D: los 20 roles de siempre + los 4 del PINCEL (fase 2) + el toggle
        //    "solo lo seleccionado" (TBR_OnlySel, mascara de pintura) = 25 botones.
        //    Fuera de Weight Paint la visibilidad es la de siempre (pincel oculto); en Weight
        //    Paint aparecen los 4 controles del pincel + el toggle y el historial se esconde.
        bool newUserPrev = cfg.newUser; cfg.newUser = true;
        Viewport3D* v3 = new Viewport3D();
        v3->x = 0; v3->y = 0; v3->Resize(900, 600);
        int roles3d[12] = { TBR_Undo, TBR_Redo, TBR_Accept, TBR_Repeat, TBR_Cancel,
                            TBR_Shift, TBR_Ctrl, TBR_View, TBR_Orient, TBR_AxisX, TBR_AxisY, TBR_AxisZ };
        bool has3d = ((int)v3->ToolButtons.size() == 25);
        for (int r=0;r<12;r++) if (!BarRoleBtn(v3->ToolButtons, roles3d[r])) has3d = false;
        for (int h=0;h<8;h++)  if (!BarRoleBtn(v3->ToolButtons, TBR_Hist+h)) has3d = false;
        int rolesP3d[4] = { TBR_BrushSize, TBR_BrushForce, TBR_BrushMode, TBR_Group };
        for (int r=0;r<4;r++) if (!BarRoleBtn(v3->ToolButtons, rolesP3d[r])) has3d = false;
        if (!BarRoleBtn(v3->ToolButtons, TBR_OnlySel)) has3d = false; // el toggle de mascara existe
        v3->ToolbarSync(); // sin transform ni tactil: undo/redo + historial; el resto oculto
        Button* b3u = BarRoleBtn(v3->ToolButtons, TBR_Undo);
        Button* b3a = BarRoleBtn(v3->ToolButtons, TBR_Accept);
        Button* b3x = BarRoleBtn(v3->ToolButtons, TBR_AxisX);
        Button* b3p = BarRoleBtn(v3->ToolButtons, TBR_BrushSize);
        int hist3d = 0; for (int h=0;h<8;h++){ Button* bh = BarRoleBtn(v3->ToolButtons, TBR_Hist+h); if (bh && bh->visible) hist3d++; }
        bool undoVis3d = b3u && b3u->visible, acceptOcu3d = b3a && !b3a->visible;
        bool axisOcu3d = b3x && !b3x->visible, pinOcu3d = b3p && !b3p->visible;
        bool vis3dOk = undoVis3d && acceptOcu3d && axisOcu3d && pinOcu3d && hist3d >= 3;
        // en WEIGHT PAINT: los 4 controles del pincel visibles, el historial oculto
        int modePrev3d = InteractionMode; InteractionMode = WeightPaint;
        v3->ToolbarSync();
        int brush3d = 0; for (int r=0;r<4;r++){ Button* bp = BarRoleBtn(v3->ToolButtons, rolesP3d[r]); if (bp && bp->visible) brush3d++; }
        int histWp = 0; for (int h=0;h<8;h++){ Button* bh = BarRoleBtn(v3->ToolButtons, TBR_Hist+h); if (bh && bh->visible) histWp++; }
        Button* bSS3d = BarRoleBtn(v3->ToolButtons, TBR_OnlySel);
        bool onlySelWp = bSS3d && bSS3d->visible;   // el toggle de mascara aparece en Weight Paint
        InteractionMode = modePrev3d;
        printf("      [uvbar] toolbar 3D: botones=%d/25 roles=%s | undo visible=%d aceptar oculto=%d ejeX oculto=%d pincel oculto=%d historial=%d\n",
               (int)v3->ToolButtons.size(), has3d?"OK":"FALTAN", undoVis3d?1:0,
               acceptOcu3d?1:0, axisOcu3d?1:0, pinOcu3d?1:0, hist3d);
        printf("      [uvbar] toolbar 3D en Weight Paint: pincel visibles=%d historial=%d soloSel visible=%d (esperado 4 / 0 / 1)\n",
               brush3d, histWp, onlySelWp?1:0);
        if (!has3d || !vis3dOk || brush3d != 4 || histWp != 0 || !onlySelWp) ok = false;
        cfg.newUser = newUserPrev;

        delete v3; delete ed; delete uv;
        if (!ok){ err="uvbar: la barra/toolbar no se porta como se espera"; return false; }
        return true;
    }
    // ---- uvcons : CONSISTENCIA del editor UV con el viewport 3D (pulido de la auditoria).
    //      Cubre, headless y por el camino REAL, los gaps que se cerraron:
    //        1) ORDEN de la barra por ROL = el del 3D (Mode, SelMode, Pivot, Snap, View, Select, Add...)
    //        2) boton de Modo CON ICONO que cambia con el modo + label "Pose Mode" (= el 3D)
    //        3) SelMode / Pivot / Cursor / Animation SOLO en los modos donde operan
    //        4) menu de Pivote variante 2D: sin "Active Element" ni "Lock Normals"
    //        5) el CLICK DERECHO coloca el cursor 2D (antes button_right era codigo muerto)
    //        6) BOX SELECT (B + arrastre) en UVs y en huesos 2D
    //        7) Frame Selected / Frame All (FrameUV)
    //        8) Assign / Remove / Select / Deselect de Vertex Groups y de UV Groups
    //        9) la toolbar (Undo/Redo) NO desaparece fuera de Edit Mode
    //      Correr con 'add cube' + 'mode edit' antes. ----
    if (cmd == "uvcons") {
        extern PopupMenu* OpenMenu;
        Mesh* m = NULL;
        { std::vector<Object*> st; if(SceneCollection) st.push_back(SceneCollection);
          while(!st.empty() && !m){ Object* n2=st.back(); st.pop_back();
            if (n2->getType()==ObjectType::mesh) m=(Mesh*)n2;
            for(size_t i=0;i<n2->Childrens.size();i++) st.push_back(n2->Childrens[i]); } }
        if (!m){ err="uvcons: sin malla (corre 'add cube' antes)"; return false; }
        DeselectAll(); ActiveObj=m; m->Select(); ObjSelects.clear(); ObjSelects.push_back(m);
        InteractionMode = EditMode; UpdateActiveEditMesh();
        m->EnsureEdit();
        if (!m->edit){ err="uvcons: la malla no genero edit mesh"; return false; }
        m->edit->SelectAll(true); // el FILTRO del 3D deja ver TODO el mapa
        m->edit->Recolor();

        UVEditor* uv = new UVEditor();
        uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->syncSelection = false;      // el modelo por default: seleccion PROPIA del UV
        bool ok = true;

        // ---------- 1) ORDEN de la barra = el del viewport 3D ----------
        // El 3D es: Mode, SelMode, Pivot, Snap, View, Select, Add, <contexto>...
        // (ViewPort3D.cpp). Se compara la SECUENCIA de roles del UV, salteando el boton [0]
        // (el icono de getType/split, que es del framework de viewports, no de la barra).
        // Vértice, arista y cara tienen su propio botón. El menú UV va después de Select.
        const int expectedOrder[10] = { BRUV_Mode, BRUV_SelMode, BRUV_SelEdge, BRUV_SelFace, BRUV_Pivot,
                                        BRUV_Snap, BRUV_View, BRUV_Select, BRUV_UV, BRUV_Add };
        bool orderOk = (uv->BarButtons.size() >= 11);
        std::string orderReal;
        for (int i = 0; i < 10 && orderOk; i++) {
            Button* bo = uv->BarButtons[i + 1];
            char tmp[16]; sprintf(tmp, "%d ", bo ? bo->role : -1); orderReal += tmp;
            if (!bo || bo->role != expectedOrder[i]) orderOk = false;
        }
        printf("      [uvcons] orden de la barra por rol: [%s] (esperado Modo/Vertice/Arista/Cara/Pivot/Iman/View/Select/UV/Add) %s\n",
               orderReal.c_str(), orderOk ? "OK" : "MAL");
        if (!orderOk) ok = false;

        // ---------- 2) boton de MODO: icono contextual + labels ----------
        Button* bMode = BarRoleBtn(uv->BarButtons, BRUV_Mode);
        Button* bSelM = BarRoleBtn(uv->BarButtons, BRUV_SelMode);
        Button* bPiv  = BarRoleBtn(uv->BarButtons, BRUV_Pivot);
        Button* bCur  = BarRoleBtn(uv->BarButtons, BRUV_UV);
        Button* bAnim = BarRoleBtn(uv->BarButtons, BRUV_Animation);
        if (!bMode || !bSelM || !bPiv || !bCur || !bAnim){
            err="uvcons: faltan botones de la barra del UV (Modo/SelMode/Pivot/Cursor/Animation)";
            delete uv; return false;
        }
        uv->uvMode = UVModeObject;  uv->SyncBar();
        int icObj = bMode->icon; std::string txObj = bMode->text;
        uv->uvMode = UVModeEdit; uv->SyncBar();
        int icEd = bMode->icon;
        uv->uvMode = UVModePose;    uv->SyncBar();
        int icPose = bMode->icon; std::string txPose = bMode->text;
        bool iconOk = (icObj == (int)IconType::object && icEd == (int)IconType::mesh &&
                        icPose == (int)IconType::armature);
        bool labelOk = (txPose == std::string(T("Pose Mode")) && txObj == std::string(T("Object Mode")));
        printf("      [uvcons] boton Modo: iconos objeto/edicion/pose = %d/%d/%d %s | labels '%s' / '%s' (esperado 'Pose Mode') %s\n",
               icObj, icEd, icPose, iconOk?"OK":"MAL", txObj.c_str(), txPose.c_str(), labelOk?"OK":"MAL");
        if (!iconOk || !labelOk) ok = false;

        // ---------- 3) visibilidad CONTEXTUAL (el gap "botones que no hacen nada") ----------
        // SelMode  -> solo en edicion de UVs
        // Pivot / Cursor -> donde hay transform (edicion, huesos, pose)
        // Animation -> donde hay algo que keyframear (edicion y pose)
        const int modes[5] = { UVModeObject, UVModeEdit, UVModeWeights, UVModeBones, UVModePose };
        const char* nameMode[5] = { "object", "edit", "paint", "bones", "pose" };
        const int espSelM[5] = { 0, 1, 0, 0, 0 };
        const int espPiv [5] = { 0, 1, 0, 1, 1 };
        const int espCur [5] = { 0, 1, 0, 1, 1 };
        const int espAnim[5] = { 0, 1, 0, 0, 1 };
        bool visOk = true;
        for (int i = 0; i < 5; i++) {
            uv->uvMode = modes[i]; uv->SyncBar();
            int vS = bSelM->visible?1:0, vP = bPiv->visible?1:0;
            int vC = bCur->visible?1:0,  vA = bAnim->visible?1:0;
            bool good = (vS==espSelM[i] && vP==espPiv[i] && vC==espCur[i] && vA==espAnim[i]);
            printf("      [uvcons] modo %-8s: SelMode=%d Pivot=%d Cursor=%d Animation=%d (esperado %d/%d/%d/%d) %s\n",
                   nameMode[i], vS, vP, vC, vA, espSelM[i], espPiv[i], espCur[i], espAnim[i], good?"OK":"MAL");
            if (!good) visOk = false;
        }
        if (!visOk) ok = false;

        // ---------- 4) menu de PIVOTE variante 2D (sin Active Element ni Lock Normals) ----------
        uv->uvMode = UVModeEdit; uv->SyncBar();
        if (OpenMenu) OpenMenu->Close();
        uv->UpdateBar();
        bool openedPiv = LayoutClickBarUV(uv, bPiv->sx + bPiv->width/2, bPiv->sy + bPiv->height/2);
        PopupMenu* menuPiv = OpenMenu;
        bool pivOk = openedPiv && menuPiv && menuPiv->items.size() == 3;
        std::string itemsPiv;
        if (menuPiv) for (size_t i = 0; i < menuPiv->items.size(); i++) {
            itemsPiv += menuPiv->items[i]->text; itemsPiv += " | ";
            if (menuPiv->items[i]->id == PivotActive) pivOk = false; // "Active Element" NO va en 2D
        }
        printf("      [uvcons] menu Pivot 2D: abrio=%s items=%d [%s] (esperado 3, sin Active Element ni Lock Normals) %s\n",
               openedPiv?"true":"false", menuPiv?(int)menuPiv->items.size():-1, itemsPiv.c_str(), pivOk?"OK":"MAL");
        if (!pivOk) ok = false;
        if (OpenMenu) OpenMenu->Close();

        // ---------- 5) el CLICK DERECHO coloca el CURSOR 2D ----------
        // Antes UVEditor::button_right era CODIGO MUERTO (controls.cpp nunca lo llamaba sin un
        // transform en curso) y el pivote "3D Cursor" era decorativo. Aca se verifica el mapeo:
        // moverse dx px a la derecha corre el cursor exactamente dx/s en U (la malla no tiene
        // textura -> aspecto 1:1) y no toca V.
        // (desde 2026-11-29 es SHIFT + derecho: el derecho solo abre el menu de lo que se puede hacer)
        float pcx, pcy, ps; uv->ParamsUV(pcx, pcy, ps);
        const bool shiftPrev = LShiftPressed;
        LShiftPressed = true;
        uv->lastMx = uv->x + 300; uv->lastMy = uv->y + 300;
        uv->button_right();
        float u1 = uv->uvCursorU, v1 = uv->uvCursorV;
        const int dxPx = 90;
        uv->lastMx += dxPx;
        uv->button_right();
        float u2 = uv->uvCursorU, v2 = uv->uvCursorV;
        float duEsp = (float)dxPx / ps, duReal = u2 - u1;
        bool cursorOk = (fabsf(duReal - duEsp) < 0.001f) && (fabsf(v2 - v1) < 0.0001f);
        printf("      [uvcons] Shift + derecho -> cursor 2D: u %.4f -> %.4f (delta %.4f, esperado %.4f) v estable=%s %s\n",
               u1, u2, duReal, duEsp, (fabsf(v2-v1) < 0.0001f)?"si":"no", cursorOk?"OK":"MAL");
        if (!cursorOk) ok = false;
        LShiftPressed = shiftPrev;
        // con un TRANSFORM en curso el derecho sigue CANCELANDO (paridad con el 3D): no mueve el cursor
        m->uvSelVert.assign(m->vertexSize, 1);
        uv->StartXform(m, 1);
        float uPrev = uv->uvCursorU;
        uv->lastMx += 50;
        uv->button_right();
        bool cancelOk = (uv->uvXform == 0) && (fabsf(uv->uvCursorU - uPrev) < 0.0001f);
        printf("      [uvcons] click derecho CON transform en curso: cancela=%d cursor intacto=%d %s\n",
               (uv->uvXform==0)?1:0, (fabsf(uv->uvCursorU-uPrev)<0.0001f)?1:0, cancelOk?"OK":"MAL");
        if (!cancelOk) ok = false;

        // ---------- 6) BOX SELECT ----------
        uv->uvMode = UVModeEdit;
        uv->uvSelMode = SelVertex;
        uv->FrameUV(true);                 // todo el mapa adentro del viewport
        uv->SelectAllUV(m, true);
        int nAll = 0; for (int i = 0; i < m->vertexSize; i++) if (m->uvSelVert[i]) nAll++;
        uv->SelectAllUV(m, false);
        // rectangulo que cubre TODO el viewport -> tiene que agarrar lo mismo que "All"
        uv->uvBoxX0 = -10000; uv->uvBoxY0 = -10000; uv->uvBoxX1 = 10000; uv->uvBoxY1 = 10000;
        int nBox = uv->BoxSelectApply(m, false);
        int nSel = 0; for (int i = 0; i < m->vertexSize; i++) if (m->uvSelVert[i]) nSel++;
        // rectangulo DEGENERADO (1px) -> no agarra nada y, sin 'add', deja la seleccion vacia
        uv->uvBoxX0 = -5000; uv->uvBoxY0 = -5000; uv->uvBoxX1 = -4999; uv->uvBoxY1 = -4999;
        int nEmpty = uv->BoxSelectApply(m, false);
        int nSel2 = 0; for (int i = 0; i < m->vertexSize; i++) if (m->uvSelVert[i]) nSel2++;
        bool boxOk = (nAll > 0 && nSel == nAll && nBox == nAll && nEmpty == 0 && nSel2 == 0);
        printf("      [uvcons] box select UVs: All=%d | caja total=%d (sel %d) | caja afuera=%d (sel %d) %s\n",
               nAll, nBox, nSel, nEmpty, nSel2, boxOk?"OK":"MAL");
        if (!boxOk) ok = false;
        // la tecla B ARMA el gesto y el press izquierdo lo ABRE (camino real del mouse)
        uv->BoxSelectBuild();
        bool built = uv->uvBoxBuilt;
        uv->lastMx = uv->x + 100; uv->lastMy = uv->y + 100;
        uv->button_left();
        bool opened = (!uv->uvBoxBuilt && uv->uvBoxSel);
        uv->BoxSelectCancel();
        printf("      [uvcons] tecla B arma=%d -> el press izquierdo abre el rectangulo=%d (esperado 1/1) %s\n",
               built?1:0, opened?1:0, (built&&opened)?"OK":"MAL");
        if (!built || !opened) ok = false;
        // BOX SELECT de HUESOS 2D: 2 huesos, caja total -> los dos seleccionados
        uv->Armature2DCreate(m);                 // deja el editor en UVModeBones con 1 hueso
        uv->Bone2DExtrude(m);                    // 2do hueso
        int nBones = (int)m->Arm2DBones().size();
        Bone2DSelClear(m);
        uv->uvBoxX0 = -10000; uv->uvBoxY0 = -10000; uv->uvBoxX1 = 10000; uv->uvBoxY1 = 10000;
        uv->BoxSelectApply(m, false);
        int nBonesSel = 0;
        for (int i = 0; i < nBones; i++) if (m->Arm2DBones()[i].select) nBonesSel++;
        printf("      [uvcons] box select huesos 2D: %d/%d seleccionados %s\n",
               nBonesSel, nBones, (nBones >= 2 && nBonesSel == nBones)?"OK":"MAL");
        if (nBones < 2 || nBonesSel != nBones) ok = false;

        // ---------- 7) FRAME SELECTED / FRAME ALL ----------
        uv->uvMode = UVModeEdit;
        uv->SelectAllUV(m, false);
        // Seleccionar UN SOLO corner: encuadrarlo tiene que ACERCAR fuerte y dejarlo en el centro.
        // (Ojo con el cubo por defecto: sus 6 caras comparten el MISMO cuadrado 0..1 del mapa, asi
        // que encuadrar "una cara" da el mismo bbox que encuadrar todo y no probaria nada.)
        int cornerFrame = -1;
        if (!m->faces3d.empty()) {
            const std::vector<int>& id0 = m->faces3d[0].idx;
            for (size_t c = 0; c < id0.size() && cornerFrame < 0; c++)
                if (id0[c] >= 0 && id0[c] < m->vertexSize) cornerFrame = id0[c];
        }
        if (cornerFrame >= 0) m->uvSelVert[cornerFrame] = 1;
        uv->FrameUV(true);
        float zoomAll = uv->zoom;
        bool frameSel = uv->FrameUV(false);
        float zoomSel = uv->zoom;
        // el CENTRO del bbox seleccionado tiene que quedar en el CENTRO del viewport
        float u0b, v0b, u1b, v1b;
        bool hasBB = uv->BBoxUV(m, false, u0b, v0b, u1b, v1b);
        float fcx, fcy, fs; uv->ParamsUV(fcx, fcy, fs);
        float scrX = fcx + ((u0b+u1b)*0.5f - 0.5f) * fs;   // aspecto 1:1 (malla sin textura)
        bool centered = hasBB && fabsf(scrX - uv->width * 0.5f) < 1.0f;
        // el bbox de un solo corner es degenerado -> BBoxUV/FrameUV lo tratan con el piso de
        // extension (no zoom infinito) y el corner queda EXACTAMENTE en el centro del viewport.
        bool bbPoint = hasBB && (fabsf(u1b - u0b) < 1e-5f) && (fabsf(v1b - v0b) < 1e-5f);
        bool frameOk = frameSel && hasBB && centered && zoomSel > zoomAll && bbPoint;
        printf("      [uvcons] Frame All zoom=%.3f -> Frame Selected zoom=%.3f (acerca=%d) | bbox de 1 punto=%d | centro en pantalla x=%.1f (esperado %.1f) %s\n",
               zoomAll, zoomSel, zoomSel > zoomAll ? 1 : 0, bbPoint?1:0, scrX, uv->width * 0.5f, frameOk?"OK":"MAL");
        if (!frameOk) ok = false;

        // ---------- 8) ASSIGN / REMOVE / SELECT / DESELECT de los DOS grupos ----------
        // (a) VERTEX GROUPS: control-points, seleccion de EDIT MODE del 3D
        CreateVertexGroup(m);
        int gv = m->activeGroup;
        m->edit->SelectAll(false);
        int nEditSel = 0;
        for (size_t k = 0; k < m->edit->vertSel.size(); k++)
            if (k < 4) { m->edit->vertSel[k] = 1; nEditSel++; }
        int asg = VertexGroupAssignSel(m, true);
        int entries = (gv >= 0 && gv < (int)m->vertexGroups.size()) ? (int)m->vertexGroups[gv]->verts.size() : -1;
        m->edit->SelectAll(false);
        int selv = VertexGroupSelect(m, true);
        int nAfterSelect = 0;
        for (size_t k = 0; k < m->edit->vertSel.size(); k++) if (m->edit->vertSel[k]) nAfterSelect++;
        int desv = VertexGroupSelect(m, false);
        int nAfterDeselect = 0;
        for (size_t k = 0; k < m->edit->vertSel.size(); k++) if (m->edit->vertSel[k]) nAfterDeselect++;
        // Remove: volver a seleccionar lo mismo y sacarlo del grupo
        VertexGroupSelect(m, true);
        VertexGroupAssignSel(m, false);
        int entries2 = (gv >= 0 && gv < (int)m->vertexGroups.size()) ? (int)m->vertexGroups[gv]->verts.size() : -1;
        bool vgOk = (asg > 0 && entries == asg && selv > 0 && nAfterSelect == selv &&
                     desv > 0 && nAfterDeselect == 0 && entries2 == 0);
        printf("      [uvcons] Vertex Group: assign=%d entradas=%d | select=%d (sel %d) deselect=%d (sel %d) | remove -> entradas=%d %s\n",
               asg, entries, selv, nAfterSelect, desv, nAfterDeselect, entries2, vgOk?"OK":"MAL");
        if (!vgOk) ok = false;
        // (b) UV GROUPS: corners, seleccion PROPIA del editor UV
        CreateUVGroup(m, "UVG Test");
        int gu = m->uvActiveGroup;
        m->uvSelVert.assign(m->vertexSize, 0);
        int nCorners = 0;
        for (int i = 0; i < m->vertexSize && i < 6; i++) { m->uvSelVert[i] = 1; nCorners++; }
        int asgU = UVGroupAssignSel(m, true);
        int entU = (gu >= 0 && gu < (int)m->uvGroups.size()) ? (int)m->uvGroups[gu]->verts.size() : -1;
        m->uvSelVert.assign(m->vertexSize, 0);
        int selU = UVGroupSelect(m, true);
        int nUVsel = 0; for (int i = 0; i < m->vertexSize; i++) if (m->uvSelVert[i]) nUVsel++;
        int desU = UVGroupSelect(m, false);
        int nUVsel2 = 0; for (int i = 0; i < m->vertexSize; i++) if (m->uvSelVert[i]) nUVsel2++;
        UVGroupSelect(m, true);
        UVGroupAssignSel(m, false);
        int entU2 = (gu >= 0 && gu < (int)m->uvGroups.size()) ? (int)m->uvGroups[gu]->verts.size() : -1;
        bool uvgOk = (asgU == nCorners && entU == nCorners && selU == nCorners && nUVsel == nCorners &&
                      desU == nCorners && nUVsel2 == 0 && entU2 == 0);
        printf("      [uvcons] UV Group: assign=%d/%d entradas=%d | select=%d (sel %d) deselect=%d (sel %d) | remove -> entradas=%d %s\n",
               asgU, nCorners, entU, selU, nUVsel, desU, nUVsel2, entU2, uvgOk?"OK":"MAL");
        if (!uvgOk) ok = false;

        // ---------- 9) la TOOLBAR (Undo/Redo) NO desaparece fuera de Edit Mode ----------
        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        bool tbVis = uv->ToolbarVisible();
        uv->ToolbarSync();
        Button* tbU = BarRoleBtn(uv->ToolButtons, TBR_Undo);
        Button* tbR = BarRoleBtn(uv->ToolButtons, TBR_Redo);
        bool undoVis = tbU && tbU->visible && tbR && tbR->visible;
        printf("      [uvcons] fuera de Edit Mode: toolbar visible=%d Undo/Redo visibles=%d (esperado 1/1) %s\n",
               tbVis?1:0, undoVis?1:0, (tbVis&&undoVis)?"OK":"MAL");
        if (!tbVis || !undoVis) ok = false;
        InteractionMode = EditMode; UpdateActiveEditMesh();

        if (OpenMenu) OpenMenu->Close();
        delete uv;
        if (!ok){ err="uvcons: el editor UV no quedo consistente con el 3D"; return false; }
        return true;
    }

    // ---- uvface [prefijo] : el BUG de mover CARAS en el UV + pivot MEDIANA + bloqueo de eje.
    //      Plane + loop cut -> 2 caras que COMPARTEN render-verts (mismo pos+uv+normal). Mover la
    //      cara 0 debe (a) separar las esquinas compartidas y (b) mover SOLO los UV de esa cara;
    //      la vecina queda BYTE-IDENTICA. Pivot = mediana (posiciones UV UNICAS). Bloqueo X: solo
    //      cambia u; bloqueo Y: solo v. ----
    // ---- uvxform : PARIDAD del transform del UV editor con el 3D (TransformUI compartido).
    //      Ejercita HEADLESS (estado puro, sin GL): el evaluador de formulas compartido
    //      (W3dEvalExpr), la entrada numerica exacta por el camino REAL (g + x + "1" via
    //      NumInputChar -> delta u = 1.0 EXACTO; en UV 1.0 = un tile completo), formulas
    //      ("1/4" -> 0.25), una expresion INVALIDA ("1/") que NO confirma (feedback "?"),
    //      la barra de INFO (XformTextBar), y los botones compartidos de la toolbar
    //      durante el transform (Confirmar/Cancelar/X/Y, mismos roles TBR_* del 3D) con su
    //      dispatch real (ToolbarActionRole -> toggle de eje / cancelar). Tambien chequea los
    //      mismos roles en la toolbar del Editor 2D. ----
    if (cmd == "uvxform") {
        extern void RestartScene();
        extern Uint32 g_lastFingerTicks; // controls.cpp: input tactil en la sesion (aca se fuerza 0: mouse)
        RestartScene();
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        m->name = "PlanoUVX";
        m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        if (!m->uv || m->vertexSize < 3) { err = "uvxform: el plano no tiene UVs"; return false; }

        UVEditor* uv = new UVEditor();
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
        uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->syncSelection = false;          // la seleccion PROPIA del UV manda
        uv->uvSelMode = SelVertex;
        g_transformPivot = PivotMedian;
        m->uvSelVert.assign(m->vertexSize, 1);   // todo seleccionado
        uv->lastMx = uv->x + 450; uv->lastMy = uv->y + 300;
        ViewportBase* vpPrev = viewPortActive;
        viewPortActive = uv;                // NumInputChar rutea al transform del viewport ACTIVO

        // 0) el EVALUADOR COMPARTIDO (W3dEvalExpr): formulas validas + invalidas
        float ev = 0.0f;
        bool e1 = W3dEvalExpr("1/3", ev)      && fabsf(ev - 0.333333f) < 1e-4f;
        bool e2 = W3dEvalExpr("0.5+0.25", ev) && fabsf(ev - 0.75f)  < 1e-6f;
        bool e3 = W3dEvalExpr("2*0.125", ev)  && fabsf(ev - 0.25f)  < 1e-6f;
        bool e4 = W3dEvalExpr("(1+2)/4", ev)  && fabsf(ev - 0.75f)  < 1e-6f;
        bool e5 = !W3dEvalExpr("1/", ev);     // incompleta -> invalida
        bool e6 = !W3dEvalExpr("abc", ev);    // basura -> invalida
        printf("      [uvxform] evaluador: 1/3=%s 0.5+0.25=%s 2*0.125=%s (1+2)/4=%s | invalidas 1/=%s abc=%s\n",
               e1?"OK":"MAL", e2?"OK":"MAL", e3?"OK":"MAL", e4?"OK":"MAL", e5?"OK":"MAL", e6?"OK":"MAL");
        if (!(e1 && e2 && e3 && e4 && e5 && e6)) ok = false;

        std::vector<float> uv0(m->uv, m->uv + m->vertexSize * 2); // snapshot de los UV

        // 1) g + x + "1": delta u = 1.0 EXACTO (un tile), v intacta; la barra muestra la expresion
        uv->StartXform(m, 1);
        if (uv->uvXform != 1) { err = "uvxform: el transform no arranco"; viewPortActive = vpPrev; delete uv; return false; }
        uv->XformToggleAxis(1);                       // tecla 'x' (mismo camino que el boton X)
        bool lockX1 = (uv->uvXAxis == 1);
        bool cons = NumInputChar('1');               // tipear "1" (el camino real del SDL_TEXTINPUT)
        bool exact = true;
        for (int i = 0; i < m->vertexSize && exact; i++) {
            if (fabsf(m->uv[i*2]   - (uv0[i*2] + 1.0f)) > 1e-6f) exact = false;
            if (fabsf(m->uv[i*2+1] -  uv0[i*2+1])       > 1e-6f) exact = false;
        }
        std::string txt = uv->XformTextBar();
        bool barOk = txt.find("[1|]") != std::string::npos &&
                       txt.find("= 1.0000") != std::string::npos &&
                       txt.find(std::string(T("along")) + " X") != std::string::npos;   // (en el idioma del sistema)
        uv->XformConfirm();
        bool confirmed = (uv->uvXform == 0) && !NumInputActive();
        printf("      [uvxform] g+x+\"1\": lockX=%s consumido=%s delta u=1.0 exacto=%s | barra='%s' %s | confirma=%s\n",
               lockX1?"OK":"MAL", cons?"OK":"MAL", exact?"OK":"MAL", txt.c_str(), barOk?"OK":"MAL", confirmed?"OK":"MAL");
        if (!lockX1 || !cons || !exact || !barOk || !confirmed) ok = false;
        for (int i = 0; i < m->vertexSize * 2; i++) m->uv[i] = uv0[i]; // restaurar

        // 2) formula "1/4" -> 0.25; la INVALIDA "1/" no confirma (la barra avisa "= ?")
        uv->StartXform(m, 1);
        uv->XformToggleAxis(1);
        NumInputChar('1'); NumInputChar('/');        // "1/" = expresion INVALIDA
        uv->XformConfirm();                          // NO debe confirmar
        bool notConfirmed = (uv->uvXform == 1);
        std::string txtInv = uv->XformTextBar();
        bool notice = txtInv.find("= ?") != std::string::npos;
        NumInputChar('4');                           // "1/4" -> 0.25
        bool quarter = true;
        for (int i = 0; i < m->vertexSize && quarter; i++)
            if (fabsf(m->uv[i*2] - (uv0[i*2] + 0.25f)) > 1e-6f) quarter = false;
        uv->XformConfirm();
        bool confirmed2 = (uv->uvXform == 0) && !NumInputActive();
        printf("      [uvxform] formula: \"1/\" no confirma=%s aviso '= ?'=%s | \"1/4\" delta=0.25=%s confirma=%s\n",
               notConfirmed?"OK":"MAL", notice?"OK":"MAL", quarter?"OK":"MAL", confirmed2?"OK":"MAL");
        if (!notConfirmed || !notice || !quarter || !confirmed2) ok = false;
        for (int i = 0; i < m->vertexSize * 2; i++) m->uv[i] = uv0[i]; // restaurar

        // 3) TOOLBAR del UV durante el transform (sesion de MOUSE, sin tactil): Confirmar/
        //    Cancelar/X/Y visibles (roles del 3D), historial/undo ocultos, y el dispatch REAL
        //    por rol. Tilde/cruz se muestran SIEMPRE durante un transform (antes solo en sesion tactil y en PC no se veian) -> esto lo pinnea con ticks=0.
        Uint32 prevTicks = g_lastFingerTicks; g_lastFingerTicks = 0;
        uv->StartXform(m, 1);
        uv->ToolbarSync();
        Button* bA = BarRoleBtn(uv->ToolButtons, TBR_Accept);
        Button* bC = BarRoleBtn(uv->ToolButtons, TBR_Cancel);
        Button* bX = BarRoleBtn(uv->ToolButtons, TBR_AxisX);
        Button* bY = BarRoleBtn(uv->ToolButtons, TBR_AxisY);
        Button* bU = BarRoleBtn(uv->ToolButtons, TBR_Undo);
        Button* bH = BarRoleBtn(uv->ToolButtons, TBR_UVHist);
        bool roles = bA && bC && bX && bY;
        bool visible = roles && bA->visible && bC->visible && bX->visible && bY->visible;
        bool hidden = bU && !bU->visible && bH && !bH->visible;
        uv->ToolbarActionRole(TBR_AxisX);  bool lockX = (uv->uvXAxis == 1); // boton X = tecla X
        uv->ToolbarSync();
        bool tintX = bX && bX->tint != NULL;       // encendido: fondo del color del eje
        uv->ToolbarActionRole(TBR_AxisY);  bool lockY = (uv->uvXAxis == 2); // cambia el lock
        uv->ToolbarActionRole(TBR_Cancel);
        bool canceled = (uv->uvXform == 0);
        bool restored = true;
        for (int i = 0; i < m->vertexSize * 2 && restored; i++)
            if (fabsf(m->uv[i] - uv0[i]) > 1e-6f) restored = false;
        uv->ToolbarSync();                    // sin transform: los 4 se esconden de vuelta
        bool reocultos = roles && !bA->visible && !bC->visible && !bX->visible && !bY->visible;
        printf("      [uvxform] toolbar UV en transform: roles=%s visibles=%s hist/undo ocultos=%s | X->lock=%s tinte=%s Y->lock=%s | cancelar=%s restaura=%s | fuera=%s\n",
               roles?"OK":"FALTAN", visible?"OK":"MAL", hidden?"OK":"MAL", lockX?"OK":"MAL",
               tintX?"OK":"MAL", lockY?"OK":"MAL", canceled?"OK":"MAL", restored?"OK":"MAL", reocultos?"OK":"MAL");
        if (!roles || !visible || !hidden || !lockX || !tintX || !lockY || !canceled || !restored || !reocultos) ok = false;

        // 4) el Editor 2D comparte los MISMOS roles de transform en su toolbar
        Editor2D* ed = new Editor2D();
        ed->x = 0; ed->y = 0; ed->Resize(800, 600);
        Button* eA = BarRoleBtn(ed->ToolButtons, TBR_Accept);
        Button* eC = BarRoleBtn(ed->ToolButtons, TBR_Cancel);
        Button* eX = BarRoleBtn(ed->ToolButtons, TBR_AxisX);
        Button* eY = BarRoleBtn(ed->ToolButtons, TBR_AxisY);
        bool roles2d = eA && eC && eX && eY;
        ed->xform = 1;  ed->ToolbarSync();    // visibilidad = estado puro (sin GL)
        bool vis2d = roles2d && eA->visible && eC->visible && eX->visible && eY->visible;
        ed->xform = 0;  ed->ToolbarSync();
        bool ocu2d = roles2d && !eA->visible && !eX->visible;
        printf("      [uvxform] toolbar 2D: roles compartidos=%s | en transform visibles=%s | fuera ocultos=%s\n",
               roles2d?"OK":"FALTAN", vis2d?"OK":"MAL", ocu2d?"OK":"MAL");
        if (!roles2d || !vis2d || !ocu2d) ok = false;
        g_lastFingerTicks = prevTicks;

        viewPortActive = vpPrev;
        delete ed; delete uv;
        if (!ok) { err = "uvxform: la paridad del transform del UV no se porta como se espera"; return false; }
        return true;
    }
    if (cmd == "uvface") {
        extern void RestartScene();
        RestartScene();
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        m->name = "PlanoUV";
        m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        m->EnsureEdit();
        if (!m->edit || m->edit->NumEdges() < 1) { err = "uvface: el plano no armo el edit mesh"; return false; }
        if (!m->LoopCutEdit(0, 1, 0.0f)) { err = "uvface: fallo el loop cut del plano"; return false; }
        if (m->faces3d.size() != 2) { err = "uvface: el corte no dejo 2 caras"; return false; }
        // PRECONDICION del bug: las 2 caras COMPARTEN render-verts (el merge de GenerateRender
        // unifica esquinas con mismo pos+uv+normal+color). Sin esto el test no prueba nada.
        int shared = 0;
        for (size_t a = 0; a < m->faces3d[0].idx.size(); a++)
            for (size_t b = 0; b < m->faces3d[1].idx.size(); b++)
                if (m->faces3d[0].idx[a] == m->faces3d[1].idx[b]) shared++;
        printf("      [uvface] plano cortado: %d verts, %d esquinas compartidas entre las 2 caras (esperado 2)\n",
               m->vertexSize, shared);
        if (shared < 2) { err = "uvface: las caras no comparten render-verts (precondicion)"; return false; }

        UVEditor* uv = new UVEditor();
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
        uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->syncSelection = false;      // la seleccion PROPIA del UV manda (control directo)
        uv->uvSelMode = SelFace;
        g_transformPivot = PivotMedian;
        // seleccionar la CARA 0 (todos sus corners)
        m->uvSelVert.assign(m->vertexSize, 0);
        for (size_t c = 0; c < m->faces3d[0].idx.size(); c++) m->uvSelVert[m->faces3d[0].idx[c]] = 1;
        // snapshot de los UV de la cara VECINA (cara 1), byte a byte
        std::vector<float> neighborPrev;
        for (size_t c = 0; c < m->faces3d[1].idx.size(); c++) {
            int k = m->faces3d[1].idx[c];
            neighborPrev.push_back(m->uv[k*2]); neighborPrev.push_back(m->uv[k*2+1]);
        }
        int vertsPrev = m->vertexSize;
        uv->lastMx = uv->x + 450; uv->lastMy = uv->y + 300;

        // 1) MOVER la cara 0: el StartXform separa las esquinas compartidas (split) y el drag
        //    mueve SOLO los UV de la cara 0
        uv->StartXform(m, 1);
        if (uv->uvXform != 1) { err = "uvface: el transform de cara no arranco"; delete uv; return false; }
        int newValue = m->vertexSize - vertsPrev;
        bool noShare = true;
        for (size_t a = 0; a < m->faces3d[0].idx.size() && noShare; a++)
            for (size_t b = 0; b < m->faces3d[1].idx.size(); b++)
                if (m->faces3d[0].idx[a] == m->faces3d[1].idx[b]) { noShare = false; break; }
        printf("      [uvface] split al mover: +%d verts (esperado %d) | las caras ya no comparten esquinas: %s\n",
               newValue, shared, noShare?"OK":"MAL");
        if (newValue != shared || !noShare) ok = false;
        uv->ApplyXform(m, uv->uvXStartU + 0.1f, uv->uvXStartV + 0.2f);
        uv->ConfirmXform();
        // la cara 1 quedo BYTE-IDENTICA; la cara 0 se movio (0.1, 0.2) exacto
        bool neighborIntact = true;
        for (size_t c = 0; c < m->faces3d[1].idx.size(); c++) {
            int k = m->faces3d[1].idx[c];
            if (m->uv[k*2] != neighborPrev[c*2] || m->uv[k*2+1] != neighborPrev[c*2+1]) { neighborIntact = false; break; }
        }
        printf("      [uvface] mover la cara 0 (+0.1,+0.2): la cara vecina quedo intacta (byte a byte): %s\n",
               neighborIntact?"OK":"MAL");
        if (!neighborIntact) ok = false;

        // 2) PIVOT = MEDIANA de la seleccion (posiciones UV UNICAS): 3 verts seleccionados, 2 en
        //    el MISMO UV -> el duplicado cuenta UNA vez: pivote = (A + B) / 2, no (A + B + B) / 3
        uv->uvSelMode = SelVertex;
        int vA = m->faces3d[0].idx[0], vB = m->faces3d[0].idx[1], vBdup = m->faces3d[0].idx[2];
        m->uv[vBdup*2] = m->uv[vB*2]; m->uv[vBdup*2+1] = m->uv[vB*2+1]; // vBdup pisa el UV de vB
        m->uvSelVert.assign(m->vertexSize, 0);
        m->uvSelVert[vA] = m->uvSelVert[vB] = m->uvSelVert[vBdup] = 1;
        uv->StartXform(m, 2);
        float espU = (m->uv[vA*2] + m->uv[vB*2]) * 0.5f, espV = (m->uv[vA*2+1] + m->uv[vB*2+1]) * 0.5f;
        bool pivotOk = fabsf(uv->uvXPivotU - espU) < 1e-6f && fabsf(uv->uvXPivotV - espV) < 1e-6f;
        printf("      [uvface] pivot mediana: (%.4f,%.4f) esperado (%.4f,%.4f) (el UV duplicado cuenta 1 vez) %s\n",
               uv->uvXPivotU, uv->uvXPivotV, espU, espV, pivotOk?"OK":"MAL");
        if (!pivotOk) ok = false;
        uv->CancelXform(m);

        // 3) BLOQUEO DE EJE (espacio de la vista): X -> solo cambia u; Y -> solo cambia v
        m->uvSelVert.assign(m->vertexSize, 0);
        m->uvSelVert[vA] = 1;
        float u0 = m->uv[vA*2], v0 = m->uv[vA*2+1];
        uv->StartXform(m, 1);
        uv->uvXAxis = 1; // X (la tecla X hace esto mismo + re-aplica)
        uv->ApplyXform(m, uv->uvXStartU + 0.07f, uv->uvXStartV + 0.09f);
        bool axisX = fabsf(m->uv[vA*2] - (u0 + 0.07f)) < 1e-6f && fabsf(m->uv[vA*2+1] - v0) < 1e-6f;
        uv->uvXAxis = 2; // Y
        uv->ApplyXform(m, uv->uvXStartU + 0.07f, uv->uvXStartV + 0.09f);
        bool axisY = fabsf(m->uv[vA*2] - u0) < 1e-6f && fabsf(m->uv[vA*2+1] - (v0 + 0.09f)) < 1e-6f;
        uv->CancelXform(m);
        bool restored = fabsf(m->uv[vA*2] - u0) < 1e-7f && fabsf(m->uv[vA*2+1] - v0) < 1e-7f;
        printf("      [uvface] bloqueo X: solo u %s | bloqueo Y: solo v %s | cancelar restaura %s\n",
               axisX?"OK":"MAL", axisY?"OK":"MAL", restored?"OK":"MAL");
        if (!axisX || !axisY || !restored) ok = false;

        InteractionMode = ObjectMode; UpdateActiveEditMesh();
        delete uv;
        if (!ok) { err = "uvface: mover caras / pivot / eje no se portan como se espera"; return false; }
        printf("      [uvface] OK (mover una cara mueve SOLO esa cara, pivot = mediana, bloqueo de eje X/Y)\n");
        return true;
    }
    // ---- uvundo : UNDO de los transforms del editor UV. Un G/R/S de UVs CONFIRMADO deja UN paso
    //      de undo; UndoUndo (el MISMO camino del Ctrl+Z global de controls.cpp, funcione
    //      el mouse donde funcione) restaura los UV BYTE-EXACTOS; cancelar o confirmar sin mover
    //      NO ensucia el stack. El transform de CARA con SPLIT de esquinas usa el snapshot
    //      COMPLETO (MeshGeoUndo: vuelve tambien el conteo de verts); el resto el LIVIANO (capa
    //      uv). Ademas: ops del ARMATURE 2D (crear/extruir discretas + drag modal del rest +
    //      POSE 2D que deforma los uv) con el patron BonesUndo adaptado a W3dBone2D, y el nucleo
    //      de la tarjeta "Transform UV" del panel (UVMoveSelectionEdit) con su undo. ----
    if (cmd == "uvundo") {
        extern void RestartScene();
        RestartScene();
        UndoClear();
        bool ok = true;
        Mesh* m = (Mesh*)NewMesh(MeshType(MeshType::plane), NULL, false);
        m->name = "PlanoUVU";
        m->GenerateRender();
        DeselectAll(); m->Select(); ActiveObj = m;
        InteractionMode = EditMode; UpdateActiveEditMesh();
        if (!m->uv || m->vertexSize < 3) { err = "uvundo: el plano no tiene UVs"; return false; }

        UVEditor* uv = new UVEditor();
        uv->uvMode = UVModeEdit; // el default es MODO OBJETO: este test edita UVs
        uv->x = 0; uv->y = 0; uv->Resize(900, 600);
        uv->syncSelection = false;              // la seleccion PROPIA del UV manda
        uv->uvSelMode = SelVertex;
        g_transformPivot = PivotMedian;
        m->uvSelVert.assign(m->vertexSize, 1);  // todo seleccionado
        uv->lastMx = uv->x + 450; uv->lastMy = uv->y + 300;
        ViewportBase* vpPrev = viewPortActive;
        viewPortActive = uv;

        std::vector<float> base(m->uv, m->uv + m->vertexSize * 2); // estado ORIGINAL

        // 1) LIVIANO: G confirmado = UN paso; UndoUndo -> byte-exacto; UndoRedo -> vuelve
        uv->StartXform(m, 1);
        uv->ApplyXformValues(m, 0.25f, 0.10f, 0.0f, 1.0f); // mover exacto (sin mouse)
        uv->ConfirmXform();
        bool pushed = UndoHasSomething();
        UndoUndo();                          // = Ctrl+Z (controls.cpp llama a esto tal cual)
        bool bx1 = true;
        for (int i = 0; i < m->vertexSize * 2 && bx1; i++) if (m->uv[i] != base[i]) bx1 = false;
        bool step = !UndoHasSomething();            // era EXACTAMENTE un paso (el stack arranco vacio)
        UndoRedo();
        bool redo1 = true;
        for (int i = 0; i < m->vertexSize && redo1; i++) {
            if (fabsf(m->uv[i*2]   - (base[i*2]   + 0.25f)) > 1e-6f) redo1 = false;
            if (fabsf(m->uv[i*2+1] - (base[i*2+1] + 0.10f)) > 1e-6f) redo1 = false;
        }
        UndoUndo();                          // de vuelta al estado base
        printf("      [uvundo] G confirmado: push=%s | undo byte-exacto=%s un-paso=%s | redo=%s\n",
               pushed?"OK":"MAL", bx1?"OK":"MAL", step?"OK":"MAL", redo1?"OK":"MAL");
        if (!pushed || !bx1 || !step || !redo1) ok = false;

        // 2) CANCELAR no ensucia el stack (y restaura); confirmar SIN mover tampoco
        UndoClear();
        uv->StartXform(m, 1);
        uv->ApplyXformValues(m, 0.3f, 0.0f, 0.0f, 1.0f);
        uv->CancelXform(m);
        bool cancelBx = true;
        for (int i = 0; i < m->vertexSize * 2 && cancelBx; i++) if (m->uv[i] != base[i]) cancelBx = false;
        bool cancelClean = !UndoHasSomething();
        uv->StartXform(m, 2);                  // R sin mover
        uv->ConfirmXform();
        bool noChange = !UndoHasSomething();
        printf("      [uvundo] cancelar: restaura=%s sin paso=%s | confirmar sin mover: sin paso=%s\n",
               cancelBx?"OK":"MAL", cancelClean?"OK":"MAL", noChange?"OK":"MAL");
        if (!cancelBx || !cancelClean || !noChange) ok = false;

        // 3) CARA con SPLIT: loop cut -> 2 caras que comparten esquinas; mover la cara 0 hace el
        //    split (sube vertexSize) -> el undo es el COMPLETO (MeshGeoUndo): vuelve el conteo Y
        //    los uv byte-exactos; el redo re-aplica split + movimiento
        m->EnsureEdit();
        m->LoopCutEdit(0, 1, 0.0f);
        if (m->faces3d.size() != 2) { err = "uvundo: el loop cut no dejo 2 caras"; viewPortActive = vpPrev; delete uv; return false; }
        uv->uvSelMode = SelFace;
        m->uvSelVert.assign(m->vertexSize, 0);   // seleccionar SOLO la cara 0 (todas sus esquinas)
        for (size_t c = 0; c < m->faces3d[0].idx.size(); c++) {
            int k = m->faces3d[0].idx[c];
            if (k >= 0 && k < m->vertexSize) m->uvSelVert[k] = 1;
        }
        int vertsPrev = m->vertexSize;
        std::vector<float> uvPrev(m->uv, m->uv + m->vertexSize * 2);
        UndoClear();
        uv->StartXform(m, 1);
        bool hadSplit = (m->vertexSize > vertsPrev);
        uv->ApplyXformValues(m, 0.1f, 0.2f, 0.0f, 1.0f);
        uv->ConfirmXform();
        int vertsPost = m->vertexSize;
        UndoUndo();
        bool cnt = (m->vertexSize == vertsPrev);
        bool bx3 = cnt;
        for (int i = 0; i < vertsPrev * 2 && bx3; i++) if (m->uv[i] != uvPrev[i]) bx3 = false;
        bool step3 = !UndoHasSomething();
        UndoRedo();
        bool redo3 = (m->vertexSize == vertsPost);
        UndoUndo();                          // de vuelta al estado pre-split
        printf("      [uvundo] cara con split: split=%s (%d->%d) | undo conteo=%s uv byte-exacto=%s un-paso=%s | redo=%s\n",
               hadSplit?"OK":"MAL", vertsPrev, vertsPost, cnt?"OK":"MAL", bx3?"OK":"MAL",
               step3?"OK":"MAL", redo3?"OK":"MAL");
        if (!hadSplit || !cnt || !bx3 || !step3 || !redo3) ok = false;

        // 4) ARMATURE 2D: ops discretas (crear/extruir) -> un paso cada una; drag modal del rest
        //    -> un paso; cancelar no ensucia
        UndoClear();
        uv->Armature2DCreate(m);                  // 1 hueso "Bone" + su UV group + modo Huesos
        bool created = (m->Arm2DBones().size() == 1);
        UndoUndo();
        bool noArm = m->Arm2DBones().empty();
        UndoRedo();
        bool withArm = (m->Arm2DBones().size() == 1);
        int nb = uv->Bone2DExtrude(m);
        bool ext = (nb == 1) && (m->Arm2DBones().size() == 2);
        UndoUndo();
        bool ext1 = (m->Arm2DBones().size() == 1);
        UndoRedo();                           // vuelve el hueso extruido
        printf("      [uvundo] armature 2D: crear=%s undo=%s redo=%s | extruir=%s undo=%s\n",
               created?"OK":"MAL", noArm?"OK":"MAL", withArm?"OK":"MAL", ext?"OK":"MAL", ext1?"OK":"MAL");
        if (!created || !noArm || !withArm || !ext || !ext1) ok = false;

        float cxu, cyu, su; uv->ParamsUV(cxu, cyu, su); // mouse (lastMx/lastMy) -> UV, como UVMouseAUV
        float mu = ((float)(uv->lastMx - uv->x) - cxu) / su + 0.5f;
        float mv = ((float)(uv->lastMy - uv->y) - cyu) / su + 0.5f;
        UndoClear();
        uv->uvMode = UVModeBones;
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 0);
        m->Arm2DActiveBone() = 0;
        float h0u = m->Arm2DBones()[0].headU, h0v = m->Arm2DBones()[0].headV;
        uv->Bone2DXformStart(m, 1);              // G del rest
        uv->Bone2DXformDelta(m, mu + 0.15f, mv);
        uv->Bone2DXformConfirm(m);
        bool drag = fabsf(m->Arm2DBones()[0].headU - (h0u + 0.15f)) < 1e-5f;
        UndoUndo();
        bool dragUndo = (m->Arm2DBones()[0].headU == h0u) && (m->Arm2DBones()[0].headV == h0v) && !UndoHasSomething();
        uv->Bone2DXformStart(m, 1);              // G cancelado: ni cambia ni ensucia
        uv->Bone2DXformDelta(m, mu + 0.3f, mv);
        uv->Bone2DXformCancel(m);
        bool cancelBone = (m->Arm2DBones()[0].headU == h0u) && !UndoHasSomething();
        printf("      [uvundo] drag rest: mueve=%s | undo byte-exacto un-paso=%s | cancel limpio=%s\n",
               drag?"OK":"MAL", dragUndo?"OK":"MAL", cancelBone?"OK":"MAL");
        if (!drag || !dragUndo || !cancelBone) ok = false;

        // 5) POSE 2D: pesar todo al hueso "Bone" y trasladar la pose -> los uv se DEFORMAN;
        //    el undo del transform de pose devuelve pose Y uv BYTE-EXACTOS
        WeightPaintEnsureMap(m);
        int gB = -1;
        for (size_t gg = 0; gg < m->uvGroups.size(); gg++)
            if (m->uvGroups[gg]->name == "Bone") gB = (int)gg;
        if (gB < 0) { err = "uvundo: no aparecio el UV group del hueso"; viewPortActive = vpPrev; delete uv; return false; }
        for (int i = 0; i < m->vertexSize; i++) WeightUVAssign(m, gB, i, 1.0f);
        std::vector<float> uvPre(m->uv, m->uv + m->vertexSize * 2);
        UndoClear();
        uv->uvMode = UVModePose;
        for (size_t i = 0; i < m->Arm2DBones().size(); i++) m->Arm2DBones()[i].select = (i == 0);
        m->Arm2DActiveBone() = 0;
        uv->Bone2DXformStart(m, 1);              // G de POSE (los uv pesados siguen al hueso)
        uv->Bone2DXformDelta(m, mu + 0.2f, mv);
        uv->Bone2DXformConfirm(m);
        bool poseMoved = false;
        for (int i = 0; i < m->vertexSize * 2 && !poseMoved; i++) if (m->uv[i] != uvPre[i]) poseMoved = true;
        UndoUndo();
        bool poseBx = (m->Arm2DBones()[0].poseTU == 0.0f);
        for (int i = 0; i < m->vertexSize * 2 && poseBx; i++) if (m->uv[i] != uvPre[i]) poseBx = false;
        printf("      [uvundo] pose 2D: deforma uv=%s | undo pose+uv byte-exactos=%s\n",
               poseMoved?"OK":"MAL", poseBx?"OK":"MAL");
        if (!poseMoved || !poseBx) ok = false;

        // 6) tarjeta "Transform UV" del panel: el nucleo (UVMoveSelectionEdit) mueve la
        //    seleccion de EDIT MODE y deja un paso de undo (mismo camino liviano)
        UndoClear();
        m->EnsureEdit();
        if (m->edit) m->edit->SelectAll(true);
        std::vector<float> uvT(m->uv, m->uv + m->vertexSize * 2);
        bool movedT = UVMoveSelectionEdit(m, 0.05f, -0.05f);
        bool changeT = false;
        for (int i = 0; i < m->vertexSize * 2 && !changeT; i++) if (m->uv[i] != uvT[i]) changeT = true;
        UndoUndo();
        bool bx6 = true;
        for (int i = 0; i < m->vertexSize * 2 && bx6; i++) if (m->uv[i] != uvT[i]) bx6 = false;
        bool noop6 = !UVMoveSelectionEdit(m, 0.0f, 0.0f) && !UndoHasSomething(); // delta 0 = ni undo ni cambio
        printf("      [uvundo] tarjeta Transform UV: mueve=%s | undo byte-exacto=%s | delta 0 no-op=%s\n",
               (movedT && changeT)?"OK":"MAL", bx6?"OK":"MAL", noop6?"OK":"MAL");
        if (!movedT || !changeT || !bx6 || !noop6) ok = false;

        UndoClear();                           // sin comandos colgando de esta escena
        viewPortActive = vpPrev;
        delete uv;
        if (!ok) { err = "uvundo: fallo (ver arriba)"; return false; }
        return true;
    }

    // ---- project <cube|cylinder|sphere> (proyecta UV sobre las caras seleccionadas) ----
    if (cmd == "project") {
        std::string s; ss >> s;
        Mesh* m = ScriptActiveMesh();
        if (!m) { err = "no hay malla activa"; return false; }
        if      (s == "cube")     m->ProjectUVFaces(0);
        else if (s == "cylinder") m->ProjectUVFaces(1);
        else if (s == "sphere")   m->ProjectUVFaces(2);
        else { err = "project desconocido: '" + s + "' (cube|cylinder|sphere)"; return false; }
        return true;
    }

    // ---- unwrap <angle|conformal|stretch> [margen] / smartuv [angulo] [margen] / lightmap [margen] / followquads / uvreset ----
    if (cmd == "unwrap") {
        std::string s; float mg = 0.02f; ss >> s >> mg;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        const int method = (s == "angle") ? W3dUnwrapAngular : (s == "conformal") ? W3dUnwrapConformal : (s == "stretch") ? W3dUnwrapStretch : -1;
        if (method < 0) { err = "unwrap desconocido: '" + s + "' (angle|conformal|stretch)"; return false; }
        std::string msg; int islands = 0;
        if (!W3dUnwrap(m, method, mg, msg, &islands)) { err = msg; return false; }
        printf("      [unwrap] %s: %d islas\n", s.c_str(), islands); return true;
    }
    if (cmd == "smartuv") {
        float ang = 66.0f, mg = 0.02f; ss >> ang >> mg;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::string msg; int islands = 0;
        if (!W3dSmartUVProject(m, ang, mg, msg, &islands)) { err = msg; return false; }
        printf("      [smartuv] %d islas\n", islands); return true;
    }
    if (cmd == "lightmap") {
        float mg = 0.02f; ss >> mg;
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::string msg; if (!W3dLightmapPack(m, mg, msg)) { err = msg; return false; }
        return true;
    }
    if (cmd == "followquads") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::string msg; int n = 0; if (!W3dFollowActiveQuads(m, msg, &n)) { err = msg; return false; }
        printf("      [followquads] %d quads\n", n); return true;
    }
    if (cmd == "uvreset") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        std::string msg; if (!W3dUVReset(m, msg)) { err = msg; return false; }
        return true;
    }
    // ---- seledgepos x1 y1 z1 x2 y2 z2 [add] : selecciona la arista con extremos mas cercanos a esas posiciones ----
    if (cmd == "seledgepos") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit(); if (!m->edit) { err = "sin edit mesh"; return false; }
        float a[3] = {0,0,0}, b[3] = {0,0,0}; std::string add; ss >> a[0] >> a[1] >> a[2] >> b[0] >> b[1] >> b[2] >> add;
        if (!UVSelEdgePos(m->edit, a[0], a[1], a[2], b[0], b[1], b[2], add == "add")) { err = "seledgepos: no hay arista entre esos vertices"; return false; }
        return true;
    }
    // ---- activeface N : la cara N del edit mesh pasa a ser la ACTIVA (modo cara), sin tocar la seleccion ----
    if (cmd == "activeface") {
        int n = -1; ss >> n; Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        m->EnsureEdit(); if (!m->edit || n < 0 || n >= m->edit->NumFaces()) { err = "activeface: cara fuera de rango"; return false; }
        EditSelectMode = SelFace; m->edit->activeIdx = n; m->edit->Recolor(); return true;
    }
    // ---- uvcheck [islas N] [enrango] [sinflips] [angmax X] [area X tol] [areamax X] [ancho X tol] : analiza los UV
    //      [extension X tol] : analiza los UV de las caras seleccionadas (ver UVParse) y falla si no cumple ----
    // Cuenta esquinas de TODAS las caras, incluso si el editor las oculta.
    if (cmd == "uvcornersat") {
        Mesh* m=ScriptActiveMesh();
        float u,v;
        int expected;
        if (!m || !m->uv || !(ss >> u >> v >> expected)) { err="uvcornersat U V cantidad"; return false; }
        int count=0;
        for (size_t f=0; f<m->faces3d.size(); ++f) {
            const std::vector<int>& ids=m->faces3d[f].idx;
            for (size_t c=0; c<ids.size(); ++c) {
                const int k=ids[c];
                if (fabsf(m->uv[k*2]-u)<1e-5f && fabsf(m->uv[k*2+1]-v)<1e-5f) ++count;
            }
        }
        printf("      [uvcornersat] (%.3f,%.3f) %d esquinas, esperadas %d\n",u,v,count,expected);
        if (count!=expected) { err="cantidad de esquinas UV inesperada"; return false; }
        return true;
    }
    if (cmd == "uvcheck") {
        Mesh* m = ScriptActiveMesh(); if (!m) { err = "no hay malla activa"; return false; }
        int islands = 0, flips = 0; bool enrango = false; double angMax = 0, angMed = 0, area = 0, bbox[4];
        if (!UVParse(m, islands, enrango, flips, angMax, angMed, area, bbox)) { err = "uvcheck: sin mapa UV"; return false; }
        printf("      [uvcheck] islas=%d enrango=%s flips=%d angulo max=%.3f medio=%.3f area=%.4f bbox=[%.3f,%.3f]-[%.3f,%.3f]\n",
               islands, enrango ? "si" : "no", flips, angMax, angMed, area, bbox[0], bbox[1], bbox[2], bbox[3]);
        std::string tok; char b[160];
        while (ss >> tok) {
            if (tok == "islands") { int n = 0; ss >> n; if (islands != n) { sprintf(b, "uvcheck: islas=%d, se esperaban %d", islands, n); err = b; return false; } }
            else if (tok == "inrange") { if (!enrango) { err = "uvcheck: hay UV fuera de [0,1]"; return false; } }
            else if (tok == "noflips") { if (flips) { sprintf(b, "uvcheck: %d triangulos dados vuelta", flips); err = b; return false; } }
            else if (tok == "angmax") { double x = 0; ss >> x; if (angMax > x) { sprintf(b, "uvcheck: desvio de angulo %.3f > %.3f", angMax, x); err = b; return false; } }
            else if (tok == "area") { double x = 0, tol = 0; ss >> x >> tol; if (fabs(area - x) > tol) { sprintf(b, "uvcheck: area %.4f, se esperaba %.4f (+-%.4f)", area, x, tol); err = b; return false; } }
            else if (tok == "areamax") { double x = 0; ss >> x; if (area > x) { sprintf(b, "uvcheck: area %.4f > %.4f", area, x); err = b; return false; } }
            else if (tok == "extension") { double x = 0, tol = 0; ss >> x >> tol; const double ext = (bbox[2] - bbox[0]) * (bbox[3] - bbox[1]); if (fabs(ext - x) > tol) { sprintf(b, "uvcheck: la caja ocupa %.4f, se esperaba %.4f", ext, x); err = b; return false; } }
            else if (tok == "width") { double x = 0, tol = 0; ss >> x >> tol; const double w = bbox[2] - bbox[0]; if (fabs(w - x) > tol) { sprintf(b, "uvcheck: ancho %.4f, se esperaba %.4f", w, x); err = b; return false; } }
            else { err = "uvcheck: opcion desconocida '" + tok + "'"; return false; }
        }
        return true;
    }

    handled = false;
    return false;
}
