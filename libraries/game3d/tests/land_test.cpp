#include "canvasrenderer.h"
#include "expectnear.h"
#include "land.h"
#include "object3d.h"
#include "paths.h"
#include "softwarebackend.h"
#include "testloader.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <utility>

using namespace mssm;
namespace fs = std::filesystem;

namespace {

double hills(double x, double z)
{
    return 5 * std::sin(x / 20) * std::cos(z / 25);
}

class LandTest : public ::testing::Test
{
protected:
    fs::path        assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    TestLoader      loader{backend};
    LandSettings    small{.distance = 100, .tileSize = 32, .squares = 8}; // these meshes have no simpler versions

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
    }
    void TearDown() override { fs::remove_all(assets); }

    static void makeAll(Land& land, Vec3d pos)
    {
        land.update(pos);
        while (land.numLoading() > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            land.update(pos);
        }
    }

    // What the land draws: each mesh, by the x and z of its center
    std::map<std::pair<float, float>, SoftwareBackend::Mesh> drawn(const Land& land, Vec3d below = {0, 0, 0})
    {
        CanvasRenderer canvas(backend);
        canvas.beginFrame(200, 200);
        canvas.setCameraParams(below + Vec3d{0, 5000, 0}, below, {0, 0, -1}, 1, 10000); // so high that everything is in view
        land.draw(canvas);
        canvas.endFrame();
        std::map<std::pair<float, float>, SoftwareBackend::Mesh> found;
        for (const auto& draw : backend.frame.draws3d) {
            for (uint32_t i = 0; i < draw.instanceCount; i++) {
                const auto& place = backend.frame.instances.at(draw.firstInstance + i).model[3];
                found[{place[0], place[2]}] = backend.meshes.at(draw.mesh);
            }
        }
        return found;
    }
};

// A number that repeats after each picture, and how far two of them are from each other
double betweenPictures(float a, float b)
{
    return std::abs(std::remainder(static_cast<double>(a) - b, 1.0));
}

} // namespace

TEST_F(LandTest, IsAsHighAsTheFunctionSays)
{
    Land land(loader, hills, GREEN, small);
    makeAll(land, {0, 0, 0});
    for (double x = -96; x <= 96; x += 4) {
        for (double z = -96; z <= 96; z += 4) { // the corners of the squares, and some are on the sides of tiles
            if (std::hypot(x, z) < 100) {
                ASSERT_NEAR(land.walls().groundBelow({x, 100, z}).value(), hills(x, z), 1e-5) << x << ", " << z;
            }
        }
    }
}

TEST_F(LandTest, GoesAsFarAsItShould)
{
    Land land(loader, hills, GREEN, small);
    EXPECT_FALSE(land.isReady({0, 0, 0}));
    for (Vec3d player : {Vec3d{0, 0, 0}, Vec3d{150, 0, -70}, Vec3d{-1e6, 0, 2e6}}) {
        makeAll(land, player);
        for (int i = 0; i < 32; i++) {
            double angle = i * std::numbers::pi / 16;
            Vec3d  out{std::cos(angle), 0, std::sin(angle)};
            EXPECT_TRUE(land.isReady(player + out * 99));
            EXPECT_TRUE(land.walls().groundBelow(player + out * 99 + Vec3d{0, 50, 0}));
            EXPECT_FALSE(land.isReady(player + out * 200)); // these were never made, or they're gone again
            EXPECT_FALSE(land.walls().groundBelow(player + out * 200 + Vec3d{0, 50, 0}));
        }
        size_t numTiles = drawn(land, player).size();
        EXPECT_GT(numTiles, 30u); // a circle with a radius of 100 is as large as 31 of them
        EXPECT_LT(numTiles, 75u);
        EXPECT_EQ(backend.meshes.size(), numTiles); // the others are gone from the graphics card too
    }
}

TEST_F(LandTest, MakesTheNearestTilesFirst)
{
    Land land(loader, hills, GREEN, {.distance = 300, .tileSize = 32, .squares = 8});
    land.update({16, 0, 16});
    EXPECT_TRUE(land.isReady({16, 0, 16})); // without waiting for the others
    EXPECT_GT(land.numLoading(), 200);

    // At any time, those that are missing aren't much nearer than those that are ready
    auto toCenter = [](const auto& place) { return std::hypot(place.first - 16, place.second - 16); };
    while (land.numLoading() > 0) {
        land.update({16, 0, 16});
        auto   ready = drawn(land);
        double farthest = 0;
        for (const auto& [place, mesh] : ready) {
            farthest = std::max<double>(farthest, toCenter(place));
        }
        for (float x = -272; x <= 304; x += 32) {
            for (float z = -272; z <= 304; z += 32) {
                if (toCenter(std::pair{x, z}) < farthest - 100) {
                    EXPECT_TRUE(ready.contains({x, z})) << x << ", " << z;
                }
            }
        }
    }
}

TEST_F(LandTest, IsMadeAgainOnlyWhereItIsMissing)
{
    std::atomic<int> numCalls{0};
    Land land(loader, [&](double x, double z) { numCalls++; return hills(x, z); }, GREEN, small);
    makeAll(land, {0, 0, 0});
    int numBefore = numCalls;
    makeAll(land, {31, 0, 0});
    EXPECT_GT(numCalls, numBefore);
    numBefore = numCalls;
    for (int i = 0; i < 5; i++) { // a short way back and forth
        makeAll(land, {0, 0, 0});
        makeAll(land, {31, 0, 0});
    }
    EXPECT_EQ(numCalls, numBefore);
}

TEST_F(LandTest, HasGroundUnderAFastPlayer)
{
    LandSettings settings{.distance = 100, .tileSize = 32, .squares = 8};
    Land         land(loader, hills, GREEN, settings);
    Cuboid       player{{0, hills(0, 0) + 1, 0}, {0.6, 2, 0.6}};
    double       speedDown = 0;
    for (int i = 0; i < 600; i++) { // no pauses, so the other threads can hardly keep up
        land.update(player.center);
        speedDown += 25 / 60.0;
        if (move(player, Vec3d{80, -speedDown, 33} / 60, land.walls()).bottom) {
            speedDown = 0;
        }
        double feet = player.center.y - 1;
        ASSERT_GT(feet, hills(player.center.x, player.center.z) - 0.3) << "after " << i << " frames"; // it's flat between the corners
    }
    EXPECT_GT(player.center.x, 500);

    player.center = {-7000, hills(-7000, 9000) + 1, 9000}; // a jump to a place without any land yet
    land.update(player.center);
    EXPECT_TRUE(land.isReady(player.center));
    EXPECT_TRUE(move(player, {0, -3, 0}, land.walls()).bottom);
}

TEST_F(LandTest, StopsARayAndKeepsBoxes)
{
    Land land(loader, [](double, double) { return 2.0; }, GREEN, small);
    land.walls().add({{5, 3, 0}, {1, 2, 1}});
    makeAll(land, {0, 0, 0});
    EXPECT_NEAR(hitDistance(Ray{{0, 5, 0}, {0, -1, 0}}, land.walls()).value(), 3, 1e-6);
    EXPECT_NEAR(hitDistance(Ray{{70, 32, -60}, {-3, -3, 0}}, land.walls()).value(), 30 * std::sqrt(2), 1e-5);
    EXPECT_NEAR(hitDistance(Ray{{0, 3, 0}, {1, 0, 0}}, land.walls()).value(), 4.5, 1e-9);
    EXPECT_FALSE(hitDistance(Ray{{0, 5, 0}, {0, 1, 0}}, land.walls()));

    Object3d ball(Model::sphere(loader, 1), {-31.9, 10, 32}); // at a corner where four tiles meet
    ball.velocity = {-1, -100, 1};
    EXPECT_TRUE(ball.update(0.2, land.walls()).bottom);
    EXPECT_NEAR(ball.pos.y, 3, 1e-6);

    land.walls().clear(); // the box is gone, and the land isn't
    EXPECT_FALSE(hitDistance(Ray{{0, 3, 0}, {1, 0, 0}}, land.walls()));
    EXPECT_TRUE(land.walls().groundBelow({0, 5, 0}));
}

// The corners on the side between two tiles are in both of them, and have to be the same
TEST_F(LandTest, HasNoSeams)
{
    backend.allowsLayers = true;
    Ground pictures(Image(loader, 1, 1, GREEN));
    pictures.addWhere(Image(loader, 1, 1, RED), [](double x, double z) { return 0.5 + 0.5 * std::sin(x / 30 + z / 9); });
    pictures.addOnSlopes(Image(loader, 1, 1, BLUE), 0.2);
    for (Vec3d player : {Vec3d{0, 0, 0}, Vec3d{3000, 0, -6000}}) { // at 3000, the numbers of the pictures start again
        Land land(loader, hills, pictures, {.pictureSize = 3, .distance = 100, .tileSize = 32, .squares = 8});
        makeAll(land, player);
        std::map<std::pair<float, float>, Vertex3dUV> corners;
        int numShared = 0;
        for (const auto& [center, mesh] : drawn(land, player)) {
            for (const auto& vertex : mesh.vertices) {
                const float x = center.first + vertex.pos.x;
                const float z = center.second + vertex.pos.z;
                EXPECT_NEAR(vertex.pos.y, hills(x, z), 1e-5);
                auto [found, isNew] = corners.try_emplace({x, z}, vertex);
                if (isNew) {
                    continue;
                }
                numShared++;
                const Vertex3dUV& other = found->second;
                EXPECT_EQ(vertex.pos.y, other.pos.y);
                EXPECT_NEAR(vertex.normal.x, other.normal.x, 1e-5);
                EXPECT_NEAR(vertex.normal.z, other.normal.z, 1e-5);
                EXPECT_NEAR(vertex.color.x, other.color.x, 1e-5);
                EXPECT_NEAR(vertex.color.y, other.color.y, 1e-5);
                for (float larger : {1.0f, 0.137f}) { // the second one is in ground.wgsl
                    EXPECT_LT(betweenPictures(vertex.uv.x * larger, other.uv.x * larger), 2e-4);
                    EXPECT_LT(betweenPictures(vertex.uv.y * larger, other.uv.y * larger), 2e-4);
                }
            }
        }
        EXPECT_GT(numShared, 500);
    }
}

TEST_F(LandTest, ShowsItsPaint)
{
    Land green(loader, hills, GREEN, small);
    green.update({0, 0, 0});
    green.roughness = 0.9;
    auto meshes = drawn(green);
    ASSERT_FALSE(meshes.empty());
    EXPECT_FLOAT_EQ(meshes.begin()->second.vertices[0].color.x, GREEN.toRealVec4<Vec4f>().x);
    EXPECT_FLOAT_EQ(meshes.begin()->second.vertices[0].color.y, GREEN.toRealVec4<Vec4f>().y);
    EXPECT_EQ(backend.frame.draws3d.at(0).texture, NoTexture);
    EXPECT_FLOAT_EQ(backend.frame.instances.at(0).roughness, 0.9f);

    Land picture(loader, hills, Image(loader, 1, 1, BLUE), small);
    picture.update({0, 0, 0});
    drawn(picture);
    EXPECT_NE(backend.frame.draws3d.at(0).texture, NoTexture);
}

TEST_F(LandTest, SaysWhatIsWrong)
{
    EXPECT_THROW(Land(loader, nullptr, GREEN), std::invalid_argument);
    EXPECT_THROW(Land(loader, hills, GREEN, {.pictureSize = 0}), std::invalid_argument);
    EXPECT_THROW(Land(loader, hills, GREEN, {.distance = -1}), std::invalid_argument);
    EXPECT_THROW(Land(loader, hills, GREEN, {.squares = 0}), std::invalid_argument);
    EXPECT_THROW(Land(loader, hills, GREEN).update({std::numeric_limits<double>::quiet_NaN(), 0, 0}), std::invalid_argument);

    Land nearby(loader, [](double x, double) { return std::sqrt(x + 4); }, GREEN, small); // not a number on the left
    EXPECT_THROW(nearby.update({0, 0, 0}), std::invalid_argument);

    // The same in another thread
    Land distant(loader, [](double x, double) { return std::sqrt(x + 50); }, GREEN, small);
    distant.update({16, 0, 16});
    EXPECT_THROW(makeAll(distant, {16, 0, 16}), std::invalid_argument);
    EXPECT_TRUE(distant.isReady({16, 0, 16}));
}

TEST_F(LandTest, CanBeReplacedWhileItIsMade)
{
    Land land(loader, hills, GREEN);
    {
        auto height = std::make_unique<double>(3);
        land = Land(loader, [&](double, double) { return *height; }, GREEN);
        land.update({0, 0, 0});
        EXPECT_NEAR(land.walls().groundBelow({0, 10, 0}).value(), 3, 1e-6);
        land = Land(loader, hills, GREEN); // from here on, nothing uses the other height
    }
    makeAll(land, {500, 0, 0});
    EXPECT_NEAR(land.walls().groundBelow({500, 100, 0}).value(), hills(500, 0), 1e-5);
}

// ------------------------------------------------------- things on the tiles

class LandThingsTest : public LandTest
{
protected:
    Model tree = Model::box(loader, {2, 6, 2});

    size_t numTrees(const Land& land, Vec3d below = {0, 0, 0}) { return placesOfTrees(land, below).size(); }

    std::set<std::tuple<float, float, float>> placesOfTrees(const Land& land, Vec3d below = {0, 0, 0})
    {
        drawn(land, below);
        std::set<std::tuple<float, float, float>> found;
        for (const auto& draw : backend.frame.draws3d) {
            if (backend.meshes.at(draw.mesh).indices.size() == 36) {
                for (uint32_t i = 0; i < draw.instanceCount; i++) {
                    const auto& place = backend.frame.instances.at(draw.firstInstance + i).model[3];
                    found.insert({place[0], place[1], place[2]});
                }
            }
        }
        return found;
    }
};

TEST_F(LandThingsTest, StandOnTheGroundOfEachTile)
{
    Land land(loader, hills, GREEN, small);
    int  numCalls = 0;
    land.onNewTile([&](LandTile& tile) {
        numCalls++;
        EXPECT_EQ(tile.size(), 32);
        for (int i = 0; i < 5; i++) {
            Vec3d place = tile.randomPlace();
            EXPECT_LE(std::abs(place.x - tile.center().x), 16);
            EXPECT_LE(std::abs(place.z - tile.center().z), 16);
            tile.add(tree, place, {.scale = 0.5});
        }
    });
    makeAll(land, {0, 0, 0});
    auto trees = placesOfTrees(land);
    EXPECT_EQ(trees.size(), 5u * static_cast<size_t>(numCalls));
    EXPECT_GT(numCalls, 30);
    for (auto [x, y, z] : trees) {
        EXPECT_NEAR(y - 1.5, land.walls().groundBelow({x, 99, z}).value(), 1e-3); // half of its height above it
    }
}

TEST_F(LandThingsTest, AreTheSameWhenThePlayerComesBack)
{
    auto planted = [&](Land& land) {
        land.onNewTile([&](LandTile& tile) { tile.add(tree, tile.randomPlace()); });
        land.onNewTile([&](LandTile& tile) { tile.add(tree, tile.randomPlace()); }, 50);
    };
    Land land(loader, hills, GREEN, small);
    planted(land);
    makeAll(land, {0, 0, 0});
    auto before = placesOfTrees(land);
    makeAll(land, {5000, 0, 0});
    EXPECT_GT(numTrees(land, {5000, 0, 0}), 30u);
    makeAll(land, {0, 0, 0});
    EXPECT_EQ(placesOfTrees(land), before); // and the second function didn't get the same places as the first one

    Land again(loader, hills, GREEN, small);
    planted(again);
    makeAll(again, {0, 0, 0});
    EXPECT_EQ(placesOfTrees(again), before);
}

TEST_F(LandThingsTest, CanBeOnlyNearThePlayer)
{
    Land land(loader, hills, GREEN, small);
    makeAll(land, {16, 0, 16});
    land.onNewTile([&](LandTile& tile) { tile.add(tree, tile.center()); }, 40); // tiles that are there already count too
    EXPECT_EQ(numTrees(land), 0u);
    makeAll(land, {16, 0, 16});
    size_t numNear = numTrees(land);
    EXPECT_GE(numNear, 9u); // the next tile begins 16 away, and the one after it 48 away
    EXPECT_LE(numNear, 21u);

    for (int i = 0; i < 20; i++) { // far enough that the first ones disappear, but not their ground
        makeAll(land, {16.0 + i * 5, 0, 16});
    }
    auto trees = placesOfTrees(land);
    EXPECT_TRUE(land.isReady({16, 0, 16}));
    EXPECT_FALSE(std::ranges::any_of(trees, [](auto& tree) { return std::get<0>(tree) < 16; }));
    EXPECT_LE(trees.size(), 35u);
}

TEST_F(LandThingsTest, TrunksStopThePlayerAndRays)
{
    Land land(loader, [](double, double) { return 0.0; }, GREEN, small);
    land.onNewTile([&](LandTile& tile) {
        // On the border, so that half of it is in the next tile. The trunk is turned by a quarter.
        tile.add(tree, tile.center() + Vec3d{16, 0, 0}, {.turn = std::numbers::pi / 2, .trunk = Cuboid{{0, -2, 0}, {2, 2, 1}}});
    });
    land.walls().add({{-10, 1, 0}, {1, 2, 1}});
    makeAll(land, {16, 0, 16});
    EXPECT_EQ(land.walls().size(), 1u);
    EXPECT_EQ(land.walls().near({{32, 1, 16}, {0.1, 0.1, 0.1}}).size(), 1u);

    for (double side : {-1, 1}) {
        Cuboid player{{32 + side * 5, 1, 16}, {1, 2, 1}};
        Sides3d stopped = move(player, {-side * 20, 0, 0}, land.walls());
        EXPECT_TRUE(side < 0 ? stopped.right : stopped.left);
        EXPECT_NEAR(player.center.x, 32 + side, 1e-3); // half of the trunk, and half of the player
        EXPECT_NEAR(hitDistance(Ray{{32 + side * 5, 1, 16}, {-side, 0, 0}}, land.walls()).value(), 4.5, 1e-6);
    }
    Cuboid inside{{32.4, 1, 16}, {1, 2, 1}}; // it's pushed out
    move(inside, {0, 0, 0}, land.walls());
    EXPECT_NEAR(std::abs(inside.center.x - 32), 1, 1e-3);

    land.walls().clear();
    EXPECT_TRUE(land.walls().near({{-10, 1, 0}, {1, 1, 1}}).empty());
    EXPECT_FALSE(land.walls().near({{32, 1, 16}, {1, 1, 1}}).empty());

    makeAll(land, {3000, 0, 16}); // they're gone with their tile
    EXPECT_TRUE(land.walls().near({{32, 1, 16}, {1, 1, 1}}).empty());
}

// The same walls in a land and in a Walls stop things in the same way
TEST_F(LandThingsTest, StopThingsLikeOtherWalls)
{
    Land  land(loader, [](double, double) { return 0.0; }, GREEN, small);
    Walls others;
    others.addGround(Object3d(Model::floor(loader, 400, 400)));
    land.onNewTile([&](LandTile& tile) {
        for (int i = 0; i < 30; i++) {
            Object3d object(tree, tile.randomPlace());
            object.scale = tile.randomDouble(0.2, 1);
            const Cuboid whole{{0, 0, 0}, tree.size()};
            tile.add(object, whole);
            others.add({object.pos, tree.size() * object.scale});
        }
    });
    makeAll(land, {0, 0, 0});
    std::mt19937 random{3};
    auto any = [&](double most) { return std::uniform_real_distribution(-most, most)(random); };
    for (int i = 0; i < 2000; i++) {
        Cuboid box{{any(60), 2.5 + any(1.5), any(60)}, {0.5, 1, 0.5}};
        if (!others.near(box).empty()) {
            continue; // it would be pushed out in another order
        }
        Cuboid      same = box;
        const Vec3d way{any(8), any(3), any(8)};
        move(box, way, others);
        move(same, way, land.walls());
        ASSERT_NEAR(box.center.x, same.center.x, 1e-4);
        ASSERT_NEAR(box.center.y, same.center.y, 1e-4);
        ASSERT_NEAR(box.center.z, same.center.z, 1e-4);
        ASSERT_NEAR(hitDistance(Ray{box.center, {way.x, -4, way.z}}, others).value(), hitDistance(Ray{box.center, {way.x, -4, way.z}}, land.walls()).value(), 1e-3);
    }
}

TEST_F(LandThingsTest, SayWhatIsWrong)
{
    Land land(loader, hills, GREEN, small);
    EXPECT_THROW(land.onNewTile(nullptr), std::invalid_argument);
    EXPECT_THROW(land.onNewTile([](LandTile&) {}, 0), std::invalid_argument);
    land.onNewTile([&](LandTile& tile) { tile.add(tree, {1000, 0, 0}); });
    EXPECT_THROW(land.update({0, 0, 0}), std::invalid_argument);
}

TEST_F(LandThingsTest, RandomNumbersStayInTheirRange)
{
    Land land(loader, hills, GREEN, small);
    std::set<int> numbers;
    land.onNewTile([&](LandTile& tile) {
        for (int i = 0; i < 100; i++) {
            double number = tile.randomDouble(-2, 3);
            EXPECT_GE(number, -2);
            EXPECT_LT(number, 3);
            numbers.insert(tile.randomInt(-1, 2));
        }
    });
    land.update({0, 0, 0});
    EXPECT_EQ(numbers, (std::set{-1, 0, 1, 2}));
}
