#ifndef SOLIDLAND_H
#define SOLIDLAND_H

// Makes a Land solid for World3d. Apps don't need this.

#include "physics3dinternal.h"

#include "loading.h"
#include "walls.h"

#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace mssm {

// Jolt needs a few milliseconds to sort the triangles of a tile, and the land has hundreds of them.
// So only those near something that moves are solid. Another thread gets them ready, before they're
// needed.
class SolidLand
{
    using Place = std::pair<int64_t, int64_t>;
    class Shape;
    struct Tile {
        std::shared_ptr<Shape>   shape;
        JPH::BodyID              ground; // invalid until the shape is ready
        std::vector<JPH::BodyID> trunks;
        int                      changes{0}; // of Walls::Tile, when the trunks were made
        int                      lastUse{0}; // the number of the update
    };

    PhysicsWorld3d&              world;
    std::shared_ptr<const Walls> land;
    std::map<Place, Tile>        tiles;
    int                          updates{0};
    BackgroundLoader             loader;

    void use(const JPH::AABox& box, double distance);
    bool makeSolid(const JPH::AABox& box);
    void addTrunks(Tile& tile, const Walls::Tile& from);
    void addBodies(const std::vector<JPH::BodyID>& ids);
    void removeBodies(std::vector<JPH::BodyID> ids);
    void remove(Tile& tile);

    // Calls function with the place of each tile that the box is on
    template <typename Function>
    void forEachPlace(const JPH::AABox& box, double distance, const Function& function) const;

public:
    SolidLand(PhysicsWorld3d& world, std::shared_ptr<const Walls> land);
    ~SolidLand();

    const Walls& walls() const { return *land; }

    void update(double seconds); // before the bodies move for that long

    // For Jolt, each tile is a thing of its own, so a crate would trip over the side of the next one. This
    // tells whether something only touches such a side, and not the ground itself or a real ridge. away is
    // the direction that Jolt would push it, with a length of 1.
    bool isSideOfTile(const JPH::Body& body, const JPH::SubShapeID& triangle, JPH::Vec3 point, JPH::Vec3 away) const;
};

} // namespace mssm

#endif // SOLIDLAND_H
