#include "solidland.h"

#include "groundtriangles.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace mssm {

namespace {

constexpr double Margin = 0.5;   // around a body. The tiles there have to be solid.
constexpr double Soon = 24;      // those at this distance get ready
constexpr int    KeepFor = 120;  // updates after something was near, so that they aren't made again and again

} // namespace

// The ground of a tile for Jolt, relative to its center
class SolidLand::Shape : public LoadingJob
{
    std::shared_ptr<const GroundTriangles> ground;

    void read() override
    {
        JPH::TriangleList triangles;
        for (const auto& [a, b, c, normal] : ground->triangles) {
            triangles.push_back({toJolt(a - center), toJolt(b - center), toJolt(c - center)});
        }
        auto made = JPH::MeshShapeSettings(triangles).Create();
        if (made.HasError()) {
            throw std::invalid_argument("World3d::addLand: a part of this land can't be solid. Jolt says: " + std::string(made.GetError().c_str()));
        }
        shape = made.Get();
    }
    bool send(int64_t&) override { return true; }

public:
    const Vec3d    center;
    JPH::ShapeRefC shape; // once it's done

    Shape(std::shared_ptr<const GroundTriangles> ground, Vec3d center) : ground{std::move(ground)}, center{center} {}

    bool isOf(const std::shared_ptr<const GroundTriangles>& other) const { return ground == other; }
};

SolidLand::SolidLand(PhysicsWorld3d& world, std::shared_ptr<const Walls> land) : world{world}, land{std::move(land)}
{
}

SolidLand::~SolidLand()
{
    for (auto& [place, tile] : tiles) {
        remove(tile);
    }
}

void SolidLand::addBodies(const std::vector<JPH::BodyID>& ids)
{
    for (JPH::BodyID id : ids) {
        world.bodies().AddBody(id, JPH::EActivation::DontActivate);
    }
}

void SolidLand::removeBodies(std::vector<JPH::BodyID> ids)
{
    if (!ids.empty()) {
        world.bodies().RemoveBodies(ids.data(), static_cast<int>(ids.size()));
        world.bodies().DestroyBodies(ids.data(), static_cast<int>(ids.size()));
    }
}

void SolidLand::remove(Tile& tile)
{
    if (!tile.ground.IsInvalid()) {
        removeBodies({tile.ground});
    }
    removeBodies(std::move(tile.trunks));
}

template <typename Function>
void SolidLand::forEachPlace(const JPH::AABox& box, double distance, const Function& function) const
{
    auto number = [&](double value) { return static_cast<int64_t>(std::floor(value / land->tileSize)); };
    for (int64_t x = number(box.mMin.GetX() - distance); x <= number(box.mMax.GetX() + distance); x++) {
        for (int64_t z = number(box.mMin.GetZ() - distance); z <= number(box.mMax.GetZ() + distance); z++) {
            function(Place{x, z});
        }
    }
}

// Starts to make the tiles at a distance, if they aren't there yet
void SolidLand::use(const JPH::AABox& box, double distance)
{
    forEachPlace(box, distance, [&](Place place) {
        auto found = land->tiles.find(place);
        if (found == land->tiles.end() || !found->second.ground) {
            return;
        }
        Tile& tile = tiles[place];
        tile.lastUse = updates;
        if (!tile.shape) {
            const double size = land->tileSize;
            tile.shape = std::make_shared<Shape>(found->second.ground, Vec3d{(static_cast<double>(place.first) + 0.5) * size, 0, (static_cast<double>(place.second) + 0.5) * size});
            loader.add(tile.shape);
        }
    });
}

// Waits for the tiles below the box. Says whether all of them are there.
bool SolidLand::makeSolid(const JPH::AABox& box)
{
    bool isSolid = true;
    forEachPlace(box, Margin + land->tileReach, [&](Place place) {
        auto found = tiles.find(place);
        if (found == tiles.end()) {
            isSolid = false; // the land isn't there
            return;
        }
        Tile& tile = found->second;
        if (tile.ground.IsInvalid()) {
            loader.finish(tile.shape);
            tile.shape->throwIfFailed();
            tile.ground = world.createWall(tile.shape->shape, tile.shape->center);
            addBodies({tile.ground});
        }
        if (const auto& from = land->tiles.at(place); tile.changes != from.changes) {
            addTrunks(tile, from);
        }
    });
    return isSolid;
}

void SolidLand::addTrunks(Tile& tile, const Walls::Tile& from)
{
    removeBodies(std::move(tile.trunks));
    tile.trunks.clear();
    for (const Cuboid& box : from.walls) {
        // Jolt can't handle much smaller ones
        constexpr double Smallest = 0.01;
        const Vec3d size{std::max(box.size.x, Smallest), std::max(box.size.y, Smallest), std::max(box.size.z, Smallest)};
        const double edge = std::min(0.05, 0.1 * std::min({size.x, size.y, size.z}));
        JPH::ShapeRefC shape = new JPH::BoxShape(toJolt(size / 2), static_cast<float>(edge));
        tile.trunks.push_back(world.createWall(shape, box.center));
    }
    addBodies(tile.trunks);
    tile.changes = from.changes;
}

void SolidLand::update(double seconds)
{
    updates++;
    loader.sendSome(); // there's nothing to send, but then it forgets those that are ready

    // Tiles that the land removed, or made again
    std::erase_if(tiles, [&](auto& entry) {
        auto&      tile = entry.second;
        auto       found = land->tiles.find(entry.first);
        const bool isGone = found == land->tiles.end() || !tile.shape->isOf(found->second.ground) || updates - tile.lastUse > KeepFor;
        if (isGone) {
            remove(tile);
        }
        return isGone;
    });

    // Where something can be at the end of this update
    auto wayOf = [&](JPH::AABox box, JPH::Vec3 velocity) {
        JPH::AABox end = box;
        end.Translate(velocity * static_cast<float>(seconds));
        box.Encapsulate(end);
        return box;
    };
    for (PhysicsPlayer3d* player : world.players) {
        const JPH::AABox box = world.bodies().GetTransformedShape(player->character->GetInnerBodyID()).GetWorldSpaceBounds();
        const JPH::AABox way = wayOf(box, player->walk + player->carried);
        use(way, std::max(Soon, Margin + land->tileReach));
        player->isWaiting = !makeSolid(way);
    }
    for (PhysicsBody3d* ours : world.ours) {
        JPH::Body& body = ours->joltBody();
        if (!body.IsDynamic()) {
            continue; // a platform doesn't need any ground
        }
        const JPH::AABox way = wayOf(body.GetWorldSpaceBounds(), ours->isWaiting ? ours->velocityBefore : body.GetLinearVelocity());
        use(way, std::max(Soon, Margin + land->tileReach));
        const bool isSolid = makeSolid(way);
        if (!isSolid && body.IsActive()) {
            if (!ours->isWaiting || !body.GetLinearVelocity().IsNearZero()) {
                ours->velocityBefore = body.GetLinearVelocity();
                ours->spinBefore = body.GetAngularVelocity();
            }
            ours->isWaiting = true;
            world.bodies().DeactivateBody(body.GetID());
        }
        else if (isSolid && ours->isWaiting) {
            ours->isWaiting = false;
            world.bodies().ActivateBody(body.GetID());
            body.SetLinearVelocity(ours->velocityBefore);
            body.SetAngularVelocity(ours->spinBefore);
        }
    }
}

bool SolidLand::isSideOfTile(const JPH::Body& body, const JPH::SubShapeID& triangle, JPH::Vec3 point, JPH::Vec3 away) const
{
    const double size = land->tileSize;
    const Vec3d  center = fromJolt(body.GetPosition());
    const Place  place{static_cast<int64_t>(std::floor(center.x / size)), static_cast<int64_t>(std::floor(center.z / size))};
    const auto   found = tiles.find(place);
    if (found == tiles.end() || found->second.ground != body.GetID()) {
        return false; // a wall or a trunk
    }

    // Which side of the tile it is at, if any
    constexpr double Near = 0.02;
    const Vec3d      pos = fromJolt(point);
    const auto       sideOf = [&](double fromCenter) { return std::abs(fromCenter) < size / 2 - Near ? 0 : fromCenter < 0 ? -1 : 1; };
    const int        sideX = sideOf(pos.x - center.x);
    const int        sideZ = sideOf(pos.z - center.z);
    if (sideX == 0 && sideZ == 0) {
        return false;
    }

    const Vec3d     push = fromJolt(away);
    const Vec3d     normal = fromJolt(body.GetWorldSpaceSurfaceNormal(triangle, point));
    constexpr double SameDirection = 0.996; // Jolt also takes 5 degrees for that
    if (push.dot(normal) > SameDirection) {
        return false;
    }
    const auto next = land->tiles.find({place.first + sideX, place.second + sideZ});
    if (next == land->tiles.end() || !next->second.ground) {
        return false;
    }
    const Vec3d corner{static_cast<double>(sideX), 0, static_cast<double>(sideZ)};
    const Vec3d outward = corner / corner.magnitude();
    const Vec3d beyond = pos + outward * (3 * Near);
    const auto  ground = next->second.ground->highest(beyond.x, beyond.z, std::numeric_limits<double>::infinity());
    if (!ground) {
        return false;
    }

    // On a ridge, it's pushed to somewhere between the directions of both sides
    constexpr double Tolerance = 0.02;
    const double     here = normal.dot(outward);
    const double     there = ground->normal.dot(outward);
    const double     pushed = push.dot(outward);
    return pushed < here - Tolerance || pushed > std::max(here, there) + Tolerance;
}

} // namespace mssm
