#ifndef REDOMESHPANEL_H
#define REDOMESHPANEL_H

#include "ViewportOperationPanel.h"
#include "WhiskUI/Propieties/GroupPropertie.h"
#include "WhiskUI/Propieties/PropFloat.h"

class Mesh;
class Viewport3D;

// Ventanita flotante "Add ..." que aparece al
// crear una primitiva (cube/plane/circle). REUSA las tarjetas de Propiedades:
// un GroupPropertie con campos PropFloat (Size / Radius+Vertices). Editar un
// campo regenera la malla en vivo (Mesh::Regenerar). Se cierra al hacer otra
// cosa (click afuera).
class RedoMeshPanel : public ViewportOperationPanel {
public:
    enum Mode { Primitive, Normals, LoopCut, Inset, Bevel, VertexSlide, TrianglesToQuads, Command };
    RedoMeshPanel(Mesh* m, Mode mode, const void* historyStep, const char* label = NULL);
    void CancelOperation() W3D_OVERRIDE;
    void SetHistoryStep(const void* step) { history = step; }
private:
    const void* history;
    void Build(Mesh* mesh, Mode mode);
};
void OpenMeshOperationPanel(Mesh* mesh, RedoMeshPanel::Mode mode, const void* historyStep);
void OpenMeshCommandPanel(Mesh* mesh, const char* label, const void* historyStep);
void RedoMeshQuadsHistory(const void* step);

// el panel (o su malla) sigue vivo? Lo usa el test 'uipunteros': si borran la malla que edita,
// el panel tiene que cerrarse, porque sus campos apuntan a MIEMBROS de ella y los ESCRIBEN.
bool RedoMeshPanelActive();
void RedoMeshPanelClose();   // undo/redo lo cierran (su snapshot quedo viejo)

#endif
