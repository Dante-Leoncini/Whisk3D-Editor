#ifndef W3D_GLTF_TRANSFORM_H
#define W3D_GLTF_TRANSFORM_H
#include "math/Quaternion.h"
#include "math/Matrix4.h"
#include "math/Vector3.h"

// Keep the determinant in the scale. A quaternion can only express a proper rotation.
// For collapsed axes, complete the frame from the axes still present in the matrix.
inline Quaternion GltfRotationScale(const Matrix4& matrix, Vector3& scale) {
    Vector3 axes[3];
    int present=0, last=0;
    for (int i=0;i<3;++i) {
        axes[i]=Vector3(matrix.m[4*i],matrix.m[4*i+1],matrix.m[4*i+2]);
        scale[i]=axes[i].Length();
        if (scale[i]>0) { axes[i]=axes[i]*(1.f/scale[i]); ++present; last=i; }
    }
    if (present==3 && Vector3::Cross(axes[0],axes[1]).Dot(axes[2])<0) {
        scale.x=-scale.x; axes[0]=axes[0]*-1.f;
    }
    if (present==1) {
        const Vector3 helper=fabsf(axes[last].x)<.8f ? Vector3(1,0,0) : Vector3(0,1,0);
        axes[(last+1)%3]=Vector3::Cross(axes[last],helper).Normalized();
    }
    if (present==1 || present==2) {
        for (int i=0;i<3;++i)
            if (axes[i].LengthSq()==0) axes[i]=Vector3::Cross(axes[(i+1)%3],axes[(i+2)%3]).Normalized();
    }
    Matrix4 rotation; rotation.Identity();
    if (present) for (int i=0;i<3;++i) for (int r=0;r<3;++r) rotation.m[4*i+r]=axes[i][r];
    return Quaternion::FromMatrix(rotation);
}
#endif
