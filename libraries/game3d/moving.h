#ifndef MOVING_H
#define MOVING_H

#include "shapes3d.h"

#include <optional>
#include <span>

// What both kinds of move and hitDistance use: with a vector<Cuboid>, and with Walls
namespace mssm::moving {

// Rounding errors can make a box that stands on another one seem to overlap it by this much
constexpr double Tiny = 1e-6;

bool isInside(const Cuboid& box, const Cuboid& wall); // by more than a rounding error

void pushOutOf(const Cuboid& wall, Cuboid& box, Sides3d& stopped); // if it's inside

// A long way is done in small steps, so that a fast diagonal move goes past the same walls as a slow one
int numSteps(const Cuboid& box, Vec3d distance);

// Without looking at walls that it starts in
void moveOneStep(Cuboid& box, Vec3d step, std::span<const Cuboid> walls, Sides3d& stopped);

// How far until a ray enters the box between two corners. The direction has a length of 1.
std::optional<double> enterDistance(Vec3d start, Vec3d direction, Vec3d low, Vec3d high);

// How far until a ray hits a triangle, from either side. The direction has a length of 1.
std::optional<double> hitTriangle(Vec3d start, Vec3d direction, Vec3d a, Vec3d b, Vec3d c);

} // namespace mssm::moving

#endif // MOVING_H
