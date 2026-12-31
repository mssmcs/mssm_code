#ifndef SHAPES3D_H
#define SHAPES3D_H

#include "vec3d.h"

#include <initializer_list>
#include <optional>
#include <vector>

namespace mssm {

// A box that is always upright. This is what stops an Object3d, and also what it touches with.
struct Cuboid {
    Vec3d center;
    Vec3d size;
};

struct Sphere {
    Vec3d  center;
    double radius{0};
};

// Do they overlap? Shapes that only share a side don't.
bool touches(const Cuboid& a, const Cuboid& b);
bool touches(const Sphere& a, const Sphere& b);
bool touches(const Cuboid& box, const Sphere& sphere);
bool touches(const Sphere& sphere, const Cuboid& box);

bool contains(const Cuboid& box, Vec3d point);
bool contains(const Sphere& sphere, Vec3d point);

// How far to move the first shape so that it no longer overlaps the second. This is the
// shortest way out, or {0, 0, 0} if they don't overlap.
Vec3d pushOut(const Cuboid& box, const Cuboid& from);
Vec3d pushOut(const Sphere& sphere, const Sphere& from);
Vec3d pushOut(const Sphere& sphere, const Cuboid& from);

// A line that starts somewhere and goes on forever. The direction can have any length except 0.
// rayThrough makes one that goes to what the mouse points at.
struct Ray {
    Vec3d start;
    Vec3d direction;
};

// How far a ray goes before it hits something. Empty if it misses, and 0 if it starts inside.
//
//     if (hitDistance(laser, enemy.box())) { ...
std::optional<double> hitDistance(const Ray& ray, const Cuboid& box);
std::optional<double> hitDistance(const Ray& ray, const Sphere& sphere);
std::optional<double> hitDistance(const Ray& ray, const std::vector<Cuboid>& walls); // the nearest one

// The sides of something that were stopped by a wall. These are directions in the world, no
// matter which way the object faces: right is positive x, top is positive y, and back is
// positive z.
struct Sides3d {
    bool left{false};
    bool right{false};
    bool top{false};
    bool bottom{false};
    bool front{false};
    bool back{false};

    bool any() const { return left || right || top || bottom || front || back; }
};

// Moves a box until a wall stops it, separately in each direction so that it slides along
// walls. It can't jump over a wall, however fast it is. If it starts inside of a wall, it's
// pushed out first. Object3d::update uses this. With thousands of walls, use Walls.
Sides3d move(Cuboid& box, Vec3d distance, const std::vector<Cuboid>& walls);
Sides3d move(Cuboid& box, Vec3d distance, std::initializer_list<Cuboid> walls); // for {}, or a few in braces

} // namespace mssm

#endif // SHAPES3D_H
