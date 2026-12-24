#include "shapes2d.h"

#include <algorithm>
#include <cmath>

namespace mssm {

namespace {

Vec2d closestPoint(const Box& box, Vec2d p)
{
    return {std::clamp(p.x, box.corner.x, box.corner.x + box.w), std::clamp(p.y, box.corner.y, box.corner.y + box.h)};
}

} // namespace

bool touches(const Box& a, const Box& b)
{
    return a.corner.x < b.corner.x + b.w && b.corner.x < a.corner.x + a.w &&
           a.corner.y < b.corner.y + b.h && b.corner.y < a.corner.y + a.h;
}

bool touches(const Circle& a, const Circle& b)
{
    return (a.center - b.center).magnitude() < a.radius + b.radius;
}

bool touches(const Box& box, const Circle& circle)
{
    return (circle.center - closestPoint(box, circle.center)).magnitude() < circle.radius;
}

bool touches(const Circle& circle, const Box& box)
{
    return touches(box, circle);
}

bool contains(const Box& box, Vec2d point)
{
    return point.x >= box.corner.x && point.x < box.corner.x + box.w &&
           point.y >= box.corner.y && point.y < box.corner.y + box.h;
}

bool contains(const Circle& circle, Vec2d point)
{
    return (point - circle.center).magnitude() < circle.radius;
}

Vec2d pushOut(const Box& box, const Box& from)
{
    if (!touches(box, from)) {
        return {0, 0};
    }
    double left  = from.corner.x - (box.corner.x + box.w); // negative
    double right = from.corner.x + from.w - box.corner.x;
    double up    = from.corner.y - (box.corner.y + box.h); // negative
    double down  = from.corner.y + from.h - box.corner.y;

    double x = -left < right ? left : right;
    double y = -up < down ? up : down;
    return std::abs(x) < std::abs(y) ? Vec2d{x, 0} : Vec2d{0, y};
}

Vec2d pushOut(const Circle& circle, const Circle& from)
{
    if (!touches(circle, from)) {
        return {0, 0};
    }
    Vec2d  away = circle.center - from.center;
    double distance = away.magnitude();
    double overlap = circle.radius + from.radius - distance;
    if (distance == 0) {
        return {0, -overlap}; // every direction is as good, so go up
    }
    return away * (overlap / distance);
}

Vec2d pushOut(const Circle& circle, const Box& from)
{
    if (!touches(circle, from)) {
        return {0, 0};
    }
    Vec2d  away = circle.center - closestPoint(from, circle.center);
    double distance = away.magnitude();
    if (distance == 0) {
        // The center is inside the box, so leave through the nearest side
        double r = circle.radius;
        return pushOut(Box{circle.center - Vec2d{r, r}, 2 * r, 2 * r}, from);
    }
    return away * ((circle.radius - distance) / distance);
}

} // namespace mssm
