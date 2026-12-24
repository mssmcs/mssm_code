#include "shapes3d.h"

#include <algorithm>
#include <cmath>

namespace mssm {

namespace {

// Rounding errors can make a box that stands on another one seem to overlap it by this much
constexpr double Tiny = 1e-6;

constexpr double Vec3d::* Axes[] = {&Vec3d::x, &Vec3d::y, &Vec3d::z};

Vec3d closestPoint(const Cuboid& box, Vec3d p)
{
    for (auto axis : Axes) {
        p.*axis = std::clamp(p.*axis, box.center.*axis - box.size.*axis / 2, box.center.*axis + box.size.*axis / 2);
    }
    return p;
}

// How deep they are in each other along one axis. Negative is the gap between them.
double overlap(const Cuboid& a, const Cuboid& b, double Vec3d::* axis)
{
    return (a.size.*axis + b.size.*axis) / 2 - std::abs(a.center.*axis - b.center.*axis);
}

bool overlaps(const Cuboid& a, const Cuboid& b, double tolerance)
{
    return std::ranges::all_of(Axes, [&](auto axis) { return overlap(a, b, axis) > tolerance; });
}

// Moves the box along one axis until a wall stops it. Returns true if one did.
bool moveAlong(Cuboid& box, double Vec3d::* axis, double distance, const std::vector<Cuboid>& walls)
{
    bool stopped = false;
    for (const Cuboid& wall : walls) {
        bool isBeside = std::ranges::any_of(Axes, [&](auto other) { return other != axis && overlap(box, wall, other) <= Tiny; });
        double toWall = wall.center.*axis - box.center.*axis;
        if (isBeside || toWall * distance <= 0) {
            continue; // it isn't in the way
        }
        double gap = -overlap(box, wall, axis);
        if (gap >= -Tiny && gap < std::abs(distance)) {
            distance = std::copysign(std::max(gap, 0.0), distance);
            stopped = true;
        }
    }
    box.center.*axis += distance;
    return stopped;
}

} // namespace

bool touches(const Cuboid& a, const Cuboid& b)
{
    return overlaps(a, b, 0);
}

bool touches(const Sphere& a, const Sphere& b)
{
    return (a.center - b.center).magnitude() < a.radius + b.radius;
}

bool touches(const Cuboid& box, const Sphere& sphere)
{
    return (sphere.center - closestPoint(box, sphere.center)).magnitude() < sphere.radius;
}

bool touches(const Sphere& sphere, const Cuboid& box)
{
    return touches(box, sphere);
}

bool contains(const Cuboid& box, Vec3d point)
{
    return std::ranges::all_of(Axes, [&](auto axis) {
        return point.*axis >= box.center.*axis - box.size.*axis / 2 && point.*axis < box.center.*axis + box.size.*axis / 2;
    });
}

bool contains(const Sphere& sphere, Vec3d point)
{
    return (point - sphere.center).magnitude() < sphere.radius;
}

Vec3d pushOut(const Cuboid& box, const Cuboid& from)
{
    if (!touches(box, from)) {
        return {0, 0, 0};
    }
    // Up is first, so it's chosen if every way is as good
    auto shortest = std::ranges::min({&Vec3d::y, &Vec3d::x, &Vec3d::z}, {}, [&](auto axis) { return overlap(box, from, axis); });
    Vec3d way;
    way.*shortest = overlap(box, from, shortest) * (box.center.*shortest < from.center.*shortest ? -1 : 1);
    return way;
}

Vec3d pushOut(const Sphere& sphere, const Sphere& from)
{
    if (!touches(sphere, from)) {
        return {0, 0, 0};
    }
    Vec3d  away = sphere.center - from.center;
    double distance = away.magnitude();
    double overlap = sphere.radius + from.radius - distance;
    if (distance == 0) {
        return {0, overlap, 0}; // every direction is as good, so go up
    }
    return away * (overlap / distance);
}

Vec3d pushOut(const Sphere& sphere, const Cuboid& from)
{
    if (!touches(sphere, from)) {
        return {0, 0, 0};
    }
    Vec3d  away = sphere.center - closestPoint(from, sphere.center);
    double distance = away.magnitude();
    if (distance == 0) {
        // The center is inside the box, so leave through the nearest side
        double width = 2 * sphere.radius;
        return pushOut(Cuboid{sphere.center, {width, width, width}}, from);
    }
    return away * ((sphere.radius - distance) / distance);
}

Sides3d move(Cuboid& box, Vec3d distance, const std::vector<Cuboid>& walls)
{
    Sides3d stopped;

    for (const Cuboid& wall : walls) {
        if (overlaps(box, wall, Tiny)) {
            Vec3d way = pushOut(box, wall);
            box.center += way;
            stopped.bottom |= way.y > 0;
            stopped.top |= way.y < 0;
        }
    }

    // Small steps, so that a fast diagonal move goes past the same walls as a slow one
    double longest = std::max({std::abs(distance.x), std::abs(distance.y), std::abs(distance.z)});
    double shortest = std::min({box.size.x, box.size.y, box.size.z});
    int    steps = shortest > 0 ? static_cast<int>(std::clamp(std::ceil(longest / (shortest / 2)), 1.0, 100.0)) : 1;
    Vec3d  step = distance / steps;

    for (int i = 0; i < steps; i++) {
        if (moveAlong(box, &Vec3d::x, step.x, walls)) {
            (step.x > 0 ? stopped.right : stopped.left) = true;
        }
        if (moveAlong(box, &Vec3d::z, step.z, walls)) {
            (step.z > 0 ? stopped.back : stopped.front) = true;
        }
        if (moveAlong(box, &Vec3d::y, step.y, walls)) {
            (step.y > 0 ? stopped.top : stopped.bottom) = true;
        }
    }
    return stopped;
}

} // namespace mssm
