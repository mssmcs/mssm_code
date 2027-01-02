#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "canvasrenderer.h"
#include "meshsimplifier.h"
#include "paths.h"
#include "softwarebackend.h"
#include "testshapes.h"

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

TEST_F(CanvasRenderer3dTest, TheStrongestHaloSetsTheGlow)
{
    mat4x4 model;
    mat4x4_identity(model);
    StaticMesh mesh{loader, triangle()};
    auto drawFrame = [&](const std::vector<MeshLook>& looks) -> const CanvasFrame& {
        canvas->beginFrame(200, 100);
        for (auto& look : looks) {
            canvas->drawMesh(mesh, model, look);
        }
        canvas->endFrame();
        return backend.frame;
    };
    auto halos = [&](const std::vector<MeshLook>& looks) {
        std::vector<float> halos;
        for (auto& instance : drawFrame(looks).instances) {
            halos.push_back(instance.halo);
        }
        return halos;
    };

    auto& plain = drawFrame({{}, {.glowAmount = 5}});
    EXPECT_EQ(plain.glow, 0);
    EXPECT_FALSE(plain.draws3d.at(0).hasHalo);

    const std::vector<MeshLook> looks{{.glows = true}, {}, {.glows = true, .glowAmount = 4}, {.glows = true, .glowAmount = 0}};
    EXPECT_EQ(halos(looks), (std::vector{0.25f, 0.0f, 1.0f, 0.0f}));
    EXPECT_EQ(backend.frame.glow, 4);
    ASSERT_EQ(backend.frame.draws3d.size(), 1u); // still all in one
    EXPECT_TRUE(backend.frame.draws3d[0].hasHalo);

    canvas->setGlow(0.5); // stays for the next frames
    for (int i = 0; i < 2; i++) {
        EXPECT_EQ(halos(looks), (std::vector{0.25f, 0.0f, 1.0f, 0.0f}));
        EXPECT_EQ(backend.frame.glow, 2);
    }
    canvas->setGlowAllowed(false);
    EXPECT_EQ(drawFrame(looks).glow, 0);
    EXPECT_FALSE(backend.frame.draws3d[0].hasHalo);
    canvas->setGlowAllowed(true);
    for (double none : {0.0, -1.0}) {
        canvas->setGlow(none);
        EXPECT_EQ(drawFrame(looks).glow, 0) << none;
        EXPECT_FALSE(backend.frame.draws3d[0].hasHalo) << none;
    }
}

TEST_F(CanvasRenderer3dTest, AmbientOcclusionIsForSolidShapes)
{
    mat4x4 model;
    mat4x4_identity(model);
    StaticMesh mesh{loader, triangle()};
    // Which draws have it, in order
    auto drawFrame = [&] {
        canvas->beginFrame(200, 100);
        canvas->drawMesh(mesh, model);
        canvas->drawMesh(mesh, model, {.glows = true});
        canvas->drawMesh(mesh, model); // joins the first one
        canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
        canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, Color(255, 255, 255, 100));
        canvas->line3d({0, 0, 0}, {5, 5, 0}, WHITE);
        std::vector<bool> result;
        for (auto& draw : finish()) {
            result.push_back(draw.hasOcclusion);
            EXPECT_EQ((draw.flags() & 64) != 0, draw.hasOcclusion);
        }
        return result;
    };
    const std::vector<bool> none{false, false, false}; // all of the meshes, all of the triangles, and the line
    EXPECT_EQ(drawFrame(), none);
    EXPECT_EQ(backend.frame.occlusion.distance, 0);

    canvas->setAmbientOcclusion(3, 2); // stays for the next frames
    for (int i = 0; i < 2; i++) {
        EXPECT_EQ(drawFrame(), (std::vector<bool>{true, false, true, false, false}));
        EXPECT_EQ(backend.frame.draws3d[0].instanceCount, 2u);
        EXPECT_EQ(backend.frame.occlusion.distance, 3);
        EXPECT_EQ(backend.frame.occlusion.strength, 5);
    }
    canvas->setOcclusionAllowed(false);
    EXPECT_EQ(drawFrame(), none);
    EXPECT_EQ(backend.frame.occlusion.distance, 0);
    canvas->setOcclusionAllowed(true);
    EXPECT_EQ(drawFrame().size(), 5u);
    for (auto [distance, amount] : {std::pair{0.0, 1.0}, {-1.0, 1.0}, {3.0, 0.0}, {3.0, -1.0}}) {
        canvas->setAmbientOcclusion(distance, amount);
        EXPECT_EQ(drawFrame(), none) << distance << " " << amount;
        EXPECT_EQ(backend.frame.occlusion.distance, 0);
    }
    for (double strange : {double{NAN}, double{INFINITY}, 1e300}) {
        canvas->setAmbientOcclusion(strange, strange);
        EXPECT_EQ(drawFrame().size(), 5u);
        const auto& occlusion = backend.frame.occlusion;
        EXPECT_TRUE(std::isfinite(occlusion.distance * occlusion.distance)) << strange;
        EXPECT_TRUE(std::isfinite(occlusion.strength)) << strange;
    }
}

TEST_F(CanvasRenderer3dTest, AmbientOcclusionIsForTheFirstCamera)
{
    auto drawTriangle = [&] { canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE); };
    canvas->setAmbientOcclusion(3);
    drawTriangle();
    canvas->setCameraParams({0, 5, 10}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    drawTriangle();
    canvas->setCameraParams({0, 0, 10}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->setLightParams({1, 2, 3}, WHITE); // this doesn't matter
    drawTriangle();
    canvas->setViewport(0, 0, 100, 100);
    drawTriangle();
    canvas->resetViewport();
    canvas->setAmbientOcclusion(0);
    drawTriangle();
    std::vector<bool> result;
    for (auto& draw : finish()) {
        result.push_back(draw.hasOcclusion);
    }
    EXPECT_EQ(result, (std::vector<bool>{true, false, true, false, false}));
}

TEST_F(CanvasRenderer3dTest, AmbientOcclusionKnowsWhereThingsAreFromTheCamera)
{
    canvas->setAmbientOcclusion(3);
    canvas->setCameraParams({100, 20, 30}, {90, 25, 0}, {0, 1, 0}, 1, 100);
    for (bool isSqueezed : {false, true}) {
        canvas->beginFrame(200, 100);
        if (isSqueezed) {
            canvas->setViewport(100, 20, 50, 40);
        }
        canvas->polygon3d({{90, 25, 0}, {95, 25, 0}, {90, 30, 0}}, TRANSPARENT, WHITE);
        auto& draw = finish().at(0);
        const vec4 place = {92, 27, 1, 1};
        vec4 screen, back;
        mat4x4_mul_vec4(screen, draw.viewProjection, place);
        mat4x4_mul_vec4(back, backend.frame.occlusion.toPlace, screen);
        EXPECT_NEAR(back[0] / back[3], 92 - 100, 0.01);
        EXPECT_NEAR(back[1] / back[3], 27 - 20, 0.01);
        EXPECT_NEAR(back[2] / back[3], 1 - 30, 0.01);
        // The camera sees 90 degrees from the bottom to the top, so 2 units at a distance of 1
        EXPECT_NEAR(backend.frame.occlusion.scale, isSqueezed ? 0.5 * 0.4 : 0.5, 1e-6);
    }
}

TEST_F(CanvasRenderer3dTest, CameraWithoutADirectionHasNoAmbientOcclusion)
{
    canvas->setAmbientOcclusion(3);
    canvas->setCameraParams({0, 0, 0}, {0, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
    for (auto& draw : finish()) {
        EXPECT_FALSE(draw.hasOcclusion);
    }
    EXPECT_EQ(backend.frame.occlusion.distance, 0);
}

TEST_F(CanvasRenderer3dTest, GlowIsAlwaysANumber)
{
    mat4x4 model;
    mat4x4_identity(model);
    StaticMesh mesh{loader, triangle()};
    auto glowOf = [&](double sceneGlow, double amount) {
        canvas->beginFrame(200, 100);
        canvas->setGlow(sceneGlow);
        canvas->drawMesh(mesh, model, {.glows = true, .glowAmount = amount});
        canvas->endFrame();
        EXPECT_EQ(backend.frame.draws3d.at(0).hasHalo, backend.frame.glow > 0);
        return backend.frame.glow;
    };
    EXPECT_EQ(glowOf(NAN, 1), 1);
    EXPECT_EQ(glowOf(1, INFINITY), 1);
    EXPECT_EQ(glowOf(1, -3), 0);
    EXPECT_EQ(glowOf(1e300, 1e300), glowOf(1000, 1000));
    EXPECT_LE(glowOf(1000, 1000), 1000);
    EXPECT_EQ(glowOf(1e-300, 1e-300), 0);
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

TEST_F(CanvasRenderer3dTest, MeshKeepsItsMaps)
{
    mat4x4 model;
    mat4x4_identity(model);
    CanvasImageLoader images{backend};
    std::optional<Image> bumps{std::in_place, images, 2, 2, WHITE};
    std::optional<Image> metal{std::in_place, images, 2, 2, WHITE};
    const CanvasMaps ids{.bumps = bumps->textureIndex(), .metal = metal->textureIndex()};
    StaticMesh mesh{loader, triangle(), Image{images, 1, 1, WHITE}, {.bumps = bumps, .metal = metal}};
    bumps.reset();
    metal.reset();
    canvas->drawMesh(mesh, model);
    canvas->drawMesh(mesh, model, {.roughness = 0.25});
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    EXPECT_EQ(draws[0].maps, ids);
    EXPECT_EQ(draws[0].maps.bits(), 5);
    EXPECT_EQ(backend.textures.count(ids.bumps), 1u);
    EXPECT_EQ(backend.textures.count(ids.metal), 1u);
    EXPECT_EQ(instance(draws[0], 0).roughness, 0.5f);
    EXPECT_EQ(instance(draws[0], 0).metal, 1);
    EXPECT_EQ(instance(draws[0], 1).roughness, 0.25f);
    EXPECT_EQ(instance(draws[0], 1).metal, 1);
}

TEST_F(CanvasRenderer3dTest, PicturesDecideWhatTheDefaultMaterialIs)
{
    mat4x4 model;
    mat4x4_identity(model);
    CanvasImageLoader images{backend};
    Image image{images, 1, 1, WHITE};
    StaticMesh bumpy{loader, triangle(), image, {.bumps = image}};
    StaticMesh rough{loader, triangle(), image, {.roughness = image}};
    canvas->drawMesh(bumpy, model);
    canvas->drawMesh(rough, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_LT(instance(draws[0]).roughness, 0); // none
    EXPECT_EQ(instance(draws[1]).roughness, 1);
    EXPECT_EQ(instance(draws[1]).metal, 0);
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

    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    ASSERT_EQ(draws[0].instanceCount, 2u);
    EXPECT_EQ(backend.frame.bones.at(instance(draws[0], 0).firstBone + 1)[12], 7);
    EXPECT_EQ(backend.frame.bones.at(instance(draws[0], 1).firstBone + 1)[12], 8);
    canvas->beginFrame(200, 100);
    canvas->endFrame();
    EXPECT_TRUE(backend.frame.bones.empty());
}

// Two bones that each move one end of a strip, and share its middle
TriangularMesh<SkinnedVertex> strip()
{
    TriangularMesh<SkinnedVertex> mesh;
    auto add = [&](float x, float y, std::array<float, 4> weights) {
        mesh.vertices.push_back({Vertex3dUV{Vec3d{x, y, 0}, Vec3d{0, 0, 1}, WHITE, Vec2f{0, 0}}, {0, 2, 1, 1}, weights}); // nothing moves with bone 1
    };
    add(0, 0, {1, 0, 0, 0});
    add(5, 0, {0.5, 0.5, 0, 0});
    add(5, 8, {0.25, 0.75, 0, 0});
    add(10, 0, {0, 1, 0, 0});
    mesh.indices = {0, 1, 2, 1, 3, 2};
    return mesh;
}

std::vector<BoneMatrix> threeBones()
{
    BoneMatrix same{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    return {same, same, same};
}

TEST_F(CanvasRenderer3dTest, MeshesWithBonesAreSkippedOutOfView)
{
    CanvasImageLoader images{backend};
    Image image{images, 1, 1, WHITE};
    StaticMesh mesh{loader, strip(), image};
    auto unbalanced = strip();
    unbalanced.vertices[1].weights = {0.5, 0, 0, 0}; // so it's not between its bones
    StaticMesh unknown{loader, unbalanced, image};

    mat4x4 outside; // the view ends at 20
    mat4x4_translate(outside, 500, 0, 0);
    auto bones = threeBones();
    canvas->drawMesh(mesh, outside, {.bones = bones});
    bones[1][12] = -500; // this one moves nothing
    canvas->drawMesh(mesh, outside, {.bones = bones});
    EXPECT_TRUE(finish().empty());
    EXPECT_TRUE(backend.frame.bones.empty());

    canvas->beginFrame(200, 100);
    canvas->drawMesh(unknown, outside, {.bones = bones});
    bones[2][12] = -500; // moves one end into the view
    canvas->drawMesh(mesh, outside, {.bones = bones});
    EXPECT_EQ(finish().size(), 2u);

    canvas->beginFrame(200, 100);
    mat4x4 inside;
    mat4x4_identity(inside);
    bones[0][12] = 500; // both ends leave it
    bones[2][12] = 500;
    canvas->drawMesh(mesh, inside, {.bones = bones});
    EXPECT_TRUE(finish().empty());
}

TEST_F(CanvasRenderer3dTest, NoMeshWithBonesIsMissing)
{
    std::mt19937 random{1};
    std::uniform_real_distribution<float> any{-1, 1};
    CanvasImageLoader images{backend};
    auto shape = strip();
    StaticMesh mesh{loader, shape, Image{images, 1, 1, WHITE}};
    int numDrawn = 0;
    int numSkipped = 0;
    for (int i = 0; i < 3000; i++) {
        auto randomMatrix = [&](float distance) {
            mat4x4 m;
            mat4x4_translate(m, any(random) * distance, any(random) * distance, any(random) * distance);
            mat4x4_rotate_X(m, m, any(random) * 3);
            mat4x4_rotate_Y(m, m, any(random) * 3);
            mat4x4_scale_aniso(m, m, any(random) * 2, any(random) * 2, any(random) * 2);
            BoneMatrix result;
            std::copy_n(&m[0][0], 16, result.begin());
            return result;
        };
        std::vector<BoneMatrix> bones{randomMatrix(15), randomMatrix(15), randomMatrix(15)};
        BoneMatrix place = randomMatrix(20);
        mat4x4 model;
        std::copy_n(place.begin(), 16, &model[0][0]);
        canvas->beginFrame(200, 100);
        canvas->drawMesh(mesh, model, {.bones = bones});
        bool isDrawn = !finish().empty();
        (isDrawn ? numDrawn : numSkipped)++;

        canvas->beginFrame(200, 100); // for the matrix of the view
        canvas->line3d({0, 0, 0}, {1, 0, 0}, WHITE);
        auto& view = finish().at(0).viewProjection;
        for (auto& vertex : shape.vertices) {
            vec4 bent = {0, 0, 0, 0};
            const vec4 corner = {vertex.corner.pos.x, vertex.corner.pos.y, vertex.corner.pos.z, 1};
            for (int b = 0; b < 4; b++) {
                mat4x4 bone;
                std::copy_n(bones[vertex.bones[b]].begin(), 16, &bone[0][0]);
                vec4 moved;
                mat4x4_mul_vec4(moved, bone, corner);
                for (int k = 0; k < 4; k++) {
                    bent[k] += vertex.weights[b] * moved[k];
                }
            }
            vec4 inWorld;
            vec4 p;
            mat4x4_mul_vec4(inWorld, model, bent);
            mat4x4_mul_vec4(p, view, inWorld);
            bool isVisible = std::abs(p[0]) < p[3] && std::abs(p[1]) < p[3] && p[2] > 0 && p[2] < p[3];
            ASSERT_TRUE(isDrawn || !isVisible) << i;
        }
    }
    EXPECT_GT(numDrawn, 300);
    EXPECT_GT(numSkipped, 300);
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

TEST_F(CanvasRenderer3dTest, CopiesWithDifferentMaterialsShareADraw)
{
    StaticMesh mesh{loader, triangle()};
    mat4x4 model;
    mat4x4_identity(model);
    canvas->drawMesh(mesh, model);
    canvas->drawMesh(mesh, model, {.roughness = 0.25});
    canvas->drawMesh(mesh, model, {.metal = 0.75});
    canvas->drawMesh(mesh, model, {.roughness = -3, .metal = 7});
    canvas->drawMesh(mesh, model, {.roughness = 7, .metal = std::nan("")});
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 1u);
    ASSERT_EQ(draws[0].instanceCount, 5u);
    const std::pair<float, float> expected[] = {{-1.0f, 0.0f}, {0.25f, 0.0f}, {0.5f, 0.75f}, {0.0f, 1.0f}, {1.0f, 0.0f}};
    for (uint32_t i = 0; i < 5; i++) {
        EXPECT_EQ(instance(draws[0], i).roughness, expected[i].first) << i;
        EXPECT_EQ(instance(draws[0], i).metal, expected[i].second) << i;
    }
}

TEST_F(CanvasRenderer3dTest, LightsAreForOneFrameAndWorkInAnyOrder)
{
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->addLight({1, 2, 3}, Color(255, 0, 51), 9);
    canvas->addSpotLight({0, 0, 5}, {0, -7, 0}, 0.5, WHITE, 20);
    finish();
    auto& lights = backend.frame.lights;
    ASSERT_EQ(lights.size(), 2u);
    expectNear(Vec3d{lights[0].position}, {1, 2, 3});
    expectNear(Vec3d{lights[0].color}, {1, 0, 0.2});
    EXPECT_EQ(lights[0].distance, 9);
    EXPECT_LT(lights[0].cosInner, -1); // every direction is inside of the cone
    expectNear(Vec3d{lights[1].direction}, {0, -1, 0});
    EXPECT_NEAR(lights[1].cosOuter, std::cos(0.5), 1e-6);
    EXPECT_NEAR(lights[1].cosInner, std::cos(0.4), 1e-6);

    canvas->beginFrame(200, 100);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    finish();
    EXPECT_TRUE(backend.frame.lights.empty());
}

TEST_F(CanvasRenderer3dTest, LightsThatCantShineAreIgnored)
{
    const double nan = std::nan("");
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->addLight({0, 0, 0}, WHITE, 0);
    canvas->addLight({0, 0, 0}, WHITE, -5);
    canvas->addLight({0, 0, 0}, WHITE, nan);
    canvas->addLight({0, nan, 0}, WHITE, 5);
    canvas->addSpotLight({0, 0, 0}, {0, 0, 0}, 0.5, WHITE, 5);
    canvas->addSpotLight({0, 0, 0}, {nan, 0, 0}, 0.5, WHITE, 5);
    canvas->addSpotLight({0, 0, 0}, {1, 0, 0}, 0, WHITE, 5);
    finish();
    EXPECT_TRUE(backend.frame.lights.empty());

    // The shader divides by the difference, even for a cone that is hardly there
    canvas->beginFrame(200, 100);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->addSpotLight({0, 0, 0}, {1, 0, 0}, 1e-6, WHITE, 5);
    finish();
    ASSERT_EQ(backend.frame.lights.size(), 1u);
    EXPECT_GT(backend.frame.lights[0].cosInner, backend.frame.lights[0].cosOuter);
}

TEST_F(CanvasRenderer3dTest, LeavesOutLightsThatReachNothingInView)
{
    // At z = 0 the camera sees 20 to the right
    auto numLights = [&](Vec3d pos, double distance) {
        canvas->beginFrame(200, 100);
        canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
        canvas->addLight(pos, WHITE, distance);
        finish();
        return backend.frame.lights.size();
    };
    EXPECT_EQ(numLights({0, 0, 0}, 1), 1u);
    EXPECT_EQ(numLights({30, 0, 0}, 1), 0u);
    EXPECT_EQ(numLights({30, 0, 0}, 15), 1u); // reaches into the view
    EXPECT_EQ(numLights({0, 0, 20}, 5), 0u);  // behind the camera
    EXPECT_EQ(numLights({0, 0, 20}, 15), 1u);
    EXPECT_EQ(numLights({0, 0, 10}, 0.5), 0u); // ends before the nearest that shows
    EXPECT_EQ(numLights({0, 0, 10}, 500), 1u);

    // Another camera in the same frame sees it
    canvas->beginFrame(200, 100);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->setCameraParams({30, 0, 10}, {30, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->line3d({30, 0, 0}, {31, 0, 0}, RED);
    canvas->addLight({30, 0, 0}, WHITE, 1);
    canvas->addLight({90, 0, 0}, WHITE, 1);
    finish();
    EXPECT_EQ(backend.frame.lights.size(), 1u);
}

TEST_F(CanvasRenderer3dTest, SkyIsBehindEverythingEvenIfNothingElseIsInView)
{
    CanvasImageLoader images{backend};
    Image             sky{images, 4, 2, BLUE};
    StaticMesh        mesh{loader, triangle()};
    mat4x4            model;
    canvas->setSky(sky, 0.5);
    for (float x : {0.0f, 1000.0f}) {
        canvas->beginFrame(200, 100);
        canvas->rect({0, 0}, 10, 10, RED, RED);
        mat4x4_translate(model, x, 0, 0);
        canvas->drawMesh(mesh, model);
        canvas->line3d({0, 0, 0}, {x, 0, 0}, RED);
        auto& draws = finish();
        ASSERT_EQ(draws.size(), x == 0 ? 3u : 2u);
        EXPECT_TRUE(draws[0].isSky);
        EXPECT_EQ(draws[0].draws2dBefore, 0u);
        EXPECT_EQ(draws[0].instanceCount, 1u);
        EXPECT_FLOAT_EQ(draws[0].skyTurn, 0.5f);
        for (auto& draw : draws) {
            EXPECT_EQ(draw.sky, sky.textureIndex());
        }
        EXPECT_FALSE(draws[1].isSky);
        EXPECT_FLOAT_EQ(onScreen(draws[0], 0.1f, 0.2f, -1).z, 1); // as far away as possible
    }

    canvas->beginFrame(200, 100); // without any 3D
    ASSERT_EQ(finish().size(), 1u);
    EXPECT_TRUE(backend.frame.draws3d[0].isSky);
    EXPECT_EQ(backend.frame.draws3d[0].clip, (CanvasRect{0, 0, 200, 100}));

    canvas->clearSky();
    canvas->beginFrame(200, 100);
    EXPECT_TRUE(finish().empty());
}

TEST_F(CanvasRenderer3dTest, SkyBelongsToTheFirstCameraInEachPartOfTheWindow)
{
    CanvasImageLoader images{backend};
    Image             sky{images, 4, 2, BLUE};
    canvas->setSky(sky);
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->setCameraParams({5, 5, 5}, {0, 0, 0}, {0, 1, 0}, 1, 100); // such as for something in the player's hand
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    canvas->setViewport(150, 0, 50, 50); // a map in the corner
    canvas->line3d({0, 0, 0}, {1, 0, 0}, RED);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 5u);
    EXPECT_TRUE(draws[0].isSky && draws[1].isSky);
    EXPECT_EQ(draws[0].clip, (CanvasRect{0, 0, 200, 100}));
    EXPECT_EQ(draws[1].clip, (CanvasRect{150, 0, 50, 50}));
    expectNear(onScreen(draws[0], 0, 0, -1), {100, 50, 1});
    expectNear(onScreen(draws[1], -1, -1, -1), {175, 25, 1});
    for (size_t i = 2; i < 5; i++) {
        EXPECT_FALSE(draws[i].isSky);
        EXPECT_EQ(draws[i].vertexCount, 2u);
    }
}

TEST_F(CanvasRenderer3dTest, SkyLightStaysAndCanChangeBetweenShapes)
{
    CanvasImageLoader images{backend};
    Image             sky{images, 4, 2, BLUE};
    StaticMesh        mesh{loader, triangle()};
    mat4x4            model;
    mat4x4_identity(model);
    canvas->setSkyLight(0.5);
    canvas->drawMesh(mesh, model);
    EXPECT_EQ(finish().at(0).skyLight, 0); // there is no sky

    canvas->beginFrame(200, 100);
    canvas->setSky(sky);
    canvas->drawMesh(mesh, model);
    canvas->drawMesh(mesh, model); // together with the first
    canvas->setSkyLight(0);
    canvas->drawMesh(mesh, model);
    canvas->setSkyLight(-1);
    canvas->drawMesh(mesh, model);
    canvas->setSkyLight(NAN);
    canvas->drawMesh(mesh, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 5);
    EXPECT_FLOAT_EQ(draws[1].skyLight, 0.2F);
    EXPECT_EQ(draws[1].instanceCount, 2);
    EXPECT_EQ(draws[2].skyLight, 0);
    EXPECT_EQ(draws[3].skyLight, 0);
    EXPECT_FLOAT_EQ(draws[4].skyLight, 0.4F);
}

TEST_F(CanvasRenderer3dTest, ExposureStaysAndCanChangeBetweenShapes)
{
    CanvasImageLoader images{backend};
    Image             sky{images, 4, 2, BLUE};
    StaticMesh        mesh{loader, triangle()};
    mat4x4            model;
    mat4x4_identity(model);
    canvas->drawMesh(mesh, model);
    canvas->setExposure(2);
    canvas->drawMesh(mesh, model);
    auto& first = finish();
    ASSERT_EQ(first.size(), 2u);
    EXPECT_EQ(first[0].exposure, 0); // off
    EXPECT_EQ(first[1].exposure, 2);

    canvas->beginFrame(200, 100);
    canvas->setSky(sky);
    canvas->drawMesh(mesh, model);
    canvas->drawMesh(mesh, model); // together with the first
    canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
    for (double amount : {0.5, -1.0, static_cast<double>(NAN), static_cast<double>(INFINITY), 1e30}) {
        canvas->setExposure(amount);
        canvas->drawMesh(mesh, model);
    }
    auto& draws = finish();
    std::vector<float> exposures;
    for (auto& draw : draws) {
        exposures.push_back(draw.exposure);
    }
    EXPECT_EQ(exposures, (std::vector<float>{2, 2, 2, 0.5F, 0, 1, 1, 1000}));
    EXPECT_TRUE(draws[0].isSky);
    EXPECT_EQ(draws[1].instanceCount, 2u);
}

TEST_F(CanvasRenderer3dTest, BrightGlowIsRelativeToTheStrongestHalo)
{
    CanvasImageLoader images{backend};
    Image             sky{images, 4, 2, BLUE};
    StaticMesh        mesh{loader, triangle()};
    mat4x4            model;
    mat4x4_identity(model);
    canvas->setSky(sky);
    canvas->drawMesh(mesh, model);
    finish();
    EXPECT_FALSE(backend.frame.hasBrightHalos); // off at first
    EXPECT_EQ(backend.frame.glow, 0);

    canvas->beginFrame(200, 100);
    canvas->setBrightGlow(2);
    canvas->drawMesh(mesh, model);
    canvas->drawMesh(mesh, model, {.glows = true}); // together with the first
    canvas->line3d({0, 0, 0}, {1, 0, 0}, WHITE);
    canvas->setBrightGlow(0.5);
    canvas->drawMesh(mesh, model);
    canvas->setBrightGlow(-1);
    canvas->drawMesh(mesh, model);
    auto& draws = finish();
    EXPECT_TRUE(backend.frame.hasBrightHalos);
    EXPECT_EQ(backend.frame.glow, 2);
    std::vector<float> halos;
    for (auto& draw : draws) {
        halos.push_back(draw.brightHalo);
    }
    EXPECT_EQ(halos, (std::vector<float>{1, 1, 0, 0.25F, 0})); // the first is the sky, and the third the line
    EXPECT_EQ(backend.frame.instances.at(draws[1].firstInstance + 1).halo, 0.5F);

    // It stays, but not for a player who doesn't want halos
    canvas->setBrightGlow(1);
    for (bool allowed : {true, false}) {
        canvas->beginFrame(200, 100);
        canvas->setGlowAllowed(allowed);
        canvas->drawMesh(mesh, model);
        finish();
        EXPECT_EQ(backend.frame.hasBrightHalos, allowed);
        EXPECT_EQ(backend.frame.glow, allowed ? 1 : 0);
    }
}

TEST_F(CanvasRenderer3dTest, SkyKeepsItsImageAlive)
{
    CanvasImageLoader images{backend};
    TextureId id = NoTexture;
    {
        Image sky{images, 4, 2, BLUE};
        id = sky.textureIndex();
        canvas->setSky(sky);
    }
    EXPECT_EQ(finish().at(0).sky, id);
    EXPECT_TRUE(backend.textures.contains(id));
    canvas->beginFrame(200, 100);
    StaticMesh mesh{loader, triangle()};
    mat4x4     model;
    mat4x4_translate(model, 1000, 0, 0); // out of view, so only the sky needs the image
    canvas->drawMesh(mesh, model);
    canvas->clearSky();
    EXPECT_TRUE(backend.textures.contains(id)); // this frame still draws it
    canvas->endFrame();
    EXPECT_FALSE(backend.textures.contains(id));
}

TEST_F(CanvasRenderer3dTest, HazeChangesWhatIsDrawnAfterIt)
{
    canvas->beginFrame(200, 100);
    StaticMesh mesh{loader, triangle()};
    mat4x4     model;
    mat4x4_identity(model);
    canvas->drawMesh(mesh, model);
    canvas->setHaze(100, 20);
    canvas->drawMesh(mesh, model);
    canvas->setHaze(100);
    canvas->drawMesh(mesh, model);
    for (double wrong : {0.0, -5.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        canvas->setHaze(wrong, wrong);
        canvas->drawMesh(mesh, model);
    }
    auto& draws = finish();
    ASSERT_GE(draws.size(), 4u);
    EXPECT_EQ(draws[0].haze, 0);
    EXPECT_FLOAT_EQ(draws[1].haze, static_cast<float>(std::log(2) / 100));
    EXPECT_FLOAT_EQ(draws[1].hazeFall, static_cast<float>(std::log(2) / 20));
    EXPECT_EQ(draws[2].haze, draws[1].haze);
    EXPECT_EQ(draws[2].hazeFall, 0);
    for (size_t i = 3; i < draws.size(); i++) {
        EXPECT_EQ(draws[i].haze, 0);
        EXPECT_EQ(draws[i].hazeFall, 0);
    }
}

TEST_F(CanvasRenderer3dTest, WindMovesOnWithTheTime)
{
    auto windAfter = [&](double seconds) {
        canvas->beginFrame(200, 100, seconds);
        finish();
        return backend.frame.wind;
    };
    canvas->setWind({3, 7, -4});
    CanvasWind wind = windAfter(0.5);
    EXPECT_FLOAT_EQ(wind.time, 0.5F);
    EXPECT_FLOAT_EQ(wind.speed[0], 3);
    EXPECT_FLOAT_EQ(wind.speed[1], -4);
    EXPECT_FLOAT_EQ(wind.moved[0], 1.5F);
    EXPECT_FLOAT_EQ(wind.moved[1], -2);

    canvas->setWind({6, 0, 0}); // the air goes on from where it was
    wind = windAfter(1);
    EXPECT_FLOAT_EQ(wind.moved[0], 7.5F);
    EXPECT_FLOAT_EQ(wind.moved[1], -2);

    wind = windAfter(1e5); // the numbers stay small
    EXPECT_LT(wind.time, CanvasWind::TimePeriod);
    EXPECT_LT(wind.moved[0], CanvasWind::MovedPeriod);

    for (double wrong : {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        canvas->setWind({wrong, 0, 1});
        EXPECT_EQ(windAfter(1).speed[0], 0);
        EXPECT_EQ(windAfter(1).speed[1], 0);
    }
    canvas->setWind({1e30, 0, 0});
    EXPECT_FLOAT_EQ(windAfter(1).speed[0], 1000);
}

TEST_F(CanvasRenderer3dTest, OnlyWhatHasASwayBendsInTheWind)
{
    StaticMesh mesh{loader, triangle()}; // from 0 to 5
    mat4x4     model;
    mat4x4_identity(model);
    auto instanceWith = [&](const MeshLook& look) {
        canvas->beginFrame(200, 100);
        canvas->drawMesh(mesh, model, look);
        return instance(finish().at(0));
    };
    EXPECT_EQ(instanceWith({.sway = 2}).sway, 0); // no wind
    canvas->setWind({1, 0, 0});
    EXPECT_EQ(instanceWith({}).sway, 0);
    EXPECT_EQ(instanceWith({.sway = -1}).sway, 0);
    EXPECT_EQ(instanceWith({.sway = std::numeric_limits<double>::quiet_NaN()}).sway, 0);

    CanvasInstance bent = instanceWith({.sway = 2});
    EXPECT_EQ(bent.sway, 2);
    EXPECT_FLOAT_EQ(bent.swayBottom, 0);
    EXPECT_FLOAT_EQ(bent.swayHeight, 5);
    bent = instanceWith({.sway = 2, .swayBottom = -3, .swayHeight = 12}); // a part of something larger
    EXPECT_FLOAT_EQ(bent.swayBottom, -3);
    EXPECT_FLOAT_EQ(bent.swayHeight, 12);
}

TEST(MeshSimplifierTest, SimplerBallsStayRound)
{
    auto ball = ballTriangles(10, WHITE);
    auto versions = simplify(ball.vertices, ball.indices);
    ASSERT_EQ(versions.size(), 3u);
    size_t numBefore = ball.indices.size();
    double errorBefore = 0;
    for (auto& version : versions) {
        EXPECT_LE(version.indices.size(), numBefore * 3 / 4);
        EXPECT_GT(version.error, errorBefore);
        EXPECT_LE(version.error, 20 * 0.05f * 1.001f);
        double farthest = 0;
        for (size_t i = 0; i < version.indices.size(); i += 3) {
            Vec3d sum;
            for (size_t j = i; j < i + 3; j++) {
                sum = sum + Vec3d(ball.vertices.at(version.indices[j]).pos);
            }
            farthest = std::max(farthest, 10 - (sum * (1.0 / 3)).magnitude());
        }
        EXPECT_LT(farthest, 2 * version.error); // that is like an average, and some places are farther off
        numBefore = version.indices.size();
        errorBefore = version.error;
    }
}

TEST(MeshSimplifierTest, TilesOfALandscapeKeepTheirEdges)
{
    constexpr uint32_t Size = 32;
    TriangularMesh<Vertex3dUV> tile;
    for (uint32_t z = 0; z <= Size; z++) {
        for (uint32_t x = 0; x <= Size; x++) {
            tile.vertices.push_back(Vertex3dUV{Vec3d(x, std::sin(x * 0.3) * std::cos(z * 0.2), z), Vec3d{0, 1, 0}, WHITE, Vec2f{0, 0}});
            if (x < Size && z < Size) {
                uint32_t i = z * (Size + 1) + x;
                tile.indices.insert(tile.indices.end(), {i, i + Size + 1, i + 1, i + 1, i + Size + 1, i + Size + 2});
            }
        }
    }
    auto versions = simplify(tile.vertices, tile.indices);
    ASSERT_FALSE(versions.empty());
    for (auto& version : versions) {
        std::set<uint32_t> used(version.indices.begin(), version.indices.end());
        for (uint32_t i = 0; i <= Size; i++) {
            for (uint32_t edge : {i, Size * (Size + 1) + i, i * (Size + 1), i * (Size + 1) + Size}) {
                EXPECT_TRUE(used.contains(edge)) << edge;
            }
        }
    }
}

// A trunk and leaves in all directions. Each leaf is a square with both sides, and touches others.
static TriangularMesh<Vertex3dUV> treeTriangles(int numLeaves)
{
    TriangularMesh<Vertex3dUV> tree;
    auto addQuad = [&](const Vec3d& center, const Vec3d& across, const Vec3d& up) {
        auto first = static_cast<uint32_t>(tree.vertices.size());
        for (auto [x, y] : {std::pair{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
            tree.vertices.push_back(Vertex3dUV{center + across * x + up * y, Vec3d{0, 1, 0}, WHITE, Vec2f{(x + 1) / 2.0f, (1 - y) / 2.0f}});
        }
        for (uint32_t i : {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2}) {
            tree.indices.push_back(first + i);
        }
    };
    addQuad({0, 2, 0}, {0.3, 0, 0}, {0, 2, 0});
    tree.indices.resize(6);
    std::mt19937 random{3};
    auto next = [&] { return static_cast<double>(random() % 1000) / 500 - 1; };
    for (int i = 0; i < numLeaves; i++) {
        double turn = 3 * next();
        addQuad({2 * next(), 5 + 2 * next(), 2 * next()}, Vec3d{std::cos(turn), 0, std::sin(turn)} * 0.1, {0, 0.1, 0});
    }
    return tree;
}

TEST(MeshSimplifierTest, TreesGetFewerButLargerLeaves)
{
    auto tree = treeTriangles(2000);
    auto versions = simplifyLeaves(tree.vertices, tree.indices);
    ASSERT_EQ(versions.size(), 4u);
    auto areaOf = [](const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices) {
        double area = 0;
        for (size_t i = 0; i < indices.size(); i += 3) {
            const Vec3d a{vertices[indices[i]].pos};
            area += crossProduct(Vec3d{vertices[indices[i + 1]].pos} - a, Vec3d{vertices[indices[i + 2]].pos} - a).magnitude() / 2;
        }
        return area;
    };
    const double fullArea = areaOf(tree.vertices, tree.indices);
    float errorBefore = 0;
    const double parts[] = {0.4, 0.15, 0.05, 0.02};
    for (size_t i = 0; i < versions.size(); i++) {
        auto& version = versions[i];
        EXPECT_NEAR(static_cast<double>(version.indices.size()) / static_cast<double>(tree.indices.size()), parts[i], 0.02);
        EXPECT_GT(areaOf(version.vertices, version.indices), 0.6 * fullArea);
        EXPECT_LT(areaOf(version.vertices, version.indices), 1.2 * fullArea);
        EXPECT_GT(version.error, errorBefore);
        errorBefore = version.error;
        for (auto& vertex : version.vertices) { // so checking the full mesh's box is enough
            EXPECT_LT(std::abs(vertex.pos.x), 2.11);
            EXPECT_LT(std::abs(vertex.pos.z), 2.11);
            EXPECT_GT(vertex.pos.y, -0.001);
            EXPECT_LT(vertex.pos.y, 7.11);
        }
        // The trunk is still there
        EXPECT_TRUE(std::ranges::any_of(version.vertices, [](auto& vertex) { return vertex.pos.y < 0.001f; }));
    }
}

// Each version turns into the next one without a jump, because what isn't in the next one has no size at the end
TEST(MeshSimplifierTest, LeavesChangeSmoothly)
{
    auto tree = treeTriangles(2000);
    auto versions = simplifyLeaves(tree.vertices, tree.indices);
    ASSERT_EQ(versions.size(), 4u);
    const std::vector<Vertex3dUV>* before = &tree.vertices;
    for (auto& version : versions) {
        ASSERT_EQ(version.versionBefore.size(), before->size());
        std::set<std::array<float, 3>> places;
        for (auto& vertex : version.vertices) {
            places.insert({vertex.pos.x, vertex.pos.y, vertex.pos.z});
        }
        size_t numLeaves = 0, numLeft = 0;
        for (size_t i = 0; i < before->size(); i += 4) { // every leaf has four
            const auto* corners = &version.versionBefore[i];
            if (i == 0) {
                for (size_t j = 0; j < 4; j++) {
                    EXPECT_EQ((Vec3d{corners[j].pos} - Vec3d{(*before)[i + j].pos}).magnitude(), 0); // the trunk stays
                }
                continue;
            }
            numLeaves++;
            const bool isLeft = (Vec3d{corners[2].pos} - Vec3d{corners[0].pos}).magnitude() > 0.1;
            numLeft += isLeft ? 1 : 0;
            for (size_t j = 0; j < 4; j++) {
                if (isLeft) {
                    EXPECT_TRUE(places.contains({corners[j].pos.x, corners[j].pos.y, corners[j].pos.z}));
                }
                else {
                    EXPECT_LT((Vec3d{corners[j].pos} - Vec3d{corners[0].pos}).magnitude(), 1e-4);
                }
                EXPECT_LT((Vec3d{corners[j].pos} - Vec3d{(*before)[i + j].pos}).magnitude(), 1.5); // it doesn't fly around
            }
        }
        EXPECT_EQ(4 + numLeft * 4, version.vertices.size());
        EXPECT_LT(numLeft, numLeaves);
        before = &version.vertices;
    }
}

TEST(MeshSimplifierTest, CutOutsWithoutManyLeavesAreLikeOthers)
{
    auto ball = ballTriangles(10, WHITE);
    auto versions = simplifyLeaves(ball.vertices, ball.indices);
    auto same = simplify(ball.vertices, ball.indices);
    ASSERT_EQ(versions.size(), same.size());
    for (size_t i = 0; i < same.size(); i++) {
        EXPECT_EQ(versions[i].indices, same[i].indices);
        EXPECT_TRUE(versions[i].vertices.empty());
    }
}

TEST(MeshSimplifierTest, SmallPiecesDisappearInTheDistance)
{
    // One large ball with many small ones around it, too small to get any simpler
    auto many = ballTriangles(10, WHITE);
    auto small = ballTriangles(0.2, WHITE, 6);
    for (int i = 0; i < 200; i++) {
        auto first = static_cast<uint32_t>(many.vertices.size());
        for (auto vertex : small.vertices) {
            vertex.pos = vertex.pos + Vec3f{static_cast<float>(12 * std::cos(i)), 0.1f * static_cast<float>(i) - 10, static_cast<float>(12 * std::sin(i))};
            many.vertices.push_back(vertex);
        }
        for (uint32_t index : small.indices) {
            many.indices.push_back(first + index);
        }
    }
    auto versions = simplify(many.vertices, many.indices);
    ASSERT_FALSE(versions.empty());
    ASSERT_FALSE(versions.back().indices.empty());
    for (uint32_t index : versions.back().indices) {
        EXPECT_LT(Vec3d{many.vertices.at(index).pos}.magnitude(), 10.01); // only the large one is left
    }
}

TEST(MeshSimplifierTest, BranchesGetMuchSimpler)
{
    // 40 thin tubes that bend and point everywhere, each with a picture around it
    TriangularMesh<Vertex3dUV> branches;
    constexpr uint32_t Rings = 9;
    constexpr uint32_t Corners = 8; // and the first one again, where the picture ends
    for (int i = 0; i < 40; i++) {
        const Vec3d out{std::cos(i), 0.5, std::sin(i)};
        const Vec3d side{-std::sin(i), 0, std::cos(i)};
        const Vec3d up = crossProduct(out, side).unit();
        for (uint32_t ring = 0; ring < Rings; ring++) {
            const Vec3d center = Vec3d{0, 0.2 * i, 0} + out * (0.5 * ring) + Vec3d{0, 0.02 * ring * ring, 0};
            for (uint32_t corner = 0; corner <= Corners; corner++) {
                const double angle = 2 * std::numbers::pi * corner / Corners;
                const Vec3d  normal = side * std::cos(angle) + up * std::sin(angle);
                const auto   index = static_cast<uint32_t>(branches.vertices.size());
                branches.vertices.push_back(Vertex3dUV{center + normal * 0.05, normal, WHITE, Vec2f{static_cast<float>(corner) / Corners, static_cast<float>(ring)}});
                if (ring > 0 && corner > 0) {
                    const uint32_t below = index - Corners - 1;
                    branches.indices.insert(branches.indices.end(), {below - 1, below, index, below - 1, index, index - 1});
                }
            }
        }
    }
    const double size = 10; // of all of them together, about
    auto versions = simplify(branches.vertices, branches.indices);
    ASSERT_GE(versions.size(), 3u);
    EXPECT_LT(versions.front().error, 0.01 * size);
    EXPECT_LT(versions.back().indices.size(), branches.indices.size() / 10);
    for (size_t i = 1; i < versions.size(); i++) {
        EXPECT_LT(versions[i].indices.size(), versions[i - 1].indices.size());
        EXPECT_GE(versions[i].error, versions[i - 1].error);
    }
}

TEST(MeshSimplifierTest, StopsWithoutDoingTheRest)
{
    auto ball = ballTriangles(10, WHITE);
    std::vector<std::shared_ptr<MeshSimplifier::Job>> jobs;
    {
        MeshSimplifier simplifier;
        for (int i = 0; i < 1000; i++) {
            jobs.push_back(std::make_shared<MeshSimplifier::Job>(ball.vertices, ball.indices));
            simplifier.add(jobs.back());
        }
    }
    EXPECT_FALSE(jobs.back()->isReady());
}

TEST(MeshSimplifierTest, CanDoOneRightNow)
{
    auto ball = ballTriangles(10, WHITE);
    auto large = ballTriangles(10, WHITE, 512);
    MeshSimplifier simplifier;
    simplifier.add(std::make_shared<MeshSimplifier::Job>(large.vertices, large.indices));
    std::vector<std::shared_ptr<MeshSimplifier::Job>> jobs;
    for (int i = 0; i < 20; i++) {
        jobs.push_back(std::make_shared<MeshSimplifier::Job>(ball.vertices, ball.indices));
        simplifier.add(jobs.back());
    }
    for (size_t i = jobs.size(); i-- > 0;) { // at some point, both threads want the same one
        jobs[i]->doNow();
        EXPECT_TRUE(jobs[i]->isReady());
        EXPECT_EQ(jobs[i]->versions().size(), 3u);
    }
    simplifier.finish();
    EXPECT_EQ(jobs[0]->versions().size(), 3u);
}

class CanvasRendererCutOutTest : public CanvasRenderer3dTest
{
protected:
    CanvasImageLoader images{backend};
    Image leaf{images, 8, 8, std::vector<Color>(64, Color(0, 200, 0, 100)), true}; // see-through, unless it's cut out
    mat4x4 model;

    void SetUp() override
    {
        CanvasRenderer3dTest::SetUp();
        backend.allowsCutOuts = true;
        mat4x4_identity(model);
        canvas->beginFrame(200, 100);
    }
};

TEST_F(CanvasRendererCutOutTest, IsOpaqueAndHasShadows)
{
    StaticMesh cutOut{loader, triangle(), leaf, SurfaceMaps{.cutOut = 0.25}};
    StaticMesh blended{loader, triangle(), leaf};
    canvas->setLightParams({0, 100, 100}, WHITE);
    canvas->setShadowDistance(50);
    canvas->drawMesh(blended, model);
    canvas->drawMesh(cutOut, model);
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_FALSE(draws[0].isCutOut);
    EXPECT_TRUE(draws[1].isCutOut);
    EXPECT_EQ(backend.frame.instances.at(draws[0].firstInstance).cutOut, 0.0f);
    EXPECT_EQ(backend.frame.instances.at(draws[1].firstInstance).cutOut, 0.25f);
    ASSERT_FALSE(backend.frame.shadows.casters.empty()); // a blended one has no shadow
    for (auto& caster : backend.frame.shadows.casters) {
        EXPECT_EQ(caster.cutOutTexture, draws[1].texture);
    }
}

TEST_F(CanvasRendererCutOutTest, IsBlendedIfItHasToBe)
{
    StaticMesh cutOut{loader, triangle(), leaf, SurfaceMaps{.cutOut = 0.25}};
    canvas->drawMesh(cutOut, model, {.tint = Color(255, 255, 255, 100)});
    EXPECT_FALSE(finish().at(0).isCutOut);
    EXPECT_EQ(backend.frame.instances.at(0).cutOut, 0.0f);

    backend.allowsCutOuts = false;
    StaticMesh other{loader, triangle(), leaf, SurfaceMaps{.cutOut = 0.25}};
    canvas->beginFrame(200, 100);
    canvas->drawMesh(other, model);
    EXPECT_FALSE(finish().at(0).isCutOut);
    EXPECT_EQ(backend.frame.instances.at(0).cutOut, 0.0f);
}

TEST_F(CanvasRendererCutOutTest, DrawsEachTriangleOnlyOnceIfItHasBothSides)
{
    auto sheet = triangle();
    sheet.indices = {0, 1, 2, 0, 2, 1};
    StaticMesh bothSides{loader, sheet, leaf, SurfaceMaps{.cutOut = 0.5}};
    canvas->beginFrame(200, 100);
    canvas->drawMesh(bothSides, model);
    EXPECT_EQ(backend.meshes.at(finish().at(0).mesh).indices, (std::vector<uint32_t>{0, 1, 2}));

    StaticMesh blended{loader, sheet, leaf};
    canvas->beginFrame(200, 100);
    canvas->drawMesh(blended, model);
    EXPECT_EQ(backend.meshes.at(finish().at(0).mesh).indices, sheet.indices);
}

TEST_F(CanvasRendererCutOutTest, HasLayersOnlyIfTheBackEndDoes)
{
    Image grass(images, 1, 1, GREEN);
    Image dirt(images, 1, 1, RED);
    auto painted = triangle();
    for (auto& vertex : painted.vertices) {
        vertex.color = Vec4f{0.25f, 0.0f, 0.5f, 1.0f};
    }
    SurfaceMaps maps;
    maps.layers[0] = dirt;
    for (bool allowed : {true, false}) {
        backend.allowsLayers = allowed;
        StaticMesh ground{loader, painted, grass, maps};
        canvas->beginFrame(200, 100);
        canvas->drawMesh(ground, model);
        auto draw = finish().at(0);
        EXPECT_EQ(draw.texture, grass.textureIndex());
        EXPECT_EQ(draw.maps.layers[0], allowed ? dirt.textureIndex() : NoTexture);
        EXPECT_EQ(draw.maps.layers[1], NoTexture);
        EXPECT_EQ(draw.flags() & 256, allowed ? 256 : 0);
        EXPECT_EQ(draw.maps.has(dirt.textureIndex()), allowed);

        // Without layers, the amounts would look like a color
        auto color = backend.meshes.at(draw.mesh).vertices.at(0).color;
        EXPECT_EQ(color.x, allowed ? 0.25f : 1.0f);
        EXPECT_EQ(color.y, allowed ? 0.0f : 1.0f);
        EXPECT_EQ(color.z, allowed ? 0.5f : 1.0f);
    }
}

// Sees 100 pixels for each unit that's 1 away
class CanvasRendererVersionsTest : public CanvasRenderer3dTest
{
protected:
    mat4x4 model;

    size_t numTriangles(MeshId id) const { return backend.meshes.at(id).indices.size() / 3; }

    void look(double viewport = 1)
    {
        canvas->beginFrame(200, 100);
        CameraParams camera;
        camera.camera = {0, 0, 0};
        camera.target = {0, 0, -1};
        camera.up = {0, 1, 0};
        camera.fov = 2 * std::atan(0.5);
        camera.near = 0.1;
        camera.far = 10000;
        canvas->setCameraParams(camera);
        canvas->setViewport(0, 0, static_cast<int>(200 * viewport), static_cast<int>(100 * viewport));
    }

    // How many triangles are drawn this far away. Only one version can be drawn.
    size_t numDrawn(const StaticMesh& mesh, float distance, float scale = 1, double viewport = 1)
    {
        look(viewport);
        mat4x4_translate(model, 0, 0, -distance);
        mat4x4_scale_aniso(model, model, scale, scale / 2, scale / 3);
        canvas->drawMesh(mesh, model);
        auto& draws = finish();
        return draws.size() == 1 ? numTriangles(draws[0].mesh) : 0;
    }
};

TEST_F(CanvasRendererVersionsTest, FarMeshesHaveFewerTriangles)
{
    auto ball = ballTriangles(1, WHITE);
    auto versions = simplify(ball.vertices, ball.indices);
    StaticMesh mesh{loader, ball};
    loader.finishSimplifying();
    EXPECT_EQ(numDrawn(mesh, 2), 4096u);
    EXPECT_EQ(numDrawn(mesh, 1), 4096u); // the camera is inside of its box

    size_t before = 4096;
    std::set<size_t> all;
    for (float distance = 2; distance < 500; distance *= 1.02f) {
        size_t num = numDrawn(mesh, distance);
        EXPECT_LE(num, before);
        EXPECT_EQ(numDrawn(mesh, distance * 3, 3), num);      // looks the same
        // Its surface moves at most half a pixel
        float allowed = 0.5f * (distance - std::sqrt(3.0f)) / 100;
        size_t expected = 4096;
        for (auto& version : versions) {
            if (version.error <= allowed) {
                expected = version.indices.size() / 3;
            }
        }
        EXPECT_EQ(num, expected) << distance;
        all.insert(num);
        before = num;
    }
    EXPECT_EQ(all.size(), 4u);
    EXPECT_LT(numDrawn(mesh, 20, 1, 0.1), numDrawn(mesh, 20)); // a small viewport needs fewer
}

TEST_F(CanvasRendererVersionsTest, CopiesOfAVersionShareADraw)
{
    StaticMesh mesh{loader, ballTriangles(1, WHITE)};
    loader.finishSimplifying();
    look();
    for (float distance : {5.0f, 1000.0f, 6.0f, 1001.0f}) {
        mat4x4_translate(model, 0, 0, -distance);
        canvas->drawMesh(mesh, model);
    }
    auto& draws = finish();
    ASSERT_EQ(draws.size(), 2u);
    EXPECT_EQ(draws[0].instanceCount, 2u);
    EXPECT_EQ(draws[1].instanceCount, 2u);
    EXPECT_GT(numTriangles(draws[0].mesh), numTriangles(draws[1].mesh));
}

TEST_F(CanvasRendererVersionsTest, ShadowsHaveTheSameVersionEvenIfTheMeshIsOffTheScreen)
{
    StaticMesh mesh{loader, ballTriangles(1, WHITE)};
    loader.finishSimplifying();
    size_t simplest = numDrawn(mesh, 1000);
    for (float right : {0.0f, 150.0f}) {
        look();
        canvas->setLightParams({3000, 2000, 1000}, WHITE);
        canvas->setShadowDistance(400);
        canvas->line3d({0, 0, -100}, {1, 0, -100}, RED); // something in view
        mat4x4_translate(model, right, 0, -120);
        canvas->drawMesh(mesh, model);
        size_t numDraws = finish().size();
        EXPECT_EQ(numDraws, right == 0 ? 2u : 1u);
        size_t numCasters = 0;
        for (auto& caster : backend.frame.shadows.casters) {
            if (caster.mesh != NoMesh) {
                EXPECT_EQ(numTriangles(caster.mesh), simplest);
                numCasters++;
            }
        }
        EXPECT_GT(numCasters, 0u);
    }
}

TEST_F(CanvasRendererVersionsTest, VersionsAreDestroyedWithTheMesh)
{
    {
        StaticMesh mesh{loader, ballTriangles(1, WHITE)};
        StaticMesh notDrawn{loader, ballTriangles(1, WHITE)};
        loader.finishSimplifying();
        numDrawn(mesh, 1000);
        EXPECT_EQ(backend.meshes.size(), 1 + 3 + 1u);
    }
    look(); // lets go of what the last frame used
    finish();
    EXPECT_TRUE(backend.meshes.empty());
}

TEST_F(CanvasRendererVersionsTest, SmallMeshesOnlyHaveOne)
{
    StaticMesh mesh{loader, ballTriangles(1, WHITE, 12)}; // 144 triangles
    loader.finishSimplifying();
    EXPECT_EQ(numDrawn(mesh, 5000), 144u);
    EXPECT_EQ(backend.meshes.size(), 1u);
}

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

    // The last of three views has everything, but the others only what they need
    std::vector<CanvasCaster> castersIn(uint32_t view) const
    {
        std::vector<CanvasCaster> casters;
        std::ranges::copy_if(shadows().casters, std::back_inserter(casters), [view](auto& caster) { return caster.view == view; });
        return casters;
    }

    // How many units wide a view is at a distance of 1 from the light
    double viewWidth(int view) const
    {
        auto& matrix = shadows().lightViews[view];
        Vec3d across{matrix[0][0], matrix[1][0], matrix[2][0]};
        return 2 / crossProduct(across, Vec3d{matrix[0][3], matrix[1][3], matrix[2][3]}).magnitude();
    }

    // Where a point is in the shadow map, and how large its w is
    vec4& inMap(Vec3d point, int view = 2)
    {
        const vec4 p = {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z), 1};
        mat4x4_mul_vec4(result, shadows().lightViews[view], p);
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
            for (int view = 0; view < 3; view++) {
                double part = view == 0 ? 1.0 / 12 : view == 1 ? 1 / 3.5 : 1; // of the distance, for each view
                auto& place = inMap(camera.camera + direction * (away * part), view);
                ASSERT_LT(std::abs(place[0]), 1);
                ASSERT_LT(std::abs(place[1]), 1);
                ASSERT_GT(place[2], 0);
                ASSERT_LT(place[2], 1);
            }
        }
        ASSERT_NEAR(viewWidth(2), 2 * std::tan(std::asin(std::min(1.0, 42.0 / 185))), 0.3);
        ASSERT_LT(viewWidth(1), viewWidth(2) / 3);
        ASSERT_LT(viewWidth(0), viewWidth(1) / 3);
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

// Otherwise the edges of the shadows would shimmer
TEST_F(CanvasRendererShadowTest, TheMapOnlyMovesByWholePixels)
{
    canvas->setLightParams({300, 600, 400}, WHITE);
    std::vector<double> before[3];
    int numChanges[3]{};
    double farthestMove = 0;
    for (int i = 0; i <= 200; i++) { // 2 units in total, and it turns a little too
        canvas->beginFrame(200, 100);
        canvas->setCameraParams({0.01 * i, 0, 10}, {0.02 * i, 0, 0}, {0, 1, 0}, 1, 100);
        canvas->line3d({0, 0, 0}, {1, 1, 1}, RED);
        finish();
        for (int view = 0; view < 3; view++) {
            std::vector<double> places; // of some points, in pixels
            for (Vec3d point : {Vec3d{0, 0, 9}, Vec3d{1, 2, 8}, Vec3d{-1, 0.5, 9}}) {
                auto& place = inMap(point, view);
                places.push_back(place[0] * ShadowMapSize / 2);
                places.push_back(place[1] * ShadowMapSize / 2);
            }
            if (i > 0) {
                bool isSame = true;
                for (size_t k = 0; k < places.size(); k++) {
                    double move = places[k] - before[view][k];
                    farthestMove = std::max(farthestMove, std::abs(move));
                    isSame = isSame && std::abs(move - std::round(move)) < 0.05;
                }
                numChanges[view] += !isSame;
            }
            before[view] = places;
        }
    }
    EXPECT_GT(farthestMove, 5);
    for (int view = 0; view < 3; view++) {
        EXPECT_LE(numChanges[view], 2) << view; // now and then the light looks somewhere else
    }
}

// Which of six views has a point, and where it is in that view
std::pair<int, Vec3d> inSixViews(const CanvasShadows& shadows, Vec3d light, Vec3d point)
{
    Vec3d away = point - light;
    double farthest = std::max({std::abs(away.x), std::abs(away.y), std::abs(away.z)});
    int view = std::abs(away.x) == farthest ? (away.x > 0 ? 0 : 1) : std::abs(away.y) == farthest ? (away.y > 0 ? 2 : 3) : away.z > 0 ? 4 : 5;
    const vec4 p = {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z), 1};
    vec4 place;
    mat4x4_mul_vec4(place, shadows.lightViews[view], p);
    EXPECT_NEAR(place[3], farthest, 1e-3); // how far ahead it is
    return {view, Vec3d{place[0], place[1], place[2]} * (1.0 / place[3])};
}

TEST_F(CanvasRendererShadowTest, LightInsideSeesInEveryDirection)
{
    std::mt19937 random{1};
    std::uniform_real_distribution<double> any{-1, 1};
    std::vector<Vec3d> lights{{0, 0, 10}, {0, 0, 9}, {3, 2, -10}, {0, 5, 10}, {0, 0, -10}}; // the first is in the camera
    for (int i = 0; i < 100; i++) {
        lights.push_back({any(random) * 10, any(random) * 10, any(random) * 10 - 10});
    }
    for (Vec3d light : lights) {
        canvas->beginFrame(200, 100);
        canvas->setLightParams(light, WHITE);
        canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE);
        EXPECT_TRUE(finish().at(0).hasShadows);
        ASSERT_EQ(shadows().numViews, 6);
        ASSERT_EQ(shadows().distance, 40);
        for (int view = 0; view < 6; view++) {
            EXPECT_NEAR(viewWidth(view), 2, 0.05);
        }
        std::set<int> views;
        for (int i = 0; i < 100; i++) {
            Vec3d point = light + Vec3d{any(random), any(random), any(random)} * 15;
            auto [view, place] = inSixViews(shadows(), light, point);
            views.insert(view);
            ASSERT_LT(std::max(std::abs(place.x), std::abs(place.y)), 0.99); // with room for looking around it
            ASSERT_GT(place.z, 0);
            ASSERT_LT(place.z, 1);
        }
        EXPECT_EQ(views.size(), 6u);
        // The farthest that the camera sees
        for (auto [x, y] : {std::pair{-1, -1}, {-1, 1}, {1, -1}, {1, 1}, {0, 0}}) {
            Vec3d point = Vec3d{0, 0, 10} + Vec3d{2.0 * x, 1.0 * y, -1}.unit() * 40;
            ASSERT_GT(inSixViews(shadows(), light, point).second.z, 0);
        }
    }
}

TEST_F(CanvasRendererShadowTest, LightOutsideHasThreeViews)
{
    // The camera sees from z = 10 to z = -30, and up to 36 to the side
    for (Vec3d light : {Vec3d{0, 60, 0}, Vec3d{0, 0, 60}, Vec3d{-70, 0, 0}, Vec3d{0, 0, -100}}) {
        canvas->beginFrame(200, 100);
        canvas->setLightParams(light, WHITE);
        canvas->line3d({0, 0, 0}, {1, 1, 1}, RED);
        finish();
        EXPECT_EQ(shadows().numViews, 3);
        EXPECT_LE(viewWidth(2), 5);
    }
}

TEST_F(CanvasRendererShadowTest, ViewsDontOverlapInTheMap)
{
    CanvasShadows six;
    six.numViews = 6;
    CanvasRect map{0, 0, six.mapWidth(), six.mapHeight()};
    std::set<std::pair<int, int>> places;
    for (uint32_t view = 0; view < 6; view++) {
        auto rect = six.viewRect(view);
        EXPECT_EQ(rect.width, 1024);
        EXPECT_EQ(rect.height, 1024);
        EXPECT_EQ(rect.x % 1024, 0);
        EXPECT_EQ(rect.y % 1024, 0);
        EXPECT_LE(rect.x + rect.width, map.width);
        EXPECT_LE(rect.y + rect.height, map.height);
        places.insert({rect.x, rect.y});
    }
    EXPECT_EQ(places.size(), 6u);
    CanvasShadows three;
    for (int view = 0; view < 3; view++) {
        auto rect = three.viewRect(static_cast<uint32_t>(view));
        EXPECT_EQ(rect.x, view * ShadowMapSize);
        EXPECT_EQ(rect.y, 0);
        EXPECT_EQ(rect.width, ShadowMapSize);
        EXPECT_EQ(rect.height, ShadowMapSize);
    }
    EXPECT_EQ(three.mapWidth(), 3 * ShadowMapSize);
    EXPECT_EQ(three.mapHeight(), ShadowMapSize);
}

TEST_F(CanvasRendererShadowTest, CopiesAreOnlyDrawnWhereALampSeesThem)
{
    canvas->setLightParams({0, 0, -5}, WHITE);
    StaticMesh mesh{loader, triangle()}; // from 0 to 5
    // One in each direction. Those behind the camera are hidden.
    for (Vec3d place : {Vec3d{20, 0, -5}, Vec3d{-25, 0, -5}, Vec3d{0, 20, -5}, Vec3d{0, -25, -5}, Vec3d{0, 0, 20}, Vec3d{0, 0, -30}}) {
        mat4x4 there;
        mat4x4_translate(there, static_cast<float>(place.x), static_cast<float>(place.y), static_cast<float>(place.z));
        canvas->drawMesh(mesh, there);
    }
    finish();
    std::vector<uint32_t> views;
    for (auto& caster : shadows().casters) {
        EXPECT_EQ(caster.mesh, shadows().casters[0].mesh);
        ASSERT_EQ(caster.instanceCount, 1u);
        views.push_back(caster.view);
        auto& at = backend.frame.instances.at(caster.firstInstance).model[3];
        const float along[] = {at[0], at[1], at[2] + 5};
        EXPECT_GT(along[caster.view / 2] * (caster.view % 2 == 0 ? 1 : -1), 15) << caster.view;
    }
    EXPECT_EQ(views, (std::vector<uint32_t>{0, 1, 2, 3, 4, 5}));
}

TEST_F(CanvasRendererShadowTest, CopiesThatStayTogetherArentStoredAgain)
{
    canvas->setLightParams({0, 0, 5}, WHITE);
    StaticMesh mesh{loader, triangle()};
    for (int i = 0; i < 10; i++) {
        mat4x4_translate(model, 0, 0, -5.0f - i); // all in the last view
        canvas->drawMesh(mesh, model);
    }
    canvas->polygon3d({{0, 0, 0}, {5, 0, 0}, {0, 5, 0}}, TRANSPARENT, WHITE); // could be anywhere
    finish();
    EXPECT_EQ(backend.frame.instances.size(), 11u);
    auto& casters = shadows().casters;
    ASSERT_EQ(casters.size(), 7u);
    for (uint32_t i = 0; i < 6; i++) {
        EXPECT_EQ(casters[i < 5 ? i : 6].mesh, NoMesh);
        EXPECT_EQ(casters[i < 5 ? i : 6].view, i);
    }
    EXPECT_EQ(casters[5].firstInstance, 0u);
    EXPECT_EQ(casters[5].instanceCount, 10u);
    EXPECT_EQ(casters[5].view, 5u);
}

TEST_F(CanvasRendererShadowTest, NoViewMissesAPartOfAMesh)
{
    std::mt19937 random{1};
    std::uniform_real_distribution<float> any{-1, 1};
    size_t numDrawn = 0;
    for (int i = 0; i < 300; i++) {
        Vec3d light{any(random) * 5, any(random) * 5, any(random) * 5 - 5};
        canvas->beginFrame(200, 100);
        canvas->setLightParams(light, WHITE);
        StaticMesh mesh{loader, triangle()};
        for (int copy = 0; copy < 10; copy++) {
            mat4x4_translate(model, any(random) * 15, any(random) * 15, any(random) * 15);
            mat4x4_rotate_X(model, model, any(random) * 3);
            mat4x4_rotate_Y(model, model, any(random) * 3);
            mat4x4_scale_aniso(model, model, any(random) * 2, any(random) * 2, any(random) * 2);
            canvas->drawMesh(mesh, model);
        }
        finish();
        // Each copy has its own matrix, which tells where it is drawn
        std::map<std::vector<float>, std::set<int>> viewsOf;
        for (auto& caster : shadows().casters) {
            for (uint32_t copy = 0; copy < caster.instanceCount; copy++) {
                auto& matrix = backend.frame.instances.at(caster.firstInstance + copy).model;
                viewsOf[{&matrix[0][0], &matrix[0][0] + 16}].insert(static_cast<int>(caster.view));
                numDrawn++;
            }
        }
        ASSERT_EQ(viewsOf.size(), 10u);
        for (auto& [numbers, views] : viewsOf) {
            mat4x4 matrix;
            std::copy(numbers.begin(), numbers.end(), &matrix[0][0]);
            for (auto [x, y] : {std::pair{0.0f, 0.0f}, {5.0f, 0.0f}, {0.0f, 5.0f}, {1.5f, 1.5f}, {2.5f, 2.5f}}) {
                const vec4 corner = {x, y, 0, 1};
                vec4 place;
                mat4x4_mul_vec4(place, matrix, corner);
                int view = inSixViews(shadows(), light, {place[0], place[1], place[2]}).first;
                ASSERT_TRUE(views.contains(view)) << view;
            }
        }
    }
    EXPECT_LT(numDrawn, 3000 * 3); // instead of 6 for each
}

TEST_F(CanvasRendererShadowTest, CopiesAreOnlyDrawnInTheViewsThatHaveThem)
{
    canvas->setLightParams({0, 300, 10}, WHITE); // above the camera
    canvas->setShadowDistance(120);
    StaticMesh mesh{loader, triangle()}; // from 0 to 5
    // The views reach 10, 34 and 120 from the camera, which is at z = 10
    for (float z : {5.0f, -15.0f, -80.0f}) {
        mat4x4_translate(model, 0, 0, z);
        canvas->drawMesh(mesh, model);
    }
    finish();
    auto depthsIn = [this](uint32_t view) {
        std::set<float> depths;
        for (auto& caster : castersIn(view)) {
            for (uint32_t copy = 0; copy < caster.instanceCount; copy++) {
                depths.insert(backend.frame.instances.at(caster.firstInstance + copy).model[3][2]);
            }
        }
        return depths;
    };
    EXPECT_EQ(depthsIn(0), (std::set{5.0f}));
    EXPECT_EQ(depthsIn(1), (std::set{5.0f, -15.0f}));
    EXPECT_EQ(depthsIn(2), (std::set{5.0f, -15.0f, -80.0f}));
}

TEST_F(CanvasRendererShadowTest, NoneOfThreeViewsMissesAPartOfAMesh)
{
    std::mt19937 random{1};
    std::uniform_real_distribution<float> any{-1, 1};
    int numInside = 0;
    for (int i = 0; i < 300; i++) {
        canvas->beginFrame(200, 100);
        canvas->setLightParams(Vec3d{any(random), 1.2, any(random)} * 80, WHITE);
        StaticMesh mesh{loader, triangle()};
        std::vector<std::vector<float>> copies;
        for (int copy = 0; copy < 10; copy++) {
            mat4x4_translate(model, any(random) * 15, any(random) * 15, any(random) * 15);
            mat4x4_rotate_X(model, model, any(random) * 3);
            mat4x4_rotate_Y(model, model, any(random) * 3);
            mat4x4_scale_aniso(model, model, any(random) * 2, any(random) * 2, any(random) * 2);
            canvas->drawMesh(mesh, model);
            copies.emplace_back(&model[0][0], &model[0][0] + 16);
        }
        finish();
        ASSERT_EQ(shadows().numViews, 3);
        for (int view = 0; view < 3; view++) {
            std::set<std::vector<float>> drawn; // each copy has its own matrix
            for (auto& caster : castersIn(static_cast<uint32_t>(view))) {
                for (uint32_t copy = 0; copy < caster.instanceCount; copy++) {
                    auto& matrix = backend.frame.instances.at(caster.firstInstance + copy).model;
                    drawn.emplace(&matrix[0][0], &matrix[0][0] + 16);
                }
            }
            for (auto& numbers : copies) {
                mat4x4 matrix;
                std::copy(numbers.begin(), numbers.end(), &matrix[0][0]);
                for (auto [x, y] : {std::pair{0.0f, 0.0f}, {5.0f, 0.0f}, {0.0f, 5.0f}, {1.5f, 1.5f}, {2.5f, 2.5f}}) {
                    const vec4 corner = {x, y, 0, 1};
                    vec4 there;
                    mat4x4_mul_vec4(there, matrix, corner);
                    auto& place = inMap({there[0], there[1], there[2]}, view);
                    if (std::max(std::abs(place[0]), std::abs(place[1])) < 1 && place[2] > 0) {
                        numInside++;
                        ASSERT_TRUE(drawn.contains(numbers)) << view;
                    }
                }
            }
        }
    }
    EXPECT_GT(numInside, 5000);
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
    ASSERT_EQ(castersIn(2).size(), 2u);
    auto copies = castersIn(2)[0];
    EXPECT_EQ(copies.mesh, draws[0].mesh);
    ASSERT_EQ(copies.instanceCount, 5u);
    for (uint32_t i = 0; i < 5; i++) {
        EXPECT_EQ(backend.frame.instances.at(copies.firstInstance + i).glows, 0);
    }
    EXPECT_EQ(castersIn(2)[1].mesh, NoMesh);
    EXPECT_EQ(castersIn(2)[1].firstVertex, 0u);
    EXPECT_EQ(castersIn(2)[1].vertexCount, 3u);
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
    ASSERT_EQ(castersIn(2).size(), 2u);
    ASSERT_EQ(frame.instances.size(), 3u);
    EXPECT_NE(castersIn(2)[1].mesh, castersIn(2)[0].mesh);
    EXPECT_EQ(castersIn(2)[1].firstInstance, 2u);
    EXPECT_EQ(castersIn(2)[1].instanceCount, 1u);
    EXPECT_EQ(frame.instances[2].model[3][1], 20);
}

TEST_F(CanvasRendererShadowTest, HiddenMeshesCastWithTheirOwnBones)
{
    CanvasImageLoader images{backend};
    StaticMesh mesh{loader, strip(), Image{images, 1, 1, WHITE}};
    auto bones = threeBones();
    canvas->drawMesh(mesh, model, {.bones = bones});
    mat4x4 between; // above the camera
    mat4x4_translate(between, 5, 20, 15);
    bones[0][13] = 1;
    canvas->drawMesh(mesh, between, {.bones = bones});
    bones[0][13] = 2;
    canvas->drawMesh(mesh, between, {.bones = bones});
    mat4x4 outside; // far to the side of both the camera and the light
    mat4x4_translate(outside, 500, 0, 0);
    canvas->drawMesh(mesh, outside, {.bones = bones});
    canvas->endFrame();

    auto& frame = backend.frame;
    ASSERT_EQ(frame.draws3d.size(), 1u);
    EXPECT_EQ(frame.draws3d[0].instanceCount, 1u);
    ASSERT_EQ(castersIn(2).size(), 2u);
    ASSERT_EQ(castersIn(2)[1].instanceCount, 2u);
    EXPECT_EQ(frame.bones.size(), 9u);
    for (uint32_t i = 0; i < 2; i++) {
        auto& copy = frame.instances.at(castersIn(2)[1].firstInstance + i);
        EXPECT_EQ(frame.bones.at(copy.firstBone)[13], i + 1.0f);
    }
}

TEST_F(CanvasRendererShadowTest, MeshesWithBonesAreOnlyDrawnWhereALampSeesThem)
{
    canvas->setLightParams({0, 0, 5}, WHITE);
    CanvasImageLoader images{backend};
    StaticMesh mesh{loader, strip(), Image{images, 1, 1, WHITE}};
    auto bones = threeBones();
    mat4x4_translate(model, 0, 0, -15);
    canvas->drawMesh(mesh, model, {.bones = bones}); // in view, and in front of the lamp
    for (int end : {0, 2}) {
        bones[end][13] = 60; // up, by the bones alone
    }
    canvas->drawMesh(mesh, model, {.bones = bones});
    finish();
    auto& casters = shadows().casters;
    ASSERT_EQ(casters.size(), 2u);
    EXPECT_EQ(casters[0].view, 2u);
    EXPECT_EQ(backend.frame.instances.at(casters[0].firstInstance).firstBone, 3u);
    EXPECT_EQ(casters[1].view, 5u);
    EXPECT_EQ(backend.frame.instances.at(casters[1].firstInstance).firstBone, 0u);

    // Where this one is isn't known, so it's drawn everywhere
    auto unbalanced = strip();
    unbalanced.vertices[0].weights = {2, 0, 0, 0};
    StaticMesh unknown{loader, unbalanced, Image{images, 1, 1, WHITE}};
    canvas->beginFrame(200, 100);
    canvas->drawMesh(unknown, model, {.bones = bones});
    finish();
    EXPECT_EQ(shadows().casters.size(), 6u);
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
    EXPECT_EQ(castersIn(2).size(), 1u);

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
    EXPECT_EQ(castersIn(2).size(), 2u);
}

TEST_F(CanvasRendererVersionsTest, LeavesAreOnTheirWayToTheNextVersion)
{
    backend.allowsCutOuts = true;
    CanvasImageLoader images{backend};
    Image             leaf{images, 1, 1, WHITE, true};
    StaticMesh        leaves{loader, treeTriangles(2000), leaf, SurfaceMaps{.cutOut = 0.5}};
    StaticMesh        ball{loader, ballTriangles(1, WHITE)};
    loader.finishSimplifying();
    canvas->setFarDetail(8); // so the first change is not right in front of the tree
    for (bool isCopy : {false, true}) {
        MeshId previous = 0;
        float  before = 0;
        int    numChanges = 0;
        for (float distance = 8; distance < 1000; distance *= 1.01f) {
            look();
            mat4x4_translate(model, 0, 0, -distance);
            if (isCopy) {
                MeshCopy copy;
                mat4x4_dup(copy.modelMatrix, model);
                const CopiesArea area{.numCopies = 1, .center = {0, 3.5f, -distance}, .halfSize = {2.2f, 3.6f, 2.2f}, .largestScale = 1};
                canvas->drawCopies(leaves, std::span{&copy, 1}, std::span{&area, 1}, {});
            }
            else {
                canvas->drawMesh(leaves, model);
            }
            auto& draws = finish();
            ASSERT_EQ(draws.size(), 1u);
            const float now = backend.frame.instances.at(draws[0].firstInstance).toNextShape;
            if (previous != 0 && draws[0].mesh != previous) {
                EXPECT_GT(before, 0.9f) << distance;
                EXPECT_LT(now, 0.1f) << distance;
                numChanges++;
            }
            else {
                EXPECT_GE(now, before) << distance;
            }
            previous = draws[0].mesh;
            before = now;
        }
        EXPECT_EQ(numChanges, 4);
        EXPECT_EQ(before, 0); // the last one has no next one
    }
    for (float distance : {3.0f, 30.0f, 300.0f}) {
        look();
        mat4x4_translate(model, 0, 0, -distance);
        canvas->drawMesh(ball, model);
        auto& draws = finish();
        EXPECT_EQ(backend.frame.instances.at(draws[0].firstInstance).toNextShape, 0);
    }
}

TEST_F(CanvasRendererVersionsTest, FarCopiesAreDrawnAsFlatPictures)
{
    backend.allowsCutOuts = true;
    StaticMesh tree{loader, ballTriangles(1, WHITE, 8)};
    StaticMesh card{loader, ballTriangles(1, WHITE, 6)};
    const MeshId ids[] = {1, 2};
    ASSERT_NE(numTriangles(ids[0]), numTriangles(ids[1]));

    // In one area or in several, every copy is drawn once
    for (size_t inArea : {1, 5, 40}) {
        std::vector<MeshCopy>   copies;
        std::vector<CopiesArea> areas;
        for (int i = 0; i < 40; i++) {
            const float scale = i % 2 == 0 ? 1.0f : 2.0f;
            const float z = -2.0f * static_cast<float>(i) - 3;
            MeshCopy    copy;
            mat4x4_translate(copy.modelMatrix, 0, 0, z);
            mat4x4_scale_aniso(copy.modelMatrix, copy.modelMatrix, scale, scale, scale);
            copies.push_back(copy);
            if (i % inArea == 0) {
                areas.push_back({.numCopies = inArea, .center = {0, 0, z - static_cast<float>(inArea - 1)},
                                 .halfSize = {2, 2, static_cast<float>(inArea + 1)}, .largestScale = inArea > 1 ? 2 : scale, .smallestScale = inArea > 1 ? 1 : scale});
            }
        }
        for (double detail : {1.0, 0.5}) {
            canvas->setFarDetail(detail);
            look();
            for (bool isCard : {false, true}) {
                canvas->drawCopies(isCard ? card : tree, copies, areas, {.farPicture = {.radius = 5, .isThis = isCard}});
            }
            finish();
            // It's 10 wide, and 100 pixels wide at a distance of 10. The picture starts at 96 pixels, and is
            // the only one left at 76. Between them, both are drawn, and share the pixels.
            std::map<float, float> shown[2];
            for (auto& draw : backend.frame.draws3d) {
                const bool isCard = draw.mesh == ids[1];
                for (uint32_t i = 0; i < draw.instanceCount; i++) {
                    auto& instance = backend.frame.instances.at(draw.firstInstance + i);
                    EXPECT_EQ(instance.cardRadius, isCard ? 5.0f : 0.0f);
                    EXPECT_EQ(draw.isFading, instance.fade != 0);
                    EXPECT_EQ(draw.isCutOut, instance.fade != 0); // both of them are solid
                    EXPECT_TRUE(isCard ? instance.fade <= 0 : instance.fade >= 0);
                    EXPECT_TRUE(shown[isCard ? 1 : 0].emplace(instance.model[3][2], isCard ? 1 + instance.fade : 1 - instance.fade).second);
                }
            }
            int numFading = 0;
            for (auto& copy : copies) {
                const float z = copy.modelMatrix[3][2];
                const double pixels = 10 * 100 * copy.modelMatrix[0][0] * detail / -z;
                const double part = std::clamp((1 / pixels - 1.0 / 96) / (1.0 / 76 - 1.0 / 96), 0.0, 1.0);
                EXPECT_EQ(shown[0].contains(z), part < 1) << z;
                EXPECT_EQ(shown[1].contains(z), part > 0) << z;
                if (part > 0 && part < 1) {
                    EXPECT_NEAR(shown[0][z], 1 - part, 1e-3);
                    EXPECT_NEAR(shown[1][z], part, 1e-3);
                    numFading++;
                }
            }
            EXPECT_GT(numFading, 0);
        }
    }
}

TEST_F(CanvasRendererVersionsTest, MarkersShowTheVersionOfEachMesh)
{
    StaticMesh ball{loader, ballTriangles(1, WHITE)};
    StaticMesh simple{loader, ballTriangles(1, WHITE, 6)}; // it has no other versions
    loader.finishSimplifying();

    // The colors of all markers. The black behind them isn't one.
    auto markers = [&](auto drawAll) {
        look();
        drawAll();
        finish();
        std::vector<Color> colors;
        for (auto& draw : backend.frame.draws3d) {
            EXPECT_TRUE(draw.mesh != NoMesh || !draw.hasShadows);
            for (uint32_t i = 0; draw.mesh == NoMesh && i < draw.vertexCount; i += 6) {
                auto& c = backend.frame.vertices3d.at(draw.firstVertex + i).color;
                Color color(static_cast<int>(std::lround(c.x * 255)), static_cast<int>(std::lround(c.y * 255)), static_cast<int>(std::lround(c.z * 255)));
                if (color != BLACK) {
                    colors.push_back(color);
                }
            }
        }
        return colors;
    };
    auto drawAt = [&](const StaticMesh& mesh, float distance) {
        mat4x4_translate(model, 0, 0, -distance);
        canvas->drawMesh(mesh, model);
    };
    const Color full = DetailMarkers::colorOf(0);
    EXPECT_TRUE(markers([&] { drawAt(ball, 2); }).empty()) << "they are off at first";

    canvas->setShowDetail(true);
    EXPECT_EQ(markers([&] { drawAt(ball, 2); }), std::vector{full});
    EXPECT_TRUE(markers([&] { drawAt(simple, 2); }).empty());
    EXPECT_EQ(markers([&] { drawAt(ball, 2); drawAt(ball, 2); }), (std::vector{full, full})) << "two parts of a model";

    // Farther and farther away, the numbers only get larger
    std::vector<Color> seen;
    for (float distance = 2; distance < 5000; distance *= 1.3f) {
        auto colors = markers([&] { drawAt(ball, distance); });
        ASSERT_EQ(colors.size(), 1u);
        if (seen.empty() || seen.back() != colors[0]) {
            seen.push_back(colors[0]);
        }
    }
    ASSERT_GT(seen.size(), 2u);
    for (size_t i = 0; i < seen.size(); i++) {
        EXPECT_EQ(seen[i], DetailMarkers::colorOf(static_cast<int>(i)));
    }

    // With another camera later in the frame, both have theirs
    EXPECT_EQ(markers([&] {
        drawAt(ball, 2);
        canvas->setCameraParams({0, 0, 1}, {0, 0, -1}, {0, 1, 0}, 0.1, 100);
        drawAt(ball, 2);
    }).size(), 2u);
}
