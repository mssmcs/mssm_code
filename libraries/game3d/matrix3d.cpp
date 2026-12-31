#include "matrix3d.h"

#include <algorithm>
#include <cmath>

namespace mssm {

ModelMatrix operator*(const ModelMatrix& a, const ModelMatrix& b)
{
    ModelMatrix result{};
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            for (int i = 0; i < 4; i++) {
                result[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
            }
        }
    }
    return result;
}

Vec3d column(const ModelMatrix& m, int i)
{
    return {m[i * 4], m[i * 4 + 1], m[i * 4 + 2]};
}

bool isMirrored(const ModelMatrix& m)
{
    return dot(column(m, 0), crossProduct(column(m, 1), column(m, 2))) < 0;
}

void transform(Vertex3dUV& vertex, const ModelMatrix& m)
{
    Vec3d x = column(m, 0);
    Vec3d y = column(m, 1);
    Vec3d z = column(m, 2);
    Vec3d p{vertex.pos};
    Vec3d n{vertex.normal};
    vertex.pos = Vec3f{x * p.x + y * p.y + z * p.z + column(m, 3)};

    // This keeps normals at a right angle to the surface when the model is stretched. Swapping
    // a mirrored triangle's corners is up to the caller.
    double sign = isMirrored(m) ? -1 : 1;
    vertex.normal = Vec3f{(crossProduct(y, z) * n.x + crossProduct(z, x) * n.y + crossProduct(x, y) * n.z) * sign};
}

void placeMatrix(mat4x4& result, Vec3d pos, const Rotation& rotation, double scale)
{
    rotation.toMatrix(result);
    for (int column = 0; column < 3; column++) {
        for (int row = 0; row < 3; row++) {
            result[column][row] *= static_cast<float>(scale);
        }
    }
    result[3][0] = static_cast<float>(pos.x);
    result[3][1] = static_cast<float>(pos.y);
    result[3][2] = static_cast<float>(pos.z);
}

Rotation rotationOf(const mat4x4& m)
{
    double scale = std::sqrt(m[0][0] * m[0][0] + m[0][1] * m[0][1] + m[0][2] * m[0][2]);
    auto   at = [&](int row, int column) { return m[column][row] / scale; };

    // Each of these is 4 times the square of a number in the quaternion. Starting with the largest
    // one doesn't divide by something close to 0.
    double w = 1 + at(0, 0) + at(1, 1) + at(2, 2);
    double x = 1 + at(0, 0) - at(1, 1) - at(2, 2);
    double y = 1 - at(0, 0) + at(1, 1) - at(2, 2);
    double z = 1 - at(0, 0) - at(1, 1) + at(2, 2);
    double largest = std::max({w, x, y, z});
    if (largest == w) {
        return Rotation::fromQuaternion(w, at(2, 1) - at(1, 2), at(0, 2) - at(2, 0), at(1, 0) - at(0, 1));
    }
    if (largest == x) {
        return Rotation::fromQuaternion(at(2, 1) - at(1, 2), x, at(0, 1) + at(1, 0), at(0, 2) + at(2, 0));
    }
    if (largest == y) {
        return Rotation::fromQuaternion(at(0, 2) - at(2, 0), at(0, 1) + at(1, 0), y, at(1, 2) + at(2, 1));
    }
    return Rotation::fromQuaternion(at(1, 0) - at(0, 1), at(0, 2) + at(2, 0), at(1, 2) + at(2, 1), z);
}

} // namespace mssm
