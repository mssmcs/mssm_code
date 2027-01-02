#include "walls.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "groundtriangles.h"
#include "modelcopies.h"
#include "moving.h"
#include "object3d.h"

namespace mssm {

namespace {

// For ground of 50 degrees
constexpr double SteepestRise = 1.19;     // how much higher it is after a distance of 1
constexpr double SteepestNormalY = 0.643; // it's less if the ground is steeper

BoxTree::Corners cornersOf(const Cuboid& box)
{
    Vec3d half = box.size / 2;
    return {box.center - half, box.center + half};
}

} // namespace

void Walls::add(const Cuboid& wall)
{
    walls.push_back(wall);
    tree = {};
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
    tree = {};
}

void Walls::addGround(const Object3d& ground)
{
    grounds.push_back(std::make_shared<const GroundTriangles>(ground.triangleCorners()));
}

void Walls::clear()
{
    walls.clear();
    grounds.clear();
    tree = {};
}

void Walls::sort() const
{
    if (tree.empty() && !walls.empty()) {
        std::vector<BoxTree::Corners> boxes;
        boxes.reserve(walls.size());
        for (const Cuboid& wall : walls) {
            boxes.push_back(cornersOf(wall));
        }
        tree = BoxTree(boxes);
    }
}

std::vector<Cuboid> Walls::near(const Cuboid& box) const
{
    sort();
    std::vector<std::pair<WallNumber, const Cuboid*>> found;
    visitWalls(cornersOf(box), [&](const WallNumber& number, const Cuboid& wall) {
        if (touches(box, wall)) {
            found.emplace_back(number, &wall);
        }
    });
    std::ranges::sort(found, {}, [](const auto& wall) { return wall.first; });

    std::vector<Cuboid> result;
    for (const auto& [number, wall] : found) {
        result.push_back(*wall);
    }
    return result;
}

void Walls::setTileWalls(TilePlace place, const std::vector<Cuboid>& boxes)
{
    Tile&                         tile = tiles[place];
    const Vec3d                   low{static_cast<double>(place.first) * tileSize, 0, static_cast<double>(place.second) * tileSize};
    std::vector<BoxTree::Corners> corners;
    for (const Cuboid& box : boxes) {
        const auto& around = corners.emplace_back(cornersOf(box));
        tileReach = std::max({tileReach, low.x - around.low.x, low.z - around.low.z, around.high.x - low.x - tileSize, around.high.z - low.z - tileSize});
    }
    tile.walls = boxes;
    tile.changes++;
    tile.tree = corners.empty() ? BoxTree{} : BoxTree(corners);
}

template <typename TFound>
void Walls::visitTiles(Vec3d low, Vec3d high, double reach, const TFound& found) const
{
    if (tiles.empty()) {
        return;
    }
    auto number = [&](double value) { return static_cast<int64_t>(std::floor(value / tileSize)); };
    for (int64_t x = number(low.x - reach); x <= number(high.x + reach); x++) {
        for (int64_t z = number(low.z - reach); z <= number(high.z + reach); z++) {
            if (auto tile = tiles.find({x, z}); tile != tiles.end()) {
                found(tile->first, tile->second);
            }
        }
    }
}

template <typename TFound>
void Walls::visitWalls(const BoxTree::Corners& box, const TFound& found) const
{
    tree.visit(box, [&](uint32_t i) { found(WallNumber{std::nullopt, i}, walls[i]); });
    visitTiles(box.low, box.high, tileReach, [&](TilePlace place, const Tile& tile) {
        tile.tree.visit(box, [&](uint32_t i) { found(WallNumber{place, i}, tile.walls[i]); });
    });
}

template <typename TFound>
void Walls::visitGrounds(Vec3d from, Vec3d to, const TFound& found) const
{
    for (const auto& ground : grounds) {
        found(*ground);
    }
    // Between two tiles, both of them count
    const Vec3d low{std::min(from.x, to.x), 0, std::min(from.z, to.z)};
    const Vec3d high{std::max(from.x, to.x), 0, std::max(from.z, to.z)};
    visitTiles(low, high, 10 * moving::Tiny, [&](TilePlace, const Tile& tile) {
        if (tile.ground) {
            found(*tile.ground);
        }
    });
}

std::optional<double> Walls::groundBelow(Vec3d pos) const
{
    std::optional<double> highest;
    visitGrounds(pos, pos, [&](const GroundTriangles& ground) {
        if (auto place = ground.highest(pos.x, pos.z, pos.y)) {
            highest = std::max(place->height, highest.value_or(place->height));
        }
    });
    return highest;
}

std::vector<Cuboid> Walls::aroundItsWay(const Cuboid& box, Vec3d distance) const
{
    constexpr double Margin = 10 * moving::Tiny;
    BoxTree::Corners way = cornersOf(box);
    for (auto axis : {&Vec3d::x, &Vec3d::y, &Vec3d::z}) {
        way.low.*axis += std::min(distance.*axis, 0.0) - Margin;
        way.high.*axis += std::max(distance.*axis, 0.0) + Margin;
    }
    std::vector<Cuboid> found;
    visitWalls(way, [&](const WallNumber&, const Cuboid& wall) { found.push_back(wall); });
    return found;
}

Sides3d move(Cuboid& box, Vec3d distance, const Walls& walls)
{
    walls.sort();
    Sides3d stopped;

    // Out of the walls that it starts in, in the order they were added. It's somewhere else after
    // each of them, so it can be in others then.
    std::optional<Walls::WallNumber> last;
    while (true) {
        std::optional<Walls::WallNumber> next;
        const Cuboid*                    nextWall = nullptr;
        walls.visitWalls(cornersOf(box), [&](const Walls::WallNumber& number, const Cuboid& wall) {
            if ((!last || number > *last) && (!next || number < *next) && moving::isInside(box, wall)) {
                next = number;
                nextWall = &wall;
            }
        });
        if (!next) {
            break;
        }
        moving::pushOutOf(*nextWall, box, stopped);
        last = next;
    }

    if (!walls.grounds.empty() || !walls.tiles.empty()) {
        walls.moveOnGround(box, distance, stopped);
        return stopped;
    }
    std::vector<Cuboid> around = walls.aroundItsWay(box, distance);
    int                 steps = moving::numSteps(box, distance);
    for (int i = 0; i < steps; i++) {
        moving::moveOneStep(box, distance / steps, around, stopped);
    }
    return stopped;
}

void Walls::moveOnGround(Cuboid& box, Vec3d distance, Sides3d& stopped) const
{
    // Out of the ground, if it isn't too deep in there
    double bottom = box.center.y - box.size.y / 2;
    if (auto height = groundBelow(box.center); height && *height > bottom + moving::Tiny) {
        box.center.y += *height - bottom;
        stopped.bottom = true;
    }

    int   steps = moving::numSteps(box, distance);
    Vec3d step = distance / steps;
    for (int i = 0; i < steps; i++) {
        Cuboid  before = box;
        Sides3d now;
        // The ground can lift it, so it isn't known yet which walls are around the whole way
        moving::moveOneStep(box, step, aroundItsWay(box, step), now);
        standOnGround(before, box, step, now);
        stopped.left |= now.left;
        stopped.right |= now.right;
        stopped.top |= now.top;
        stopped.bottom |= now.bottom;
        stopped.front |= now.front;
        stopped.back |= now.back;
    }
}

// After a step past the walls
void Walls::standOnGround(const Cuboid& before, Cuboid& box, Vec3d step, Sides3d& stopped) const
{
    double half = box.size.y / 2;
    double higher = std::max(before.center.y, box.center.y) - half; // its bottom, before or after the step
    auto   mostClimb = [&] { return SteepestRise * std::hypot(box.center.x - before.center.x, box.center.z - before.center.z) + moving::Tiny; };

    // Ground that's too steep is in the way at the height that it could climb to
    for (int attempt = 0; attempt < 2; attempt++) {
        double height = higher + mostClimb();
        Vec3d  from{before.center.x, height, before.center.z};
        Vec3d  to{box.center.x, height, box.center.z};
        std::optional<Vec3d> normal;
        visitGrounds(from, to, [&](const GroundTriangles& ground) {
            if (!normal) {
                normal = ground.inTheWay(from, to);
            }
        });
        if (!normal) {
            break;
        }
        Vec3d outward = Vec3d{normal->x, 0, normal->z}.unit();
        if (std::abs(outward.x) > std::abs(outward.z)) {
            (outward.x > 0 ? stopped.left : stopped.right) = true;
        }
        else {
            (outward.z > 0 ? stopped.front : stopped.back) = true;
        }
        // Slide along it, unless there's more of it in that direction
        Vec3d way = to - from;
        way = attempt == 0 ? way - outward * dot(way, outward) : Vec3d{0, 0, 0};
        box.center.x = before.center.x + way.x;
        box.center.z = before.center.z + way.z;
    }

    auto below = [&] {
        std::optional<GroundTriangles::Place> highest;
        visitGrounds(box.center, box.center, [&](const GroundTriangles& ground) {
            auto place = ground.highest(box.center.x, box.center.z, higher + mostClimb());
            if (place && (!highest || place->height > highest->height)) {
                highest = place;
            }
        });
        return highest;
    };
    auto place = below();
    if (!place) {
        return;
    }
    double gap = box.center.y - half - place->height;
    if (place->normal.y < SteepestNormalY) {
        if (gap < 0) {
            // It slides down, because the ground only pushes it straight away
            box.center += place->normal * (-gap * place->normal.y);
            if (auto now = below()) {
                box.center.y = std::max(box.center.y, now->height + half);
            }
        }
        return;
    }
    // When something walks down a slope, there's a small gap after each step until gravity closes
    // it. It would hardly ever stand on the ground, and couldn't jump.
    bool isWalkingDown = step.y < 0 && !stopped.bottom && gap <= mostClimb();
    if (gap < 0 || isWalkingDown) {
        box.center.y -= gap;
        stopped.bottom = true;
    }
}

std::optional<double> hitDistance(const Ray& ray, const Walls& walls)
{
    double length = ray.direction.magnitude();
    if (length == 0) {
        return std::nullopt;
    }
    walls.sort();
    Vec3d direction = ray.direction / length;
    auto  nearest = walls.tree.nearest(ray.start, direction, [&](uint32_t i) { return hitDistance(ray, walls.walls[i]); });
    auto look = [&](const GroundTriangles& ground) {
        auto distance = ground.hitDistance(ray.start, direction);
        if (distance && (!nearest || *distance < *nearest)) {
            nearest = distance;
        }
    };
    for (const auto& ground : walls.grounds) {
        look(*ground);
    }
    for (const auto& [place, tile] : walls.tiles) { // one that the ray misses takes very little time
        if (tile.ground) {
            look(*tile.ground);
        }
        auto distance = tile.tree.nearest(ray.start, direction, [&](uint32_t i) { return hitDistance(ray, tile.walls[i]); });
        if (distance && (!nearest || *distance < *nearest)) {
            nearest = distance;
        }
    }
    return nearest;
}

} // namespace mssm
