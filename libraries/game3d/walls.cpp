#include "walls.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "modelcopies.h"
#include "moving.h"

namespace mssm {

namespace {

constexpr uint32_t MaxInLeaf = 8; // looking at a few walls is as fast as looking at more nodes

Vec3d lowCorner(const Cuboid& box)
{
    return box.center - box.size / 2;
}

Vec3d highCorner(const Cuboid& box)
{
    return box.center + box.size / 2;
}

} // namespace

void Walls::add(const Cuboid& wall)
{
    walls.push_back(wall);
    nodes.clear();
}

void Walls::add(const ModelCopies& copies)
{
    add(copies.boxes());
}

void Walls::add(const ModelCopies& copies, const Cuboid& part)
{
    add(copies.boxes(part));
}

void Walls::add(const std::vector<Cuboid>& more)
{
    walls.insert(walls.end(), more.begin(), more.end());
    nodes.clear();
}

void Walls::clear()
{
    walls.clear();
    nodes.clear();
}

void Walls::sort() const
{
    if (!nodes.empty() || walls.empty()) {
        return;
    }
    order.resize(walls.size());
    for (uint32_t i = 0; i < order.size(); i++) {
        order[i] = i;
    }
    addNode(0, static_cast<uint32_t>(walls.size()));
}

void Walls::addNode(uint32_t first, uint32_t count) const
{
    constexpr double Most = std::numeric_limits<double>::infinity();
    Node  node{{Most, Most, Most}, {-Most, -Most, -Most}, first, count, 0};
    Vec3d leastCenter = node.low;
    Vec3d mostCenter = node.high;
    auto  indices = order.begin() + first;
    for (auto i = indices; i != indices + count; ++i) {
        const Cuboid& wall = walls[*i];
        Vec3d low = lowCorner(wall);
        Vec3d high = highCorner(wall);
        for (auto axis : {&Vec3d::x, &Vec3d::y, &Vec3d::z}) {
            node.low.*axis = std::min(node.low.*axis, low.*axis);
            node.high.*axis = std::max(node.high.*axis, high.*axis);
            leastCenter.*axis = std::min(leastCenter.*axis, wall.center.*axis);
            mostCenter.*axis = std::max(mostCenter.*axis, wall.center.*axis);
        }
    }

    size_t self = nodes.size();
    nodes.push_back(node);
    if (count <= MaxInLeaf) {
        return;
    }

    // Half of them on each side, across the direction in which they're spread the most. That works
    // for any shape, and no matter how far apart they are.
    Vec3d    spread = mostCenter - leastCenter;
    auto     widest = std::ranges::max({&Vec3d::x, &Vec3d::y, &Vec3d::z}, {}, [&](auto axis) { return spread.*axis; });
    uint32_t half = count / 2;
    std::nth_element(indices, indices + half, indices + count, [&](uint32_t a, uint32_t b) { return walls[a].center.*widest < walls[b].center.*widest; });
    addNode(first, half);
    nodes[self].second = static_cast<uint32_t>(nodes.size());
    addNode(first + half, count - half);
}

// Calls found with the index of each wall that could overlap the box between two corners. A few
// that don't are among them.
template <typename TFound>
void Walls::visit(Vec3d low, Vec3d high, const TFound& found) const
{
    sort();
    // Each level of the tree has half as many walls in a node, so there are at most 32 levels, and
    // one node of each has to wait
    uint32_t waiting[40];
    int      numWaiting = 0;
    if (!nodes.empty()) {
        waiting[numWaiting++] = 0;
    }
    while (numWaiting > 0) {
        uint32_t    index = waiting[--numWaiting];
        const Node& node = nodes[index];
        if (node.low.x > high.x || node.high.x < low.x || node.low.y > high.y || node.high.y < low.y || node.low.z > high.z || node.high.z < low.z) {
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

std::vector<Cuboid> Walls::near(const Cuboid& box) const
{
    std::vector<uint32_t> found;
    visit(lowCorner(box), highCorner(box), [&](uint32_t i) {
        if (touches(box, walls[i])) {
            found.push_back(i);
        }
    });
    std::ranges::sort(found);

    std::vector<Cuboid> result;
    for (uint32_t i : found) {
        result.push_back(walls[i]);
    }
    return result;
}

Sides3d move(Cuboid& box, Vec3d distance, const Walls& walls)
{
    Sides3d stopped;

    // Out of the walls that it starts in, in the order they were added. It's somewhere else after
    // each of them, so it can be in others then.
    uint32_t from = 0;
    while (true) {
        auto next = static_cast<uint32_t>(walls.size());
        walls.visit(lowCorner(box), highCorner(box), [&](uint32_t i) {
            if (i >= from && i < next && moving::isInside(box, walls.walls[i])) {
                next = i;
            }
        });
        if (next == walls.size()) {
            break;
        }
        moving::pushOutOf(walls.walls[next], box, stopped);
        from = next + 1;
    }

    // Everything around its way
    constexpr double Margin = 10 * moving::Tiny;
    Vec3d low = lowCorner(box);
    Vec3d high = highCorner(box);
    for (auto axis : {&Vec3d::x, &Vec3d::y, &Vec3d::z}) {
        low.*axis += std::min(distance.*axis, 0.0) - Margin;
        high.*axis += std::max(distance.*axis, 0.0) + Margin;
    }
    std::vector<Cuboid> onItsWay;
    walls.visit(low, high, [&](uint32_t i) { onItsWay.push_back(walls.walls[i]); });
    moving::moveInSteps(box, distance, onItsWay, stopped);
    return stopped;
}

std::optional<double> hitDistance(const Ray& ray, const Walls& walls)
{
    double length = ray.direction.magnitude();
    if (length == 0 || walls.size() == 0) {
        return std::nullopt;
    }
    walls.sort();
    Vec3d direction = ray.direction / length;
    auto  distanceTo = [&](uint32_t node) { return moving::enterDistance(ray.start, direction, walls.nodes[node].low, walls.nodes[node].high); };

    struct Waiting {
        uint32_t node;
        double   distance;
    };
    Waiting waiting[40]; // see visit
    int     numWaiting = 0;
    if (auto distance = distanceTo(0)) {
        waiting[numWaiting++] = {0, *distance};
    }

    std::optional<double> nearest;
    while (numWaiting > 0) {
        auto [index, distance] = waiting[--numWaiting];
        if (nearest && distance >= *nearest) {
            continue; // everything in there is farther away
        }
        const auto& node = walls.nodes[index];
        if (node.second == 0) {
            for (uint32_t i = node.first; i < node.first + node.count; i++) {
                auto hit = hitDistance(ray, walls.walls[walls.order[i]]);
                if (hit && (!nearest || *hit < *nearest)) {
                    nearest = hit;
                }
            }
            continue;
        }
        // The nearer child is last, so it's next
        auto a = distanceTo(index + 1);
        auto b = distanceTo(node.second);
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
