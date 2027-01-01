#include "groundtriangles.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mssm {

namespace {

// So that nothing falls through between two triangles that share a side
constexpr double Overlap = 1e-9;

} // namespace

GroundTriangles::GroundTriangles(const std::vector<Vec3d>& corners)
{
    std::vector<BoxTree::Corners> boxes;
    for (size_t i = 0; i + 2 < corners.size(); i += 3) {
        const Vec3d& a = corners[i];
        const Vec3d& b = corners[i + 1];
        const Vec3d& c = corners[i + 2];
        Vec3d  across = crossProduct(b - a, c - a);
        double length = across.magnitude();
        if (length == 0) {
            continue; // nothing can stand on it or hit it
        }
        triangles.push_back({a, b, c, across / length});
        boxes.push_back({{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})},
                         {std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})}});
    }
    tree = BoxTree(boxes);
}

std::optional<GroundTriangles::Place> GroundTriangles::highest(double x, double z, double maxHeight) const
{
    constexpr double Lowest = -std::numeric_limits<double>::infinity();
    std::optional<Place> best;
    tree.visit({{x, Lowest, z}, {x, maxHeight, z}}, [&](uint32_t i) {
        const auto& [a, b, c, normal] = triangles[i];
        if (normal.y <= 0) {
            return;
        }
        // How much of each corner there is at x and z, as seen from above. They add up to 1.
        double area = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
        double partA = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / area;
        double partB = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / area;
        double partC = 1 - partA - partB;
        if (!(partA >= -Overlap && partB >= -Overlap && partC >= -Overlap)) {
            return;
        }
        double height = partA * a.y + partB * b.y + partC * c.y;
        if (height > maxHeight) {
            return;
        }
        // Where two of them meet, the flatter one counts, so it's possible to stand right at the
        // foot of a steep slope
        bool isSame = best && std::abs(height - best->height) <= moving::Tiny;
        if (!best || (isSame ? normal.y > best->normal.y : height > best->height)) {
            best = {height, normal};
        }
    });
    return best;
}

std::optional<Vec3d> GroundTriangles::inTheWay(Vec3d from, Vec3d to) const
{
    Vec3d  way = to - from;
    double length = way.magnitude();
    if (length == 0) {
        return std::nullopt;
    }
    Vec3d                 direction = way / length;
    std::optional<double> nearest;
    Vec3d                 normal;
    BoxTree::Corners      box{{std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z)},
                              {std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z)}};
    tree.visit(box, [&](uint32_t i) {
        const Triangle& t = triangles[i];
        if (dot(direction, t.normal) >= 0) {
            return; // it's on the way out, not in
        }
        auto distance = moving::hitTriangle(from, direction, t.a, t.b, t.c);
        if (distance && *distance <= length && (!nearest || *distance < *nearest)) {
            nearest = distance;
            normal = t.normal;
        }
    });
    return nearest ? std::optional{normal} : std::nullopt;
}

std::optional<double> GroundTriangles::hitDistance(Vec3d start, Vec3d direction) const
{
    return tree.nearest(start, direction, [&](uint32_t i) { return moving::hitTriangle(start, direction, triangles[i].a, triangles[i].b, triangles[i].c); });
}

} // namespace mssm
