#ifndef VRM_CONSTRAINT_H
#define VRM_CONSTRAINT_H
// VRMC_node_constraint (VRM 1.0), copiado tal cual al importar y al exportar. Whisk3D todavia no lo evalua.
// Los datos viven en W3dVrmData::constraints (animation/W3dVrm.h): se guardan en el .w3d y siguen al armature.
// Este archivo solo arma el JSON del nodo.
#include <string>
struct W3dVrmConstraint;

// el contenido de "VRMC_node_constraint" de un nodo ({"specVersion":...,"constraint":{...}}); sourceNode = indice de nodo
std::string W3dVrmConstraintJson(const W3dVrmConstraint& c, int sourceNode);
#endif
