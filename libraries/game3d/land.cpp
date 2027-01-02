#include "land.h"

#include "groundtriangles.h"
#include "linmath.h"
#include "modelshapes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>

namespace mssm {

namespace {

// The main thread sends the ones that are ready to the graphics card, so more of them would take too
// long in one frame. And when the player turns around, those in the queue may not be the nearest.
constexpr size_t MaxMaking = 8;

// A picture repeats, and so does the larger copy of it that hides the repeats, which is 1 / 0.137
// times as large. So a place looks the same if it's this many pictures further. Smaller numbers are
// more exact on the graphics card.
constexpr double PicturesUntilSame = 1000;

void checkSettings(const HeightFunction& height, const LandSettings& settings)
{
    if (!height) {
        throw std::invalid_argument("Land needs a height function");
    }
    for (double size : {settings.pictureSize, settings.distance, settings.tileSize, static_cast<double>(settings.squares)}) {
        if (!(size > 0 && std::isfinite(size))) {
            throw std::invalid_argument("Land: every size has to be larger than 0");
        }
    }
}

} // namespace

namespace {

// A number that looks random, but is always the same one. This is called splitmix64.
uint64_t mix(uint64_t number)
{
    number += 0x9e3779b97f4a7c15u;
    number = (number ^ (number >> 30)) * 0xbf58476d1ce4e5b9u;
    number = (number ^ (number >> 27)) * 0x94d049bb133111ebu;
    return number ^ (number >> 31);
}

} // namespace

// ---------------------------------------------------------------- LandTile

LandTile::LandTile(std::vector<LandModel>& models, const Walls& walls, Vec3d middle, double width, uint64_t seed)
    : models{models}, walls{walls}, middle{middle}, width{width}, random{seed}
{
}

double LandTile::randomDouble(double low, double high)
{
    // uniform_real_distribution isn't the same with every compiler
    return low + (high - low) * (static_cast<double>(random() >> 11) / 9007199254740992.0);
}

int LandTile::randomInt(int low, int high)
{
    const int64_t count = std::max<int64_t>(static_cast<int64_t>(high) - low + 1, 1);
    return static_cast<int>(low + static_cast<int64_t>(random() % static_cast<uint64_t>(count)));
}

Vec3d LandTile::randomPlace()
{
    const double x = middle.x + randomDouble(-width / 2, width / 2);
    const double z = middle.z + randomDouble(-width / 2, width / 2);
    return {x, walls.groundBelow({x, std::numeric_limits<double>::max(), z}).value_or(0), z};
}

Vec3d LandTile::center() const
{
    return {middle.x, walls.groundBelow({middle.x, std::numeric_limits<double>::max(), middle.z}).value_or(0), middle.z};
}

size_t LandTile::numberOf(const Model& model)
{
    auto isSame = [&](const LandModel& other) { return other.none.model.parts == model.parts && other.none.model.yaw == model.yaw; };
    auto found = std::ranges::find_if(models, isSame);
    auto number = static_cast<size_t>(found - models.begin());
    if (found == models.end()) {
        models.push_back({ModelCopies(model), ModelCopies(model)});
    }
    return number;
}

void LandTile::add(const Model& model, Vec3d place, const LandThing& thing)
{
    Object3d object(model, place);
    object.pos.y -= thing.scale * model.bottom;
    object.turnLeft(thing.turn);
    object.scale = thing.scale;
    object.tint = thing.tint;
    object.roughness = thing.roughness;
    object.sway = thing.sway;
    add(object, thing.trunk);
}

void LandTile::add(const Object3d& object, const std::optional<Cuboid>& trunk)
{
    // Walls look for it on this tile, and would have to look further and further
    if (!(std::abs(object.pos.x - middle.x) <= 1.5 * width && std::abs(object.pos.z - middle.z) <= 1.5 * width)) {
        throw std::invalid_argument("LandTile::add: this place isn't on the tile");
    }
    const size_t number = numberOf(object.model);
    const auto&  none = models[number].none;
    things.copies.try_emplace(number, none).first->second.add(object);
    if (trunk) {
        ModelCopies one = none;
        one.add(object);
        things.trunks.push_back(one.boxes(*trunk).front());
    }
}

// -------------------------------------------------------------------- Land

// What's the same for all tiles
struct Land::Recipe {
    Loader3d              g;
    HeightFunction        height;
    LandSettings          settings;
    Color                 color{WHITE};
    std::optional<Paint>  paint;
    std::optional<Ground> pictures; // one of these two

    Recipe(Loader3d g, const HeightFunction& height, const LandSettings& settings) : g{g}, height{height}, settings{settings}
    {
        checkSettings(height, settings);
        // The corners are floats. With this, the sides of two tiles are at exactly the same place.
        this->settings.tileSize = 2.0 * static_cast<float>(settings.tileSize / 2);
    }

    double size() const { return settings.tileSize; }
    Vec3d centerOf(Place place) const
    {
        return {(static_cast<double>(place.first) + 0.5) * size(), 0, (static_cast<double>(place.second) + 0.5) * size()};
    }
};

// The corners of its mesh are relative to its center. Far away from 0, a float isn't exact enough.
class Land::Tile : public LoadingJob
{
    std::shared_ptr<const Recipe> recipe;
    Triangles                     triangles; // until they're sent

    void read() override;
    bool send(int64_t& bytesLeft) override;
public:
    Vec3d                                  center;
    std::unique_ptr<const StaticMesh>      mesh;   // once it's done
    std::shared_ptr<const GroundTriangles> ground; // also

    std::vector<std::optional<LandTile::Things>> things; // for each planter that it's near enough for

    Tile(std::shared_ptr<const Recipe> recipe, Place place) : recipe{std::move(recipe)}, center{this->recipe->centerOf(place)} {}
};

void Land::Tile::read()
{
    const auto& settings = recipe->settings;
    const double size = recipe->size();
    triangles = landscapeTriangles(size, size, [&](double x, double z) { return recipe->height(center.x + x, center.z + z); },
                                   recipe->color, settings.pictureSize, settings.squares);

    const auto  offset = [&](double middle) { return static_cast<float>(std::fmod((middle - size / 2) / settings.pictureSize, PicturesUntilSame)); };
    const Vec2f firstPicture{offset(center.x), offset(center.z)};
    std::vector<Vec3d> places;
    for (auto& vertex : triangles.vertices) {
        const Vec3d place = center + Vec3d{vertex.pos};
        if (!std::isfinite(vertex.pos.y)) {
            throw std::invalid_argument("Land: the height at " + std::to_string(place.x) + ", " + std::to_string(place.z) + " isn't a number");
        }
        places.push_back(place);
        vertex.uv = Vec2f{vertex.uv.x + firstPicture.x, vertex.uv.y + firstPicture.y};
    }
    if (recipe->pictures) {
        Triangles inWorld = triangles;
        for (size_t i = 0; i < places.size(); i++) {
            inWorld.vertices[i].pos = Vec3f{places[i]};
        }
        recipe->pictures->setAmounts(inWorld);
        for (size_t i = 0; i < places.size(); i++) {
            triangles.vertices[i].color = inWorld.vertices[i].color;
        }
    }

    std::vector<Vec3d> corners;
    corners.reserve(triangles.indices.size());
    for (uint32_t index : triangles.indices) {
        corners.push_back(places[index]);
    }
    ground = std::make_shared<const GroundTriangles>(corners);
}

bool Land::Tile::send(int64_t& bytesLeft)
{
    mesh = recipe->pictures ? recipe->pictures->makeMesh(recipe->g, triangles) : recipe->paint->makeMesh(recipe->g, triangles);
    bytesLeft -= static_cast<int64_t>(triangles.vertices.size() * sizeof(Vertex3dUV));
    triangles = {}; // free the memory
    return true;
}

Land::Land(std::shared_ptr<const Recipe> recipe) : recipe{std::move(recipe)}, loader{std::make_unique<BackgroundLoader>()}
{
    ground->tileSize = this->recipe->size();
}

Land::Land(Loader3d g, const HeightFunction& height, const Paint& paint, const LandSettings& settings)
    : Land([&] {
          auto made = std::make_shared<Recipe>(g, height, settings);
          made->color = paint.material.color;
          made->paint = paint;
          return made;
      }())
{
}

Land::Land(Loader3d g, const HeightFunction& height, const Ground& pictures, const LandSettings& settings)
    : Land([&] {
          auto made = std::make_shared<Recipe>(g, height, settings);
          made->pictures = pictures;
          return made;
      }())
{
}

Land::~Land() = default;
Land::Land(Land&& other) noexcept = default;

Land& Land::operator=(Land&& other) noexcept
{
    loader = std::move(other.loader); // first, because this waits for tiles that are being made
    recipe = std::move(other.recipe);
    tiles = std::move(other.tiles);
    making = std::move(other.making);
    missing = std::move(other.missing);
    planned = other.planned;
    ground = std::move(other.ground);
    planters = std::move(other.planters);
    models = std::move(other.models);
    thingsChanged = other.thingsChanged;
    canPlant = other.canPlant;
    numUnplanted = other.numUnplanted;
    roughness = other.roughness;
    metal = other.metal;
    return *this;
}

// From the side that's nearest, and 0 inside the tile. Heights don't count.
double Land::distanceTo(Place place, Vec3d pos) const
{
    const Vec3d  center = recipe->centerOf(place);
    const double half = recipe->size() / 2;
    return std::hypot(std::max(std::abs(pos.x - center.x) - half, 0.0), std::max(std::abs(pos.z - center.z) - half, 0.0));
}

std::vector<Land::Place> Land::placesWithin(double distance, Vec3d pos) const
{
    const auto number = [&](double value) { return static_cast<int64_t>(std::floor(value / recipe->size())); };
    std::vector<Place> places;
    for (int64_t x = number(pos.x - distance); x <= number(pos.x + distance); x++) {
        for (int64_t z = number(pos.z - distance); z <= number(pos.z + distance); z++) {
            if (distanceTo({x, z}, pos) <= distance) {
                places.emplace_back(x, z);
            }
        }
    }
    return places;
}

void Land::plan(Vec3d pos)
{
    // A bit further than where they're made, so that going back and forth doesn't make them again
    const double tooFar = recipe->settings.distance + recipe->size();
    std::erase_if(making, [&](Place place) { return distanceTo(place, pos) > tooFar; });
    std::erase_if(ground->tiles, [&](const auto& tile) { return distanceTo(tile.first, pos) > tooFar; });
    if (std::erase_if(tiles, [&](const auto& tile) { return distanceTo(tile.first, pos) > tooFar; }) > 0) {
        thingsChanged = true;
    }

    for (auto& [place, tile] : tiles) {
        bool isLess = false;
        for (size_t i = 0; i < tile->things.size(); i++) {
            if (tile->things[i] && distanceTo(place, pos) > planters[i].distance + recipe->size()) {
                tile->things[i].reset();
                isLess = true;
            }
        }
        if (isLess) {
            thingsChanged = true;
            setTrunks(place);
        }
    }
    canPlant = true;

    missing = placesWithin(recipe->settings.distance, pos);
    std::erase_if(missing, [&](Place place) { return tiles.contains(place); });
    std::ranges::sort(missing, std::greater{}, [&](Place place) { return std::pair{distanceTo(place, pos), place}; });
    planned = pos;
}

void Land::finish(Place place)
{
    auto& tile = tiles[place];
    if (!tile) {
        tile = std::make_shared<Tile>(recipe, place);
        making.push_back(place);
        std::erase(missing, place);
        tile->runNow();
    }
    else {
        loader->finish(tile);
    }
}

void Land::takeFinished()
{
    for (Place place : making) {
        if (const auto& tile = tiles.at(place); tile->isDone()) {
            tile->throwIfFailed();
        }
    }
    std::erase_if(making, [&](Place place) {
        const auto& tile = tiles.at(place);
        if (!tile->isDone()) {
            return false;
        }
        ground->tiles[place].ground = tile->ground;
        canPlant = true;
        return true;
    });
}

void Land::onNewTile(const std::function<void(LandTile&)>& plant)
{
    onNewTile(plant, recipe->settings.distance);
}

void Land::onNewTile(const std::function<void(LandTile&)>& plant, double distance)
{
    if (!plant) {
        throw std::invalid_argument("Land::onNewTile needs a function");
    }
    if (!(distance > 0)) {
        throw std::invalid_argument("Land::onNewTile: the distance has to be larger than 0");
    }
    planters.push_back({plant, std::min(distance, recipe->settings.distance)});
    canPlant = true;
}

// On the tiles that are near enough, but only on a few in each frame, as far as they can wait
void Land::plantNear(Vec3d pos)
{
    if (planters.empty() || !canPlant) {
        return;
    }
    struct Waiting {
        double distance;
        Place  place;
        size_t planter;
        auto operator<=>(const Waiting&) const = default;
    };
    std::vector<Waiting> waiting;
    for (const auto& [place, tile] : ground->tiles) {
        const double distance = distanceTo(place, pos);
        const auto&  things = tiles.at(place)->things;
        for (size_t i = 0; i < planters.size(); i++) {
            if (distance <= planters[i].distance && (i >= things.size() || !things[i])) {
                waiting.push_back({distance, place, i});
            }
        }
    }
    std::ranges::sort(waiting);
    const size_t most = MaxMaking * planters.size();
    numUnplanted = static_cast<int>(waiting.size());
    for (size_t i = 0; i < waiting.size() && (i < most || waiting[i].distance <= recipe->size() / 4); i++) {
        plant(waiting[i].place, waiting[i].planter);
        numUnplanted--;
    }
    canPlant = numUnplanted > 0;
}

void Land::plant(Place place, size_t planter)
{
    Tile&          tile = *tiles.at(place);
    const uint64_t seed = mix(mix(mix(static_cast<uint64_t>(place.first)) + static_cast<uint64_t>(place.second)) + planter);
    LandTile       toFill(models, *ground, tile.center, recipe->size(), seed);
    planters[planter].plant(toFill);

    for (auto& [number, copies] : toFill.things.copies) {
        copies.sort();
    }
    tile.things.resize(planters.size());
    tile.things[planter] = std::move(toFill.things);
    thingsChanged = true;
    setTrunks(place);
}

void Land::setTrunks(Place place)
{
    std::vector<Cuboid> trunks;
    for (const auto& things : tiles.at(place)->things) {
        if (things) {
            trunks.insert(trunks.end(), things->trunks.begin(), things->trunks.end());
        }
    }
    ground->setTileWalls(place, trunks);
}

// One ModelCopies for all tiles is much faster to draw than one for each
void Land::collectThings()
{
    if (!thingsChanged) {
        return;
    }
    thingsChanged = false;
    for (auto& model : models) {
        model.all.clearSorted();
    }
    for (const auto& [place, tile] : tiles) {
        for (const auto& things : tile->things) {
            if (things) {
                for (const auto& [number, copies] : things->copies) {
                    models[number].all.addSorted(copies);
                }
            }
        }
    }
}

void Land::update(Vec3d pos)
{
    constexpr double Farthest = 1e12; // the numbers of the tiles would get too large
    if (!(std::abs(pos.x) < Farthest && std::abs(pos.z) < Farthest)) {
        throw std::invalid_argument("Land::update: this place isn't a number, or it's too far away");
    }
    const double size = recipe->size();
    if (!planned || std::hypot(pos.x - planned->x, pos.z - planned->z) > size / 8) {
        plan(pos);
    }
    for (Place place : placesWithin(size / 4, pos)) {
        finish(place);
    }
    loader->sendSome();
    takeFinished();
    plantNear(pos);
    collectThings();

    while (making.size() < MaxMaking && !missing.empty()) {
        const Place place = missing.back();
        missing.pop_back();
        auto tile = std::make_shared<Tile>(recipe, place);
        tiles[place] = tile;
        making.push_back(place);
        loader->add(std::move(tile));
    }
}

void Land::draw(Canvas3d& g) const
{
    const MeshLook look{.roughness = roughness, .metal = metal};
    for (const auto& [place, tile] : tiles) {
        if (tile->isDone() && tile->mesh) {
            mat4x4 matrix;
            mat4x4_translate(matrix, static_cast<float>(tile->center.x), 0, static_cast<float>(tile->center.z));
            g.drawMesh(*tile->mesh, matrix, look);
        }
    }
    for (const auto& model : models) {
        model.all.drawSorted(g);
    }
}

bool Land::isReady(Vec3d pos) const
{
    const auto number = [&](double value) { return static_cast<int64_t>(std::floor(value / recipe->size())); };
    return std::isfinite(pos.x) && std::isfinite(pos.z) && ground->tiles.contains({number(pos.x), number(pos.z)});
}

} // namespace mssm
