#ifndef W3D_BONE_DISPLAY_H
#define W3D_BONE_DISPLAY_H

#include "math/Vector3.h"
#include <vector>

class Armature;
class Viewport3D;

// Coordinates in armature space, shared by drawing and hit testing.
struct BoneDisplayGeometry {
    std::vector<Vector3> lines, triangles;
};
void BoneBuildDisplay(Armature* arm, int index, bool posed, BoneDisplayGeometry& geometry);
int BonePickDisplay(Viewport3D* view, Armature* arm, float x, float y, bool posed, bool tips, int* mask);
#endif
