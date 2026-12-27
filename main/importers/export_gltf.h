#ifndef EXPORT_GLTF_H
#define EXPORT_GLTF_H

#include <string>
#include <vector>

class Mesh;

// ORDEN CANONICO de las caras de una malla al exportarla a glTF: los indices de m->faces3d en el MISMO
// orden en que ExportGLTF emite sus triangulos (por mesh part ascendente y, dentro de cada uno, en orden
// de faces3d; se saltean las caras de menos de 3 corners y las de 'mat' fuera de rango cuentan como 0).
// La usa el propio exportador. La compartia con el bloque "topologia" del .w3d, que ya no se escribe
// (la geometria va en .w3dm, con los poligonos nativos); el LECTOR de ese bloque la sigue necesitando
// para MIGRAR los proyectos viejos, asi que el criterio de emision no se puede cambiar solo.
void OrderFacesGLB(const Mesh* m, std::vector<int>& order);

// Exporta la escena (o solo lo seleccionado) a glTF 2.0. Es el INVERSO del importador (import_gltf.cpp):
// malla en BIND pose + skin (JOINTS/WEIGHTS + inverseBindMatrices) + huesos (nodos TRS) + animaciones
// (samplers TRS por hueso). NO hornea el skinning: exporta el rig y sus clips.
//   binary=false -> .gltf (JSON con geometría e imágenes embebidas en base64)
//   binary=true  -> .glb (contenedor binario con geometría e imágenes en el chunk BIN)
bool ExportGLTF(const std::string& filepath, bool selectedOnly, bool binary);
bool ExportGLTF(const std::string& filepath, bool selectedOnly, bool binary, bool compress);

// VRM 0.x: GLB + extension VRM (humanoid por nombre de hueso, expresiones = shape keys, springs). Necesita armature.
bool ExportVRM(const std::string& filepath, bool selectedOnly);
bool ExportVRM1(const std::string& filepath, bool selectedOnly);

#endif // EXPORT_GLTF_H
