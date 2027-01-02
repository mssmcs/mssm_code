#ifndef WALLS_H
#define WALLS_H

#include "boxtree.h"
#include "shapes3d.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mssm {

class GroundTriangles;
class ModelCopies;
class Object3d;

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
// because it sorts all boxes by where they are. So it's best to add them before the loop.
class Walls
{
    using GroundPtr = std::shared_ptr<const GroundTriangles>; // it's sorted already

    std::vector<Cuboid>    walls;   // as they were added
    std::vector<GroundPtr> grounds; // from addGround
    mutable BoxTree        tree;    // of the walls. It's made when it's needed.

    // Squares next to each other, which a Land adds and removes. The corner of {0, 0} is at 0, 0.
    struct Tile {
        GroundPtr           ground;
        std::vector<Cuboid> walls; // their centers can be a bit outside of the square
        BoxTree             tree;  // of these walls
        int                 changes{0}; // how often the walls were set
    };
    using TilePlace = std::pair<int64_t, int64_t>;
    std::map<TilePlace, Tile> tiles;
    double                    tileSize{1};
    double                    tileReach{0}; // how far any of their walls reach out of their square
    void setTileWalls(TilePlace place, const std::vector<Cuboid>& boxes);

    // The order of all walls: first those that were added here, and then those of each tile
    struct WallNumber {
        std::optional<TilePlace> tile; // without one comes first
        uint32_t                 number;
        auto operator<=>(const WallNumber&) const = default;
    };

    template <typename TFound>
    void visitTiles(Vec3d low, Vec3d high, double reach, const TFound& found) const; // calls found with the place and the Tile
    template <typename TFound>
    void visitGrounds(Vec3d from, Vec3d to, const TFound& found) const; // those below and above the way
    template <typename TFound>
    void visitWalls(const BoxTree::Corners& box, const TFound& found) const; // calls found with a WallNumber and the wall. Call sort first.

    void add(const std::vector<Cuboid>& more);
    void sort() const;
    void moveOnGround(Cuboid& box, Vec3d distance, Sides3d& stopped) const;
    void standOnGround(const Cuboid& before, Cuboid& box, Vec3d step, Sides3d& stopped) const;

    std::vector<Cuboid> aroundItsWay(const Cuboid& box, Vec3d distance) const;

    friend class Land;
    friend class SolidLand;
    friend Sides3d move(Cuboid& box, Vec3d distance, const Walls& walls);
    friend std::optional<double> hitDistance(const Ray& ray, const Walls& walls);

public:
    void add(const Cuboid& wall);

    // A box for each of the copies. They aren't connected, so copies that are added later need
    // another add. The part is where the box is in the model, such as the trunk of a tree without
    // its crown. A copy moves and scales it. If a copy is turned, its box stays straight.
    //
    //     walls.add(trees, {{0, 1, 0}, {0.5, 3, 0.5}}); // the center and size of the trunk
    //     walls.add(stones);                            // whole stones
    void add(const ModelCopies& copies);
    void add(const ModelCopies& copies, const Cuboid& part);

    // A landscape with hills. Things stand on its triangles, wherever the object is now and however
    // it's turned. Slopes of more than 50 degrees are too steep to walk up, and things slide down.
    // Only what's below the middle of a thing counts, so a wide one goes into a slope a little.
    //
    //     Object3d island(Model::load(g, "island.glb", 500));
    //     walls.addGround(island);
    //
    // Something that starts deep below the ground falls, so use groundBelow to put things on it.
    void addGround(const Object3d& ground);

    // How high the ground is below a place, or empty if there is none. This is only about
    // addGround, not about boxes. With a high y, it's the highest ground:
    //
    //     if (auto height = walls.groundBelow({x, 1000, z})) {
    //         trees.add({x, *height, z});
    //     }
    std::optional<double> groundBelow(Vec3d pos) const;

    void clear(); // removes all of them, and the ground. Only the ground and the trees of a Land stay.

    size_t size() const { return walls.size(); } // the number of boxes, without those of a Land

    std::vector<Cuboid> near(const Cuboid& box) const; // those that touch it, in the order they were added
};

// These do the same as with a vector<Cuboid>, and the ground counts too
Sides3d move(Cuboid& box, Vec3d distance, const Walls& walls);
std::optional<double> hitDistance(const Ray& ray, const Walls& walls);

} // namespace mssm

#endif // WALLS_H
