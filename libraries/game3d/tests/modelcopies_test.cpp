#include "canvasrenderer.h"
#include "expectnear.h"
#include "modelcopies.h"
#include "paths.h"
#include "softwarebackend.h"
#include "testloader.h"
#include "testshapes.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <vector>

using namespace mssm;
using std::numbers::pi;
namespace fs = std::filesystem;

class ModelCopiesTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    TestLoader loader{backend};
    std::unique_ptr<CanvasRenderer> canvas;
    std::mt19937 random{1};

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<CanvasRenderer>(backend);
        start();
    }
    void TearDown() override
    {
        canvas.reset();
        fs::remove_all(assets);
    }

    // Looks forward from 0, 0, 0
    void start()
    {
        canvas->beginFrame(200, 100);
        canvas->setCameraParams({0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 1, 10000);
        canvas->setLightParams({3000, 5000, 1000}, WHITE);
    }

    double any(double most) { return std::uniform_real_distribution<double>{-most, most}(random); }

    // All about each copy that's drawn, in any order
    std::multiset<std::vector<float>> drawn()
    {
        canvas->endFrame();
        std::multiset<std::vector<float>> all;
        for (auto& draw : backend.frame.draws3d) {
            for (uint32_t i = 0; i < draw.instanceCount; i++) {
                auto& instance = backend.frame.instances.at(draw.firstInstance + i);
                std::vector<float> values(&instance.model[3][0], &instance.model[3][0] + 4); // the place comes first, because it sorts them
                values.insert(values.end(), &instance.model[0][0], &instance.model[0][0] + 12);
                for (int value : {int{instance.tint.r}, int{instance.tint.g}, int{instance.tint.b}, int{instance.tint.a}, int{draw.hasShadows}}) {
                    values.push_back(static_cast<float>(value));
                }
                values.insert(values.end(), {instance.glows, instance.halo, instance.roughness, instance.metal, instance.swayBottom, instance.swayHeight, instance.sway});
                all.insert(values);
            }
        }
        start();
        return all;
    }
};

TEST_F(ModelCopiesTest, LookLikeObjects)
{
    Model model = Model::box(loader, {1, 2, 3}).turned(0.5);
    ModelCopies copies(model);
    std::vector<Object3d> objects;
    for (int i = 0; i < 500; i++) {
        Object3d object(i % 2 ? model : model.turned(1), {any(20), any(10), -50 + any(5)});
        object.rotation = Rotation::yawPitchRoll(any(3), any(1), any(3));
        object.scale = 1 + any(0.9);
        object.tint = Color(i % 256, 100, 50, i % 10 == 0 ? 100 : 255);
        object.glows = i % 7 == 0;
        object.glowAmount = i % 3;
        if (i % 5 == 0) {
            object.roughness = 0.25;
        }
        if (i % 6 == 0) {
            object.metal = 1;
        }
        object.sway = i % 4;
        objects.push_back(object);
        copies.add(object);
    }
    EXPECT_EQ(copies.size(), 500u);
    canvas->setWind({5, 0, 0});
    canvas->setShadowDistance(100);
    for (auto& object : objects) {
        object.draw(*canvas);
    }
    auto expected = drawn();
    EXPECT_EQ(expected.size(), 500u);

    // The same, except that how it was turned was put together in another order
    canvas->setShadowDistance(100);
    copies.draw(*canvas);
    auto actual = drawn();
    ASSERT_EQ(actual.size(), expected.size());
    for (auto a = actual.begin(), e = expected.begin(); a != actual.end(); ++a, ++e) {
        for (size_t i = 0; i < a->size(); i++) {
            ASSERT_NEAR((*a)[i], (*e)[i], 1e-5);
        }
    }
}

TEST_F(ModelCopiesTest, AddTakesAPlaceTurnScaleAndTint)
{
    Model model = Model::box(loader, {1, 2, 3});
    Object3d object(model, {1, 2, -20});
    object.turnLeft(1);
    object.scale = 0.5;
    object.tint = RED;
    ModelCopies copies(model);
    copies.add({1, 2, -20}, Rotation::yawPitchRoll(1, 0), 0.5, RED);
    copies.add({5, 2, -20});
    copies.draw(*canvas);
    auto actual = drawn();
    object.draw(*canvas);
    Object3d(model, {5, 2, -20}).draw(*canvas);
    EXPECT_EQ(actual, drawn());
}

TEST_F(ModelCopiesTest, AllOfThemCanSway)
{
    canvas->setWind({5, 0, 0});
    ModelCopies copies(Model::box(loader, {1, 2, 3}));
    copies.add({0, 0, -20});
    auto swayOf = [&] {
        copies.draw(*canvas);
        canvas->endFrame();
        auto& instances = backend.frame.instances;
        const float sway = instances.empty() ? -1 : instances[0].sway;
        start();
        return sway;
    };
    EXPECT_EQ(swayOf(), 0);
    copies.sway = 3;
    EXPECT_EQ(swayOf(), 3);
}

TEST_F(ModelCopiesTest, NothingInViewIsLeftOut)
{
    Model model = Model::sphere(loader, 1);
    ModelCopies copies(model);
    std::vector<Object3d> objects;
    for (int i = 0; i < 3000; i++) {
        // Most are close together, and some are far away
        double spread = i % 10 ? 50 : 2000;
        objects.emplace_back(model, Vec3d{any(spread), any(5), any(spread)});
        copies.add(objects.back());
    }
    for (auto& object : objects) {
        object.draw(*canvas);
    }
    auto expected = drawn();
    copies.draw(*canvas);
    auto actual = drawn();
    EXPECT_TRUE(std::ranges::includes(actual, expected));
    EXPECT_GE(actual.size(), expected.size());
    EXPECT_LT(actual.size(), 2000u); // those behind the camera are left out
}

TEST_F(ModelCopiesTest, HiddenOnesCastShadows)
{
    ModelCopies copies(Model::box(loader, {4, 4, 4}));
    copies.add({60, 50, -30}); // above the view, and between the light and the ground
    canvas->setShadowDistance(100);
    canvas->line3d({0, 0, -20}, {1, 0, -20}, RED);
    copies.draw(*canvas);
    canvas->endFrame();
    EXPECT_EQ(backend.frame.draws3d.size(), 1u);
    EXPECT_FALSE(backend.frame.shadows.casters.empty());
}

TEST_F(ModelCopiesTest, FarAreasHaveSimplerVersions)
{
    auto triangles = ballTriangles(1, WHITE);
    ModelCopies copies(Model::fromTriangles(loader, triangles));
    for (int i = 0; i < 200; i++) {
        copies.add({any(1), any(1), -4 + any(1)});
        copies.add({any(3), any(3), -2000 + any(3)});
    }
    loader.finishSimplifying();
    copies.draw(*canvas);
    canvas->endFrame();
    std::vector<size_t> numIndices;
    uint32_t numCopies = 0;
    for (auto& draw : backend.frame.draws3d) {
        numIndices.push_back(backend.meshes.at(draw.mesh).indices.size());
        numCopies += draw.instanceCount;
    }
    std::ranges::sort(numIndices);
    ASSERT_GE(numIndices.size(), 2u);
    EXPECT_LT(numIndices.front(), triangles.indices.size() / 5);
    EXPECT_GT(numIndices.back(), 2 * numIndices.front());
    EXPECT_EQ(numCopies, 400u);
}

TEST_F(ModelCopiesTest, ThousandsAreSimplerInTheFirstFrame)
{
    auto triangles = ballTriangles(1, WHITE);
    Model large = Model::fromTriangles(loader, ballTriangles(1, WHITE, 512)); // the simplifier starts with this
    ModelCopies copies(Model::fromTriangles(loader, triangles));
    for (int i = 0; i < 2000; i++) {
        copies.add({any(10), any(10), -2000});
    }
    copies.draw(*canvas);
    canvas->endFrame();
    ASSERT_EQ(backend.frame.draws3d.size(), 1u);
    EXPECT_LT(backend.meshes.at(backend.frame.draws3d[0].mesh).indices.size(), triangles.indices.size() / 5);
}

TEST_F(ModelCopiesTest, EachHasTheVersionItWouldHaveAlone)
{
    Model model = Model::fromTriangles(loader, ballTriangles(5, WHITE));
    loader.finishSimplifying();
    ModelCopies copies(model);
    std::vector<Object3d> objects;
    for (int i = 0; i < 1000; i++) {
        objects.emplace_back(model, Vec3d{any(100), any(100), any(100)});
        objects.back().scale = 1.5 + any(1);
        copies.add(objects.back());
    }
    // How many of each version are in view
    auto count = [&] {
        canvas->endFrame();
        std::map<MeshId, int> numCopies;
        for (auto& draw : backend.frame.draws3d) {
            for (uint32_t i = 0; i < draw.instanceCount; i++) {
                // The copies can have some more that are just out of view
                auto& place = backend.frame.instances.at(draw.firstInstance + i).model[3];
                bool isInView = place[2] < -2 && std::abs(place[0]) < -place[2] && std::abs(place[1]) < -place[2] / 2;
                numCopies[draw.mesh] += isInView;
            }
        }
        start();
        return numCopies;
    };
    for (auto& object : objects) {
        object.draw(*canvas);
    }
    auto expected = count();
    EXPECT_GE(expected.size(), 3u);
    copies.draw(*canvas);
    EXPECT_EQ(count(), expected);
}

TEST_F(ModelCopiesTest, CanChange)
{
    ModelCopies copies(Model::box(loader, {1, 1, 1}));
    copies.draw(*canvas);
    EXPECT_EQ(drawn().size(), 0u);
    for (int i = 0; i < 100; i++) {
        copies.add({0, 0, -20}); // all in the same place
    }
    copies.draw(*canvas);
    EXPECT_EQ(drawn().size(), 100u);
    copies.add({1, 0, -20});
    copies.draw(*canvas);
    EXPECT_EQ(drawn().size(), 101u);
    copies.clear();
    EXPECT_EQ(copies.size(), 0u);
    copies.draw(*canvas);
    EXPECT_EQ(drawn().size(), 0u);
    copies.add({1, 0, -20});
    copies.draw(*canvas);
    EXPECT_EQ(drawn().size(), 1u);
}

TEST_F(ModelCopiesTest, ObjectsNeedTheSameModel)
{
    ModelCopies copies(Model::box(loader, {1, 1, 1}));
    EXPECT_THROW(copies.add(Object3d(Model::box(loader, {1, 1, 1}))), std::logic_error);
}

TEST_F(ModelCopiesTest, CanBeWalls)
{
    ModelCopies copies(Model::box(loader, {2, 4, 6}));
    copies.add({10, 0, 0});
    copies.add({20, 1, 0}, Rotation::yawPitchRoll(pi / 2, 0), 0.5);
    Walls walls;
    walls.add({{0, -5, 0}, {1, 1, 1}});
    walls.add(copies);
    ASSERT_EQ(walls.size(), 3u);
    auto one = walls.near({{10, 0, 0}, {1, 1, 1}});
    ASSERT_EQ(one.size(), 1u);
    expectNear(one[0].center, {10, 0, 0});
    expectNear(one[0].size, {2, 4, 6});
    auto turned = walls.near({{20, 0, 0}, {1, 1, 1}});
    ASSERT_EQ(turned.size(), 1u);
    expectNear(turned[0].center, {20, 1, 0});
    expectNear(turned[0].size, {3, 2, 1});
}

TEST_F(ModelCopiesTest, APartOfThemCanBeWalls)
{
    ModelCopies trees(Model::cone(loader, 3, 8));
    trees.add({10, 0, 0}, Rotation::yawPitchRoll(0.6, 0), 2);
    trees.add({30, 0, 0}, Rotation::yawPitchRoll(0, pi / 2)); // fell backward
    Walls walls;
    walls.add(trees, {{0, -3, 0}, {1, 2, 1}});
    auto trunk = walls.near({{10, -6, 0}, {1, 1, 1}});
    ASSERT_EQ(trunk.size(), 1u);
    expectNear(trunk[0].center, {10, -6, 0});
    expectNear(trunk[0].size, {2, 4, 2}); // it doesn't get thicker when it's turned
    EXPECT_TRUE(walls.near({{10, 0, 0}, {1, 1, 1}}).empty()); // below the crown

    auto fallen = walls.near({{30, 0, 0}, {1, 1, 10}});
    ASSERT_EQ(fallen.size(), 1u);
    expectNear(fallen[0].center, {30, 0, -3});
    expectNear(fallen[0].size, {1, 1, 2});
}

// The part is where someone sees it when the model isn't turned by a copy
TEST_F(ModelCopiesTest, WallsKnowThatTheModelIsTurned)
{
    ModelCopies copies(Model::box(loader, {2, 4, 6}).turned(pi / 2));
    copies.add({10, 0, 0});
    Walls walls;
    walls.add(copies);
    walls.add(copies, {{2, 5, 0}, {4, 2, 1}});
    auto whole = walls.near({{10, 0, 0}, {1, 1, 1}});
    ASSERT_EQ(whole.size(), 1u);
    expectNear(whole[0].size, {6, 4, 2});
    auto part = walls.near({{12, 5, 0}, {1, 1, 1}});
    ASSERT_EQ(part.size(), 1u);
    expectNear(part[0].center, {12, 5, 0});
    expectNear(part[0].size, {4, 2, 1});
}
