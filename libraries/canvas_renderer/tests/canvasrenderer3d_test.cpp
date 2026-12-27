#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <tuple>
#include <random>
#include <stdexcept>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "canvasrenderer.h"
#include "paths.h"
#include "softwarebackend.h"

using namespace mssm;
namespace fs = std::filesystem;

// A 200 x 100 canvas. The camera is 10 in front of 0, 0, 0 and sees 90 degrees from the bottom
// to the top, so there it sees 10 up, 10 down, 20 left and 20 right.
class CanvasRenderer3dTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    CanvasMeshLoader loader{backend};
    std::unique_ptr<CanvasRenderer> canvas;

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<CanvasRenderer>(backend);
        canvas->setCameraParams({0, 0, 10}, {0, 0, 0}, {0, 1, 0}, 1, 100);
        canvas->beginFrame(200, 100);
    }
    void TearDown() override { fs::remove_all(assets); }

    const std::vector<CanvasDraw3d>& finish()
    {
        canvas->endFrame();
        return backend.frame.draws3d;
    }

    bool isDrawn(const StaticMesh& mesh, const mat4x4& model)
    {
        canvas->beginFrame(200, 100);
        canvas->drawMesh(mesh, model);
        return !finish().empty();
    }

    static TriangularMesh<Vertex3dUV> triangle()
    {
        TriangularMesh<Vertex3dUV> mesh;
        for (Vec3d p : {Vec3d{0, 0, 0}, Vec3d{5, 0, 0}, Vec3d{0, 5, 0}}) {
            mesh.vertices.push_back(Vertex3dUV{p, Vec3d{0, 0, 1}, WHITE, Vec2f{0, 0}});
        }
        mesh.indices = {0, 1, 2};
        return mesh;
    }

    const CanvasInstance& instance(const CanvasDraw3d& draw, uint32_t i = 0) const
    {
        EXPECT_LT(i, draw.instanceCount);
        return backend.frame.instances.at(draw.firstInstance + i);
    }

    // Where a point of the first copy ends up on the canvas, and its depth in z
    Vec3d onScreen(const CanvasDraw3d& draw, float x, float y, float z) const
    {
        const vec4 point = {x, y, z, 1};
        vec4 world, clip;
        mat4x4_mul_vec4(world, instance(draw).model, point);
        mat4x4_mul_vec4(clip, draw.viewProjection, world);
        return {(clip[0] / clip[3] + 1) * 100, (1 - clip[1] / clip[3]) * 50, clip[2] / clip[3]};
    }

    static void expectNear(Vec3d actual, Vec3d expected)
    {
        EXPECT_NEAR(actual.x, expected.x, 0.001);
        EXPECT_NEAR(actual.y, expected.y, 0.001);
        EXPECT_NEAR(actual.z, expected.z, 0.001);
    }
};

TEST_F(CanvasRenderer3dTest, CameraPutsPointsOnTheScreen)
{
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    auto& draw = finish().at(0);
    EXPECT_TRUE(draw.isLines);
    EXPECT_EQ(draw.vertexCount, 2u);
    double middleDepth = 100.0 / 99 * (1 - 1.0 / 10);
    expectNear(onScreen(draw, 0, 0, 0), {100, 50, middleDepth});
    expectNear(onScreen(draw, 20, 10, 0), {200, 0, middleDepth}); // top right
    expectNear(onScreen(draw, 0, 0, 9), {100, 50, 0});            // near
    expectNear(onScreen(draw, 0, 0, -90), {100, 50, 1});          // far
}

TEST_F(CanvasRenderer3dTest, ViewportSqueezesThePictureAndCutsOffTheRest)
{
    canvas->setViewport(100, 20, 50, 40);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->resetViewport();
    auto& draw = finish().at(0);
    EXPECT_EQ(draw.clip, (CanvasRect{100, 20, 50, 40}));
    Vec3d topRight = onScreen(draw, 20, 10, 0);
    EXPECT_NEAR(topRight.x, 150, 0.001);
    EXPECT_NEAR(topRight.y, 20, 0.001);
    Vec3d bottomLeft = onScreen(draw, -20, -10, 0);
    EXPECT_NEAR(bottomLeft.x, 100, 0.001);
    EXPECT_NEAR(bottomLeft.y, 60, 0.001);
}

TEST_F(CanvasRenderer3dTest, ShapesJoinUntilSomethingChanges)
{
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->line3d({0, 0, 0}, {0, 1, 0}, GREEN);
    canvas->polygon3d({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}, TRANSPARENT, BLUE); // triangles
    canvas->polygon3d({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}}, TRANSPARENT, BLUE);
    canvas->setLightParams({1, 2, 3}, YELLOW);
    canvas->polygon3d({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}}, TRANSPARENT, BLUE);
    canvas->pushClip(0, 0, 10, 10, false);
    canvas->polygon3d({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}}, TRANSPARENT, BLUE);
    canvas->popClip();
    canvas->polygon3d({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}}, TRANSPARENT, BLUE);

    auto& draws = finish();
    ASSERT_EQ(draws.size(), 5u);
    EXPECT_EQ(draws[0].vertexCount, 4u);
    EXPECT_EQ(draws[1].firstVertex, 4u);
    EXPECT_EQ(draws[1].vertexCount, 9u);
    EXPECT_EQ(draws[1].lightColor, WHITE);
    EXPECT_EQ(draws[2].lightColor, YELLOW);
    EXPECT_EQ(draws[2].lightPosition.z, 3);
    EXPECT_EQ(draws[3].clip, (CanvasRect{0, 0, 10, 10}));
    EXPECT_EQ(draws[4].clip, (CanvasRect{0, 0, 200, 100}));
}

TEST_F(CanvasRenderer3dTest, Keeps2dAnd3dInOrder)
{
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, RED);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, RED);
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, RED);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_EQ(draws[0].draws2dBefore, 1u);
    EXPECT_EQ(draws[1].draws2dBefore, 2u);
    ASSERT_EQ(backend.frame.draws.size(), 2u);
    EXPECT_EQ(backend.frame.draws[1].vertexCount, 12u);
}

TEST_F(CanvasRenderer3dTest, PolygonFacesItsFrontAndHasABorder)
{
    canvas->polygon3d({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}, RED, BLUE);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_EQ(draws[0].vertexCount, 6u);
    EXPECT_EQ(backend.frame.vertices3d[0].normal.z, 1);
    EXPECT_TRUE(draws[1].isLines);
    EXPECT_EQ(draws[1].vertexCount, 8u);
}

TEST_F(CanvasRenderer3dTest, ModelMatrixLastsUntilTheNextFrameAndCameraStays)
{
    mat4x4 model;
    mat4x4_translate(model, 5, 0, 0);
    canvas->setModelMatrix(model);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    EXPECT_NEAR(onScreen(finish().at(0), 0, 0, 0).x, 125, 0.001);

    canvas->beginFrame(200, 100);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    auto& draw = finish().at(0);
    EXPECT_NEAR(onScreen(draw, 5, 0, 0).x, 125, 0.001);
    EXPECT_EQ(draw.cameraPosition.z, 10);
}

TEST_F(CanvasRenderer3dTest, TriangleWriterDrawsWhenFinished)
{
    auto v = triangle().vertices;
    auto writer = canvas->getTriangleWriter(1); // more is fine
    writer->push(v[0], v[1], v[2]);
    writer->push(v[0]);
    writer->push(v[1], v[2]);
    writer->push(v[0]); // only a part of a triangle
    writer->finish();
    writer->finish();
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    EXPECT_FALSE(draws[0].isLines);
    EXPECT_EQ(draws[0].vertexCount, 6u);
}

TEST_F(CanvasRenderer3dTest, MeshLivesUntilItIsDrawn)
{
    mat4x4 model;
    mat4x4_translate(model, 5, 0, 0);
    {
        StaticMesh mesh{loader, triangle()};
        canvas->drawMesh(mesh, model);
    }
    EXPECT_EQ(backend.meshes.size(), 1u);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    EXPECT_NE(draws[0].mesh, NoMesh);
    EXPECT_NEAR(onScreen(draws[0], 0, 0, 0).x, 125, 0.001);
    EXPECT_TRUE(backend.meshes.empty());
}

TEST_F(CanvasRenderer3dTest, MeshLookIsForOneDraw)
{
    mat4x4 model;
    mat4x4_identity(model);
    StaticMesh mesh{loader, triangle()};
    canvas->drawMesh(mesh, model, {ORANGE, true});
    canvas->drawMesh(mesh, model);
    canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    ASSERT_EQ(draws[0].instanceCount, 2u);
    EXPECT_EQ(instance(draws[0]).tint, ORANGE);
    EXPECT_EQ(instance(draws[0]).glows, 1);
    for (auto& plain : {instance(draws[0], 1), instance(draws[1])}) {
        EXPECT_EQ(plain.tint, WHITE);
        EXPECT_EQ(plain.glows, 0);
    }
}

TEST_F(CanvasRenderer3dTest, MeshKeepsItsTexture)
{
    mat4x4 model;
    mat4x4_identity(model);
    CanvasImageLoader images{backend};
    std::optional<Image> image{std::in_place, images, 2, 2, ORANGE};
    auto texture = image->textureIndex();
    StaticMesh mesh{loader, triangle(), *image};
    image.reset();
    EXPECT_EQ(backend.textures.count(texture), 1u);
    EXPECT_EQ(mesh.internal->getMeshType(), MeshType::Textured);
    canvas->drawMesh(mesh, model);
    EXPECT_EQ(finish().at(0).texture, texture);
}

TEST_F(CanvasRenderer3dTest, EachCopyHasItsOwnBones)
{
    TriangularMesh<SkinnedVertex> bent;
    for (const auto& corner : triangle().vertices) {
        bent.vertices.push_back({corner, {0, 1, 0, 0}, {0.5, 0.5, 0, 0}});
    }
    bent.indices = {0, 1, 2};
    CanvasImageLoader images{backend};
    StaticMesh mesh{loader, bent, Image{images, 1, 1, WHITE}};
    EXPECT_EQ(mesh.internal->getMeshType(), MeshType::Skinned);
    EXPECT_EQ(mesh.internal->getBoneCount(), 2u);

    mat4x4 model;
    mat4x4_identity(model);
    std::vector<BoneMatrix> bones(2);
    bones[1][12] = 7;
    canvas->drawMesh(mesh, model, {.bones = bones});
    bones[1][12] = 8; // the first copy keeps its own
    canvas->drawMesh(mesh, model, {.bones = bones});
    bones.pop_back();
    EXPECT_THROW(canvas->drawMesh(mesh, model, {.bones = bones}), std::logic_error);

    // This one isn't in view without its bones, but they could move it there
    mat4x4 outside;
    mat4x4_translate(outside, 500, 0, 0);
    bones.emplace_back();
    canvas->drawMesh(mesh, outside, {.bones = bones});

    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    ASSERT_EQ(draws[0].instanceCount, 3u);
    EXPECT_EQ(backend.frame.bones.at(instance(draws[0], 0).firstBone + 1)[12], 7);
    EXPECT_EQ(backend.frame.bones.at(instance(draws[0], 1).firstBone + 1)[12], 8);
    canvas->beginFrame(200, 100);
    canvas->endFrame();
    EXPECT_TRUE(backend.frame.bones.empty());
}

TEST_F(CanvasRenderer3dTest, CopiesOfAMeshJoinEvenWithOthersBetween)
{
    StaticMesh trunk{loader, triangle()};
    StaticMesh leaves{loader, triangle()};
    mat4x4 model;
    for (int i = 0; i < 3; i++) {
        mat4x4_translate(model, static_cast<float>(i), 0, 0);
        canvas->drawMesh(trunk, model);
        canvas->setModelMatrix(model); // only matters for lines and polygons
        canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
        canvas->drawMesh(leaves, model, {GREEN});
    }
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 5u); // each line has its own model matrix
    EXPECT_EQ(backend.frame.instances.size(), 9u);
    int numLines = 0;
    int numMeshes = 0;
    for (auto& draw : draws) {
        if (draw.isLines) {
            EXPECT_EQ(draw.instanceCount, 1u);
            EXPECT_EQ(instance(draw).model[3][0], numLines++);
            continue;
        }
        ASSERT_EQ(draw.instanceCount, 3u);
        for (int i = 0; i < 3; i++) {
            EXPECT_EQ(instance(draw, i).model[3][0], i); // in order
            EXPECT_EQ(instance(draw, i).tint, numMeshes == 0 ? WHITE : GREEN);
        }
        numMeshes++;
    }
    EXPECT_EQ(numLines, 3);

    // Nothing is left for the next frame
    canvas->beginFrame(200, 100);
    canvas->drawMesh(leaves, model);
    auto& next = finish();
    ASSERT_EQ(next.size(), 1u);
    EXPECT_EQ(next[0].instanceCount, 1u);
    EXPECT_EQ(backend.frame.instances.size(), 1u);
}

TEST_F(CanvasRenderer3dTest, PolygonDoesntJoinAcrossAModelMatrixWithAMeshBetween)
{
    StaticMesh mesh{loader, triangle()};
    mat4x4 model;
    mat4x4_identity(model);
    canvas->drawMesh(mesh, model);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    mat4x4_translate(model, 5, 0, 0);
    canvas->setModelMatrix(model);
    canvas->drawMesh(mesh, model); // joins the first, so the line is still the last draw
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 3u);
    EXPECT_EQ(draws[0].instanceCount, 2u);
    EXPECT_EQ(instance(draws[2]).model[3][0], 5);
}

TEST_F(CanvasRenderer3dTest, CopiesWithOtherSettingsDontJoin)
{
    StaticMesh mesh{loader, triangle()};
    mat4x4 model;
    mat4x4_identity(model);
    canvas->drawMesh(mesh, model);
    canvas->setCameraParams({0, 0, 11}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->drawMesh(mesh, model);
    canvas->setCameraParams(CameraParams{});
    canvas->drawMesh(mesh, model);
    canvas->setLightParams({1, 2, 3}, YELLOW);
    canvas->drawMesh(mesh, model);
    canvas->setClip(50, 0, 100, 100);
    canvas->drawMesh(mesh, model);
    canvas->resetClip();
    canvas->drawMesh(mesh, model);
    canvas->setViewport(0, 0, 100, 50);
    canvas->drawMesh(mesh, model);
    canvas->resetViewport();
    canvas->drawMesh(mesh, model);
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, RED); // on top of what was before it
    canvas->drawMesh(mesh, model);
    canvas->drawMesh(mesh, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 9u);
    EXPECT_EQ(draws[8].instanceCount, 2u);
    EXPECT_EQ(draws[8].draws2dBefore, 1u);
}

TEST_F(CanvasRenderer3dTest, NothingMovesPastASeeThroughShape)
{
    auto seeThrough = triangle();
    seeThrough.vertices[1].color.w = 0.5f;
    CanvasImageLoader images{backend};
    Image window{images, 1, 1, Color(255, 255, 255, 100), true};
    StaticMesh plain{loader, triangle()};
    StaticMesh other{loader, triangle()};
    StaticMesh colored{loader, seeThrough};
    StaticMesh textured{loader, triangle(), window};
    mat4x4 model;
    mat4x4_identity(model);

    // How many draws it takes for two plain ones with something between them
    auto numDraws = [&](const std::function<void()>& between) {
        canvas->beginFrame(200, 100);
        canvas->drawMesh(plain, model);
        between();
        canvas->drawMesh(plain, model);
        return finish().size();
    };
    EXPECT_EQ(numDraws([&] { canvas->drawMesh(other, model); }), 2u);
    EXPECT_EQ(numDraws([&] { canvas->drawMesh(other, model, {Color(255, 255, 255, 254)}); }), 3u);
    EXPECT_EQ(numDraws([&] { canvas->drawMesh(colored, model); }), 3u);
    EXPECT_EQ(numDraws([&] { canvas->drawMesh(textured, model); }), 3u);
    EXPECT_EQ(numDraws([&] { canvas->line3d({0, 0, 0}, {1, 0, 0}, RED); }), 2u);
    EXPECT_EQ(numDraws([&] { canvas->line3d({0, 0, 0}, {1, 0, 0}, Color(255, 0, 0, 100)); }), 3u);
    window.setPixel(0, 0, WHITE);
    window.updatePixels();
    EXPECT_EQ(numDraws([&] { canvas->drawMesh(textured, model); }), 2u);

    // A see-through copy doesn't move either
    canvas->beginFrame(200, 100);
    canvas->drawMesh(plain, model);
    canvas->drawMesh(other, model);
    canvas->drawMesh(plain, model, {Color(255, 255, 255, 100)});
    EXPECT_EQ(finish().size(), 3u);

    // But it can join the draw right before it
    canvas->beginFrame(200, 100);
    canvas->drawMesh(plain, model);
    canvas->drawMesh(plain, model, {Color(255, 255, 255, 100)});
    canvas->drawMesh(plain, model);
    canvas->drawMesh(other, model);
    canvas->drawMesh(plain, model, {Color(255, 255, 255, 100)});
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 3u);
    EXPECT_EQ(draws[0].instanceCount, 3u);
    EXPECT_EQ(instance(draws[0], 1).tint.a, 100);
}

// The triangle goes from 0, 0 to 5 right and 5 up
TEST_F(CanvasRenderer3dTest, SkipsMeshesOutsideOfTheView)
{
    StaticMesh mesh{loader, triangle()};
    auto isDrawnAt = [&](float x, float y, float z) {
        mat4x4 model;
        mat4x4_translate(model, x, y, z);
        return isDrawn(mesh, model);
    };
    EXPECT_TRUE(isDrawnAt(0, 0, 0));
    EXPECT_TRUE(isDrawnAt(-24.9f, 0, 0));
    EXPECT_FALSE(isDrawnAt(-25.5f, 0, 0));
    EXPECT_TRUE(isDrawnAt(19.9f, 0, 0));
    EXPECT_FALSE(isDrawnAt(20.5f, 0, 0));
    EXPECT_TRUE(isDrawnAt(0, 9.9f, 0));
    EXPECT_FALSE(isDrawnAt(0, 10.5f, 0));
    EXPECT_TRUE(isDrawnAt(0, -14.9f, 0));
    EXPECT_FALSE(isDrawnAt(0, -15.5f, 0));
    EXPECT_TRUE(isDrawnAt(0, 0, 8.9f)); // the nearest that shows is at 9, and the farthest at -90
    EXPECT_FALSE(isDrawnAt(0, 0, 9.1f));
    EXPECT_TRUE(isDrawnAt(0, 0, -89.9f));
    EXPECT_FALSE(isDrawnAt(0, 0, -90.1f));
    EXPECT_FALSE(isDrawnAt(0, 0, 30)); // behind the camera
}

TEST_F(CanvasRenderer3dTest, DrawsAMeshAroundTheCamera)
{
    auto room = triangle();
    room.vertices[0].pos = {-500, -500, -500};
    room.vertices[1].pos = {500, -500, 500};
    room.vertices[2].pos = {0, 500, 0};
    StaticMesh mesh{loader, room};
    mat4x4 model;
    mat4x4_identity(model);
    canvas->drawMesh(mesh, model);
    EXPECT_EQ(finish().size(), 1u);
}

TEST_F(CanvasRenderer3dTest, SkipsMeshesOutsideOfTheViewportAndClip)
{
    StaticMesh mesh{loader, triangle()};
    mat4x4 right;
    mat4x4_translate(right, 10, 0, 0); // 150 to 175 right on the whole canvas
    canvas->setClip(0, 0, 140, 100);
    canvas->drawMesh(mesh, right);
    canvas->setClip(0, 0, 160, 100);
    canvas->drawMesh(mesh, right);
    canvas->resetClip();

    // The view is squeezed into the viewport, so the same things show
    mat4x4 outside;
    mat4x4_translate(outside, 24, 0, 0);
    canvas->setViewport(0, 0, 100, 50);
    canvas->drawMesh(mesh, right);
    canvas->drawMesh(mesh, outside);
    canvas->resetViewport();

    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_EQ(draws[0].clip.width, 160);
    EXPECT_EQ(draws[1].clip.width, 100);
}

TEST_F(CanvasRenderer3dTest, SkipsWithTheCameraInUse)
{
    StaticMesh mesh{loader, triangle()};
    mat4x4 model;
    mat4x4_translate(model, 100, 0, 0);
    canvas->drawMesh(mesh, model);
    canvas->setCameraParams({100, 0, 10}, {100, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->drawMesh(mesh, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    EXPECT_EQ(draws[0].cameraPosition.x, 100);
}

// Compares with where each corner of the triangle ends up
TEST_F(CanvasRenderer3dTest, NeverSkipsAMeshThatShows)
{
    std::mt19937 random{1};
    std::uniform_real_distribution<float> place{-60, 60};
    std::uniform_real_distribution<float> angle{0, 6.28f};
    std::uniform_real_distribution<float> size{-3, 3};
    auto corners = triangle();
    corners.vertices[2].pos = {-2, 4, 7}; // not flat, and not around 0, 0, 0
    StaticMesh mesh{loader, corners};
    canvas->setCameraParams({5, 20, 30}, {0, 0, 0}, {0, 1, 0}, 1, 100);

    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED); // has the matrix from the world to the screen
    canvas->endFrame();
    CanvasDraw3d draw = backend.frame.draws3d.at(0);

    int numShown = 0;
    int numSkipped = 0;
    for (int i = 0; i < 10000; i++) {
        mat4x4 moved, turned, model;
        mat4x4_translate(moved, place(random), place(random), place(random));
        mat4x4_rotate(turned, moved, 1, 2, 3, angle(random));
        mat4x4_scale_aniso(model, turned, size(random), size(random), size(random));

        bool shows = false;
        for (auto& corner : corners.vertices) {
            const vec4 point = {corner.pos.x, corner.pos.y, corner.pos.z, 1};
            vec4 world, clip;
            mat4x4_mul_vec4(world, model, point);
            mat4x4_mul_vec4(clip, draw.viewProjection, world);
            shows |= std::abs(clip[0]) <= clip[3] && std::abs(clip[1]) <= clip[3] && clip[2] >= 0 && clip[2] <= clip[3];
        }
        bool isSent = isDrawn(mesh, model);
        EXPECT_TRUE(isSent || !shows) << i;
        numShown += shows;
        numSkipped += !isSent;
    }
    EXPECT_GT(numShown, 1000);
    EXPECT_GT(numSkipped, 3000);
}

TEST_F(CanvasRenderer3dTest, SaysWhatIsWrongWithAMesh)
{
    auto mesh = triangle();
    mesh.indices = {0, 1};
    EXPECT_THROW(loader.createMesh(mesh), std::runtime_error);
    mesh.indices = {0, 1, 3};
    EXPECT_THROW(loader.createMesh(mesh), std::runtime_error);
    EXPECT_THROW(loader.loadMesh("skull.obj"), std::runtime_error);
    EXPECT_TRUE(backend.meshes.empty());
}

// ----------------------------------------------------------------- shadows

class CanvasRendererShadowTest : public CanvasRenderer3dTest
{
protected:
    mat4x4 model;

    void SetUp() override
    {
        CanvasRenderer3dTest::SetUp();
        mat4x4_identity(model);
        canvas->setLightParams({30, 60, 40}, WHITE);
        canvas->setShadowDistance(40);
    }

    const CanvasShadows& shadows() const { return backend.frame.shadows; }

    // Where a point is in the shadow map, and how large its w is
    vec4& inMap(Vec3d point)
    {
        const vec4 p = {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z), 1};
        mat4x4_mul_vec4(result, shadows().lightView, p);
        for (int i = 0; i < 3; i++) {
            result[i] /= result[3];
        }
        return result;
    }

private:
    vec4 result;
};

TEST_F(CanvasRendererShadowTest, TheMapHasEverythingUpToTheDistance)
{
    CameraParams camera;
    std::mt19937 random{1};
    std::uniform_real_distribution<double> any{-1, 1};
    for (int i = 0; i < 1000; i++) {
        camera.camera = {any(random) * 20, any(random) * 5, any(random) * 20};
        camera.target = camera.camera + Vec3d{any(random), any(random) / 2, any(random)};
        camera.fov = 1 + any(random) / 2;
        canvas->beginFrame(200, 100);
        canvas->setLightParams({100, 200, 50}, WHITE);
        canvas->setCameraParams(camera);
        canvas->line3d({0, 0, 0}, {1, 1, 1}, RED);
        finish();
        ASSERT_EQ(shadows().distance, 40);

        // The corners of the screen, the middle, and the camera
        for (auto [across, up, away] : {std::tuple{-1, -1, 40}, {-1, 1, 40}, {1, -1, 40}, {1, 1, 40}, {0, 0, 40}, {0, 0, 0}}) {
            double slope = std::tan(camera.fov / 2);
            Vec3d direction = (camera.ForwardDir() + camera.UpDir() * (slope * up) + camera.LeftDir() * (slope * 2 * across)).unit();
            auto& place = inMap(camera.camera + direction * away);
            ASSERT_LT(std::abs(place[0]), 1);
            ASSERT_LT(std::abs(place[1]), 1);
            ASSERT_GT(place[2], 0);
            ASSERT_LT(place[2], 1);
        }
        ASSERT_NEAR(shadows().pixelSize * ShadowMapSize, 2 * std::tan(std::asin(std::min(1.0, 42.0 / 185))), 0.3);
    }
}

TEST_F(CanvasRendererShadowTest, NearerToTheLightIsLarger)
{
    canvas->line3d({0, 0, 0}, {1, 1, 1}, RED);
    finish();
    float before = 1;
    for (double part : {0.1, 0.5, 0.9, 1.0}) { // of the way from the light to 0, 0, 0
        float depth = inMap(Vec3d{30, 60, 40} * (1 - part))[2];
        EXPECT_GT(depth, 0);
        EXPECT_LT(depth, before);
        before = depth;
    }
}

TEST_F(CanvasRendererShadowTest, TheMapStaysStillWhileTheCameraMovesALittle)
{
    canvas->line3d({0, 0, 0}, {1, 1, 1}, RED);
    finish();
    mat4x4 first;
    mat4x4_dup(first, shadows().lightView);
    int numChanges = 0;
    for (int i = 1; i <= 100; i++) { // 2 units in total
        canvas->beginFrame(200, 100);
        canvas->setCameraParams({0.02 * i, 0, 10}, {0.02 * i, 0, 0}, {0, 1, 0}, 1, 100);
        canvas->line3d({0, 0, 0}, {1, 1, 1}, RED);
        finish();
        numChanges += !std::equal(&first[0][0], &first[0][0] + 16, &shadows().lightView[0][0]);
        mat4x4_dup(first, shadows().lightView);
    }
    EXPECT_LE(numChanges, 1);
}

TEST_F(CanvasRendererShadowTest, LightInTheMiddleOfTheSceneStillWorks)
{
    for (Vec3d light : {Vec3d{0, 0, 9}, Vec3d{3, 2, -10}, Vec3d{0, 5, 10}}) {
        canvas->beginFrame(200, 100);
        canvas->setLightParams(light, WHITE);
        canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
        finish();
        for (auto& column : shadows().lightView) {
            for (float number : column) {
                EXPECT_TRUE(std::isfinite(number));
            }
        }
        EXPECT_LE(shadows().pixelSize * ShadowMapSize, 5.01);
    }
}

TEST_F(CanvasRendererShadowTest, CopiesThatCastShareADraw)
{
    StaticMesh mesh{loader, triangle()};
    for (int i = 0; i < 10; i++) {
        canvas->drawMesh(mesh, model, {.glows = i % 2 == 1}); // every second one casts
    }
    canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
    canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, Color(255, 0, 0, 100));
    canvas->line3d({0, 0, 0}, {5, 0, 0}, RED);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 5u);
    ASSERT_EQ(shadows().casters.size(), 2u);
    auto& copies = shadows().casters[0];
    EXPECT_EQ(copies.mesh, draws[0].mesh);
    ASSERT_EQ(copies.instanceCount, 5u);
    for (uint32_t i = 0; i < 5; i++) {
        EXPECT_EQ(backend.frame.instances.at(copies.firstInstance + i).glows, 0);
    }
    EXPECT_EQ(shadows().casters[1].mesh, NoMesh);
    EXPECT_EQ(shadows().casters[1].firstVertex, 0u);
    EXPECT_EQ(shadows().casters[1].vertexCount, 3u);
    for (auto& draw : draws) {
        EXPECT_TRUE(draw.hasShadows);
    }
}

TEST_F(CanvasRendererShadowTest, HiddenMeshesOnlyCast)
{
    StaticMesh visible{loader, triangle()};
    std::optional<StaticMesh> mesh{std::in_place, loader, triangle()};
    canvas->drawMesh(visible, model);
    canvas->drawMesh(visible, model);
    mat4x4 between; // above the camera
    mat4x4_translate(between, 5, 20, 15);
    canvas->drawMesh(*mesh, between);
    canvas->drawMesh(*mesh, between, {.glows = true});
    canvas->drawMesh(*mesh, between, {Color(255, 255, 255, 100)});
    mat4x4 outside; // far to the side of both the camera and the light
    mat4x4_translate(outside, 500, 0, 0);
    canvas->drawMesh(*mesh, outside);
    mesh.reset(); // it has to stay until the frame is drawn
    EXPECT_EQ(backend.meshes.size(), 2u);
    canvas->endFrame();
    EXPECT_EQ(backend.meshes.size(), 1u);

    auto& frame = backend.frame;
    ASSERT_EQ(frame.draws3d.size(), 1u);
    EXPECT_EQ(frame.draws3d[0].instanceCount, 2u);
    ASSERT_EQ(shadows().casters.size(), 2u);
    ASSERT_EQ(frame.instances.size(), 3u);
    EXPECT_NE(shadows().casters[1].mesh, shadows().casters[0].mesh);
    EXPECT_EQ(shadows().casters[1].firstInstance, 2u);
    EXPECT_EQ(shadows().casters[1].instanceCount, 1u);
    EXPECT_EQ(frame.instances[2].model[3][1], 20);
}

TEST_F(CanvasRendererShadowTest, NothingIsLeftWithoutShadows)
{
    StaticMesh mesh{loader, triangle()};
    canvas->drawMesh(mesh, model);
    canvas->setShadowDistance(0); // for the shapes after this
    canvas->drawMesh(mesh, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_TRUE(draws[0].hasShadows);
    EXPECT_FALSE(draws[1].hasShadows);
    EXPECT_EQ(shadows().casters.size(), 1u);

    canvas->beginFrame(200, 100);
    canvas->drawMesh(mesh, model);
    EXPECT_FALSE(finish().at(0).hasShadows);
    EXPECT_EQ(shadows().distance, 0);
    EXPECT_TRUE(shadows().casters.empty());
}

TEST_F(CanvasRendererShadowTest, OnlyTheFirstCameraAndLightHaveThem)
{
    StaticMesh mesh{loader, triangle()};
    canvas->drawMesh(mesh, model);
    canvas->setCameraParams({0, 0, 11}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->drawMesh(mesh, model);
    canvas->setCameraParams({0, 0, 10}, {0, 0, 0}, {0, 1, 0}, 1, 100); // the first one again
    canvas->drawMesh(mesh, model);
    canvas->setLightParams({30, 60, 41}, WHITE);
    canvas->drawMesh(mesh, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 4u);
    EXPECT_TRUE(draws[0].hasShadows);
    EXPECT_FALSE(draws[1].hasShadows);
    EXPECT_TRUE(draws[2].hasShadows);
    EXPECT_FALSE(draws[3].hasShadows);
    EXPECT_EQ(shadows().casters.size(), 2u);
}
