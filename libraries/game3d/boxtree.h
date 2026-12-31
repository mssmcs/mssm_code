#ifndef BOXTREE_H
#define BOXTREE_H

#include "moving.h"
#include "vec3d.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace mssm {

// Finds the things near a place or along a ray without looking at all of them. Walls and Ground
// use this. It only knows the box around each thing, and gives back its number.
class BoxTree
{
public:
    struct Corners {
        Vec3d low;
        Vec3d high;
    };

private:
    // A node has all of the things in a region, and its two children have half of them each
    struct Node {
        Corners  box;   // around its things
        uint32_t first; // in order
        uint32_t count;
        uint32_t second; // its second child, or 0 if it has none. The first one is the next node.
    };

    // Each level has half as many things in a node, so there are at most 32 levels, and one node of
    // each has to wait while the others are searched
    static constexpr int MaxWaiting = 40;

    std::vector<uint32_t> order; // the numbers of the things. Those of a node are together.
    std::vector<Node>     nodes;

    void addNode(const std::vector<Corners>& boxes, uint32_t first, uint32_t count);

public:
    BoxTree() = default;
    explicit BoxTree(const std::vector<Corners>& boxes);

    bool empty() const { return nodes.empty(); }

    // Calls found with the number of each thing that could be in the box. A few others are among them.
    template <typename TFound>
    void visit(const Corners& box, const TFound& found) const;

    // The nearest one along a ray, whose direction has a length of 1. distanceTo gets the number of a
    // thing, and returns how far it is until the ray hits it, or nothing if it misses.
    template <typename TDistance>
    std::optional<double> nearest(Vec3d start, Vec3d direction, const TDistance& distanceTo) const;
};

template <typename TFound>
void BoxTree::visit(const Corners& box, const TFound& found) const
{
    uint32_t waiting[MaxWaiting];
    int      numWaiting = 0;
    if (!nodes.empty()) {
        waiting[numWaiting++] = 0;
    }
    while (numWaiting > 0) {
        uint32_t    index = waiting[--numWaiting];
        const Node& node = nodes[index];
        if (node.box.low.x > box.high.x || node.box.high.x < box.low.x || node.box.low.y > box.high.y || node.box.high.y < box.low.y
            || node.box.low.z > box.high.z || node.box.high.z < box.low.z) {
            continue;
        }
        if (node.second == 0) {
            for (uint32_t i = node.first; i < node.first + node.count; i++) {
                found(order[i]);
            }
        }
        else {
            waiting[numWaiting++] = node.second;
            waiting[numWaiting++] = index + 1;
        }
    }
}

template <typename TDistance>
std::optional<double> BoxTree::nearest(Vec3d start, Vec3d direction, const TDistance& distanceTo) const
{
    struct Waiting {
        uint32_t node;
        double   distance;
    };
    Waiting waiting[MaxWaiting];
    int     numWaiting = 0;
    auto    distanceToNode = [&](uint32_t node) { return moving::enterDistance(start, direction, nodes[node].box.low, nodes[node].box.high); };
    if (!nodes.empty()) {
        if (auto distance = distanceToNode(0)) {
            waiting[numWaiting++] = {0, *distance};
        }
    }

    std::optional<double> nearest;
    while (numWaiting > 0) {
        auto [index, distance] = waiting[--numWaiting];
        if (nearest && distance >= *nearest) {
            continue; // everything in there is farther away
        }
        const Node& node = nodes[index];
        if (node.second == 0) {
            for (uint32_t i = node.first; i < node.first + node.count; i++) {
                std::optional<double> hit = distanceTo(order[i]);
                if (hit && (!nearest || *hit < *nearest)) {
                    nearest = hit;
                }
            }
            continue;
        }
        // The nearer child is last, so it's next
        auto a = distanceToNode(index + 1);
        auto b = distanceToNode(node.second);
        if (a && b && *a < *b) {
            waiting[numWaiting++] = {node.second, *b};
            waiting[numWaiting++] = {index + 1, *a};
        }
        else {
            if (a) {
                waiting[numWaiting++] = {index + 1, *a};
            }
            if (b) {
                waiting[numWaiting++] = {node.second, *b};
            }
        }
    }
    return nearest;
}

} // namespace mssm

#endif // BOXTREE_H
