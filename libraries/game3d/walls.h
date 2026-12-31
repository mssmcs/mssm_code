#ifndef WALLS_H
#define WALLS_H

#include "shapes3d.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mssm {

// Boxes that stop things, like a vector<Cuboid>, but it only looks at those nearby. With
// thousands of them, that's much faster:
//
//     Walls walls;
//     walls.add({{0, -1, 0}, {400, 2, 400}}); // the ground
//     for (const Object3d& rock : rocks) {
//         walls.add(rock.box());
//     }
//
//     while (g.draw()) {
//         // ...
//         player.update(seconds, walls);
//     }
//
// It's for walls that stay where they are. After more are added, the next use takes longer,
// because it sorts all of them by where they are. So it's best to add them before the loop.
class Walls
{
    // A tree. Each node has all of the walls in a region, and its two children have half of them each.
    struct Node {
        Vec3d    low; // the corners of a box around its walls
        Vec3d    high;
        uint32_t first; // in order
        uint32_t count;
        uint32_t second; // its second child, or 0 if it has none. The first one is the next node.
    };

    std::vector<Cuboid> walls; // as they were added
    // These are made when they're needed
    mutable std::vector<uint32_t> order; // indices of walls. Those of a node are together.
    mutable std::vector<Node>     nodes;

    void sort() const;
    void addNode(uint32_t first, uint32_t count) const;

    template <typename TFound>
    void visit(Vec3d low, Vec3d high, const TFound& found) const;

    friend Sides3d move(Cuboid& box, Vec3d distance, const Walls& walls);
    friend std::optional<double> hitDistance(const Ray& ray, const Walls& walls);

public:
    void add(const Cuboid& wall);
    void clear(); // removes all of them

    size_t size() const { return walls.size(); }

    std::vector<Cuboid> near(const Cuboid& box) const; // those that touch it, in the order they were added
};

// These do the same as with a vector<Cuboid>
Sides3d move(Cuboid& box, Vec3d distance, const Walls& walls);
std::optional<double> hitDistance(const Ray& ray, const Walls& walls);

} // namespace mssm

#endif // WALLS_H
