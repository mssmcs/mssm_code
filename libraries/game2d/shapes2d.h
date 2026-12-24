#ifndef SHAPES2D_H
#define SHAPES2D_H

#include "vec2d.h"

namespace mssm {

// Always upright. corner is the top left.
struct Box {
    Vec2d  corner;
    double w{0};
    double h{0};

    Vec2d center() const { return {corner.x + w / 2, corner.y + h / 2}; }
};

struct Circle {
    Vec2d  center;
    double radius{0};
};

// Do they overlap? Shapes that only share an edge don't.
bool touches(const Box& a, const Box& b);
bool touches(const Circle& a, const Circle& b);
bool touches(const Box& box, const Circle& circle);
bool touches(const Circle& circle, const Box& box);

bool contains(const Box& box, Vec2d point);
bool contains(const Circle& circle, Vec2d point);

// How far to move the first shape so that it no longer overlaps the second. This is the
// shortest way out, or {0, 0} if they don't overlap.
Vec2d pushOut(const Box& box, const Box& from);
Vec2d pushOut(const Circle& circle, const Circle& from);
Vec2d pushOut(const Circle& circle, const Box& from);

} // namespace mssm

#endif // SHAPES2D_H
