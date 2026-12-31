#ifndef MATRIX3D_H
#define MATRIX3D_H

// Matrices for model files and bones. Apps don't need this.

#include "linmath.h"
#include "rotation.h"
#include "skinnedvertex.h"
#include "vec3d.h"

namespace mssm {

// A 4 x 4 matrix, stored by column as in glTF files and linmath.h. Unlike a mat4x4, it can be
// copied.
using ModelMatrix = BoneMatrix;

inline constexpr ModelMatrix IdentityMatrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

ModelMatrix operator*(const ModelMatrix& a, const ModelMatrix& b); // does b first, and then a

Vec3d column(const ModelMatrix& m, int i); // 0 to 2 are where x, y and z go, and 3 is where {0, 0, 0} goes
bool  isMirrored(const ModelMatrix& m);

// Scales something, then turns it, and then moves it to pos
void placeMatrix(mat4x4& result, Vec3d pos, const Rotation& rotation, double scale);

Rotation rotationOf(const mat4x4& m); // of a matrix from placeMatrix

// Moves a vertex and its normal. The length of the normal can change.
void transform(Vertex3dUV& vertex, const ModelMatrix& m);

} // namespace mssm

#endif // MATRIX3D_H
