#include "io/W3dNodes.h"
#include <math.h>                  // floorf (celda = 1 + floor(indice), como la VisZone)
#include "objects/Mesh.h"
#include "objects/Objects.h"
#include "objects/Camera.h"        // CameraActive + FindObjectByName (riel de la camara)
#include "objects/Curve.h"         // el path "de verdad": el riel (FindNearest)
#include "objects/Culling.h"       // metodo Riel: hijos-objetos por nodo (listRender cacheada)
#include "edit/Modifier.h"         // pathName / onlyCameraActive / sectorPVS
#include "edit/MeshEdit.h"         // W3dPVSSync (materializa el sector, idempotente)
#include "ViewPorts/ViewPort3D.h" // Viewport3DActive->ViewCam(): la vista libre del editor

// nodo (0-based) mas cercano al ojo sobre el path. Curve: FindNearest (lineal, ~1000 nodos
// = trivial). Malla de aristas (Add > Path): lineal sobre sus vertices, mismo criterio.
// El ojo se lleva al espacio del path restando su posicion global (mismo contrato que
// Camera::UpdatePosition con el riel: traslacion, sin rotacion).
static int NearestNode(Object* path, const Vector3& eye, const std::vector<char>* branchesOn) {
    Vector3 local = eye - path->GetGlobalPosition();
    if (path->getType() == ObjectType::curve)
        return ((Curve*)path)->FindNearestFiltered(local, branchesOn);   // solo las ramas habilitadas
    if (path->getType() == ObjectType::mesh) {
        Mesh* pm = (Mesh*)path;
        if (!pm->vertex || pm->vertexSize < 1) return -1;
        int best = -1; float md = 3.4e38f;
        for (int i = 0; i < pm->vertexSize; i++) {
            float dx = pm->vertex[i*3] - local.x, dy = pm->vertex[i*3+1] - local.y, dz = pm->vertex[i*3+2] - local.z;
            float d = dx*dx + dy*dy + dz*dz;
            if (d < md) { md = d; best = i; }
        }
        return best;
    }
    return -1;
}

// El nodo del path para un OJO que es LA CAMARA ACTIVA: si la camara viaja sobre ESE
// mismo riel, su railIndex es la verdad exacta (el que UpdatePosition dejo al pararse;
// mismo contrato que la VisZone vieja: celda = 1 + floor(indice)). La busqueda por
// cercania queda de fallback (camara en otro riel, vista libre, path de aristas): la
// posicion real lleva offsetRail y el nearest puede errarle por nodos ENTEROS justo
// en los bordes fino/lejos de la SLST -> triangulos de mas y agujeros.
static int CameraNodeInPath(Object* path) {
    if (!CameraActive || !CameraActive->Rail) return -1;
    if ((Object*)CameraActive->Rail != path) return -1;
    float idx = CameraActive->railIndex;
    if (idx < 0.0f) return -1;
    return (int)floorf(idx);
}

extern bool PlayAnimation;

static bool ResolveEye(bool byCamera, Vector3& eye) {
    if (byCamera) {
        if (!CameraActive) return false;
        eye = CameraActive->GetGlobalPosition();
    } else {
        if (!Viewport3DActive) return false;
        eye = Viewport3DActive->ViewCam().pos;
    }
    return true;
}

static bool UpdateRailChildren(Culling* culling) {
    if (culling->method != Culling::Rail || culling->railName.empty() ||
        !W3dAttachedTo(culling, SceneCollection)) return false;

    const bool byCamera = culling->onlyCameraActive || PlayAnimation;
    Vector3 eye;
    if (!ResolveEye(byCamera, eye)) return false;
    Object* rail = W3dFindNameFrom(culling, culling->railName, SceneCollection);
    if (!rail || rail->getType() != ObjectType::curve) return false;

    int node = byCamera ? CameraNodeInPath(rail) : -1;
    if (node < 0) node = static_cast<Curve*>(rail)->FindNearestFiltered(eye - rail->GetGlobalPosition(), NULL);
    return node >= 0 && culling->RailApplyNode(node + 1);
}

static bool UpdateMeshSectors(Mesh* mesh) {
    bool changed = false;
    for (size_t k = 0; k < mesh->modifiers.size(); ++k) {
        Modifier* mod = mesh->modifiers[k];
        if (!mod || mod->type != ModifierType::CullingTri || mod->pathName.empty() || !mod->showViewport) continue;
        // En pausa se conserva el nodo manual si el modificador sigue la cámara activa.
        const bool byCamera = mod->onlyCameraActive;
        if (byCamera && !PlayAnimation) continue;
        if (!W3dAttachedTo(mesh, SceneCollection)) return false;
        Vector3 eye;
        if (!ResolveEye(byCamera, eye)) continue;
        Object* path = W3dFindNameFrom(mesh, mod->pathName, SceneCollection);
        if (!path) continue;

        int node = byCamera ? CameraNodeInPath(path) : -1;
        if (node < 0) node = NearestNode(path, eye, &mod->branchesOn);
        if (node < 0 || mod->sectorPVS == node + 1) continue;
        mod->sectorPVS = node + 1;
        W3dPVSSync(mesh);
        changed = true;
    }
    return changed;
}

bool W3dOcclusionTick() {
    if (!SceneCollection) return false;
    bool changed = false;
    const std::vector<Object*>& cullings = W3dLiveOfType(ObjectType::culling);
    for (size_t i = 0; i < cullings.size(); ++i)
        if (UpdateRailChildren(static_cast<Culling*>(cullings[i]))) changed = true;
    const std::vector<Object*>& meshes = W3dLiveOfType(ObjectType::mesh);
    for (size_t i = 0; i < meshes.size(); ++i)
        if (UpdateMeshSectors(static_cast<Mesh*>(meshes[i]))) changed = true;
    return changed;
}
