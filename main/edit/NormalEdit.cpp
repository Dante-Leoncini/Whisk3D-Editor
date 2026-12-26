#include "edit/NormalEdit.h"
#include "objects/Mesh.h"
#include "objects/EditMesh.h"
#include "objects/W3dViewportGeometry.h"
#include "edit/MeshEdit.h"
#include <algorithm>
#include <set>
#include "ui/ViewPorts/ViewPort3D.h"
#include "ui/ViewPorts/TransformUI.h"
#include "WhiskUI/core/UI.h"
#include "render/RenderOptions.h"
#include "render/RayTracer.h"
#include "base/W3dInteractionState.h"
#include "Undo.h"
#include "ui/ViewPorts/PopUp/RedoMeshPanel.h"
#include <cmath>

extern bool g_redraw;
float normalEditLength = 0.45f;

namespace {
Mesh* target = NULL;
unsigned targetSerial = 0;
enum Preview { Idle, ViewportRotation, PropertyRotation };
Preview preview = Idle;
Quaternion deltaRotation;
Vector3 propertyAngles;
Matrix4 world, inverse;

// Los indices de la jaula, de las esquinas y de los vertices de render
// pueden ser distintos en un borde afilado o una costura UV.
struct Corner {
    size_t index;
    int renderVertex;
    int first, second; // una esquina puede pertenecer a dos aristas elegidas
    int face; // cara de la jaula
    Vector3 original;
};

// Indices de esquina en faces3d. Son estables al separar vertices GPU para sombrear.
std::set<size_t> picked;
// En un borde abierto el promedio y su unico lado cubren las mismas
// esquinas, pero sus manijas se dibujan y se seleccionan en sitios distintos.
std::set<int> pickedAverages;
std::vector<unsigned char> ownerSelection;
std::vector<size_t> ownerCorners;
int ownerMode = -1;
unsigned ownerVersion = 0;
Vector3 guideCenter;
int centerSamples = -1;
unsigned centerGeometry = 0;

struct Selection {
    std::vector<Corner> corners;
    unsigned version;
    int mode;
    bool Valid(const Mesh& mesh) const {
        return !corners.empty() && mesh.edit && mesh.geoVersion == version && mode == EditSelectMode;
    }
    void Read(Mesh& mesh, bool onlyPicked = true);
    Vector3 Direction(const Corner& c) const;
    void ElementDirections(const EditMesh& edit, std::vector<Vector3>& sums) const;
    Vector3 Average(const Mesh& mesh) const;
};
Selection drag;

Vector3 TransposedDirection(const Matrix4& a, const Vector3& n) {
    return Vector3(a.m[0]*n.x + a.m[1]*n.y + a.m[2]*n.z,
                   a.m[4]*n.x + a.m[5]*n.y + a.m[6]*n.z,
                   a.m[8]*n.x + a.m[9]*n.y + a.m[10]*n.z);
}

Vector3 ReadNormal(const GLbyte* n) {
    return Vector3(n[0], n[1], n[2]).Normalized();
}

void Selection::Read(Mesh& mesh, bool onlyPicked) {
    corners.clear();
    mesh.EnsureEdit();
    if (!mesh.edit || !mesh.normals) return;
    version = mesh.geoVersion;
    mode = EditSelectMode;
    const EditMesh& e = *mesh.edit;
    const bool faces = EditSelectMode == SelFace;
    const bool edges = EditSelectMode == SelEdge;
    const std::vector<unsigned char>& selected = faces ? e.faceSel : edges ? e.edgeSel : e.vertSel;
    if (ownerMode >= 0 && ownerMode != mode) NormalGuideReset();
    // Deshacer o separar un vertice GPU puede renumerar la jaula. La esquina
    // de la cara sigue siendo la misma en ambas operaciones.
    const bool checkScope = ownerMode >= 0 && (ownerVersion != version || ownerSelection != selected);
    std::vector<size_t> scope;
    size_t offset = 0, source = 0;
    for (size_t f = 0; f < e.faceSrc.size(); ++f) {
        const size_t face = e.faceSrc[f];
        if (face >= mesh.faces3d.size() || e.Hidden(SelFace, (int)f)) continue;
        if (faces && !selected[f]) continue;
        while (source < face) offset += mesh.faces3d[source++].idx.size();
        const std::vector<int>& ring = mesh.faces3d[face].idx;
        if (ring.size() != e.faces[f].size()) continue; // poligono degenerado
        for (size_t c = 0; c < ring.size(); ++c) {
            int a = faces ? (int)f : edges ? e.faceEdges[f][c] : e.faces[f][c];
            int b = edges ? e.faceEdges[f][(c + ring.size() - 1) % ring.size()] : -1;
            if (b >= 0 && !selected[b]) b = -1;
            if (!selected[a]) { a = b; b = -1; }
            if (a < 0 || ring[c] < 0 || ring[c] >= mesh.vertexSize) continue;
            if (checkScope) scope.push_back(offset + c);
            else if (onlyPicked && ownerMode >= 0 && !picked.count(offset + c)) continue;
            Corner sample = {offset + c, ring[c], a, b, (int)f, ReadNormal(mesh.normals + 3 * ring[c])};
            corners.push_back(sample);
        }
    }
    if (checkScope) {
        if (scope != ownerCorners) { NormalGuideReset(); return; }
        ownerVersion = version;
        ownerSelection = selected;
        if (onlyPicked) {
            size_t keep = 0;
            for (size_t i = 0; i < corners.size(); ++i)
                if (picked.count(corners[i].index)) corners[keep++] = corners[i];
            corners.resize(keep);
        }
    }
}

Vector3 Selection::Direction(const Corner& c) const {
    if (preview == Idle) return c.original;
    if (preview == PropertyRotation) return (deltaRotation * c.original).Normalized();
    // Las normales pasan a mundo con la inversa transpuesta, incluso con escala desigual.
    const Vector3 n = TransposedDirection(inverse, c.original);
    return TransposedDirection(world, deltaRotation * n).Normalized();
}

// Cada elemento tiene el mismo peso, independientemente de cuantas esquinas
// compartan un vertice o de cuantos lados tenga una cara.
void Selection::ElementDirections(const EditMesh& e, std::vector<Vector3>& sums) const {
    sums.assign(mode == SelFace ? e.faceSel.size() : mode == SelEdge ? e.edgeSel.size() : e.vertSel.size(), Vector3(0,0,0));
    for (size_t i = 0; i < corners.size(); ++i) {
        const Corner& c = corners[i];
        const Vector3 n = Direction(c);
        sums[c.first] += n;
        if (c.second >= 0) sums[c.second] += n;
    }
}

Vector3 Selection::Average(const Mesh& mesh) const {
    Vector3 sum(0,0,0);
    if (!Valid(mesh)) return sum;
    std::vector<Vector3> sums;
    ElementDirections(*mesh.edit, sums);
    for (size_t i = 0; i < sums.size(); ++i)
        if (sums[i].Length() > 1e-6f) sum += sums[i].Normalized();
    return sum.Length() > 1e-6f ? sum.Normalized() : Vector3(0,0,0);
}

// Rotacion minima desde el eje vertical de la malla. Una normal no define roll.
Quaternion Orientation(const Vector3& n) {
    if (n.y < -0.999999f) return Quaternion(0,1,0,0);
    return Quaternion(1.0f + n.y, n.z, 0, -n.x).Normalized();
}

GLbyte Pack(float x) {
    const float v = x * 127.0f;
    return (GLbyte)(v < 0 ? v - 0.5f : v + 0.5f);
}

// Vista previa de una rotacion. Si todas las esquinas de un vertice GPU
// giran juntas basta con otro array de normales. Si solo gira una parte,
// separar esas esquinas UNA vez y reutilizar los indices durante el gesto.
struct LiveShading {
    std::vector<GLbyte> normals;
    std::vector<GLfloat> positions, uv;
    std::vector<GLubyte> colors;
    std::vector<MeshIndex> triangles;
    std::vector<MaterialGroup> groups;
    std::vector<size_t> samples;
    bool dirty, bound, ready;
    GLbyte* normalData;
    bool generated;
    GLfloat *positionData, *uvData;
    GLubyte* colorData;
    MeshIndex* indexData;
    int vertexCount, indexCount;
    LiveShading() : dirty(true), bound(false), ready(false) {}

    bool Prepare(Mesh& m) {
        const int count = m.vertexSize;
        std::vector<int> remaining(count, 0), moved(count, -1);
        for (size_t f = 0; f < m.faces3d.size(); ++f) {
            const std::vector<int>& ring = m.faces3d[f].idx;
            for (size_t j = 0; j < ring.size(); ++j)
                if (ring[j] >= 0 && ring[j] < count) ++remaining[ring[j]];
        }
        for (size_t i = 0; i < drag.corners.size(); ++i)
            --remaining[drag.corners[i].renderVertex];

        int total = count;
        for (size_t i = 0; i < drag.corners.size(); ++i) {
            Corner& corner = drag.corners[i];
            const int v = corner.renderVertex;
            if (moved[v] < 0) {
                moved[v] = remaining[v] ? total++ : v;
                samples.push_back(i);
            }
            corner.renderVertex = moved[v];
        }
        if ((size_t)(MeshIndex)(total-1) != (size_t)(total-1)) return false;
        normals.resize(total * 3);
        std::copy(m.normals, m.normals + count*3, normals.begin());
        normalData = &normals[0];
        generated = total != count;
        if (!generated) return true;

        positions.resize(total*3);
        if (m.uv) uv.resize(total*2);
        if (m.vertexColor) colors.resize(total*4);
        for (int v = 0; v < count; ++v) {
            CopyVertex(m, v, v);
            if (moved[v] >= count) CopyVertex(m, v, moved[v]);
        }
        groups = m.materialsGroup;
        if (groups.empty()) groups.resize(1);
        std::vector<std::vector<MeshIndex> > byGroup(groups.size());
        std::vector<char> hidden;
        W3dMeshHiddenFaces(&m, hidden);
        size_t offset = 0, selected = 0;
        std::vector<int> ring;
        for (size_t f = 0; f < m.faces3d.size(); ++f) {
            const MeshFace& face = m.faces3d[f];
            ring = face.idx;
            while (selected < drag.corners.size() && drag.corners[selected].index < offset + ring.size()) {
                const Corner& c = drag.corners[selected++];
                ring[c.index - offset] = c.renderVertex;
            }
            offset += ring.size();
            if (!hidden.empty() && hidden[f]) continue;
            const size_t g = (size_t)face.mat < groups.size() ? face.mat : 0;
            W3dTriangulateFace(&positions[0], ring, byGroup[g]);
        }
        for (size_t g = 0; g < groups.size(); ++g) {
            groups[g].startDrawn = (int)triangles.size();
            groups[g].indicesDrawnCount = (int)byGroup[g].size();
            triangles.insert(triangles.end(), byGroup[g].begin(), byGroup[g].end());
        }
        if (triangles.empty()) return false;
        positionData = &positions[0];
        uvData = uv.empty() ? NULL : &uv[0];
        colorData = colors.empty() ? NULL : &colors[0];
        indexData = &triangles[0];
        vertexCount = total;
        indexCount = (int)triangles.size();
        return true;
    }

    void CopyVertex(const Mesh& m, int src, int dst) {
        std::copy(m.vertex + src*3, m.vertex + src*3+3, &positions[dst*3]);
        if (m.uv) std::copy(m.uv + src*2, m.uv + src*2+2, &uv[dst*2]);
        if (m.vertexColor) std::copy(m.vertexColor + src*4, m.vertexColor + src*4+4, &colors[dst*4]);
    }

    void Update() {
        for (size_t i = 0; i < samples.size(); ++i) {
            const Corner& c = drag.corners[samples[i]];
            const Vector3 n = drag.Direction(c);
            GLbyte* dst = &normals[c.renderVertex * 3];
            dst[0] = Pack(n.x); dst[1] = Pack(n.y); dst[2] = Pack(n.z);
        }
        dirty = false;
    }
    // Los punteros de la malla solo se prestan durante RenderObject. Los arrays
    // reales quedan intactos para guardar, cancelar y capturar el paso de undo.
    void SwapBuffers(Mesh& m) {
        bound = !bound;
        std::swap(m.genValid, generated);
        if (triangles.empty()) {
            std::swap(m.normals, normalData);
            m.chromeUVValid = m.tangentsValid = false;
            if (m.skinArmature) {
                m.lastSkinFrame = -999999;
                m.skinIncOk = false;
            }
            return;
        }
        std::swap(m.genNormals, normalData);
        std::swap(m.genVertex, positionData);
        std::swap(m.genUV, uvData);
        std::swap(m.genColor, colorData);
        std::swap(m.genFaces, indexData);
        std::swap(m.genVertexSize, vertexCount);
        std::swap(m.genFacesSize, indexCount);
        m.genMaterialsGroup.swap(groups);
        m.genChromeValid = false;
    }
};

LiveShading* shading = NULL;
bool PreviewMesh(Mesh* m, bool entering) {
    if (!entering) { shading->SwapBuffers(*m); return true; }
    if (m != target || !NormalEditActive() || !drag.Valid(*m) || !m->normals) return false;
    if (!shading) {
        shading = new LiveShading();
        shading->ready = shading->Prepare(*m);
    }
    if (!shading->ready || shading->bound) return false;
    if (shading->dirty) shading->Update();
    shading->SwapBuffers(*m);
    return true;
}

void EndPreview() {
    g_w3dMeshPreview = NULL;
    delete shading;
    shading = NULL;
    preview = Idle;
}

enum Change { Rotate, Recalculate, Invert, SetDirection };
void Apply(Mesh& mesh, const Selection& selection, Change change, const Vector3& direction = Vector3()) {
    if (!selection.Valid(mesh)) return;
    if (change == SetDirection && direction.LengthSq() < 1e-12f) return;

    // Calcular la capa nueva aparte. Hasta aceptar no se cambia la malla ni se
    // genera un paso de deshacer, incluso al girar con el gizmo.
    std::vector<GLbyte> saved, result, calculated;
    saved.swap(mesh.cornerNormal);
    mesh.SyncCornerNormal();
    result.swap(mesh.cornerNormal);
    if (change == Recalculate) {
        mesh.CornerNormalWithSharp();
        calculated.swap(mesh.cornerNormal);
    }
    saved.swap(mesh.cornerNormal);
    bool changed = false;
    for (size_t i = 0; i < selection.corners.size(); ++i) {
        const Corner& c = selection.corners[i];
        const size_t k = c.index * 3;
        Vector3 n;
        switch (change) {
            case Rotate: n = selection.Direction(c); break;
            case Invert: n = c.original * -1.0f; break;
            case SetDirection: n = direction; break;
            case Recalculate: n = ReadNormal(&calculated[k]); break;
        }
        const GLbyte packed[3] = { Pack(n.x), Pack(n.y), Pack(n.z) };
        for (int j = 0; j < 3; ++j) {
            if (result[k+j] != packed[j]) changed = true;
            result[k+j] = packed[j];
        }
    }
    if (!changed) return;
    EditSelSnap keep;
    mesh.edit->SaveSelection(keep);
    UndoCaptureMeshGeo(&mesh);
    mesh.GenerateRenderWithNormals(result);
    ownerVersion = mesh.geoVersion;
    mesh.EnsureEdit();
    if (mesh.edit) mesh.edit->RestoreSelection(keep);
    mesh.overlayLcache = -1;
    RTInvalidate();
    g_redraw = true;
}
} // namespace

bool NormalEditActive() {
    return target && InteractionMode == EditMode && g_editMesh == target &&
           ActiveObj == target && target->serial == targetSerial;
}

void NormalEditSync() {
    if (target && !NormalEditActive()) NormalEditSet(false);
}

void NormalEditSet(bool enabled) {
    target = enabled && InteractionMode == EditMode && g_editMesh && g_editMesh == ActiveObj &&
             g_editMesh->getType() == ObjectType::mesh ? (Mesh*)g_editMesh : NULL;
    NormalGuideReset();
    targetSerial = target ? target->serial : 0;
    EndPreview();
    std::vector<Corner>().swap(drag.corners);
    g_redraw = true;
}

bool NormalEditBegin() {
    if (!NormalEditActive() || preview != Idle) return false;
    target->GetWorldMatrix(world);
    if (!Matrix4::InvertAffine(world, inverse)) return false;
    drag.Read(*target);
    deltaRotation = Quaternion();
    if (!drag.Valid(*target)) return false;
    preview = ViewportRotation;
    g_w3dMeshPreview = PreviewMesh;
    return true;
}

bool NormalEditPreviewing() { return preview != Idle; }
bool NormalEditRotating() { return preview == ViewportRotation; }
void NormalEditRotate(const Quaternion& q) {
    deltaRotation = q.Normalized();
    if (shading) shading->dirty = true;
    g_redraw = true;
}

void NormalEditFinish(bool accept) {
    if (accept && preview != Idle && NormalEditActive() &&
        (deltaRotation.x != 0 || deltaRotation.y != 0 || deltaRotation.z != 0))
        Apply(*target, drag, Rotate);
    EndPreview();
    drag.corners.clear();
    g_redraw = true;
}

void NormalEditApply(NormalOperation operation) {
    if (!NormalEditActive() || preview != Idle) return;
    const void* before = UndoLast();
    Selection selection;
    selection.Read(*target);
    if (operation == NormalAverage) Apply(*target, selection, SetDirection, selection.Average(*target));
    else Apply(*target, selection, operation == NormalRecalculate ? Recalculate : Invert);
    if (UndoLast() != before) {
        const char* label = operation == NormalAverage ? "Average Normals" :
                            operation == NormalRecalculate ? "Recalculate Normals" : "Flip Normals";
        OpenMeshCommandPanel(target, label, UndoLast());
    }
}

// La misma direccion local que muestra Propiedades, tanto desde Malla como
// desde el editor de normales. En este ultimo Read respeta las esquinas elegidas.
static Mesh* ClipboardMesh() {
    if (preview != Idle || InteractionMode != EditMode || !g_editMesh || g_editMesh != ActiveObj ||
        g_editMesh->getType() != ObjectType::mesh) return NULL;
    return static_cast<Mesh*>(g_editMesh);
}

bool NormalEditCopy(Vector3& direction) {
    Mesh* mesh = ClipboardMesh();
    if (!mesh) return false;
    Selection selection;
    selection.Read(*mesh);
    const Vector3 mean = selection.Average(*mesh);
    if (mean.LengthSq() < 1e-12f) return false;
    direction = mean;
    return true;
}

void NormalEditPaste(const Vector3& direction) {
    Mesh* mesh = ClipboardMesh();
    if (!mesh) return;
    Selection selection;
    selection.Read(*mesh);
    Apply(*mesh, selection, SetDirection, direction);
}

bool NormalEditAngles(Vector3& degrees, bool* cancelled) {
    if (cancelled) *cancelled = false;
    if (!NormalEditActive()) return false;
    Selection current;
    if (preview == Idle) current.Read(*target);
    else if (!drag.Valid(*target)) return false;
    if (preview == PropertyRotation) { degrees = propertyAngles; return true; }
    const Selection& selection = preview == Idle ? current : drag;
    const Vector3 n = selection.Average(*target);
    if (n.Length() < 1e-6f) {
        if (cancelled) *cancelled = !selection.corners.empty();
        return false;
    }
    const Vector3 a = Orientation(n).ToEulerXYZ();
    degrees = Vector3(a.x, a.z, a.y); // interfaz Z arriba
    return true;
}

// Un arrastre o una tecla mantenida parte siempre de las normales originales.
// La vista usa una copia. Solo al soltar se reconstruye la malla y se crea un paso de undo.
void NormalEditSetAngles(const Vector3& degrees, bool gesture) {
    if (!NormalEditActive() || preview == ViewportRotation) return;
    static Quaternion from;
    if (preview == Idle) {
        drag.Read(*target);
        const Vector3 n = drag.Average(*target);
        if (n.Length() < 1e-6f) return;
        from = Orientation(n).Inverted();
        preview = PropertyRotation;
        g_w3dMeshPreview = PreviewMesh;
    }
    if (shading) shading->dirty = true;
    propertyAngles = degrees;
    deltaRotation = Quaternion::FromEulerXYZ(degrees.x, degrees.z, degrees.y) * from;
    g_redraw = true;
    if (!gesture) NormalEditFinish(true);
}

void NormalEditReleaseAngles() {
    if (preview == PropertyRotation) NormalEditFinish(true);
}

NormalGuideHistory::NormalGuideHistory() : mode(ownerMode), scope(ownerCorners), chosen(picked.begin(), picked.end()),
    averages(pickedAverages.begin(), pickedAverages.end()) {}

void NormalGuideHistory::Exchange(Mesh* mesh) {
    if (!NormalEditActive() || target != mesh) return;
    std::vector<size_t> previous(picked.begin(), picked.end());
    picked.clear();
    picked.insert(chosen.begin(), chosen.end());
    chosen.swap(previous);
    std::vector<int> oldAverages(pickedAverages.begin(), pickedAverages.end());
    pickedAverages.clear();
    pickedAverages.insert(averages.begin(), averages.end());
    averages.swap(oldAverages);
    scope.swap(ownerCorners);
    centerSamples = -1;
    std::swap(mode, ownerMode);
    ownerSelection.clear(); // Read revalida las esquinas tras restaurar la jaula.
    g_redraw = true;
}

void NormalGuideReset() {
    ownerMode = -1;
    centerSamples = -1;
    ownerSelection.clear();
    ownerCorners.clear();
    picked.clear();
    pickedAverages.clear();
}

void NormalGuideSelect(const NormalGuide& guide, bool extend) {
    if (!NormalEditActive() || preview != Idle) return;
    Selection all;
    all.Read(*target, false);
    if (!all.Valid(*target)) return;
    const EditMesh& e = *target->edit;
    centerSamples = -1;
    ownerCorners.clear();
    ownerSelection = all.mode == SelEdge ? e.edgeSel : all.mode == SelVertex ? e.vertSel : e.faceSel;
    ownerMode = all.mode;
    ownerVersion = target->geoVersion;
    if (!extend) { picked.clear(); pickedAverages.clear(); }
    if (guide.face < 0 && !(extend && guide.selected)) pickedAverages.insert(guide.element);
    else pickedAverages.erase(guide.element);
    for (size_t i = 0; i < all.corners.size(); ++i) {
        const Corner& c = all.corners[i];
        ownerCorners.push_back(c.index);
        if ((guide.face >= 0 && guide.face != c.face) ||
            (guide.element != c.first && guide.element != c.second)) continue;
        if (extend && guide.selected) picked.erase(c.index);
        else picked.insert(c.index);
    }
    g_redraw = true;
}

namespace {
struct GuideIndices {
    int average, side;
    GuideIndices() : average(-1), side(-1) {}
};
struct GuideSum {
    Vector3 sum;
    int element, face;
    bool allPicked;
    GuideSum(int e, int f) : element(e), face(f), allPicked(true) {}
};

// Las esquinas vienen en orden de cara. Las dos puntas de una arista
// encuentran la misma guia lateral sin buscar entre las otras caras.
void AddGuideSample(std::vector<GuideSum>& groups, int& index, int element, int face,
                    const Vector3& direction, bool pickedCorner) {
    if (index < 0 || groups[index].face != face) {
        index = (int)groups.size();
        groups.push_back(GuideSum(element, face));
    }
    groups[index].sum += direction;
    groups[index].allPicked = groups[index].allPicked && pickedCorner;
}
}

void NormalEditGuides(std::vector<NormalGuide>& guides) {
    guides.clear();
    if (!NormalEditActive()) return;
    Selection all;
    all.Read(*target, false);
    if (!all.Valid(*target)) return;

    const EditMesh& e = *target->edit;
    std::vector<GuideIndices> indices(all.mode == SelFace ? e.NumFaces() : all.mode == SelEdge ? e.NumEdges() : e.NumVerts());
    std::vector<GuideSum> groups;
    for (size_t i = 0; i < all.corners.size(); ++i) {
        const Corner& c = all.corners[i];
        const bool included = ownerMode < 0 || picked.count(c.index);
        const Vector3 n = included ? all.Direction(c) : c.original;
        const int elements[] = { c.first, c.second };
        for (int j = 0; j < 2 && elements[j] >= 0; ++j) {
            GuideIndices& index = indices[elements[j]];
            AddGuideSample(groups, index.average, elements[j], -1, n, included);
            if (all.mode != SelFace) AddGuideSample(groups, index.side, elements[j], c.face, n, included);
        }
    }

    centerSamples = 0;
    guideCenter = Vector3();
    centerGeometry = target->skinGeomVersion;
    Matrix4 w, inv;
    target->GetWorldMatrix(w);
    if (!Matrix4::InvertAffine(w, inv)) return;
    for (size_t i = 0; i < groups.size(); ++i) {
        const int element = groups[i].element, face = groups[i].face;
        const bool edge = all.mode == SelEdge;
        const float* p = all.mode == SelFace ? &e.faceCenter[3*element] : &e.pos[3*(edge ? e.lineIdx[2*element] : element)];
        Vector3 origin(p[0], p[1], p[2]);
        if (edge) {
            const float* q = &e.pos[3*e.lineIdx[2*element+1]];
            origin = (origin + Vector3(q[0], q[1], q[2])) * 0.5f;
        }
        if (face >= 0) {
            const float* center = &e.faceCenter[3*face];
            origin += (Vector3(center[0], center[1], center[2]) - origin) * 0.25f;
        }
        // La media ya representa a todos sus lados. Contarla una sola vez
        // centra el gizmo en el elemento al volver a elegir la linea violeta.
        const bool average = groups[indices[element].average].allPicked && pickedAverages.count(element);
        const bool selectedGuide = ownerMode >= 0 && groups[i].allPicked && (face < 0 ? average : !average);
        if (selectedGuide) {
            guideCenter += origin;
            ++centerSamples;
        }
        const Vector3 start = w * origin;
        const Vector3 n = TransposedDirection(inv, groups[i].sum);
        const Vector3 end = n.Length() > 1e-6f ? start + n.Normalized() * normalEditLength : start;
        NormalGuide guide = {start, end, element, face, selectedGuide};
        guides.push_back(guide);
    }
}

bool NormalEditCenter(Vector3& worldCenter) {
    if (!NormalEditActive()) return false;
    target->EnsureEdit();
    if (!target->edit) return false;
    EditMesh& e = *target->edit;
    const std::vector<unsigned char>& selected = EditSelectMode == SelEdge ? e.edgeSel :
        EditSelectMode == SelFace ? e.faceSel : e.vertSel;
    if (ownerMode >= 0 && (centerSamples < 0 || centerGeometry != target->skinGeomVersion ||
        ownerVersion != target->geoVersion || ownerMode != EditSelectMode || ownerSelection != selected)) {
        std::vector<NormalGuide> guides;
        NormalEditGuides(guides);
    }
    Vector3 local;
    if (ownerMode >= 0) {
        if (centerSamples <= 0) return false;
        local = guideCenter * (1.0f / centerSamples);
    } else if (!e.SelectionCenter(local.x, local.y, local.z)) return false;
    Matrix4 world;
    target->GetWorldMatrix(world);
    worldCenter = world * local;
    return true;
}

// Misma geometria y proyeccion para el dibujo, el toque y el mouse.
bool NormalGuideAt(Viewport3D* vp, int mx, int my, NormalGuide& hit) {
    if (!NormalEditActive() || preview != Idle || !vp || !vp->showOverlays || EditSelectMode == SelFace) return false;
    std::vector<NormalGuide> guides;
    NormalEditGuides(guides);
    const float radius = (ToolbarUsesTouch() ? 9.0f : 5.0f) * GlobalScale;
    const float markerRadius = 2.5f * GlobalScale;
    float best = radius * radius;
    bool bestMarker = false;
    bool found = false;
    for (size_t i = 0; i < guides.size(); ++i) {
        const NormalGuide& g = guides[i];
        float ax, ay, bx, by;
        if (!vp->ProjectPoint(g.start, ax, ay) || !vp->ProjectPoint(g.end, bx, by)) continue;
        const float dx = bx-ax, dy = by-ay;
        const float x = mx - vp->x - ax, y = my - vp->y - ay;
        const float length2 = dx*dx + dy*dy;
        float t = length2 > 0.001f ? (x*dx + y*dy) / length2 : 0.0f;
        // El cuadrado en el origen tambien pertenece a la guia, incluso de frente.
        t = std::max(0.0f, std::min(t, 1.0f));
        const float ex = x - t*dx, ey = y - t*dy;
        const float startDistance = x*x + y*y;
        const bool onMarker = startDistance <= markerRadius * markerRadius;
        const float distance = onMarker ? startDistance : ex*ex + ey*ey;
        if ((onMarker && !bestMarker) || (onMarker == bestMarker && distance < best)) {
            hit = g;
            best = distance;
            bestMarker = onMarker;
            found = true;
        }
    }
    return found;
}
