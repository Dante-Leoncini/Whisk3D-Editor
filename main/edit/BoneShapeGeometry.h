#ifndef W3D_BONE_SHAPE_GEOMETRY_H
#define W3D_BONE_SHAPE_GEOMETRY_H
#include "objects/Empty.h"
#include "objects/Mesh.h"
#include "objects/MeshResource.h"

// Append the same wire geometry for picking, drawing and the library thumbnail.
inline void BoneShapeLines(Object* shape, const Matrix4& frame, float scale, std::vector<Vector3>& lines, size_t maxEdges=0) {
    if (shape->getType()==ObjectType::mesh) {
        Mesh* mesh=static_cast<Mesh*>(shape);
        const std::vector<int>* edges=W3dMeshEdgesView(mesh);
        if (!edges || edges->empty()) edges=&mesh->looseEdges;
        const size_t count=edges->size()/2;
        // Bound the work of a 64px thumbnail on dense meshes; viewport uses every edge.
        const size_t stride=maxEdges && count>maxEdges ? 1+(count-1)/maxEdges : 1;
        for (size_t i=0; mesh->vertex && i+1<edges->size(); i+=2*stride) {
            const int a=(*edges)[i], b=(*edges)[i+1];
            if (a<0 || b<0 || a>=mesh->vertexSize || b>=mesh->vertexSize) continue;
            const GLfloat* p=mesh->vertex+3*a;
            const GLfloat* q=mesh->vertex+3*b;
            lines.push_back(frame*(Vector3(p[0],p[1],p[2])*scale));
            lines.push_back(frame*(Vector3(q[0],q[1],q[2])*scale));
        }
    } else if (shape->getType()==ObjectType::empty) {
        std::vector<GLfloat> points;
        static_cast<Empty*>(shape)->WireGeometry(points);
        for (size_t i=0;i+2<points.size();i+=3)
            lines.push_back(frame*(Vector3(points[i],points[i+1],points[i+2])*scale));
    }
}
#endif
