#include "object3d.h"

#include <cmath>

namespace mssm {

Object3d::Object3d(const Model& model, Vec3d pos) : model{model}, pos{pos}
{
}

void Object3d::update(double seconds)
{
    pos += velocity * seconds;
}

void Object3d::draw(Canvas3d& g) const
{
    mat4x4 matrix;
    rotation.toMatrix(matrix);
    for (int column = 0; column < 3; column++) {
        for (int row = 0; row < 3; row++) {
            matrix[column][row] *= static_cast<float>(scale);
        }
    }
    matrix[3][0] = static_cast<float>(pos.x);
    matrix[3][1] = static_cast<float>(pos.y);
    matrix[3][2] = static_cast<float>(pos.z);
    model.draw(g, matrix, {tint, glows});
}

void Object3d::turnLeft(double angle)
{
    rotation = rotation * Rotation::around({0, 1, 0}, angle);
}

void Object3d::tipUp(double angle)
{
    rotation = rotation * Rotation::around({1, 0, 0}, angle);
}

void Object3d::rollRight(double angle)
{
    rotation = rotation * Rotation::around({0, 0, -1}, angle);
}

void Object3d::turnToward(Vec3d target)
{
    Vec3d way = target - pos;
    double alongGround = std::hypot(way.x, way.z);
    if (alongGround == 0 && way.y == 0) {
        return; // it's already there
    }
    double yaw = alongGround > 0 ? std::atan2(-way.x, -way.z) : rotation.yaw();
    rotation = Rotation::yawPitchRoll(yaw, std::atan2(way.y, alongGround));
}

} // namespace mssm
