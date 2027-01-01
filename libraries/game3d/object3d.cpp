#include "object3d.h"

#include <cmath>

#include "matrix3d.h"

namespace mssm {

Object3d::Object3d(const Model& model, Vec3d pos) : model{model}, animator{model.parts->skeleton}, pos{pos}
{
}

void Object3d::update(double seconds)
{
    pos += velocity * seconds;
    animator.update(seconds, animationSpeed);
}

Sides3d Object3d::update(double seconds, const std::vector<Cuboid>& walls)
{
    Cuboid  moved = box();
    Sides3d stopped = move(moved, velocity * seconds, walls);
    return finishUpdate(seconds, moved, stopped);
}

Sides3d Object3d::update(double seconds, const Walls& walls)
{
    Cuboid  moved = box();
    Sides3d stopped = move(moved, velocity * seconds, walls);
    return finishUpdate(seconds, moved, stopped);
}

Sides3d Object3d::update(double seconds, std::initializer_list<Cuboid> walls)
{
    return update(seconds, std::vector<Cuboid>(walls));
}

Sides3d Object3d::finishUpdate(double seconds, const Cuboid& moved, Sides3d stopped)
{
    pos = moved.center;
    animator.update(seconds, animationSpeed);

    if (stopped.left || stopped.right) {
        velocity.x = 0;
    }
    if (stopped.top || stopped.bottom) {
        velocity.y = 0;
    }
    if (stopped.front || stopped.back) {
        velocity.z = 0;
    }
    return stopped;
}

std::vector<Vec3d> Object3d::triangleCorners() const
{
    const auto&        parts = *model.parts;
    Rotation           turn = rotation * Rotation::yawPitchRoll(model.yaw, 0);
    std::vector<Vec3d> corners;
    corners.reserve(parts.triangles.size());
    for (uint32_t index : parts.triangles) {
        corners.push_back(pos + turn * (Vec3d{parts.corners[index]} * scale));
    }
    return corners;
}

Sphere Object3d::sphere() const
{
    Vec3d s = size() * hitScale;
    return {pos, (s.x + s.y + s.z) / 6};
}

bool Object3d::touches(const Object3d& other) const
{
    return mssm::touches(box(), other.box());
}

void Object3d::draw(Canvas3d& g) const
{
    mat4x4 matrix;
    placeMatrix(matrix, pos, rotation, scale);
    auto bones = animator.matrices();
    model.draw(g, matrix, {.tint = tint, .glows = glows, .glowAmount = glowAmount, .roughness = roughness, .metal = metal, .bones = bones, .sway = sway});
}

void Object3d::play(const std::string& animation)
{
    animator.play(animation);
}

void Object3d::playOnce(const std::string& animation)
{
    animator.playOnce(animation);
}

bool Object3d::isPlayingOnce() const
{
    return animator.isPlayingOnce();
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
