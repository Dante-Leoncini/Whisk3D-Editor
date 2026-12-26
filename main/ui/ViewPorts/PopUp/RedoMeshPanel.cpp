#include "w3dGraphics.h" // abstraccion de graficos (independencia de OpenGL)
#include "W3dLang.h"   // T(): los textos salen en el idioma del sistema
#include "RedoMeshPanel.h"
#include "Undo.h"
#include "WhiskUI/Propieties/PropBool.h"
#include "objects/Mesh.h"          // Mesh + Regenerar + MeshType
#include "ViewPorts/LayoutInput.h" // LayoutKey
#include "ViewPorts/ViewPort3D.h"  // Viewport3DActive (rect del viewport que crea)
#include "ViewPorts/LayoutTree.h"  // aviso de destruccion de viewports (vpCreator)
#include "WhiskUI/widgets/PopupMenu.h"          // MenuScreenW / MenuScreenH (tamano ventana)
#include "edit/MeshEdit.h"              // InsetOptions (el panel "Inset Faces")
#include "ViewPorts/Pick3D.h"           // InsetRedoApply / InsetCurrentOptions

// la malla que el panel esta editando + un espejo float de los vertices (los
// PropFloat trabajan con float*; meshVerts es int). onChange unico para todos.
static Mesh* gRedoMesh = NULL;
static float gRedoVertsF = 8.0f;   // circulo: vertices / esfera: segments
static float gRedoVerts2F = 8.0f;  // esfera: rings
static bool  gRedoInside = false;  // Recalculate Normals: tilde "Inside"
static float gRedoCutsF   = 1.0f;  // Loop Cut: Number of Cuts (espejo float)
static float gRedoFactorF = 0.0f;  // Loop Cut: Factor (-1..1)
static RedoMeshPanel* gRedoPanel = NULL;

// ============================================================================
//  EL PANEL NO PUEDE SOBREVIVIR A SU MALLA
//
//  Este panel es el caso mas crudo de la familia: no solo se guarda la malla (gRedoMesh), sino
//  que sus campos apuntan a MIEMBROS de ella (PropFloat::value = &m->meshSize, &m->meshDepth,
//  PropBool::value = &m->meshSmooth...). El arrastre escribe esos campos mediante PropFloat::Set.
//  Si la malla se borra con el panel
//  abierto, arrastrar escribe en memoria liberada; y con la direccion reciclada por la malla
//  siguiente, escribe el tamano/profundidad de OTRA malla y la regenera, en silencio.
//  El aviso de destruccion de Object (W3dUnlinkRegister, Objects.h) cierra el panel: es
//  lo unico correcto, porque los punteros de los campos se arman en el constructor y no hay
//  forma de "revalidarlos" uno por uno.
// ============================================================================
static void RedoMeshUnlink(Object* deleted){
    if (!deleted || (Object*)gRedoMesh != deleted) return;
    RedoMeshPanelClose();
}
struct RedoMeshHook { RedoMeshHook(){ W3dUnlinkRegister(RedoMeshUnlink); } };
static RedoMeshHook g_redoMeshHook;
static void RedoMeshForgetViewport(ViewportBase* vp) {
    if (gRedoPanel && gRedoPanel->OwnedBy(vp)) RedoMeshPanelClose();
}
struct RedoMeshHookVp { RedoMeshHookVp(){ ViewportForgetRegister(RedoMeshForgetViewport); } };
static RedoMeshHookVp g_redoMeshHookVp;

static void RedoOnChange(){
    if (!gRedoMesh) return;
    int v = (int)(gRedoVertsF + 0.5f);   if (v < 3) v = 3;
    int v2 = (int)(gRedoVerts2F + 0.5f); if (v2 < 2) v2 = 2;
    gRedoMesh->meshVerts = v;
    gRedoMesh->meshVerts2 = v2;
    gRedoMesh->Regenerate(); // reposiciona (tamano) o recrea (vertices) en vivo
}

// Las caras ya son coherentes. Cambiar Inside invierte ese resultado, también en superficies abiertas.
static void RedoNormalsOnChange(){
    if (!gRedoMesh) return;
    gRedoMesh->FlipNormalsEdit(false);
}

// Loop Cut: cambiar cortes o factor -> re-corta desde el snapshot (en el modulo de loop cut)
static bool  gRedoLCCorrectUV = true;   // Correct UVs (por defecto SI)
static float gRedoLCEdgeF = 1.0f;       // arista de entrada elegida, 1..N (N = aristas del primer quad)
static void RedoLoopCutOnChange(){
    int cuts = (int)(gRedoCutsF + 0.5f); if (cuts < 1) cuts = 1;
    LoopCutRedoApply(cuts, gRedoFactorF, gRedoLCCorrectUV, (int)(gRedoLCEdgeF + 0.5f) - 1);
}

// BEVEL: las opciones de "elegir uno" van como numeros (PropFloat con nombres): estos los reflejan y vuelven
static float gBvF[10];   // 0 afecta, 1 tipo de ancho, 2 segmentos, 3 material, 4 inglete afuera, 5 adentro, 6 interseccion,
                         // 7 fuerza de cara, 8 tipo de perfil
static void BevelPanelOnChange() {
    BevelOptions& o = BevelCurrentOptions();
    o.affects = (int)(gBvF[0] + 0.5f); o.widthType = (int)(gBvF[1] + 0.5f);
    o.segments = (int)(gBvF[2] + 0.5f); if (o.segments < 1) o.segments = 1;
    o.material = (int)floorf(gBvF[3] + 0.5f);
    o.miterOutside = (int)(gBvF[4] + 0.5f); o.miterInside = (int)(gBvF[5] + 0.5f);
    o.intersection = (int)(gBvF[6] + 0.5f); o.forceFace = (int)(gBvF[7] + 0.5f); o.profileType = (int)(gBvF[8] + 0.5f);
    BevelRedoApply();
}

RedoMeshPanel::RedoMeshPanel(Mesh* m, Mode mode, const void* historyStep, const char* label)
    : ViewportOperationPanel(viewPortActive && viewPortActive->ViewportKind() == 1 ? viewPortActive : Viewport3DActive, mode == TrianglesToQuads ? 280 : 200), history(historyStep) {
    gRedoMesh = m;
    if (label) group = new GroupPropertie(T(label));
    else Build(m, mode);
    AddActions();
    group->arrow = true;
    group->open = false;
    ResizeGroup();
    Relocate();
}

void RedoMeshPanel::Build(Mesh* m, Mode mode) {
    if (mode == TrianglesToQuads) {
        TrianglesToQuadsOptions& o = LayoutTrianglesToQuadsOptions();
        group = new GroupPropertie(T("Triangles to Quads"));
        group->valueWidth = 0.32f;
        struct Number { const char* label; float* value; bool angle; };
        const Number numbers[] = {
            { "Max Face Angle", &o.faceAngle, true },
            { "Max Shape Angle", &o.shapeAngle, true },
            { "Topology Influence", &o.topologyInfluence, false }
        };
        for (size_t i = 0; i < sizeof(numbers)/sizeof(numbers[0]); i++) {
            const Number& n = numbers[i];
            PropFloat* p = new PropFloat(T(n.label), n.angle ? "\xC2\xB0" : "");
            p->value = n.value;
            p->fineStep = n.angle ? 1.0f : 0.01f;
            p->thickStep = n.angle ? 5.0f : 0.1f;
            p->dragStep = n.angle ? 0.25f : 0.005f;
            p->SetRange(0.0f, n.angle ? 180.0f : 2.0f);
            p->centered = true;
            p->onChange = LayoutTrianglesToQuadsAdjust;
            group->properties.push_back(p);
        }
        struct Check { const char* label; bool* value; };
        const Check checks[] = {
            { "Compare UVs", &o.compareUVs },
            { "Compare Color Attributes", &o.compareColors },
            { "Compare Seam", &o.compareSeam },
            { "Compare Sharp", &o.compareSharp },
            { "Compare Materials", &o.compareMaterials },
            { "Deselect Joined", &o.deselectJoined }
        };
        for (size_t i = 0; i < sizeof(checks)/sizeof(checks[0]); i++) {
            PropBool* p = new PropBool(T(checks[i].label));
            p->value = checks[i].value;
            p->onChange = LayoutTrianglesToQuadsAdjust;
            group->properties.push_back(p);
        }
        return;
    }

    if (mode == VertexSlide) { // VERTEX SLIDE (G G / Shift+V),: cada cambio rehace el deslizar desde como estaba
        VertexSlideOptions& o = VertexSlideCurrentOptions();
        group = new GroupPropertie(T("Vertex Slide"));
        group->valueWidth = 0.5f;
        PropFloat* fac = new PropFloat(T("Factor"));
        fac->value = &o.factor; fac->fineStep = 0.05f; fac->thickStep = 0.1f; fac->dragStep = 0.005f;
        fac->SetRange(-1.0f, 2.0f); fac->onChange = VertexSlideRedoApply; fac->centered = true;
        group->properties.push_back(fac);
        struct Check { const char* name; bool* value; };
        const Check checks[4] = { { "Even", &o.even }, { "Flipped", &o.flipped }, { "Clamp", &o.clamp }, { "Correct UVs", &o.correctUV } };
        for (int i = 0; i < 4; i++) {
            PropBool* b = new PropBool(T(checks[i].name)); b->value = checks[i].value; b->onChange = VertexSlideRedoApply;
            group->properties.push_back(b);
        }
        return;
    }

    if (mode == Bevel) { // Bevel: Cada cambio re-bisela desde la malla de antes
        BevelOptions& o = BevelCurrentOptions();
        gBvF[0] = (float)o.affects; gBvF[1] = (float)o.widthType; gBvF[2] = (float)o.segments; gBvF[3] = (float)o.material;
        gBvF[4] = (float)o.miterOutside; gBvF[5] = (float)o.miterInside; gBvF[6] = (float)o.intersection;
        gBvF[7] = (float)o.forceFace; gBvF[8] = (float)o.profileType;
        group = new GroupPropertie(T("Bevel"));
        group->valueWidth = 0.5f;
        struct List { static PropFloat* New(const char* name, float* v, const char* const* ops, int n) {
            PropFloat* p = new PropFloat(T(name)); p->value = v; p->integer = true; p->arrows = true; p->centered = true;
            p->options = ops; p->nOptions = n; p->fineStep = 1.0f; p->thickStep = 1.0f; p->dragStep = 0.05f;
            p->SetRange(0.0f, (float)(n - 1)); p->onChange = BevelPanelOnChange; return p; } };
        static const char* const kAffects[2] = { "Vertices", "Edges" };
        static const char* const kType[5] = { "Offset", "Width", "Depth", "Percent", "Absolute" };
        static const char* const kInter[2] = { "Grid Fill", "Cutoff" };
        static const char* const kForce[4] = { "None", "New", "Affected", "All" };
        group->properties.push_back(List::New("Affect", &gBvF[0], kAffects, 2));
        group->properties.push_back(List::New("Width Type", &gBvF[1], kType, 5));
        PropFloat* width = new PropFloat(T("Width"));
        width->value = &o.width; width->fineStep = 0.01f; width->thickStep = 0.1f; width->dragStep = 0.005f;
        width->SetRange(0.0f, 100000.0f); width->onChange = BevelRedoApply; width->centered = true;
        group->properties.push_back(width);
        PropFloat* segs = new PropFloat(T("Segments"));
        segs->value = &gBvF[2]; segs->integer = true; segs->arrows = true; segs->centered = true;
        segs->fineStep = 1.0f; segs->thickStep = 1.0f; segs->dragStep = 0.1f; segs->SetRange(1.0f, 100.0f); segs->onChange = BevelPanelOnChange;
        group->properties.push_back(segs);
        PropFloat* profile = new PropFloat(T("Profile Shape"));
        profile->value = &o.profile; profile->fineStep = 0.01f; profile->thickStep = 0.1f; profile->dragStep = 0.005f;
        profile->SetRange(0.0f, 1.0f); profile->onChange = BevelRedoApply; profile->centered = true;
        group->properties.push_back(profile);
        PropFloat* mat = new PropFloat(T("Material Index"));
        mat->value = &gBvF[3]; mat->integer = false; mat->centered = true;
        mat->fineStep = 1.0f; mat->thickStep = 1.0f; mat->dragStep = 0.1f; mat->SetRange(-1.0f, 1000.0f); mat->onChange = BevelPanelOnChange;
        group->properties.push_back(mat);
        struct Check { const char* name; bool* value; };
        const Check checks[5] = { { "Harden Normals", &o.harden }, { "Clamp Overlap", &o.limitOverlap },
                                  { "Loop Slide", &o.slide }, { "Mark Seams", &o.markSeams }, { "Mark Sharp", &o.markSharp } };
        for (int i = 0; i < 5; i++) {
            PropBool* b = new PropBool(T(checks[i].name)); b->value = checks[i].value; b->onChange = BevelRedoApply;
            group->properties.push_back(b);
        }
        group->properties.push_back(List::New("Intersection Type", &gBvF[6], kInter, 2));
        group->properties.push_back(List::New("Face Strength", &gBvF[7], kForce, 4));
        return;
    }

    if (mode == Inset) { // Inset Faces: Cada cambio re-inseta desde la malla de antes
        InsetOptions& o = InsetCurrentOptions();
        group = new GroupPropertie(T("Inset Faces"));
        group->valueWidth = 0.5f;
        struct Check { const char* name; bool* value; };
        const Check up[4] = { { "Boundary", &o.border }, { "Offset Even", &o.even },
                                  { "Offset Relative", &o.relative }, { "Edge Rail", &o.rail } };
        for (int i = 0; i < 4; i++) {
            PropBool* b = new PropBool(T(up[i].name)); b->value = up[i].value; b->onChange = InsetRedoApply;
            group->properties.push_back(b);
        }
        PropFloat* thickness = new PropFloat(T("Thickness"));
        thickness->value = &o.thickness; thickness->fineStep = 0.01f; thickness->thickStep = 0.1f; thickness->dragStep = 0.005f;
        thickness->SetRange(0.0f, 1000.0f); thickness->onChange = InsetRedoApply; thickness->centered = true;
        group->properties.push_back(thickness);
        PropFloat* prof = new PropFloat(T("Depth"));
        prof->value = &o.depth; prof->fineStep = 0.01f; prof->thickStep = 0.1f; prof->dragStep = 0.005f;
        prof->SetRange(-1000.0f, 1000.0f); prof->onChange = InsetRedoApply; prof->centered = true;
        group->properties.push_back(prof);
        const Check down[4] = { { "Outset", &o.outside }, { "Select Outer", &o.selOutside },
                                 { "Individual", &o.individual }, { "Interpolate", &o.interpolate } };
        for (int i = 0; i < 4; i++) {
            PropBool* b = new PropBool(T(down[i].name)); b->value = down[i].value; b->onChange = InsetRedoApply;
            group->properties.push_back(b);
        }
        return;
    }

    if (mode == Normals) { // Recalculate Normals: una tarjeta con la tilde "Inside"
        group = new GroupPropertie(T("Recalculate Normals"));
        group->valueWidth = 0.5f;
        gRedoInside = false;
        PropBool* inside = new PropBool(T("Inside"));
        inside->value = &gRedoInside; inside->onChange = RedoNormalsOnChange;
        group->properties.push_back(inside);
        return;
    }

    if (mode == LoopCut) { // Loop Cut and Slide: Number of Cuts + Factor
        group = new GroupPropertie(T("Loop Cut and Slide"));
        group->valueWidth = 0.5f;
        gRedoCutsF   = (float)LoopCutGetCuts();
        gRedoFactorF = LoopCutGetFactor();
        PropFloat* cuts = new PropFloat(T("Number of Cuts"));
        cuts->value = &gRedoCutsF;
        cuts->fineStep = 1.0f; cuts->thickStep = 1.0f; cuts->dragStep = 0.1f;
        cuts->SetRange(1.0f, 32.0f); cuts->onChange = RedoLoopCutOnChange;
        cuts->integer = true; cuts->centered = true; cuts->arrows = true;
        group->properties.push_back(cuts);
        PropFloat* fac = new PropFloat(T("Factor"));
        fac->value = &gRedoFactorF;
        fac->fineStep = 0.05f; fac->thickStep = 0.05f; fac->dragStep = 0.01f;
        fac->SetRange(-1.0f, 1.0f); fac->onChange = RedoLoopCutOnChange;
        fac->centered = true;
        group->properties.push_back(fac);
        // Correct UVs: los corners nuevos interpolan uv/color a lo largo de la arista (tildado por defecto)
        gRedoLCCorrectUV = LoopCutGetCorrectUV();
        PropBool* cuv = new PropBool(T("Correct UVs"));
        cuv->value = &gRedoLCCorrectUV; cuv->onChange = RedoLoopCutOnChange;
        group->properties.push_back(cuv);
        // Edge: por cual de las aristas del primer quad entra el corte (cambia la direccion del loop)
        if (LoopCutGetCandN() > 1) {
            gRedoLCEdgeF = (float)(LoopCutGetCandSel() + 1);
            PropFloat* edge = new PropFloat(T("Edge"));
            edge->value = &gRedoLCEdgeF;
            edge->fineStep = 1.0f; edge->thickStep = 1.0f; edge->dragStep = 0.1f;
            edge->SetRange(1.0f, (float)LoopCutGetCandN()); edge->onChange = RedoLoopCutOnChange;
            edge->integer = true; edge->centered = true; edge->arrows = true;
            group->properties.push_back(edge);
        }
        return;
    }

    gRedoVertsF = (float)m->meshVerts;
    gRedoVerts2F = (float)m->meshVerts2;

    const char* title = (m->meshType == (int)MeshType::cube)     ? "Add Cube"
                       : (m->meshType == (int)MeshType::plane)    ? "Add Plane"
                       : (m->meshType == (int)MeshType::UVsphere) ? "Add UV Sphere"
                       : (m->meshType == (int)MeshType::cone)     ? "Add Cone"
                       : (m->meshType == (int)MeshType::cylinder) ? "Add Cylinder"
                                                                  : "Add Circle";
    group = new GroupPropertie(T(title));
    group->valueWidth = 0.5f;

    if (m->meshType == (int)MeshType::circle){
        PropFloat* radius = new PropFloat(T("Radius"));
        radius->value = &m->meshSize;
        radius->fineStep = 0.05f; radius->thickStep = 0.05f; // flechas: +-0.05 (fino)
        radius->dragStep = 0.02f;
        radius->SetRange(0.01f, 1000.0f); radius->onChange = RedoOnChange;
        radius->centered = true; // valor centrado (float: misma logica, se ve bien)
        group->properties.push_back(radius);

        PropFloat* verts = new PropFloat(T("Vertices"));
        verts->value = &gRedoVertsF;
        verts->fineStep = 1.0f; verts->thickStep = 1.0f; // flechas/teclas: +-1
        verts->dragStep = 0.1f; // LENTO: ~10px por vertice (que no explote)
        verts->SetRange(3.0f, 256.0f); verts->onChange = RedoOnChange;
        verts->integer = true; verts->centered = true; verts->arrows = true;
        group->properties.push_back(verts);
    } else if (m->meshType == (int)MeshType::UVsphere){
        PropFloat* segs = new PropFloat(T("Segments"));
        segs->value = &gRedoVertsF; // segments (longitud)
        segs->fineStep = 1.0f; segs->thickStep = 1.0f;
        segs->dragStep = 0.1f; // LENTO (que no explote)
        segs->SetRange(3.0f, 64.0f); segs->onChange = RedoOnChange; // 64 max (flat no pasa el limite de indices)
        segs->integer = true; segs->centered = true; segs->arrows = true;
        group->properties.push_back(segs);

        PropFloat* rings = new PropFloat(T("Rings"));
        rings->value = &gRedoVerts2F; // rings (latitud)
        rings->fineStep = 1.0f; rings->thickStep = 1.0f;
        rings->dragStep = 0.1f;
        rings->SetRange(2.0f, 64.0f); rings->onChange = RedoOnChange;
        rings->integer = true; rings->centered = true; rings->arrows = true;
        group->properties.push_back(rings);

        PropFloat* radius = new PropFloat(T("Radius"));
        radius->value = &m->meshSize;
        radius->fineStep = 0.05f; radius->thickStep = 0.05f;
        radius->dragStep = 0.02f;
        radius->SetRange(0.01f, 1000.0f); radius->onChange = RedoOnChange;
        radius->centered = true;
        group->properties.push_back(radius);

        PropBool* smooth = new PropBool(T("Shade Smooth"));
        smooth->value = &m->meshSmooth; smooth->onChange = RedoOnChange;
        group->properties.push_back(smooth);
    } else if (m->meshType == (int)MeshType::cone){
        PropFloat* r1 = new PropFloat(T("Radius 1")); // base
        r1->value = &m->meshSize;
        r1->fineStep = 0.05f; r1->thickStep = 0.05f; r1->dragStep = 0.02f;
        r1->SetRange(0.0f, 1000.0f); r1->onChange = RedoOnChange;
        r1->centered = true;
        group->properties.push_back(r1);

        PropFloat* r2 = new PropFloat(T("Radius 2")); // punta (0 = puntiagudo)
        r2->value = &m->meshSize2;
        r2->fineStep = 0.05f; r2->thickStep = 0.05f; r2->dragStep = 0.02f;
        r2->SetRange(0.0f, 1000.0f); r2->onChange = RedoOnChange;
        r2->centered = true;
        group->properties.push_back(r2);

        PropFloat* depth = new PropFloat(T("Depth")); // altura
        depth->value = &m->meshDepth;
        depth->fineStep = 0.05f; depth->thickStep = 0.05f; depth->dragStep = 0.02f;
        depth->SetRange(0.01f, 1000.0f); depth->onChange = RedoOnChange;
        depth->centered = true;
        group->properties.push_back(depth);

        PropFloat* verts = new PropFloat(T("Vertices"));
        verts->value = &gRedoVertsF;
        verts->fineStep = 1.0f; verts->thickStep = 1.0f; verts->dragStep = 0.1f;
        verts->SetRange(3.0f, 256.0f); verts->onChange = RedoOnChange;
        verts->integer = true; verts->centered = true; verts->arrows = true;
        group->properties.push_back(verts);

        PropBool* smooth = new PropBool(T("Shade Smooth"));
        smooth->value = &m->meshSmooth;
        smooth->onChange = RedoOnChange; // regenera con/sin normales compartidas
        group->properties.push_back(smooth);
    } else if (m->meshType == (int)MeshType::cylinder){
        PropFloat* radius = new PropFloat(T("Radius")); // un solo radio
        radius->value = &m->meshSize;
        radius->fineStep = 0.05f; radius->thickStep = 0.05f; radius->dragStep = 0.02f;
        radius->SetRange(0.01f, 1000.0f); radius->onChange = RedoOnChange;
        radius->centered = true;
        group->properties.push_back(radius);

        PropFloat* depth = new PropFloat(T("Depth"));
        depth->value = &m->meshDepth;
        depth->fineStep = 0.05f; depth->thickStep = 0.05f; depth->dragStep = 0.02f;
        depth->SetRange(0.01f, 1000.0f); depth->onChange = RedoOnChange;
        depth->centered = true;
        group->properties.push_back(depth);

        PropFloat* verts = new PropFloat(T("Vertices"));
        verts->value = &gRedoVertsF;
        verts->fineStep = 1.0f; verts->thickStep = 1.0f; verts->dragStep = 0.1f;
        verts->SetRange(3.0f, 256.0f); verts->onChange = RedoOnChange;
        verts->integer = true; verts->centered = true; verts->arrows = true;
        group->properties.push_back(verts);

        PropBool* smooth = new PropBool(T("Shade Smooth"));
        smooth->value = &m->meshSmooth; smooth->onChange = RedoOnChange;
        group->properties.push_back(smooth);
    } else if (m->meshType == (int)MeshType::cube){
        PropFloat* size = new PropFloat(T("Size"));
        size->value = &m->meshSize;
        size->fineStep = 0.05f; size->thickStep = 0.05f; size->dragStep = 0.02f;
        size->SetRange(0.01f, 1000.0f); size->onChange = RedoOnChange;
        size->centered = true;
        group->properties.push_back(size);

        PropBool* smooth = new PropBool(T("Shade Smooth"));
        smooth->value = &m->meshSmooth; smooth->onChange = RedoOnChange;
        group->properties.push_back(smooth);
    } else {
        PropFloat* size = new PropFloat(T("Size"));
        size->value = &m->meshSize;
        size->fineStep = 0.05f; size->thickStep = 0.05f; // flechas: +-0.05 (fino)
        size->dragStep = 0.02f;
        size->SetRange(0.01f, 1000.0f); size->onChange = RedoOnChange;
        size->centered = true;
        group->properties.push_back(size);
    }

}

void RedoMeshPanel::CancelOperation() {
    const bool revert = history && UndoLast() == history;
    Close();
    if (revert) UndoUndo();
}

void RedoMeshPanelClose(){
    if (!gRedoPanel) return;
    if (PopUpActive == gRedoPanel) gRedoPanel->Close();
    delete gRedoPanel; gRedoPanel = NULL;
    gRedoMesh = NULL;
}
bool RedoMeshPanelActive(){ return gRedoPanel && PopUpActive == gRedoPanel; }

static void OpenPanel(Mesh* mesh, RedoMeshPanel::Mode mode, const char* label, const void* step) {
    if (!mesh) return;
    RedoMeshPanelClose();
    gRedoPanel = new RedoMeshPanel(mesh, mode, step, label);
    PopUpActive = gRedoPanel;
    g_redraw = true;
}

void OpenMeshOperationPanel(Mesh* mesh, RedoMeshPanel::Mode mode, const void* step) {
    OpenPanel(mesh, mode, NULL, step);
}

void OpenMeshCommandPanel(Mesh* mesh, const char* label, const void* step) {
    if (step) OpenPanel(mesh, RedoMeshPanel::Command, label, step);
}

void RedoMeshQuadsHistory(const void* step) {
    if (gRedoPanel && PopUpActive == gRedoPanel) gRedoPanel->SetHistoryStep(step);
}
