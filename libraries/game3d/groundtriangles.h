#ifndef GROUNDTRIANGLES_H
#define GROUNDTRIANGLES_H

#include "boxtree.h"
#include "vec3d.h"

#include <optional>
#include <vector>

namespace mssm {

// The triangles of a landscape, for Walls::addGround. Each landscape sorts its own triangles, so
// another one can come and go without sorting them again.
class GroundTriangles
{
    struct Triangle {
        Vec3d a, b, c;
        Vec3d normal; // length 1, or 0 if the triangle has no area
    };
    std::vector<Triangle> triangles;
    BoxTree               tree;
    friend class SolidLand;

public:
    explicit GroundTriangles(const std::vector<Vec3d>& corners); // 3 for each triangle, counterclockwise from its front

    struct Place {
        double height;
        Vec3d  normal;
    };

    // The highest place at x and z that isn't above maxHeight. Only triangles that face up count.
    std::optional<Place> highest(double x, double z, double maxHeight) const;

    // The front of a triangle that's in the way from one place to another. Returns its normal.
    std::optional<Vec3d> inTheWay(Vec3d from, Vec3d to) const;

    std::optional<double> hitDistance(Vec3d start, Vec3d direction) const; // from both sides. The direction has a length of 1.
};

} // namespace mssm

#endif // GROUNDTRIANGLES_H
