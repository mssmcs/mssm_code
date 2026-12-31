#include "canvasrenderer.h"
#include "expectnear.h"
#include "object3d.h"
#include "paths.h"
#include "softwarebackend.h"
#include "testloader.h"

#include <filesystem>
#include <memory>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace mssm;
using std::numbers::pi;
namespace fs = std::filesystem;

class Object3dTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    TestLoader loader{backend};
    std::unique_ptr<CanvasRenderer> canvas;

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<CanvasRenderer>(backend);
        canvas->beginFrame(40, 30);
    }
    void TearDown() override
    {
        canvas->beginFrame(40, 30);
        canvas->endFrame();
        EXPECT_TRUE(backend.meshes.empty()) << "a mesh was not destroyed";
        canvas.reset();
        EXPECT_TRUE(backend.textures.empty()) << "a texture was not destroyed";
        fs::remove_all(assets);
    }

    const std::vector<CanvasDraw3d>& finish()
    {
        canvas->endFrame();
        return backend.frame.draws3d;
    }

    const CanvasInstance& instance(const CanvasDraw3d& draw) const { return backend.frame.instances.at(draw.firstInstance); }

    // Where a point of the model ends up in the world
    Vec3d inWorld(const CanvasDraw3d& draw, float x, float y, float z) const
    {
        const vec4 point = {x, y, z, 1};
        vec4 world;
        mat4x4_mul_vec4(world, instance(draw).model, point);
        return {world[0], world[1], world[2]};
    }
};

TEST_F(Object3dTest, DrawsAtItsPlaceTurnedAndScaled)
{
    Object3d object(Model::box(loader, {1, 1, 1}), {10, 20, 30});
    object.scale = 2;
    object.turnLeft(pi / 2);
    object.tint = RED;
    canvas->setCameraParams({10, 20, 40}, {10, 20, 30}, {0, 1, 0}, 1, 100); // so it's in view
    object.draw(*canvas);
    auto& draw = finish().at(0);
    expectNear(inWorld(draw, 0, 0, 0), {10, 20, 30});
    expectNear(inWorld(draw, 0, 0, -1), {8, 20, 30}); // its front
    expectNear(inWorld(draw, 0, 1, 0), {10, 22, 30});
    EXPECT_EQ(instance(draw).tint, RED);
    EXPECT_EQ(instance(draw).glows, 0);
    expectNear(object.size(), {2, 2, 2});
}

TEST_F(Object3dTest, CanGlow)
{
    Object3d object(Model::sphere(loader, 1));
    object.glows = true;
    object.draw(*canvas);
    auto& draw = finish().at(0);
    EXPECT_EQ(instance(draw).glows, 1);
    EXPECT_EQ(instance(draw).halo, 1);
    EXPECT_EQ(instance(draw).tint, WHITE);
}

TEST_F(Object3dTest, CanGlowWithoutAHalo)
{
    Object3d object(Model::sphere(loader, 1));
    object.glows = true;
    object.glowAmount = 0;
    object.draw(*canvas);
    auto& draw = finish().at(0);
    EXPECT_EQ(instance(draw).glows, 1);
    EXPECT_EQ(instance(draw).halo, 0);
}

TEST_F(Object3dTest, MovesByItsVelocity)
{
    Object3d object(Model::box(loader, {1, 1, 1}), {1, 2, 3});
    object.velocity = {10, 0, -20};
    object.update(0.5);
    expectNear(object.pos, {6, 2, -7});
}

TEST_F(Object3dTest, TurnsRelativeToTheWayItFaces)
{
    Object3d plane(Model::box(loader, {1, 1, 1}));
    expectNear(plane.forward(), {0, 0, -1});
    expectNear(plane.right(), {1, 0, 0});
    expectNear(plane.up(), {0, 1, 0});

    plane.rollRight(pi / 2); // now its top points right
    expectNear(plane.up(), {1, 0, 0});
    plane.tipUp(pi / 2);
    expectNear(plane.forward(), {1, 0, 0});
    plane.turnLeft(pi / 2); // its left is up
    expectNear(plane.forward(), {0, 1, 0});
}

TEST_F(Object3dTest, TurnsTowardAPlace)
{
    Object3d object(Model::box(loader, {1, 1, 1}), {1, 1, 1});
    object.rollRight(1);
    object.turnToward({4, 5, 1});
    expectNear(object.forward(), {0.6, 0.8, 0});
    EXPECT_NEAR(object.rotation.roll(), 0, 1e-9);

    object.turnToward({1, 9, 1}); // straight up
    expectNear(object.forward(), {0, 1, 0});
    object.turnToward({1, 1, 1}); // nowhere
    expectNear(object.forward(), {0, 1, 0});
}

TEST_F(Object3dTest, CopiesShareAModel)
{
    std::vector<Object3d> forest;
    {
        Model tree = Model::cone(loader, 1, 3, GREEN);
        for (int i = 0; i < 100; i++) {
            forest.emplace_back(tree, Vec3d(i, 0, 0));
        }
    }
    EXPECT_EQ(backend.meshes.size(), 1u);
    forest.erase(forest.begin(), forest.begin() + 10);
    expectNear(forest.at(0).pos, {10, 0, 0});
    expectNear(forest.at(0).size(), {2, 3, 2});
}

TEST_F(Object3dTest, KeepsItsPictureAlive)
{
    std::optional<Image> picture{std::in_place, loader, 2, 2, ORANGE};
    auto texture = picture->textureIndex();
    Object3d object(Model::sphere(loader, 1, *picture));
    picture.reset();
    object.draw(*canvas);
    EXPECT_EQ(finish().at(0).texture, texture);
}

TEST_F(Object3dTest, CanHaveAMaterialWithSeveralPictures)
{
    Material bricks{.color = GREEN,
                    .picture = Image(loader, 2, 2, ORANGE),
                    .bumps = Image(loader, 2, 2, BLUE),
                    .roughness = Image(loader, 2, 2, WHITE)};
    Object3d wall(Model::box(loader, {4, 3, 1}, bricks));
    Object3d copy(wall);
    copy.roughness = 0.5;
    wall.draw(*canvas);
    copy.draw(*canvas);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    EXPECT_EQ(draws[0].instanceCount, 2u);
    EXPECT_EQ(draws[0].texture, bricks.picture->textureIndex());
    const CanvasMaps maps{.bumps = bricks.bumps->textureIndex(), .roughness = bricks.roughness->textureIndex()};
    EXPECT_EQ(draws[0].maps, maps);
    EXPECT_EQ(backend.frame.instances.at(0).roughness, 1);
    EXPECT_EQ(backend.frame.instances.at(1).roughness, 0.5f);
    EXPECT_EQ(backend.meshes.at(draws[0].mesh).vertices.at(0).color.x, 0);
    EXPECT_EQ(backend.meshes.at(draws[0].mesh).vertices.at(0).color.y, 1);
}

TEST_F(Object3dTest, MapsWorkWithoutAPicture)
{
    Object3d ball(Model::sphere(loader, 1, Material{.color = RED, .metal = Image(loader, 2, 2, WHITE)}));
    ball.draw(*canvas);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    EXPECT_EQ(backend.textures.at(draws[0].texture).pixels, std::vector<unsigned char>(4, 255));
    EXPECT_NE(draws[0].maps.metal, NoTexture);
    EXPECT_EQ(draws[0].maps.bumps, NoTexture);
}

TEST_F(Object3dTest, MakesAModelFromTriangles)
{
    TriangularMesh<Vertex3dUV> triangle;
    for (Vec3d p : {Vec3d{0, 0, 0}, Vec3d{5, 0, 0}, Vec3d{0, 4, 0}}) {
        triangle.vertices.push_back(Vertex3dUV{p, Vec3d{0, 0, 1}, Color(255, 255, 0), Vec2f{0, 0}});
    }
    EXPECT_THROW(Model::fromTriangles(loader, triangle), std::invalid_argument);
    triangle.indices = {0, 1, 2};
    auto model = Model::fromTriangles(loader, triangle, Color(255, 0, 255));
    expectNear(model.size(), {5, 4, 0});
    auto color = backend.meshes.begin()->second.vertices.at(0).color;
    EXPECT_FLOAT_EQ(color.x, 1);
    EXPECT_FLOAT_EQ(color.y, 0);
    EXPECT_FLOAT_EQ(color.z, 0);
}

TEST_F(Object3dTest, SaysThatASizeIsWrong)
{
    EXPECT_THROW(Model::box(loader, {1, 0, 1}), std::invalid_argument);
    EXPECT_THROW(Model::sphere(loader, -1), std::invalid_argument);
    EXPECT_THROW(Model::cylinder(loader, 1, 0), std::invalid_argument);
    EXPECT_THROW(Model::cone(loader, 0, 1), std::invalid_argument);
    EXPECT_THROW(Model::torus(loader, 1, std::nan("")), std::invalid_argument);
    EXPECT_THROW(Model::floor(loader, 1, 1, WHITE, 0), std::invalid_argument);
}

TEST_F(Object3dTest, WallsStopIt)
{
    Object3d player(Model::box(loader, {1, 2, 1}), {0, 1, 0});
    std::vector<Cuboid> walls{{{0, -1, 0}, {40, 2, 40}}, {{0, 1, -3}, {4, 2, 1}}};
    player.velocity = {1, -5, -10};
    auto stopped = player.update(0.5, walls);
    expectNear(player.pos, {0.5, 1, -2});
    expectNear(player.velocity, {1, 0, 0});
    EXPECT_TRUE(stopped.bottom && stopped.front);

    Walls fasterWalls;
    for (const Cuboid& wall : walls) {
        fasterWalls.add(wall);
    }
    Object3d other(Model::box(loader, {1, 2, 1}), {0, 1, 0});
    other.velocity = {1, -5, -10};
    stopped = other.update(0.5, fasterWalls);
    expectNear(other.pos, {0.5, 1, -2});
    expectNear(other.velocity, {1, 0, 0});
    EXPECT_TRUE(stopped.bottom && stopped.front);
}

TEST_F(Object3dTest, TouchesWithItsBox)
{
    Object3d a(Model::box(loader, {2, 4, 6}), {1, 0, 0});
    expectNear(a.box().center, {1, 0, 0});
    expectNear(a.box().size, {2, 4, 6});
    EXPECT_NEAR(a.sphere().radius, 2, 1e-6);
    Object3d b(Model::sphere(loader, 1), {2.5, 0, 0});
    EXPECT_NEAR(b.sphere().radius, 1, 1e-6);
    EXPECT_TRUE(a.touches(b));
    a.hitScale = 0.5;
    expectNear(a.box().size, {1, 2, 3});
    EXPECT_FALSE(a.touches(b));
    a.scale = 2;
    expectNear(a.box().size, {2, 4, 6});
}

TEST_F(Object3dTest, TurnedModelIsDrawnTurned)
{
    Object3d object(Model::box(loader, {1, 2, 3}).turned(pi / 2), {5, 0, 0});
    expectNear(object.size(), {3, 2, 1});
    object.draw(*canvas);
    expectNear(inWorld(finish().at(0), 0, 0, -1), {4, 0, 0});
}
