#ifndef LAND_H
#define LAND_H

#include "ground.h"
#include "loading.h"
#include "model.h"
#include "walls.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace mssm {

struct LandSettings {
    double pictureSize{1}; // each copy of a picture is this wide and deep
    double distance{1000}; // how far the land goes on around the player. Set the far of the camera to at least this.
    double tileSize{64};
    int    squares{32};    // along each side of a tile, with two triangles each. The ground is flat between their corners.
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

    std::shared_ptr<const Recipe>          recipe; // the tiles that are being made use it too
    std::map<Place, std::shared_ptr<Tile>> tiles;  // also those that aren't ready yet
    std::vector<Place>                     making; // those of them that aren't ready yet
    std::vector<Place>                     missing; // the nearest one is last
    std::optional<Vec3d>                   planned; // where the player was when missing was made
    Walls                                  ground;
    std::unique_ptr<BackgroundLoader>      loader; // its own, because it has to stop before the height function is gone

    explicit Land(std::shared_ptr<const Recipe> recipe);

    double distanceTo(Place place, Vec3d pos) const;
    std::vector<Place> placesWithin(double distance, Vec3d pos) const;
    void plan(Vec3d pos);
    void finish(Place place);
    void takeFinished();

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

    void draw(Canvas3d& g) const;

    // The ground of the tiles that are ready. It works wherever Walls do: in move, hitDistance and
    // groundBelow. You can add boxes too, and they stay. Further away there may be no ground yet, so
    // only move animals where isReady is true.
    Walls&       walls() { return ground; }
    const Walls& walls() const { return ground; }
    bool         isReady(Vec3d pos) const;

    // How many tiles are still on their way, for a loading screen:
    //
    //     land.update(player.center);
    //     while (land.numLoading() > 0 && g.draw()) {
    //         land.update(player.center);
    //         g.text({500, 400}, 30, "Loading...");
    //     }
    int numLoading() const { return static_cast<int>(making.size() + missing.size()); }

    // What the ground is made of, as in an Object3d
    std::optional<double> roughness;
    std::optional<double> metal;
};

} // namespace mssm

#endif // LAND_H
