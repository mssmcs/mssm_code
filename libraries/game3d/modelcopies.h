#ifndef MODELCOPIES_H
#define MODELCOPIES_H

#include "canvas3d.h"
#include "model.h"
#include "object3d.h"
#include "rotation.h"

#include <cstddef>
#include <map>
#include <optional>
#include <tuple>
#include <vector>

namespace mssm {

// Many copies of a model that stay where they are, such as the trees of a forest or the stones
// on a beach. They're much faster to draw than an Object3d each:
//
//     ModelCopies forest(Model::cone(g, 1, 3, GREEN));
//     for (int i = 0; i < 50000; i++) {
//         forest.add({g.randomDouble(-500, 500), 1.5, g.randomDouble(-500, 500)});
//     }
//
//     while (g.draw()) {
//         // ...
//         forest.draw(g);
//     }
//
// To stop things, add them to Walls.
//
// Use an Object3d for something that moves or plays an animation, or that has to disappear.
//
// After more copies are added, the next draw takes longer, because it sorts all of them by where
// they are. So it's best to add them before the loop.
class ModelCopies
{
    // Copies that differ in anything but their place and tint are drawn separately
    struct Look {
        bool                  isOpaque;
        bool                  glows;
        double                glowAmount;
        std::optional<double> roughness;
        std::optional<double> metal;
        double                sway;

        auto operator<=>(const Look&) const = default;
    };
    struct SameLook {
        std::vector<MeshCopy>   copies;
        std::vector<CopiesArea> areas; // of a few copies each, which are together in the vector
    };

    Model                    model;
    Vec3d                    center;   // of the box around the model
    Vec3d                    halfSize;
    std::map<Look, SameLook> looks;
    size_t                   numCopies{0};
    bool                     isSorted{true};

    void add(Vec3d pos, const Rotation& rotation, double scale, Color tint, const Look& look);
    void sort();

    // For Walls: a box around each copy, or around a part of it
    std::vector<Cuboid> boxes() const { return boxes(center, halfSize); }
    std::vector<Cuboid> boxes(const Cuboid& part) const;
    std::vector<Cuboid> boxes(Vec3d partCenter, Vec3d partHalfSize) const; // before the model's yaw turns it
    friend class Walls;

    // For World3d, where walls can be turned. These are for boxes in the model after its yaw turned it.
    struct Place {
        Vec3d    pos;
        Rotation rotation;
        double   scale;
    };
    std::vector<Place> places() const;
    Cuboid             wholeModel() const;
    friend class World3d;

    // For Land, which keeps the copies of each tile, and draws those of all tiles together
    void addSorted(const ModelCopies& others);
    void clearSorted(); // but keeps the memory, because almost the same number comes back
    void drawSorted(Canvas3d& g) const;
    friend class Land;
    friend class LandTile;

public:
    // How easily the wind bends all of them: 1 is like a tree, and 5 like grass. 0 stays still. It can change at any
    // time. Copies of an object with a sway of its own keep that. See setWind in canvas3d.h.
    double sway{0};

    explicit ModelCopies(const Model& model);

    void add(Vec3d pos, const Rotation& rotation = {}, double scale = 1, Color tint = WHITE);

    // A copy with the place and the look of an object, which has to have the same model. It stays
    // there when the object moves.
    void add(const Object3d& object);

    void   clear(); // removes all of them
    size_t size() const { return numCopies; }

    void draw(Canvas3d& g);
};

} // namespace mssm

#endif // MODELCOPIES_H
