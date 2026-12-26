// ===================================================================================================
//  OVERLAY de estadisticas del Viewport3D (arriba a la derecha): vertices, caras, modgen, ms, fps.
//  Extraido de ViewPort3D.cpp (Fase 2 del reorg). El metodo ya esta declarado en Viewport3D (ViewPort3D.h).
// ===================================================================================================
#include "w3dGraphics.h"                 // w3dEngine::Color4f/PushMatrix/Translatef/PopMatrix
#include "ViewPorts/ViewPort3D.h"        // Viewport3D + members; arrastra variables.h (SceneCollection)
#include "WhiskUI/text/bitmapText.h"     // RenderBitmapText + textAlign
#include "WhiskUI/theme/colors.h"        // ColorList / ColorID
#include "WhiskUI/core/UI.h"             // gapGS, LetterHeightGS
#include "W3dProfile.h"                  // g_profShow (ms por categoria del frame)
#include "render/RenderOptions.h"        // g_genMeshCount, g_currentFps
#include "render/RayTracer.h"            // g_rt / RTImagesPerSecond (las imagenes trazadas por segundo)
#include "objects/Mesh.h"                // Mesh (contar vertices/caras de la escena)
#include "objects/EditMesh.h"
#include "objects/W3dViewportGeometry.h"
#include "objects/Routine.h"             // W3dRoutineCount (lo que dibujan las rutinas)
#include <cstdio>                        // sprintf
#include <set>
#include "W3dLang.h"                      // T(): las lineas de vertices / caras en el idioma del sistema

static int LogicalFaces(const Mesh* mesh) {
    if (!mesh->faces3d.empty()) return (int)mesh->faces3d.size();
    if (!mesh->pendingEdit.empty() && mesh->w3dmForeign.nFaces > 0) return mesh->w3dmForeign.nFaces;
    return mesh->facesSize / 3;
}

// Contador global del comando de prueba facestotal.
void W3dCountMeshes(Object* o, int& vAdd, int& vReal, int& fLog, int& fTri){
    if (!o) return;
    if (o->getType() == ObjectType::mesh){
        Mesh* m = (Mesh*)o;
        vAdd  += (m->groupedVerts > 0) ? m->groupedVerts : m->vertexSize;
        vReal += m->vertexSize;
        // caras LOGICAS: las de la edicion; si esta pendiente (la malla de un recurso compartido,
        // o una .w3db leida como el juego), las que dice el sello del archivo (sin materializar)
        fLog  += LogicalFaces(m);
        fTri  += m->facesSize / 3;
    } else if (o->getType() == ObjectType::routine){
        // lo que dibujan las rutinas (un escenario unido, instancias): sin esto "dibujadas" pasaba al total
        int v = 0, t = 0;
        W3dRoutineCount((Routine*)o, v, t);
        vAdd += v; vReal += v; fLog += t; fTri += t;
    }
    for (size_t i = 0; i < o->Childrens.size(); i++)
        W3dCountMeshes(o->Childrens[i], vAdd, vReal, fLog, fTri);
}

namespace {
Viewport3D* statsViewport = NULL;
std::set<const Object*> measuredObjects;

void CountViewportGeometry(Object* object) {
    if (!measuredObjects.insert(object).second) return;
    Viewport3D& vp = *statsViewport;
    if (object->getType() == ObjectType::routine) {
        int verts, tris;
        W3dRoutineCount(static_cast<Routine*>(object), verts, tris);
        vp.statVisibleVerts += verts;
        vp.statVisibleFaces += tris;
        vp.statVisibleTris += tris;
        return;
    }

    const Mesh* mesh = static_cast<Mesh*>(object);
    if (W3dMeshHidesHidden(mesh)) {
        const EditMesh& edit = *mesh->edit;
        for (int i = 0; i < edit.NumVerts(); ++i)
            if (!edit.Hidden(SelVertex, i)) ++vp.statVisibleVerts;
        for (int i = 0; i < edit.NumFaces(); ++i) {
            if (edit.Hidden(SelFace, i) || edit.faces[i].size() < 3) continue;
            ++vp.statVisibleFaces;
            vp.statVisibleTris += (int)edit.faces[i].size() - 2;
        }
    } else if (object != g_editMesh && mesh->genValid && mesh->genVertex && mesh->genFaces) {
        vp.statVisibleVerts += mesh->genVertexSize;
        vp.statVisibleFaces += mesh->genFacesSize / 3;
        vp.statVisibleTris += mesh->genFacesSize / 3;
    } else if (object != g_editMesh && mesh->pvsFaces && mesh->pvsGroups.size() == mesh->materialsGroup.size()) {
        std::vector<char> seen(mesh->vertexSize, 0);
        const bool grouped = mesh->posRep.size() == seen.size();
        for (int i = 0; i < mesh->pvsFacesSize; ++i) {
            const int idx = mesh->pvsFaces[i];
            if (idx < 0 || idx >= mesh->vertexSize) continue;
            const int rep = grouped ? mesh->posRep[idx] : idx;
            if (rep < 0 || rep >= mesh->vertexSize || seen[rep]) continue;
            seen[rep] = 1;
            ++vp.statVisibleVerts;
        }
        vp.statVisibleFaces += mesh->pvsFacesSize / 3;
        vp.statVisibleTris += mesh->pvsFacesSize / 3;
    } else {
        vp.statVisibleVerts += mesh->groupedVerts > 0 ? mesh->groupedVerts : mesh->vertexSize;
        vp.statVisibleFaces += LogicalFaces(mesh);
        vp.statVisibleTris += mesh->facesSize / 3;
    }
}
}

void Viewport3D::BeginGeometryStats() {
    statVisibleVerts = statVisibleFaces = statVisibleTris = 0;
    if (!OverlayStatVertices && !OverlayStatFaces) return;
    statsViewport = this;
    g_w3dViewportGeometry = CountViewportGeometry;
}

void Viewport3D::EndGeometryStats() {
    if (statsViewport != this) return;
    g_w3dViewportGeometry = NULL;
    statsViewport = NULL;
    measuredObjects.clear();
}

// dibuja una linea del overlay alineada a la derecha, en la fila actual, y avanza a la siguiente
static void StatLine(const char* buf, int width, int margin, int& ly, int lineH){
    w3dEngine::PushMatrix();
    w3dEngine::Translatef((GLfloat)(width - margin), (GLfloat)ly, 0);
    RenderBitmapText(buf, textAlign::right, width);
    w3dEngine::PopMatrix();
    ly += lineH;
}

// Muestra la geometria del pase de escena de este visor dentro del pase 2D de RenderUI.
void Viewport3D::RenderStats(){
    // Las stats (faces/gl/lua/times/fps) son DEBUG y se controlan por SUS PROPIOS flags (View menu / --stats),
    // NO por "Show Overlays" (que es para los gizmos del editor: grilla, ejes...). Sin esto no se veian jugando,
    // porque el pase de camara del juego apaga showOverlays (ViewPort3D.cpp) y arrastraba a las stats con el.
    if (!OverlayStatVertices && !OverlayStatFaces && !OverlayStatModgen && !OverlayStatTimes && !OverlayFps && !OverlayStatGL) return;
    SetColorID(ColorID::white);
    const int margin = gapGS * 2;
    const int lineH = LetterHeightGS + gapGS;
    int ly = (barDown ? 0 : BarHeight()) + gapGS; // debajo de la barra si esta arriba
    char buf[64];
    if (OverlayStatVertices) {
        snprintf(buf, sizeof buf, "%s: %d", T("Vertices"), statVisibleVerts);
        StatLine(buf, width, margin, ly, lineH);
    }
    if (OverlayStatFaces) {
        snprintf(buf, sizeof buf, "%s: %d", T("Faces"), statVisibleFaces);
        StatLine(buf, width, margin, ly, lineH);
        snprintf(buf, sizeof buf, "%s: %d", T("Triangles"), statVisibleTris);
        StatLine(buf, width, margin, ly, lineH);
    }
    if (OverlayStatGL){
        snprintf(buf, sizeof buf, "%s: %d", T("GL Calls"), statSceneGL);
        StatLine(buf, width, margin, ly, lineH);
        sprintf(buf, " escena: dw %d tx %d st %d", statDrawsFrame, statBindsFrame, statStatesFrame);
        StatLine(buf, width, margin, ly, lineH);
    }
    if (OverlayStatModgen){
        // DIAGNOSTICO de performance: regeneraciones de la malla de modificadores. Al ROTAR la camara NO debe subir
        // (la subdivision/screw se cachea en genValid). Si sube al rotar -> se esta recalculando de mas.
        sprintf(buf, "modgen: %ld", g_genMeshCount); StatLine(buf, width, margin, ly, lineH);
    }
    if (OverlayStatTimes){
        // PROFILER: ms por categoria del frame (para saber a que atacar). scene=modelo+skinning; 3d=overhead del
        // viewport (grilla/overlays/huesos); ui=paneles (outliner/props/timeline); log=input+anim; swap=espera vsync.
        // Formato en DECIMAS sin %f (el printf de Symbian no formatea floats; misma regla que W3dFmtF del 3D).
        long ms[6];
        { double vs[6] = { g_profShow.scene, g_profShow.viewport3d - g_profShow.scene,
                           g_profShow.render - g_profShow.viewport3d, g_profShow.logic,
                           g_profShow.swap, g_profShow.logic + g_profShow.render + g_profShow.swap };
          for (int i = 0; i < 6; i++) { double v = vs[i]; if (v < 0) v = 0; ms[i] = (long)(v * 10.0 + 0.5); } }
        sprintf(buf, "ms scn:%ld.%ld 3d:%ld.%ld",  ms[0]/10, ms[0]%10, ms[1]/10, ms[1]%10); StatLine(buf, width, margin, ly, lineH);
        sprintf(buf, "ms ui:%ld.%ld log:%ld.%ld",  ms[2]/10, ms[2]%10, ms[3]/10, ms[3]%10); StatLine(buf, width, margin, ly, lineH);
        sprintf(buf, "ms swap:%ld.%ld tot:%ld.%ld", ms[4]/10, ms[4]%10, ms[5]/10, ms[5]%10); StatLine(buf, width, margin, ly, lineH);
        // SCRIPTS lua: ms del loop + activos/total. "activos" = los que corrieron (visibles/escena activa); los
        // que estan fuera de camara NO cuentan (el "solo calcular lo cercano"). caras/draws ya salen arriba (faces:/gl:).
        { extern int g_luaActiveScripts, g_luaScriptsTotal; extern double g_luaTickMs;
          long lm = (long)(g_luaTickMs * 10.0 + 0.5); if (lm < 0) lm = 0;
          sprintf(buf, "lua:%ld.%ld ms scr:%d/%d", lm/10, lm%10, g_luaActiveScripts, g_luaScriptsTotal);
          StatLine(buf, width, margin, ly, lineH); }
    }
    if (OverlayFps){
        if (g_currentFps < 10.0f) sprintf(buf, "fps: %.1f", g_currentFps);
        else sprintf(buf, "fps: %d", (int)(g_currentFps + 0.5f));
        StatLine(buf, width, margin, ly, lineH);
        // con el trazado: las imagenes trazadas terminadas por segundo (el editor puede dibujar mas cuadros que eso)
        if (view == RenderType::Rendered && g_rt.on) {
            sprintf(buf, "rt: %.1f fps", RTImagesPerSecond()); StatLine(buf, width, margin, ly, lineH);
            const double rps = RTRaysPerSecond();
            if (rps > 0.0) { sprintf(buf, "rt: %.0f Mrayos/s", rps / 1e6); StatLine(buf, width, margin, ly, lineH); }
        }
    }
}
