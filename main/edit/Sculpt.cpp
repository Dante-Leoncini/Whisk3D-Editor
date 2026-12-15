#include "edit/Sculpt.h"

#include "ViewPorts/ViewPort3D.h"
#include "Undo.h"
#include "W3dLang.h"
#include "W3dNotice.h"
#include "edit/MeshEdit.h"
#include "edit/ModeMemory.h"
#include "edit/WeightPaint.h"
#include "objects/EditMesh.h"
#include "objects/Mesh.h"
#include "objects/MeshResource.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>

void W3dBuildSculptNormalGroups(Mesh& mesh, std::vector<int>& groups);
bool W3dUpdateSculptNormals(Mesh& mesh, const std::vector<int>& groups,
                            std::vector<Vector3>& sums, std::vector<int>& written);
extern bool g_meshesEdited;

bool& SculptDyntopo() { static bool enabled = false; return enabled; }
float& SculptDetailPixels() { static float pixels = 24.0f; return pixels; }
bool& SculptSubtract() { static bool subtract = false; return subtract; }
SculptRefine& SculptRefinement() { static SculptRefine method = SculptSplitCollapse; return method; }

static SculptBrush activeBrush = SculptDraw;
SculptBrush SculptCurrentBrush() { return activeBrush; }
const char* SculptBrushName(SculptBrush brush) {
    static const char* names[] = {"Drawing", "Smooth", "Inflate", "Flatten", "Fill Cavity", "Grab",
                                  "Clay", "Draw Sharp"};
    return names[brush];
}
void SculptSelectBrush(SculptBrush brush) {
    if (brush < SculptDraw || brush >= SculptBrushCount) return;
    activeBrush = brush;
    g_redraw = true;
}

namespace {

struct GrabVertex {
    int index;
    Vector3 original;
    float weight;
};

typedef std::pair<int, int> EdgeKey;
EdgeKey Edge(int a, int b) {
    return a < b ? EdgeKey(a, b) : EdgeKey(b, a);
}

int Rep(const Mesh& mesh, int v) {
    return mesh.posRep.size() == (size_t)mesh.vertexSize ? mesh.posRep[v] : v;
}

Vector3 Point(const Mesh& mesh, int v) {
    const GLfloat* p = mesh.vertex + (size_t)v * 3;
    return Vector3(p[0], p[1], p[2]);
}

struct ScreenPoint {
    Vector3 world;
    float x, y, z, w;
    bool visible;
};

struct Triangle {
    int face, v[3], corner[3];
    Vector3 normal;
    float area;
    float left, right, top, bottom;
};

float DistSq(float x, float y) { return x * x + y * y; }

struct FaceCorner {
    int face, corner;
};

// Packed one-rings by welded vertex. Render vertices on UV/normal seams share
// a row, so the brush can find all incident faces without scanning the mesh.
struct SculptTopology {
    std::vector<int> offsets, editIndex, renderOffsets, renderVertices;
    std::vector<FaceCorner> corners;

    void Build(const Mesh& mesh);
    void Clear() { offsets.clear(); editIndex.clear(); corners.clear(); renderOffsets.clear(); renderVertices.clear(); }
    void IncidentTriangles(int vertex, const std::vector<int>& faceStart, std::vector<int>& out) const;
};

void SculptTopology::Build(const Mesh& mesh) {
    offsets.assign(mesh.vertexSize + 1, 0);
    for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
        const std::vector<int>& ring = mesh.faces3d[f].idx;
        for (size_t k = 0; k < ring.size(); ++k) ++offsets[Rep(mesh, ring[k]) + 1];
    }
    for (size_t v = 1; v < offsets.size(); ++v) offsets[v] += offsets[v - 1];
    corners.resize(offsets.back());
    std::vector<int> next(offsets);
    int corner = 0;
    for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
        const std::vector<int>& ring = mesh.faces3d[f].idx;
        for (size_t k = 0; k < ring.size(); ++k, ++corner) {
            const FaceCorner incidence = {(int)f, corner};
            corners[next[Rep(mesh, ring[k])]++] = incidence;
        }
    }
    renderOffsets.assign(mesh.vertexSize + 1, 0);
    renderVertices.resize(mesh.vertexSize);
    for (int v = 0; v < mesh.vertexSize; ++v) ++renderOffsets[Rep(mesh, v) + 1];
    for (size_t v = 1; v < renderOffsets.size(); ++v) renderOffsets[v] += renderOffsets[v - 1];
    next = renderOffsets;
    for (int v = 0; v < mesh.vertexSize; ++v) renderVertices[next[Rep(mesh, v)]++] = v;

    editIndex.assign(mesh.vertexSize, -1);
    if (mesh.edit) {
        for (size_t n = 0; n < mesh.edit->editVerts.size(); ++n)
            editIndex[mesh.edit->editVerts[n]] = (int)n;
    }
}

void SculptTopology::IncidentTriangles(int vertex, const std::vector<int>& faceStart, std::vector<int>& out) const {
    int previous = -1;
    for (int i = offsets[vertex]; i < offsets[vertex + 1]; ++i) {
        const int f = corners[i].face;
        if (f == previous) continue;
        previous = f;
        for (int j = faceStart[f]; j < faceStart[f + 1]; ++j) out.push_back(j);
    }
}

struct SculptSurface {
    enum { CellSize = 64, WideThreshold = 16 };
    struct Cells { int left, right, top, bottom; };

    std::vector<ScreenPoint> points;
    std::vector<Triangle> triangles;
    std::vector<int> faceStart;
    std::vector<std::vector<int> > cells;
    std::vector<int> wideTriangles;
    Matrix4 world, inverse;
    Viewport3D::Lens lens;
    int width, height, columns, rows;
    float pixelScale, orientation;
    bool ortho;
    mutable SculptTopology topology;

    SculptSurface() : width(0), height(0), columns(0), rows(0), pixelScale(0), orientation(1), ortho(false) {}
    void Invalidate() {
        points.clear();
        triangles.clear();
        faceStart.clear();
        topology.Clear();
    }
    const SculptTopology& Topology(const Mesh& mesh) const {
        if (topology.offsets.empty()) topology.Build(mesh);
        return topology;
    }
    void Project(Mesh& mesh, Viewport3D& view);
    void BuildTriangles(const Mesh& mesh);
    void ProjectVertex(const Mesh& mesh, int v);
    void UpdateTriangle(Triangle& t);
    void MoveTriangles(const Mesh& mesh, const std::vector<int>& affected);
    void RemapRenderVertices(const Mesh& mesh);
    void Candidates(float x, float y, float radius, std::vector<int>& out) const;

    Cells Bounds(float left, float right, float top, float bottom) const;
    void IndexTriangle(int index, bool insert);
};

struct Stroke {
    Mesh* mesh;
    Viewport3D* view;
    unsigned serial;
    bool changed, hasPoint, positionsDirty, normalsDirty;
    float x, y, refineTravel, dabTravel;
    SculptBrush brush;
    int grabbed;
    unsigned geoVersion;
    Vector3 grabRight, grabDown;
    std::vector<GrabVertex> grab;
    std::vector<int> normalGroups, normalWritten;
    std::vector<Vector3> normalSums;
    SculptSurface surface, live;
    Stroke() : mesh(NULL), view(NULL), serial(0), changed(false), hasPoint(false), positionsDirty(false),
               normalsDirty(false), x(0), y(0), refineTravel(0), dabTravel(0),
               brush(SculptDraw), grabbed(-1), geoVersion(0) {}
} stroke;

// Keep one projected surface for hover, independent of the surface frozen during a stroke.
struct SculptHover {
    SculptSurface surface;
    unsigned meshSerial, geometry, renderGeometry;

    SculptHover() : meshSerial(0), geometry(0), renderGeometry(0) {}

    const SculptSurface& Project(Mesh& mesh, Viewport3D& view) {
        if (meshSerial != mesh.serial || geometry != mesh.geoVersion ||
            renderGeometry != mesh.skinGeomVersion) {
            surface.Invalidate();
            meshSerial = mesh.serial;
            geometry = mesh.geoVersion;
            renderGeometry = mesh.skinGeomVersion;
        }
        surface.Project(mesh, view);
        return surface;
    }
};
SculptHover* hover = NULL;

void ReleaseSculptHover() {
    delete hover;
    hover = NULL;
}
W3D_MODE_MEMORY(W3D_MODE_BIT(SculptMode), ReleaseSculptHover);

void Capture(Mesh* mesh) {
    if (stroke.changed) return;
    UndoCaptureMeshGeo(mesh);
    stroke.changed = true;
}

struct Patch {
    enum { GridSize = 8 };
    const SculptSurface& surface;
    const std::vector<ScreenPoint>& points;
    const std::vector<Triangle>& triangles;
    const std::vector<int>& faceStart;
    const Matrix4& inverse;
    std::vector<int> nearTriangles;
    std::vector<std::vector<int> > depthGrid;
    float gridX, gridY, gridScale;
    Vector3 normal, center;
    float depth, pixelSize;
    int centerTriangle;
    float centerWeights[3];
    bool hit;

    Patch(const SculptSurface& source, float x, float y, float radius, bool sampleNeighbors = true);
    float FrontDepth(float x, float y, int* triangle = NULL, float* weights = NULL) const;
    bool IsVisible(int v, float tolerance) const;
    void BuildDepthGrid(float x, float y, float radius);
};

float Patch::FrontDepth(float x, float y, int* triangle, float* weights) const {
    float closest = 1e30f;
    const std::vector<int>* candidates = &nearTriangles;
    if (!depthGrid.empty()) {
        const float col = (x - gridX) * gridScale, row = (y - gridY) * gridScale;
        if (col >= 0.0f && col < GridSize && row >= 0.0f && row < GridSize)
            candidates = &depthGrid[(int)row * GridSize + (int)col];
    }
    for (size_t i = 0; i < candidates->size(); ++i) {
        const int index = (*candidates)[i];
        const Triangle& t = triangles[index];
        const ScreenPoint& a = points[t.v[0]];
        const ScreenPoint& b = points[t.v[1]];
        const ScreenPoint& c = points[t.v[2]];
        const float ux = b.x - a.x, uy = b.y - a.y;
        const float vx = c.x - a.x, vy = c.y - a.y;
        const float det = ux * vy - uy * vx;
        if (fabsf(det) < 1e-6f) continue;
        const float s = ((x - a.x) * vy - (y - a.y) * vx) / det;
        const float r = (ux * (y - a.y) - uy * (x - a.x)) / det;
        const float q = 1.0f - s - r;
        if (s < -1e-4f || r < -1e-4f || q < -1e-4f) continue;
        const float u = q / a.w, v = s / b.w, w = r / c.w;
        const float sum = u + v + w;
        const float z = (u * a.z + v * b.z + w * c.z) / sum;
        if (z >= closest) continue;
        closest = z;
        if (triangle) *triangle = index;
        if (weights) {
            weights[0] = u / sum;
            weights[1] = v / sum;
            weights[2] = w / sum;
        }
    }
    return closest;
}

void Patch::BuildDepthGrid(float x, float y, float radius) {
    if (nearTriangles.size() <= 48) return;
    depthGrid.resize(GridSize * GridSize);
    gridX = x - radius;
    gridY = y - radius;
    gridScale = GridSize / (2.0f * radius);
    for (size_t i = 0; i < nearTriangles.size(); ++i) {
        const Triangle& t = triangles[nearTriangles[i]];
        // Cover the depth test's barycentric tolerance along triangle edges.
        const float padX = (t.right - t.left) * 0.0002f, padY = (t.bottom - t.top) * 0.0002f;
        const int left = (int)(std::max)(0.0f, (t.left - padX - gridX) * gridScale);
        const int right = (int)(std::min)((float)(GridSize - 1), (t.right + padX - gridX) * gridScale);
        const int top = (int)(std::max)(0.0f, (t.top - padY - gridY) * gridScale);
        const int bottom = (int)(std::min)((float)(GridSize - 1), (t.bottom + padY - gridY) * gridScale);
        for (int row = top; row <= bottom; ++row)
            for (int col = left; col <= right; ++col)
                depthGrid[row * GridSize + col].push_back(nearTriangles[i]);
    }
}

bool Patch::IsVisible(int v, float tolerance) const {
    const ScreenPoint& p = points[v];
    return p.visible && p.z <= FrontDepth(p.x, p.y) + tolerance;
}

bool SameVector(const Vector3& a, const Vector3& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

bool SameLens(const Viewport3D::Lens& a, const Viewport3D::Lens& b) {
    return a.ortho == b.ortho && a.sx == b.sx && a.sy == b.sy && a.zoom == b.zoom &&
           a.panX == b.panX && a.panY == b.panY && SameVector(a.pos, b.pos) &&
           SameVector(a.fwd, b.fwd) && SameVector(a.right, b.right) && SameVector(a.arr, b.arr);
}

void SculptSurface::ProjectVertex(const Mesh& mesh, int v) {
    ScreenPoint& p = points[v];
    p.x = p.y = p.w = 0.0f;
    p.world = world * Point(mesh, v);
    const Vector3 relative = p.world - lens.pos;
    p.z = relative.Dot(lens.fwd);
    p.visible = p.z >= 0.0001f;
    if (!p.visible) return;
    p.w = lens.ortho ? 1.0f : p.z;
    p.x = (1.0f + relative.Dot(lens.right) * (lens.zoom / lens.sx) / p.w + lens.panX) * (width * 0.5f);
    p.y = (1.0f - relative.Dot(lens.arr) * (lens.zoom / lens.sy) / p.w - lens.panY) * (height * 0.5f);
}

void SculptSurface::UpdateTriangle(Triangle& t) {
    const ScreenPoint& a = points[t.v[0]];
    const ScreenPoint& b = points[t.v[1]];
    const ScreenPoint& c = points[t.v[2]];
    t.left = (std::min)(a.x, (std::min)(b.x, c.x));
    t.right = (std::max)(a.x, (std::max)(b.x, c.x));
    t.top = (std::min)(a.y, (std::min)(b.y, c.y));
    t.bottom = (std::max)(a.y, (std::max)(b.y, c.y));
    t.area = 0.0f;
    if (!a.visible || !b.visible || !c.visible) return;
    const Vector3 normal = Vector3::Cross(b.world - a.world, c.world - a.world) * orientation;
    if (normal.Dot(ortho ? lens.fwd : a.world - lens.pos) >= 0.0f) return;
    t.area = normal.Length();
    if (t.area > 0.0f) t.normal = normal * (1.0f / t.area);
}

int SculptCell(float pixel, int count) {
    return (int)(std::max)(0.0f, (std::min)((float)(count - 1), pixel / SculptSurface::CellSize));
}

SculptSurface::Cells SculptSurface::Bounds(float left, float right, float top, float bottom) const {
    const Cells bounds = { SculptCell(left, columns), SculptCell(right, columns),
                           SculptCell(top, rows), SculptCell(bottom, rows) };
    return bounds;
}

void IndexEntry(std::vector<int>& entries, int index, bool insert) {
    if (insert) entries.push_back(index);
    else {
        const std::vector<int>::iterator found = std::find(entries.begin(), entries.end(), index);
        if (found != entries.end()) { *found = entries.back(); entries.pop_back(); }
    }
}

void SculptSurface::IndexTriangle(int index, bool insert) {
    const Triangle& t = triangles[index];
    if (t.area <= 0.0f) return;
    const Cells b = Bounds(t.left, t.right, t.top, t.bottom);
    if ((b.right - b.left + 1) * (b.bottom - b.top + 1) > WideThreshold) {
        IndexEntry(wideTriangles, index, insert);
        return;
    }
    for (int y = b.top; y <= b.bottom; ++y)
        for (int x = b.left; x <= b.right; ++x)
            IndexEntry(cells[y * columns + x], index, insert);
}

void SculptSurface::Candidates(float x, float y, float radius, std::vector<int>& out) const {
    if (points.empty() || cells.empty()) return;
    const Cells b = Bounds(x - radius, x + radius, y - radius, y + radius);
    out = wideTriangles;
    for (int row = b.top; row <= b.bottom; ++row)
        for (int col = b.left; col <= b.right; ++col) {
            const std::vector<int>& bucket = cells[row * columns + col];
            out.insert(out.end(), bucket.begin(), bucket.end());
        }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    size_t used = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        const Triangle& t = triangles[out[i]];
        if (t.left <= x + radius && t.right >= x - radius && t.top <= y + radius && t.bottom >= y - radius)
            out[used++] = out[i];
    }
    out.resize(used);
}

void SculptSurface::MoveTriangles(const Mesh& mesh, const std::vector<int>& affected) {
    for (size_t i = 0; i < affected.size(); ++i) {
        const int index = affected[i];
        Triangle& t = triangles[index];
        IndexTriangle(index, false);
        for (int k = 0; k < 3; ++k) {
            ProjectVertex(mesh, t.v[k]);
            const int rep = Rep(mesh, t.v[k]);
            if (rep != t.v[k]) ProjectVertex(mesh, rep);
        }
        UpdateTriangle(t);
        IndexTriangle(index, true);
    }
}

void SculptSurface::Project(Mesh& mesh, Viewport3D& view) {
    view.BindView();
    const Viewport3D::Lens next = view.CurrentLens();
    Matrix4 matrix;
    mesh.GetWorldMatrix(matrix);
    if (!points.empty() && width == view.width && height == view.height && SameLens(lens, next) &&
        std::memcmp(matrix.m, world.m, sizeof world.m) == 0) return;
    points.clear();
    wideTriangles.clear();
    pixelScale = 0.0f;
    world = matrix;
    if (!Matrix4::InvertAffine(world, inverse)) return;
    lens = next;
    width = view.width;
    height = view.height;
    if (width <= 0 || height <= 0 || lens.zoom <= 0.0f || lens.sx <= 0.0f || lens.sy <= 0.0f) return;
    const Vector3 axisX(world.m[0], world.m[1], world.m[2]);
    const Vector3 axisY(world.m[4], world.m[5], world.m[6]);
    const Vector3 axisZ(world.m[8], world.m[9], world.m[10]);
    orientation = Vector3::Cross(axisX, axisY).Dot(axisZ) < 0.0f ? -1.0f : 1.0f;
    ortho = lens.ortho;
    pixelScale = 2.0f * lens.sy / (lens.zoom * height);
    columns = (width + CellSize - 1) / CellSize;
    rows = (height + CellSize - 1) / CellSize;
    cells.resize(columns * rows);
    for (size_t i = 0; i < cells.size(); ++i) cells[i].clear();
    points.resize(mesh.vertexSize);
    for (int i = 0; i < mesh.vertexSize; ++i) ProjectVertex(mesh, i);
    if (faceStart.empty()) BuildTriangles(mesh);
    for (size_t i = 0; i < triangles.size(); ++i) {
        UpdateTriangle(triangles[i]);
        IndexTriangle((int)i, true);
    }
}

void SculptSurface::BuildTriangles(const Mesh& mesh) {
    std::vector<MeshIndex> indices;
    triangles.reserve(mesh.faces3d.size());
    faceStart.reserve(mesh.faces3d.size() + 1);
    int corner = 0;
    for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
        const std::vector<int>& ring = mesh.faces3d[f].idx;
        faceStart.push_back((int)triangles.size());
        indices.clear();
        if (ring.size() > 3) W3dTriangulateFace(mesh.vertex, ring, indices);
        const size_t indexCount = ring.size() == 3 ? 3 : indices.size();
        for (size_t i = 0; i + 2 < indexCount; i += 3) {
            Triangle t = {};
            t.face = (int)f;
            for (int k = 0; k < 3; ++k) {
                t.v[k] = ring.size() == 3 ? ring[k] : indices[i + k];
                t.corner[k] = corner + (ring.size() == 3 ? k :
                    (int)(std::find(ring.begin(), ring.end(), t.v[k]) - ring.begin()));
            }
            triangles.push_back(t);
        }
        corner += (int)ring.size();
    }
    faceStart.push_back((int)triangles.size());
}

void SculptSurface::RemapRenderVertices(const Mesh& mesh) {
    if (points.empty()) return;
    // A normal split changes render indices while preserving the face corner order.
    std::vector<int> corners;
    corners.reserve(mesh.CountCorners());
    for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
        const std::vector<int>& ring = mesh.faces3d[f].idx;
        corners.insert(corners.end(), ring.begin(), ring.end());
    }
    std::vector<ScreenPoint> remapped(mesh.vertexSize);
    for (size_t i = 0; i < triangles.size(); ++i) {
        Triangle& t = triangles[i];
        for (int k = 0; k < 3; ++k) {
            const int v = corners[t.corner[k]];
            remapped[v] = points[t.v[k]];
            remapped[Rep(mesh, v)] = remapped[v];
            t.v[k] = v;
        }
    }
    points.swap(remapped);
    topology.Clear();
}

Patch::Patch(const SculptSurface& source, float x, float y, float radius, bool sampleNeighbors)
    : surface(source), points(source.points), triangles(source.triangles), faceStart(source.faceStart),
      inverse(source.inverse), gridX(0), gridY(0), gridScale(0),
      depth(0), pixelSize(0), centerTriangle(-1), hit(false) {
    source.Candidates(x, y, radius, nearTriangles);
    if (sampleNeighbors) BuildDepthGrid(x, y, radius);
    depth = FrontDepth(x, y, &centerTriangle, centerWeights);
    if (centerTriangle < 0) return;
    const Triangle& triangle = triangles[centerTriangle];
    normal = triangle.normal;
    for (int i = 0; i < 3; ++i) center += points[triangle.v[i]].world * centerWeights[i];
    pixelSize = source.pixelScale * (source.ortho ? 1.0f : depth);
    hit = pixelSize > 0.0f;
}

struct Split {
    int index, a, b;
    Split() : index(-1), a(-1), b(-1) {}
};

std::string PositionKey(const Vector3& v) {
    const float p[3] = {v.x, v.y, v.z};
    return std::string((const char*)p, sizeof p);
}

std::string MarkKey(const Vector3& a, const Vector3& b) {
    const std::string x = PositionKey(a), y = PositionKey(b);
    return x < y ? x + y : y + x;
}

void SplitMark(std::set<std::string>& marks, const Vector3& a, const Vector3& b, const Vector3& mid) {
    if (!marks.erase(MarkKey(a, b))) return;
    marks.insert(MarkKey(a, mid));
    marks.insert(MarkKey(mid, b));
}

void AddTriangle(const MeshFace& source, int a, int b, int c,
                 const CornerSrc& s, const CornerSrc& t, const CornerSrc& u,
                 std::vector<MeshFace>& faces, std::vector<CornerSrc>& corners) {
    MeshFace face;
    face.mat = source.mat;
    face.smooth = source.smooth;
    face.idx.push_back(a);
    face.idx.push_back(b);
    face.idx.push_back(c);
    faces.push_back(face);
    corners.push_back(s);
    corners.push_back(t);
    corners.push_back(u);
}

// Longest-edge bisection keeps the children of a square or triangle regular.
// When a shared edge is shorter on the other side, refine that neighbor's
// longest edge first. Splitting only mutually longest edges keeps the surface
// conforming and avoids the fan of thin triangles created by inserting points
// directly under the cursor.
struct EdgeFaces {
    int first, second;
    bool nonManifold;
    EdgeFaces() : first(-1), second(-1), nonManifold(false) {}
    void Add(int triangle) {
        if (first < 0) first = triangle;
        else if (second < 0) second = triangle;
        else nonManifold = true;
    }
};

// Transfer the existing corner storage during a topology rebuild.
void TransferFace(MeshFace& source, std::vector<MeshFace>& faces) {
    faces.push_back(MeshFace());
    MeshFace& dst = faces.back();
    dst.mat = source.mat;
    dst.smooth = source.smooth;
    dst.idx.swap(source.idx);
}

struct LongestEdge {
    EdgeKey edge;
    float lengthSq;
    LongestEdge() : edge(-1, -1), lengthSq(0.0f) {}
};

struct LongestEdges {
    const Mesh& mesh;
    const Patch& patch;
    std::map<int, LongestEdge> cache;

    LongestEdges(const Mesh& m, const Patch& p) : mesh(m), patch(p) {}

    const LongestEdge& Get(int index) {
        const std::pair<std::map<int, LongestEdge>::iterator, bool> entry =
            cache.insert(std::make_pair(index, LongestEdge()));
        LongestEdge& longest = entry.first->second;
        if (!entry.second) return longest;
        const Triangle& tri = patch.triangles[index];
        for (int k = 0; k < 3; ++k) {
            const EdgeKey edge = Edge(Rep(mesh, tri.v[k]), Rep(mesh, tri.v[(k + 1) % 3]));
            if (edge.first == edge.second) continue;
            const float size = (patch.points[edge.first].world - patch.points[edge.second].world).LengthSq();
            if (size > longest.lengthSq || (size == longest.lengthSq && edge < longest.edge)) {
                longest.edge = edge;
                longest.lengthSq = size;
            }
        }
        return longest;
    }
};

EdgeFaces SculptEdgeFaces(const Mesh& mesh, const Patch& patch, const EdgeKey& edge, std::vector<int>& incident) {
    incident.clear();
    patch.surface.Topology(mesh).IncidentTriangles(edge.first, patch.faceStart, incident);
    EdgeFaces faces;
    for (size_t i = 0; i < incident.size(); ++i) {
        const Triangle& tri = patch.triangles[incident[i]];
        for (int k = 0; k < 3; ++k) {
            if (Edge(Rep(mesh, tri.v[k]), Rep(mesh, tri.v[(k + 1) % 3])) == edge)
                faces.Add(incident[i]);
        }
        if (faces.nonManifold) break;
    }
    return faces;
}

int SplitVertex(const std::map<int, int>& splits, int triangle) {
    const std::map<int, int>::const_iterator found = splits.find(triangle);
    return found == splits.end() ? -1 : found->second;
}

float ScreenSegmentDistance(const ScreenPoint& p, const ScreenPoint& q, float x, float y) {
    const float dx = q.x - p.x, dy = q.y - p.y;
    const float length = DistSq(dx, dy);
    const float fraction = length <= 0.0f ? 0.0f :
        (std::max)(0.0f, (std::min)(1.0f, ((x - p.x) * dx + (y - p.y) * dy) / length));
    return DistSq(x - p.x - dx * fraction, y - p.y - dy * fraction);
}

bool SplitEdges(Mesh& mesh, const Patch& patch, float x, float y, float radius, float target, int budget) {
    const float threshold = target * target;
    LongestEdges longest(mesh, patch);
    if (longest.Get(patch.centerTriangle).lengthSq <= threshold) {
        bool needsSplit = false;
        for (size_t i = 0; i < patch.nearTriangles.size() && !needsSplit; ++i) {
            const int index = patch.nearTriangles[i];
            needsSplit = patch.triangles[index].normal.Dot(patch.normal) >= 0.35f &&
                         longest.Get(index).lengthSq > threshold;
        }
        if (!needsSplit) return false;
    }
    typedef std::map<EdgeKey, Split> Splits;

    // Prefer the triangle actually hit. Other candidates must intersect the
    // footprint and lie on the same visible side of the surface.
    std::vector<int> targets(1, patch.centerTriangle);
    const float reach = radius * radius;
    for (size_t i = 0; i < patch.nearTriangles.size() && budget > 1; ++i) {
        const int index = patch.nearTriangles[i];
        if (index == patch.centerTriangle || longest.Get(index).lengthSq <= threshold) continue;
        const Triangle& tri = patch.triangles[index];
        if (tri.normal.Dot(patch.normal) < 0.35f) continue;
        for (int k = 0; k < 3; ++k) {
            const ScreenPoint& a = patch.points[tri.v[k]];
            const ScreenPoint& b = patch.points[tri.v[(k + 1) % 3]];
            if (ScreenSegmentDistance(a, b, x, y) > reach) continue;
            const float t = b.w / (a.w + b.w);
            const float mx = a.x + (b.x - a.x) * t, my = a.y + (b.y - a.y) * t;
            if ((a.z + b.z) * 0.5f > patch.FrontDepth(mx, my) + patch.pixelSize) continue;
            targets.push_back(index);
            break;
        }
    }

    const int oldCount = mesh.vertexSize;
    std::map<int, int> triangleEdge;
    std::vector<int> incident;
    Splits splits;
    for (size_t i = 0; i < targets.size() && (int)splits.size() < budget; ++i) {
        int current = targets[i];
        // Length and the edge-id tie-break strictly increase along this walk.
        // Bound the work if an imported mesh contains an unusually long chain.
        for (int step = 0; step < 32; ++step) {
            const LongestEdge& edge = longest.Get(current);
            if (edge.lengthSq <= threshold || splits.count(edge.edge)) break;
            const EdgeFaces faces = SculptEdgeFaces(mesh, patch, edge.edge, incident);
            if (faces.nonManifold) break;
            const int other = current == faces.first ? faces.second : faces.first;
            if (other >= 0 && longest.Get(other).edge != edge.edge) {
                current = other;
                continue;
            }
            if (triangleEdge.count(current) || (other >= 0 && triangleEdge.count(other))) break;
            Split split;
            split.a = edge.edge.first;
            split.b = edge.edge.second;
            split.index = oldCount + (int)splits.size();
            if (sizeof(MeshIndex) == 2 && split.index >= 65535 - 3 * budget) break;
            splits.insert(std::make_pair(edge.edge, split));
            triangleEdge[current] = split.index;
            if (other >= 0) triangleEdge[other] = split.index;
            break;
        }
    }
    if (splits.empty()) return false;
    Capture(&mesh);
    mesh.UninstantiateData(W3DMD_ALL);
    mesh.PopulateLayers();
    const size_t oldFloats = (size_t)oldCount * 3;
    GLfloat* positions = new GLfloat[oldFloats + splits.size() * 3];
    std::memcpy(positions, mesh.vertex, oldFloats * sizeof(GLfloat));
    mesh.vtxAnimRecipeBase = oldCount;
    mesh.vtxAnimRecipes.resize(splits.size());
    for (Splits::const_iterator it = splits.begin(); it != splits.end(); ++it) {
        const Split& s = it->second;
        const Vector3 a = Point(mesh, s.a), b = Point(mesh, s.b), mid = (a + b) * 0.5f;
        for (int k = 0; k < 3; ++k) positions[s.index * 3 + k] = mid[k];
        mesh.vtxAnimRecipes[s.index - oldCount] = Mesh::VtxRecipe(s.a, s.b, 0.5f);
        SplitMark(mesh.seamEdges, a, b, mid);
        SplitMark(mesh.sharpEdges, a, b, mid);
    }

    std::vector<MeshFace> faces;
    std::vector<CornerSrc> corners;
    faces.reserve(mesh.faces3d.size() + splits.size() * 4);
    corners.reserve(mesh.CountCorners() + splits.size() * 8);
    int base = 0;
    for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
        MeshFace& source = mesh.faces3d[f];
        const int count = (int)source.idx.size();
        const int begin = patch.faceStart[f], end = patch.faceStart[f + 1];
        bool changed = false;
        for (int i = begin; i < end; ++i) if (triangleEdge.count(i)) changed = true;
        if (!changed) {
            TransferFace(source, faces);
            for (int k = 0; k < count; ++k) corners.push_back(CornerSrc(base + k));
        } else {
            for (int i = begin; i < end; ++i) {
                const Triangle& t = patch.triangles[i];
                const int mid = SplitVertex(triangleEdge, i);
                int side = 0;
                if (mid >= 0) {
                    for (int k = 0; k < 3; ++k) {
                        const EdgeKey key = Edge(Rep(mesh, t.v[k]), Rep(mesh, t.v[(k + 1) % 3]));
                        Splits::const_iterator s = splits.find(key);
                        if (s != splits.end() && s->second.index == mid) { side = k; break; }
                    }
                }
                const int j = (side + 1) % 3, k = (side + 2) % 3;
                const CornerSrc a(t.corner[side]), b(t.corner[j]), c(t.corner[k]);
                if (mid >= 0) {
                    const CornerSrc center(a.a, b.a, 0.5f);
                    AddTriangle(source, t.v[side], mid, t.v[k], a, center, c, faces, corners);
                    AddTriangle(source, mid, t.v[j], t.v[k], center, b, c, faces, corners);
                } else {
                    AddTriangle(source, t.v[0], t.v[1], t.v[2], a, b, c, faces, corners);
                }
            }
        }
        base += count;
    }
    delete[] mesh.vertex;
    mesh.vertex = positions;
    mesh.vertexSize = oldCount + (int)splits.size();
    mesh.faces3d.swap(faces);
    RebuildLayersFrom(&mesh, corners);
    mesh.GenerateRender();
    return true;
}

bool TriangulatePatch(Mesh& mesh, const Patch& patch, float x, float y, float radius) {
    std::vector<char> triangulate(mesh.faces3d.size(), 0);
    size_t count = 0;
    for (size_t i = 0; i < patch.nearTriangles.size(); ++i) {
        const int index = patch.nearTriangles[i];
        const Triangle& t = patch.triangles[index];
        if (triangulate[t.face] || mesh.faces3d[t.face].idx.size() <= 3 || t.normal.Dot(patch.normal) <= 0.0f) continue;
        const ScreenPoint& a = patch.points[t.v[0]];
        const ScreenPoint& b = patch.points[t.v[1]];
        const ScreenPoint& c = patch.points[t.v[2]];
        const float sx = (a.x + b.x + c.x) / 3.0f, sy = (a.y + b.y + c.y) / 3.0f;
        if (index != patch.centerTriangle) {
            if (DistSq(sx - x, sy - y) > radius * radius) continue;
            int closest = -1;
            patch.FrontDepth(sx, sy, &closest);
            if (closest < 0 || patch.triangles[closest].face != t.face) continue;
        }
        triangulate[t.face] = 1;
        ++count;
    }
    if (!count) return false;
    Capture(&mesh);
    mesh.PopulateLayers();
    std::vector<MeshFace> faces;
    std::vector<int> corners;
    faces.reserve(mesh.faces3d.size() + count);
    corners.reserve(mesh.CountCorners() + 2 * count);
    int base = 0;
    for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
        MeshFace& source = mesh.faces3d[f];
        const int oldCorners = (int)source.idx.size();
        if (!triangulate[f]) {
            TransferFace(source, faces);
            for (int k = 0; k < oldCorners; ++k) corners.push_back(base + k);
        } else {
            for (int i = patch.faceStart[f]; i < patch.faceStart[f + 1]; ++i) {
                const Triangle& tri = patch.triangles[i];
                MeshFace face;
                face.mat = source.mat;
                face.smooth = source.smooth;
                face.idx.assign(tri.v, tri.v + 3);
                faces.push_back(face);
                corners.insert(corners.end(), tri.corner, tri.corner + 3);
            }
        }
        base += oldCorners;
    }
    CompactLayers(&mesh, corners);
    mesh.faces3d.swap(faces);
    mesh.GenerateRender();
    return true;
}

// Collapse interior triangle edges only. Leave boundaries, attribute splits,
// loose geometry and creases intact, and reject folds or duplicate faces.
bool SameCornerAttributes(const Mesh& mesh, int first, int other) {
    for (size_t i = 0; i < mesh.uvMaps.size(); ++i) {
        const std::vector<GLfloat>& uv = mesh.uvMaps[i]->uv;
        if (uv.size() <= (size_t)(2 * (std::max)(first, other) + 1)) continue;
        for (int axis = 0; axis < 2; ++axis)
            if (fabsf(uv[first * 2 + axis] - uv[other * 2 + axis]) > 1e-5f) return false;
    }
    for (size_t i = 0; i < mesh.colorLayers.size(); ++i) {
        const ColorLayer& layer = *mesh.colorLayers[i];
        if (layer.perVertex) continue;
        const size_t last = (size_t)(std::max)(first, other);
        if (layer.color.size() >= (last + 1) * 4 &&
            std::memcmp(&layer.color[first * 4], &layer.color[other * 4], 4) != 0) return false;
        if (layer.byIndex && layer.index.size() > last && layer.index[first] != layer.index[other]) return false;
    }
    return true;
}

float TriangleQuality(const Vector3* p) {
    const Vector3 a = p[1] - p[0], b = p[2] - p[0];
    const float sum = a.LengthSq() + b.LengthSq() + (p[2] - p[1]).LengthSq();
    return sum > 0.0f ? 3.464101615f * Vector3::Cross(a, b).Length() / sum : 0.0f;
}

int StableCorner(const Mesh& mesh, const SculptTopology& topology, int v) {
    const int begin = topology.offsets[v], end = topology.offsets[v + 1];
    if (begin == end) return -1;
    const int first = topology.corners[begin].corner;
    for (int i = begin + 1; i < end; ++i)
        if (!SameCornerAttributes(mesh, first, topology.corners[i].corner)) return -1;
    return first;
}

bool CollapseEdge(Mesh& mesh, const Patch& patch, float x, float y, float radius, float detail) {
    if (!mesh.looseEdges.empty() || !mesh.looseVerts.empty() || !mesh.vertexGroups.empty() ||
        !mesh.uvGroups.empty()) return false;
    const bool hasMarks = !mesh.sharpEdges.empty() || !mesh.seamEdges.empty();

    std::vector<int> incident;
    std::set<EdgeKey> tried;
    const float minLength = patch.pixelSize * detail * 0.65f;
    for (size_t i = 0; i < patch.nearTriangles.size(); ++i) {
        const Triangle& seed = patch.triangles[patch.nearTriangles[i]];
        if (seed.normal.Dot(patch.normal) < 0.85f || mesh.faces3d[seed.face].idx.size() != 3) continue;
        for (int k = 0; k < 3; ++k) {
            const int a = Rep(mesh, seed.v[k]), b = Rep(mesh, seed.v[(k + 1) % 3]);
            const ScreenPoint& p = patch.points[a];
            const ScreenPoint& q = patch.points[b];
            if (a == b || (p.world - q.world).LengthSq() >= minLength * minLength ||
                DistSq(x - p.x, y - p.y) >= radius * radius ||
                DistSq(x - q.x, y - q.y) >= radius * radius) continue;
            const SculptTopology& topology = patch.surface.Topology(mesh);
            const int cornerA = StableCorner(mesh, topology, a);
            if (cornerA < 0 || StableCorner(mesh, topology, b) < 0 ||
                !tried.insert(Edge(a, b)).second) continue;
            if (tried.size() > 24) return false;
            if (!patch.IsVisible(a, patch.pixelSize) || !patch.IsVisible(b, patch.pixelSize)) continue;

            const MeshFace& source = mesh.faces3d[seed.face];
            std::map<int, int> aroundA, aroundB;
            std::set<int> opposite;
            bool safe = true;
            incident.clear();
            for (int i = topology.offsets[a]; i < topology.offsets[a + 1]; ++i)
                incident.push_back(topology.corners[i].face);
            for (int i = topology.offsets[b]; i < topology.offsets[b + 1]; ++i)
                incident.push_back(topology.corners[i].face);
            std::sort(incident.begin(), incident.end());
            incident.erase(std::unique(incident.begin(), incident.end()), incident.end());
            for (size_t i = 0; i < incident.size() && safe; ++i) {
                const int f = incident[i];
                const MeshFace& face = mesh.faces3d[f];
                const std::vector<int>& ring = face.idx;
                bool hasA = false, hasB = false;
                for (size_t j = 0; j < ring.size(); ++j) {
                    const int v = Rep(mesh, ring[j]);
                    hasA = hasA || v == a;
                    hasB = hasB || v == b;
                }
                if (!hasA && !hasB) continue;
                if (ring.size() != 3 || face.mat != source.mat || face.smooth != source.smooth) { safe = false; break; }
                for (int j = 0; j < 3; ++j) {
                    const int v = Rep(mesh, ring[j]);
                    if (hasA && v != a) ++aroundA[v];
                    if (hasB && v != b) ++aroundB[v];
                    if (hasA && hasB && v != a && v != b) opposite.insert(v);
                    if (hasMarks) {
                        const int next = Rep(mesh, ring[(j + 1) % 3]);
                        if (v == a || v == b || next == a || next == b) {
                            const std::string mark = MarkKey(Point(mesh, v), Point(mesh, next));
                            if (mesh.sharpEdges.count(mark) || mesh.seamEdges.count(mark)) safe = false;
                        }
                    }
                }
                if (!safe) break;
                if (hasB && !hasA) {
                    Vector3 old[3], next[3];
                    for (int j = 0; j < 3; ++j) {
                        old[j] = patch.points[ring[j]].world;
                        next[j] = Rep(mesh, ring[j]) == b ? p.world : old[j];
                    }
                    const Vector3 n = Vector3::Cross(old[1] - old[0], old[2] - old[0]);
                    const Vector3 nn = Vector3::Cross(next[1] - next[0], next[2] - next[0]);
                    safe = n.Normalized().Dot(nn.Normalized()) > 0.90f &&
                           TriangleQuality(next) >= (std::max)(0.48f, TriangleQuality(old) * 0.88f);
                }
            }
            if (!safe || opposite.size() != 2 || aroundA.size() < 3 || aroundB.size() < 3 ||
                (aroundA.size() == 3 && aroundB.size() == 3)) continue;
            for (std::map<int, int>::const_iterator n = aroundA.begin(); n != aroundA.end(); ++n) {
                if (n->second != 2 || (aroundB.count(n->first) && !opposite.count(n->first))) safe = false;
            }
            for (std::map<int, int>::const_iterator n = aroundB.begin(); n != aroundB.end(); ++n)
                if (n->second != 2) safe = false;
            if (!safe) continue;

            Capture(&mesh);
            std::vector<MeshFace> faces;
            std::vector<int> corners;
            faces.reserve(mesh.faces3d.size() - 2);
            corners.reserve(mesh.CountCorners());
            int base = 0;
            for (size_t f = 0; f < mesh.faces3d.size(); ++f) {
                MeshFace& face = mesh.faces3d[f];
                const int count = (int)face.idx.size();
                bool hasA = false, hasB = false;
                for (size_t j = 0; j < face.idx.size(); ++j) {
                    const int v = Rep(mesh, face.idx[j]);
                    hasA = hasA || v == a;
                    hasB = hasB || v == b;
                }
                if (!hasA || !hasB) {
                    for (size_t j = 0; j < face.idx.size(); ++j) {
                        const bool replace = Rep(mesh, face.idx[j]) == b;
                        if (replace) face.idx[j] = a;
                        corners.push_back(replace ? cornerA : base + (int)j);
                    }
                    TransferFace(face, faces);
                }
                base += count;
            }
            CompactLayers(&mesh, corners);
            mesh.faces3d.swap(faces);
            mesh.GenerateRender();
            return true;
        }
    }
    return false;
}

Vector3 LocalDirection(const Matrix4& inverse, const Vector3& world) {
    return inverse * world - inverse * Vector3();
}

struct Sample {
    int index;
    float weight;
    Vector3 normal;

    bool operator<(const Sample& rhs) const { return index < rhs.index; }
};

void SampleArea(const Mesh& mesh, const Patch& patch, float x, float y, float radius,
                const Vector3& normal, float depth, float pixelSize, bool tangentDepth,
                std::vector<Sample>& samples) {
    const SculptTopology& topology = patch.surface.Topology(mesh);
    std::map<int, Vector3> normals;
    for (size_t i = 0; i < patch.nearTriangles.size(); ++i) {
        const Triangle& t = patch.triangles[patch.nearTriangles[i]];
        if (t.normal.Dot(normal) <= 0.0f) continue;
        const Vector3 areaNormal = t.normal * t.area;
        for (int k = 0; k < 3; ++k) normals[Rep(mesh, t.v[k])] += areaNormal;
    }
    for (std::map<int, Vector3>::const_iterator it = normals.begin(); it != normals.end(); ++it) {
        const int v = it->first, index = topology.editIndex[v];
        if (index < 0 || it->second.LengthSq() <= 0.0f) continue;
        const ScreenPoint& p = patch.points[v];
        const float distance = DistSq(x - p.x, y - p.y);
        if (distance >= radius * radius) continue;
        // Camera depth varies quickly along a steep face even on a completely flat mesh.
        const float offset = tangentDepth ? (p.world - patch.center).Dot(normal) : p.z - depth;
        if (fabsf(offset) > pixelSize * radius || !patch.IsVisible(v, pixelSize * 1.5f)) continue;
        const float weight = BrushGet().falloff.Eval(sqrtf(distance) / radius);
        if (weight <= 0.0f) continue;
        Sample sample = {index, weight, it->second.Normalized()};
        samples.push_back(sample);
    }
    std::sort(samples.begin(), samples.end());
}

Vector3 EditPoint(const EditMesh& edit, int index) {
    const GLfloat* p = &edit.pos[index * 3];
    return Vector3(p[0], p[1], p[2]);
}

void Neighbors(const EditMesh& edit, std::vector<Vector3>& means, std::vector<int>& counts) {
    means.resize(edit.editVerts.size());
    counts.resize(edit.editVerts.size());
    for (size_t k = 0; k + 1 < edit.lineIdx.size(); k += 2) {
        const int a = edit.lineIdx[k], b = edit.lineIdx[k + 1];
        means[a] += EditPoint(edit, b);
        means[b] += EditPoint(edit, a);
        ++counts[a];
        ++counts[b];
    }
}

void SculptPositionsChanged(Mesh& mesh) {
    ++mesh.geoVersion;
    stroke.geoVersion = mesh.geoVersion;
    stroke.normalsDirty = true;
}

void PushSculptPositions(Mesh& mesh) {
    mesh.edit->PushPositions();
    SculptPositionsChanged(mesh);
}

void FlushSculpt(Mesh& mesh) {
    if (stroke.positionsDirty) {
        PushSculptPositions(mesh);
        stroke.positionsDirty = false;
    }
    if (!stroke.normalsDirty) return;
    if (stroke.normalGroups.empty()) W3dBuildSculptNormalGroups(mesh, stroke.normalGroups);
    if (!W3dUpdateSculptNormals(mesh, stroke.normalGroups, stroke.normalSums, stroke.normalWritten)) {
        // An imported mesh can share one render vertex across coplanar hard faces.
        // Preserve the Grab handles by position when those vertices are split.
        std::map<std::string, size_t> handles;
        for (size_t i = 0; i < stroke.grab.size(); ++i)
            handles[PositionKey(Point(mesh, mesh.edit->editVerts[stroke.grab[i].index]))] = i;
        const std::string anchor = stroke.grabbed >= 0 ? PositionKey(Point(mesh, stroke.grabbed)) : std::string();
        mesh.GenerateRender();
        stroke.geoVersion = mesh.geoVersion;
        stroke.normalGroups.clear();
        stroke.surface.RemapRenderVertices(mesh);
        stroke.live.Invalidate();
        if (!handles.empty()) {
            mesh.EnsureEdit();
            size_t found = 0;
            for (size_t i = 0; i < mesh.edit->editVerts.size(); ++i) {
                const int v = mesh.edit->editVerts[i];
                const std::string position = PositionKey(Point(mesh, v));
                const std::map<std::string, size_t>::const_iterator handle = handles.find(position);
                if (handle == handles.end()) continue;
                stroke.grab[handle->second].index = (int)i;
                if (position == anchor) stroke.grabbed = v;
                ++found;
            }
            if (found != stroke.grab.size()) {
                stroke.grab.clear();
                stroke.grabbed = -1;
            }
        }
    } else {
        mesh.chromeUVValid = false;
        mesh.tangentsValid = false;
        g_meshesEdited = true;
        W3dMeshMarkEdited(&mesh);
        if (!mesh.modifiers.empty()) mesh.GenerateMeshModified();
    }
    stroke.normalsDirty = false;
    g_redraw = true;
}

typedef std::map<int, Vector3> SculptMoves;

void PushSculptMoves(Mesh& mesh, const SculptTopology& topology, const SculptMoves& moves) {
    W3dMoveVerts moving(&mesh); // COW y conserva las marcas de costuras y aristas.
    for (SculptMoves::const_iterator it = moves.begin(); it != moves.end(); ++it) {
        const int rep = it->first;
        const GLfloat* pos = &mesh.edit->pos[topology.editIndex[rep] * 3];
        for (int i = topology.renderOffsets[rep]; i < topology.renderOffsets[rep + 1]; ++i)
            std::memcpy(mesh.vertex + topology.renderVertices[i] * 3, pos, 3 * sizeof(GLfloat));
    }
    SculptPositionsChanged(mesh);
}

Vector3 SculptMoveAt(const SculptMoves& moves, int vertex) {
    const SculptMoves::const_iterator it = moves.find(vertex);
    return it == moves.end() ? Vector3() : it->second;
}

float SafeDeformScale(const Mesh& mesh, const Patch& patch, const SculptMoves& moves,
                      const std::vector<int>& affected) {
    float scale = 1.0f;
    for (int pass = 0; pass < 5; ++pass, scale *= 0.5f) {
        bool safe = true;
        for (size_t i = 0; i < affected.size(); ++i) {
            const Triangle& t = patch.triangles[affected[i]];
            const Vector3 a = SculptMoveAt(moves, Rep(mesh, t.v[0]));
            const Vector3 b = SculptMoveAt(moves, Rep(mesh, t.v[1]));
            const Vector3 c = SculptMoveAt(moves, Rep(mesh, t.v[2]));
            if (a.LengthSq() + b.LengthSq() + c.LengthSq() <= 0.0f) continue;
            const Vector3 before[] = { patch.points[t.v[0]].world, patch.points[t.v[1]].world, patch.points[t.v[2]].world };
            const Vector3 after[] = { before[0] + a * scale, before[1] + b * scale, before[2] + c * scale };
            const Vector3 oldNormal = Vector3::Cross(before[1] - before[0], before[2] - before[0]);
            if (oldNormal.LengthSq() <= 1e-20f) continue;
            const Vector3 newNormal = Vector3::Cross(after[1] - after[0], after[2] - after[0]);
            if (oldNormal.Normalized().Dot(newNormal.Normalized()) < 0.65f ||
                TriangleQuality(after) < (std::min)(0.48f, TriangleQuality(before) * 0.99f)) {
                safe = false;
                break;
            }
        }
        if (safe) return scale;
    }
    return 0.0f;
}

void Deform(Mesh& mesh, const Patch& patch, float x, float y, float radius) {
    mesh.EnsureEdit();
    if (!mesh.edit) return;
    EditMesh& edit = *mesh.edit;
    const bool adaptive = SculptDyntopo();
    std::vector<Sample> samples;
    SampleArea(mesh, patch, x, y, radius, patch.normal, patch.depth, patch.pixelSize, !adaptive, samples);
    if (samples.empty()) return;

    std::vector<Vector3> means;
    std::vector<int> counts;
    if (stroke.brush == SculptSmooth || stroke.brush == SculptFill ||
        (stroke.brush == SculptFlatten && samples.size() < 3)) Neighbors(edit, means, counts);
    Vector3 planeCenter = patch.center, planeNormal = patch.normal;
    if (stroke.brush == SculptFlatten || stroke.brush == SculptClay) {
        Vector3 sum, normals;
        float total = 0.0f;
        for (size_t i = 0; i < samples.size(); ++i) {
            const Sample& sample = samples[i];
            Vector3 p = EditPoint(edit, sample.index);
            if (!counts.empty() && counts[sample.index])
                p = means[sample.index] * (1.0f / counts[sample.index]);
            sum += (patch.surface.world * p) * sample.weight;
            normals += sample.normal * sample.weight;
            total += sample.weight;
        }
        planeCenter = sum * (1.0f / total);
        planeNormal = normals.Normalized();
    }

    const float sign = (SculptSubtract() != LCtrlPressed) ? -1.0f : 1.0f;
    const float size = patch.pixelSize * radius;
    const float height = adaptive ? (std::min)(size * 0.18f, SculptDetailPixels() * patch.pixelSize * 0.18f) :
                                      size * 0.18f;
    const float strength = BrushGet().force;
    bool changed = false;
    SculptMoves moves;
    for (size_t i = 0; i < samples.size(); ++i) {
        const Sample& sample = samples[i];
        const int index = sample.index;
        const Vector3 p = patch.surface.world * EditPoint(edit, index);
        Vector3 delta;
        float weight = sample.weight;
        switch (stroke.brush) {
            case SculptDraw: delta = patch.normal * (height * sign); break;
            case SculptInflate: delta = sample.normal * (height * sign); break;
            case SculptClay: {
                const float gap = height + sign * (planeCenter - p).Dot(planeNormal);
                delta = planeNormal * (sign * (std::max)(0.0f, (std::min)(gap, height * 2.0f)));
                weight = weight * (2.0f - weight);
                break;
            }
            case SculptDrawSharp:
                delta = patch.normal * (-height * sign);
                weight *= sample.weight * sample.weight;
                break;
            case SculptFlatten: delta = planeNormal * (sign * (planeCenter - p).Dot(planeNormal)); break;
            case SculptSmooth:
            case SculptFill: {
                if (!counts[index]) continue;
                const Vector3 neighbor = patch.surface.world * (means[index] * (1.0f / counts[index])) - p;
                delta = stroke.brush == SculptSmooth ? neighbor * (0.5f * sign) :
                        sample.normal * (sign * (std::max)(0.0f, sign * neighbor.Dot(sample.normal)));
                break;
            }
            default: return;
        }
        if (delta.LengthSq() <= size * size * 1e-12f) continue;
        delta = delta * (strength * weight);
        if (adaptive) {
            moves[edit.editVerts[index]] = delta;
        } else {
            Capture(&mesh);
            const Vector3 local = LocalDirection(patch.inverse, delta);
            for (int k = 0; k < 3; ++k) edit.pos[index * 3 + k] += local[k];
        }
        changed = true;
    }
    if (changed && adaptive) {
        const SculptTopology& topology = patch.surface.Topology(mesh);
        std::vector<int> affected;
        for (SculptMoves::const_iterator it = moves.begin(); it != moves.end(); ++it)
            topology.IncidentTriangles(it->first, patch.faceStart, affected);
        std::sort(affected.begin(), affected.end());
        affected.erase(std::unique(affected.begin(), affected.end()), affected.end());
        const float scale = SafeDeformScale(mesh, patch, moves, affected);
        if (scale <= 0.0f) return;
        Capture(&mesh);
        for (SculptMoves::const_iterator it = moves.begin(); it != moves.end(); ++it) {
            const int index = topology.editIndex[it->first];
            const Vector3 local = LocalDirection(patch.inverse, it->second) * scale;
            for (int k = 0; k < 3; ++k) edit.pos[index * 3 + k] += local[k];
        }
        PushSculptMoves(mesh, topology, moves);
        stroke.live.MoveTriangles(mesh, affected);
    } else if (changed) {
        stroke.positionsDirty = true;
    }
}

int FindGrabVertex(const Patch& patch, float x, float y, float radius) {
    const Triangle* center = patch.hit ? &patch.triangles[patch.centerTriangle] : NULL;
    float best = radius * radius;
    int vertex = -1;
    for (size_t i = 0; i < patch.nearTriangles.size(); ++i) {
        const Triangle& tri = patch.triangles[patch.nearTriangles[i]];
        if (center && tri.normal.Dot(center->normal) <= 0.0f) continue;
        for (int k = 0; k < 3; ++k) {
            const int v = tri.v[k];
            const ScreenPoint& p = patch.points[v];
            const float distance = DistSq(p.x - x, p.y - y);
            if (distance >= best || !patch.IsVisible(v, 0.0001f * p.z)) continue;
            best = distance;
            vertex = v;
        }
    }
    if (vertex < 0 && center) {
        best = 1e30f;
        for (int k = 0; k < 3; ++k) {
            const int v = center->v[k];
            const ScreenPoint& p = patch.points[v];
            const float distance = DistSq(p.x - x, p.y - y);
            if (distance < best) { best = distance; vertex = v; }
        }
    }
    return vertex;
}

void GrabStart(Mesh& mesh, Viewport3D& view, float x, float y) {
    const float radius = BrushGet().radiusPx;
    if (radius <= 0.0f || !mesh.edit) return;
    SculptSurface surface;
    surface.Project(mesh, view);
    const Patch pick(surface, x, y, radius);
    const int selected = FindGrabVertex(pick, x, y, radius);
    if (selected < 0) return;

    const ScreenPoint& p = pick.points[selected];
    const Patch patch(surface, p.x, p.y, radius);
    const int representative = Rep(mesh, selected);
    const Viewport3D::Lens lens = view.CurrentLens();
    const float px = 2.0f * lens.sx * p.w / (view.width * lens.zoom);
    const float py = 2.0f * lens.sy * p.w / (view.height * lens.zoom);
    const Vector3 normal = patch.hit ? patch.normal : pick.hit ? pick.normal : -lens.fwd;
    std::vector<Sample> samples;
    SampleArea(mesh, patch, p.x, p.y, radius, normal, p.z, py, patch.hit && !SculptDyntopo(), samples);
    for (size_t i = 0; i < samples.size(); ++i) {
        const Sample& sample = samples[i];
        const int v = mesh.edit->editVerts[sample.index];
        if (v == representative) continue;
        GrabVertex item = {sample.index, Point(mesh, v), sample.weight};
        stroke.grab.push_back(item);
    }
    const std::vector<int>& verts = mesh.edit->editVerts;
    const std::vector<int>::const_iterator it = std::find(verts.begin(), verts.end(), representative);
    if (it == verts.end()) { stroke.grab.clear(); return; }
    GrabVertex anchor = {(int)(it - verts.begin()), Point(mesh, representative), 1.0f};
    stroke.grab.push_back(anchor);
    stroke.grabbed = representative;
    stroke.grabRight = LocalDirection(pick.inverse, lens.right * px);
    stroke.grabDown = LocalDirection(pick.inverse, lens.arr * -py);
}

void GrabMove(Mesh& mesh, float x, float y) {
    if (stroke.grab.empty() || !mesh.edit) return;
    const Vector3 delta = stroke.grabRight * (x - stroke.x) + stroke.grabDown * (y - stroke.y);
    const float strength = BrushGet().force;
    bool changed = false;
    for (size_t i = 0; i < stroke.grab.size(); ++i) {
        const GrabVertex& vert = stroke.grab[i];
        const Vector3 p = vert.original + delta * (vert.weight * strength);
        GLfloat* pos = &mesh.edit->pos[vert.index * 3];
        if (p.x == pos[0] && p.y == pos[1] && p.z == pos[2]) continue;
        Capture(&mesh);
        pos[0] = p.x; pos[1] = p.y; pos[2] = p.z;
        changed = true;
    }
    if (changed) PushSculptPositions(mesh);
}

bool HasBrushVertex(const Patch& patch, float x, float y, float radius) {
    for (size_t i = 0; i < patch.nearTriangles.size(); ++i) {
        const Triangle& tri = patch.triangles[patch.nearTriangles[i]];
        if (tri.normal.Dot(patch.normal) <= 0.0f) continue;
        for (int k = 0; k < 3; ++k) {
            const ScreenPoint& p = patch.points[tri.v[k]];
            if (DistSq(p.x - x, p.y - y) < radius * radius * 0.64f &&
                fabsf(p.z - patch.depth) < patch.pixelSize * radius &&
                patch.IsVisible(tri.v[k], patch.pixelSize)) return true;
        }
    }
    return false;
}

void Dab(Viewport3D& view, float x, float y, bool allowRefine) {
    Mesh& mesh = *stroke.mesh;
    const float radius = BrushGet().radiusPx;
    if (radius <= 0.0f || BrushGet().force <= 0.0f) return;
    const float detail = SculptDetailPixels();
    const SculptRefine method = SculptRefinement();
    const bool adaptive = SculptDyntopo();
    const bool refine = allowRefine && adaptive && stroke.brush != SculptSmooth;
    // Pick against the surface at the start of a fixed-topology stroke.
    // The relief from one dab can otherwise hide the next dab on a grazing face.
    if (adaptive) stroke.surface.Invalidate();
    else {
        stroke.live.Invalidate();
        if (stroke.surface.points.empty()) stroke.surface.Project(mesh, view);
    }
    bool split = false;
    for (int pass = 0; ; ++pass) {
        if (adaptive) stroke.live.Project(mesh, view);
        const Patch patch(adaptive ? stroke.live : stroke.surface, x, y, radius);
        if (!patch.hit) return;
        if (refine && pass == 0) {
            stroke.refineTravel = 0.0f;
            bool changed = method != SculptSplit && CollapseEdge(mesh, patch, x, y, radius, detail);
            if (!changed && method != SculptCollapse)
                changed = split = SplitEdges(mesh, patch, x, y, radius, detail * 1.4f * patch.pixelSize, 4);
            if (!changed) changed = TriangulatePatch(mesh, patch, x, y, radius);
            if (changed) {
                stroke.geoVersion = mesh.geoVersion;
                stroke.normalGroups.clear();
                stroke.live.Invalidate();
                stroke.normalsDirty = false;
                g_redraw = true;
                continue;
            }
        }
        // Allow two more longest-edge bisections on a very coarse face
        // when the footprint still has no vertex to displace.
        if (split && pass <= 2 && !HasBrushVertex(patch, x, y, radius) &&
            SplitEdges(mesh, patch, x, y, radius, detail * 1.4f * patch.pixelSize, 1)) {
            stroke.geoVersion = mesh.geoVersion;
            stroke.normalGroups.clear();
            stroke.live.Invalidate();
            stroke.normalsDirty = false;
            g_redraw = true;
            continue;
        }
        Deform(mesh, patch, x, y, radius);
        return;
    }
}
}

void SculptCursorProject(Viewport3D& view, int x, int y, SculptCursor& cursor) {
    if (!ActiveObj || ActiveObj->getType() != ObjectType::mesh) return;
    Mesh& mesh = *static_cast<Mesh*>(ActiveObj);
    const float radius = BrushGet().radiusPx;
    if (radius <= 0.0f || !mesh.vertex || mesh.faces3d.empty()) return;
    const float px = (float)(x - view.x), py = (float)(y - view.y);
    const bool inStroke = stroke.mesh == &mesh && stroke.serial == mesh.serial &&
                          stroke.view == &view && stroke.geoVersion == mesh.geoVersion;
    const SculptSurface* surface;
    if (inStroke && !SculptDyntopo() && !stroke.surface.points.empty()) {
        surface = &stroke.surface;
    } else if (inStroke && SculptDyntopo() && stroke.brush != SculptGrab) {
        stroke.live.Project(mesh, view);
        surface = &stroke.live;
    } else {
        if (!hover) hover = new SculptHover();
        surface = &hover->Project(mesh, view);
    }
    const bool grab = SculptCurrentBrush() == SculptGrab || (inStroke && stroke.brush == SculptGrab);
    const Patch patch(*surface, px, py, radius, grab);
    if (grab) {
        const bool grabbing = inStroke && stroke.grabbed >= 0;
        const int v = grabbing ? stroke.grabbed : FindGrabVertex(patch, px, py, radius);
        if (v >= 0 && v < (int)patch.points.size() && patch.points[v].visible) {
            cursor.markerX = patch.points[v].x;
            cursor.markerY = patch.points[v].y;
            cursor.hasMarker = true;
        }
    }
    if (!patch.hit) return;
    const Viewport3D::Lens lens = view.CurrentLens();
    Vector3 tangent = lens.right - patch.normal * lens.right.Dot(patch.normal);
    if (tangent.LengthSq() < 1e-5f) tangent = lens.arr - patch.normal * lens.arr.Dot(patch.normal);
    tangent = tangent.Normalized();
    const Vector3 bitangent = Vector3::Cross(patch.normal, tangent);
    const float size = radius * patch.pixelSize;
    for (int i = 0; i < SculptCursorSegments; ++i) {
        const float angle = i * (6.28318530718f / SculptCursorSegments);
        const Vector3 p = patch.center + (tangent * cosf(angle) + bitangent * sinf(angle)) * size;
        if (!view.ProjectPoint(p, cursor.circle[i * 2], cursor.circle[i * 2 + 1])) return;
    }
    cursor.hasCircle = true;
}

bool SculptStrokeStart(Mesh* mesh) {
    if (!mesh || mesh->noEditable) return false;
    if (mesh->posedByAnim || mesh->skinArmature) {
        Notify(T("Sculpt needs a mesh without active deformation"), true);
        return false;
    }
    mesh->EnsureEdit();
    if (mesh->faces3d.empty() || !mesh->vertex) return false;
    SculptStrokeEnd();
    stroke.mesh = mesh;
    stroke.serial = mesh->serial;
    stroke.geoVersion = mesh->geoVersion;
    stroke.brush = SculptCurrentBrush();
    return true;
}

void SculptStrokeMove(Viewport3D* view, int x, int y) {
    if (!view || !stroke.mesh || ActiveObj != stroke.mesh || stroke.serial != stroke.mesh->serial) return;
    if (stroke.geoVersion != stroke.mesh->geoVersion) {
        SculptStrokeEnd();
        return;
    }
    if (stroke.view && stroke.view != view) return;
    stroke.view = view;
    const float px = (float)(x - view->x), py = (float)(y - view->y);
#if defined(__ANDROID__) || defined(__SYMBIAN32__)
    const int maxDabs = 2;
    const float refineSpacing = (std::max)(6.0f, SculptDetailPixels() * 0.8f);
#else
    const int maxDabs = 4;
    const float refineSpacing = (std::max)(4.0f, SculptDetailPixels() * 0.55f);
#endif
    if (!stroke.hasPoint) {
        stroke.x = px;
        stroke.y = py;
        stroke.refineTravel = refineSpacing;
        stroke.hasPoint = true;
        if (stroke.brush == SculptGrab) GrabStart(*stroke.mesh, *view, px, py);
        else Dab(*view, px, py, true);
        FlushSculpt(*stroke.mesh);
        return;
    }
    if (stroke.brush == SculptGrab) {
        GrabMove(*stroke.mesh, px, py);
        FlushSculpt(*stroke.mesh);
        return;
    }
    const float dx = px - stroke.x, dy = py - stroke.y;
    const float distance = sqrtf(DistSq(dx, dy));
    if (distance <= 0.0f) return;
    if (!SculptDyntopo()) {
        const float spacing = (std::max)(1.0f, BrushGet().radiusPx * 0.25f);
        float along = (std::max)(0.0f, spacing - stroke.dabTravel);
        while (along <= distance) {
            const float t = along / distance;
            Dab(*view, stroke.x + dx * t, stroke.y + dy * t, false);
            along += spacing;
        }
        stroke.dabTravel = spacing + distance - along;
        stroke.x = px;
        stroke.y = py;
        FlushSculpt(*stroke.mesh);
        return;
    }
    stroke.dabTravel = 0.0f;
    const float spacing = (std::max)(2.0f, BrushGet().radiusPx * 0.25f);
    if (distance < spacing) return;
    const int count = (std::min)(maxDabs, (int)(distance / spacing));
    const float step = (std::max)(spacing, distance / maxDabs) / distance;
    for (int i = 0; i < count; ++i) {
        stroke.x += dx * step;
        stroke.y += dy * step;
        stroke.refineTravel += distance * step;
        const bool refine = i == count - 1 && stroke.refineTravel >= refineSpacing;
        Dab(*view, stroke.x, stroke.y, refine);
    }
    FlushSculpt(*stroke.mesh);
}

void SculptStrokeEnd() {
    if (stroke.changed && stroke.mesh && W3dObjectLive(stroke.mesh) && stroke.serial == stroke.mesh->serial &&
        stroke.geoVersion == stroke.mesh->geoVersion) {
        if (stroke.mesh->edit) stroke.mesh->edit->RefreshOverlay();
        stroke.mesh->ComputeBorders(false, false);
        if (!stroke.mesh->modifiers.empty()) stroke.mesh->GenerateMeshModified();
    }
    stroke = Stroke();
}
