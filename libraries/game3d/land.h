#ifndef LAND_H
#define LAND_H

#include "ground.h"
#include "loading.h"
#include "model.h"
#include "modelcopies.h"
#include "object3d.h"
#include "walls.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace mssm {

struct LandSettings {
    double pictureSize{1}; // each copy of a picture is this wide and deep
    double distance{1000}; // how far the land goes on around the player. Set the far of the camera to at least this.
    double tileSize{64};
    int    squares{32};    // along each side of a tile, with two triangles each. The ground is flat between their corners.
};

// How something looks that stands on the land
struct LandThing {
    double turn{0};   // to the left, in radians
    double scale{1};
    Color  tint{WHITE};
    std::optional<double> roughness{};
    double sway{0};   // how easily the wind bends it: 1 is like a tree, and 5 like grass

    // The part that stops things, if there is one, as in Walls::add: its center, as seen from the middle
    // of the model, and its size. For a whole stone, it's {{0, 0, 0}, stone.size()}.
    std::optional<Cuboid> trunk{};
};

// One of the squares of a Land, to put things on. See Land::onNewTile.
class LandTile
{
    struct Things {
        std::map<size_t, ModelCopies> copies; // by the number of the model in Land::models
        std::vector<Cuboid>           trunks;
    };
    struct LandModel {
        ModelCopies none; // to copy for a new tile. Making one takes longer.
        ModelCopies all;  // those on all tiles, to draw them
    };

    std::vector<LandModel>&   models;
    const Walls&              walls;
    Vec3d                     middle;
    double                    width;
    std::mt19937_64           random;
    Things                    things;

    LandTile(std::vector<LandModel>& models, const Walls& walls, Vec3d middle, double width, uint64_t seed);
    size_t numberOf(const Model& model);
    friend class Land;

public:
    // These are always the same for the same tile, in the same order. So if the player walks away and
    // comes back, everything is where it was. That's why g.randomDouble isn't a good idea here.
    Vec3d  randomPlace();                         // somewhere on its ground
    double randomDouble(double low, double high);
    int    randomInt(int low, int high);          // both of them are possible

    Vec3d  center() const; // on the ground
    double size() const { return width; } // from one side to the other

    // A copy of a model that stands on a place. They're drawn as fast as with ModelCopies. Load the model
    // before, not in onNewTile.
    void add(const Model& model, Vec3d place, const LandThing& thing = {});

    // A copy that is where the object is, and looks like it. That has to be on this tile, or close to it.
    // The trunk is the same as above.
    void add(const Object3d& object, const std::optional<Cuboid>& trunk = {});
};

// Hills that never end. They are made in square tiles around the player while the program goes on,
// and those that are too far away are removed:
//
//     double hills(double x, double z)
//     {
//         return 5 * sin(x / 40) * cos(z / 50);
//     }
//     ...
//     Land land(g, hills, GREEN);
//
//     while (g.draw()) {
//         land.update(player.center);
//         move(player, velocity * seconds, land.walls());
//         // ... the camera ...
//         land.draw(g);
//     }
//
// The height function works as for Model::landscape, and so do a color, a picture or a Ground. But
// other threads call it, several at the same time. So it can only use x, z and things that don't
// change, and it always has to give the same height for the same place. That's also true for the
// functions of a Ground.
class Land
{
    using Place = std::pair<int64_t, int64_t>; // the column and row of a tile. The corner of {0, 0} is at 0, 0.
    struct Recipe;
    class Tile;
    friend class World3d;

    std::shared_ptr<const Recipe>          recipe; // the tiles that are being made use it too
    std::map<Place, std::shared_ptr<Tile>> tiles;  // also those that aren't ready yet
    std::vector<Place>                     making; // those of them that aren't ready yet
    std::vector<Place>                     missing; // the nearest one is last
    std::optional<Vec3d>                   planned; // where the player was when missing was made
    std::shared_ptr<Walls>                 ground{std::make_shared<Walls>()}; // World3d has it too
    std::unique_ptr<BackgroundLoader>      loader; // its own, because it has to stop before the height function is gone

    // What onNewTile got
    struct Planter {
        std::function<void(LandTile&)> plant;
        double                         distance;
    };
    std::vector<Planter>             planters;
    std::vector<LandTile::LandModel> models;
    bool                             thingsChanged{false}; // so LandModel::all isn't up to date
    bool                             canPlant{false};      // there may be tiles that need a planter
    int                              numUnplanted{0};      // those that have to wait for the next frame

    explicit Land(std::shared_ptr<const Recipe> recipe);

    double distanceTo(Place place, Vec3d pos) const;
    std::vector<Place> placesWithin(double distance, Vec3d pos) const;
    void plan(Vec3d pos);
    void finish(Place place);
    void takeFinished();
    void plantNear(Vec3d pos);
    void plant(Place place, size_t planter);
    void setTrunks(Place place);
    void collectThings();

public:
    Land(Loader3d g, const HeightFunction& height, const Paint& paint = WHITE, const LandSettings& settings = {});
    Land(Loader3d g, const HeightFunction& height, const Ground& pictures, const LandSettings& settings = {});
    ~Land();

    Land(Land&& other) noexcept;
    Land& operator=(Land&& other) noexcept;

    // Call this once for each frame, before the player moves. The nearest tiles are made first. It
    // only waits for those right around pos, so the player never falls through. That's at the start,
    // or after a jump to somewhere far away. If a height isn't a number, this throws an error.
    void update(Vec3d pos);

    void draw(Canvas3d& g) const; // also everything on it

    // Puts things on the land. The function runs once for each new tile, and what it adds disappears
    // together with the tile:
    //
    //     land.onNewTile([&](LandTile& tile) {
    //         for (int i = 0; i < 20; i++) {
    //             tile.add(oak, tile.randomPlace(), {.sway = 1, .trunk = Cuboid{{0, -4, 0}, {0.5, 4, 0.5}}});
    //         }
    //     });
    //
    // Small things can't be seen from far away. With a distance, they're only on the tiles that are
    // nearer than that. There can be several functions, such as one for trees and one for flowers.
    //
    // It runs in land.update, not in another thread. So it can use everything in your program, but the
    // program waits for it, and it shouldn't take long.
    void onNewTile(const std::function<void(LandTile&)>& plant);
    void onNewTile(const std::function<void(LandTile&)>& plant, double distance);

    // The ground and the trunks of the tiles that are ready. It works wherever Walls do: in move, hitDistance and
    // groundBelow. You can add boxes too, and they stay. Further away there may be no ground yet, so
    // only move animals where isReady is true.
    Walls&       walls() { return *ground; }
    const Walls& walls() const { return *ground; }
    bool         isReady(Vec3d pos) const;

    // How many tiles are still on their way, for a loading screen:
    //
    //     land.update(player.center);
    //     while (land.numLoading() > 0 && g.draw()) {
    //         land.update(player.center);
    //         g.text({500, 400}, 30, "Loading...");
    //     }
    int numLoading() const { return static_cast<int>(making.size() + missing.size()) + numUnplanted; }

    // What the ground is made of, as in an Object3d
    std::optional<double> roughness;
    std::optional<double> metal;
};

} // namespace mssm

#endif // LAND_H
