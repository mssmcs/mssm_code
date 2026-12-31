#include "boxtree.h"

#include <algorithm>
#include <limits>

namespace mssm {

namespace {
constexpr uint32_t MaxInLeaf = 8; // looking at a few things is as fast as looking at more nodes
}

BoxTree::BoxTree(const std::vector<Corners>& boxes)
{
    order.resize(boxes.size());
    for (uint32_t i = 0; i < order.size(); i++) {
        order[i] = i;
    }
    if (!boxes.empty()) {
        addNode(boxes, 0, static_cast<uint32_t>(boxes.size()));
    }
}

void BoxTree::addNode(const std::vector<Corners>& boxes, uint32_t first, uint32_t count)
{
    constexpr double Most = std::numeric_limits<double>::infinity();
    Node  node{{{Most, Most, Most}, {-Most, -Most, -Most}}, first, count, 0};
    Vec3d least = node.box.low; // of the centers, times 2
    Vec3d most = node.box.high;
    auto  numbers = order.begin() + first;
    for (auto i = numbers; i != numbers + count; ++i) {
        const auto& [low, high] = boxes[*i];
        for (auto axis : {&Vec3d::x, &Vec3d::y, &Vec3d::z}) {
            node.box.low.*axis = std::min(node.box.low.*axis, low.*axis);
            node.box.high.*axis = std::max(node.box.high.*axis, high.*axis);
            least.*axis = std::min(least.*axis, low.*axis + high.*axis);
            most.*axis = std::max(most.*axis, low.*axis + high.*axis);
        }
    }

    size_t self = nodes.size();
    nodes.push_back(node);
    if (count <= MaxInLeaf) {
        return;
    }

    // Half of them on each side, across the direction in which they're spread the most. That works
    // for any shape, and no matter how far apart they are.
    Vec3d    spread = most - least;
    auto     widest = std::ranges::max({&Vec3d::x, &Vec3d::y, &Vec3d::z}, {}, [&](auto axis) { return spread.*axis; });
    auto     center = [&](uint32_t i) { return boxes[i].low.*widest + boxes[i].high.*widest; };
    uint32_t half = count / 2;
    std::nth_element(numbers, numbers + half, numbers + count, [&](uint32_t a, uint32_t b) { return center(a) < center(b); });
    addNode(boxes, first, half);
    nodes[self].second = static_cast<uint32_t>(nodes.size());
    addNode(boxes, first + half, count - half);
}

} // namespace mssm
