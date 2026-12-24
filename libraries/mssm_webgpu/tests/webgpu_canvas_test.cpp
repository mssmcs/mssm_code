#include <algorithm>
#include <cmath>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "canvasrenderer.h"
#include "offscreenimage.h"
#include "paths.h"
#include "webgpu_canvas_backend.h"

using namespace mssm;
namespace fs = std::filesystem;

// Draws on a 100 x 60 black canvas. What the canvas asks for is tested in canvas_renderer,
// so these tests are about WebGPU drawing it right.
class WebGpuCanvasTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    WebGpuContext context;
    std::unique_ptr<WebGpuCanvasBackend> backend;
    std::unique_ptr<CanvasRenderer> canvas;
    std::vector<Color> pixels;
    int pixelWidth{100};

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        try {
            context.connect();
        }
        catch (const std::runtime_error& e) {
            GTEST_SKIP() << e.what();
        }
        backend = std::make_unique<WebGpuCanvasBackend>(context, OffscreenImage::Format);
        canvas = std::make_unique<CanvasRenderer>(*backend);
        canvas->beginFrame(100, 60);
    }
    void TearDown() override { fs::remove_all(assets); }

    // scale: how many pixels each canvas unit has
    void finish(int scale = 1)
    {
        pixelWidth = 100 * scale;
        OffscreenImage image(context, 100 * scale, 60 * scale);
        backend->setTarget(image.view(), image.width, image.height);
        canvas->endFrame();
        pixels = image.read();
    }

    Color at(int x, int y) const { return pixels.at(y * pixelWidth + x); }

    // With 4 samples per pixel, some versions of Mesa's software GPU (llvmpipe) let half of a
    // pixel through on the left and top of a clip rectangle. Everything else must be exact.
    bool mustClipExactly() const { return context.description().find("llvmpipe") == std::string::npos; }

    int numDrawn() const
    {
        return static_cast<int>(std::count_if(pixels.begin(), pixels.end(), [](auto& c) { return !(c == BLACK); }));
    }
};

TEST_F(WebGpuCanvasTest, DrawsShapesInTheRightPlaceAndColor)
{
    canvas->rect({10, 5}, 20, 10, TRANSPARENT, Color(200, 100, 50));
    canvas->line({50, 40}, {59, 40}, GREEN);
    finish();
    EXPECT_EQ(numDrawn(), 210);
    EXPECT_EQ(at(10, 5), Color(200, 100, 50));
    EXPECT_EQ(at(29, 14), Color(200, 100, 50));
    EXPECT_EQ(at(50, 40), GREEN);
    EXPECT_EQ(at(59, 40), GREEN);
}

TEST_F(WebGpuCanvasTest, FillsTheBackground)
{
    canvas->setBackground(Color(10, 20, 30));
    finish();
    EXPECT_EQ(at(0, 0), Color(10, 20, 30));
    EXPECT_EQ(at(99, 59), Color(10, 20, 30));
}

TEST_F(WebGpuCanvasTest, SmoothsSlantedEdges)
{
    canvas->polygon({{10, 10}, {50, 10}, {10, 50}}, TRANSPARENT, WHITE);
    finish();
    EXPECT_EQ(at(15, 15), WHITE);
    EXPECT_GT(at(30, 29).r, 30);
    EXPECT_LT(at(30, 29).r, 225);
}

TEST_F(WebGpuCanvasTest, BlendsAndClips)
{
    canvas->rect({0, 0}, 20, 20, TRANSPARENT, RED);
    canvas->pushClip(10, 0, 5, 60, false);
    canvas->rect({0, 0}, 100, 60, TRANSPARENT, Color(0, 0, 255, 128));
    canvas->popClip();
    finish();
    EXPECT_EQ(at(mustClipExactly() ? 9 : 8, 5), RED);
    EXPECT_NEAR(at(10, 5).r, 127, 1);
    EXPECT_NEAR(at(10, 5).b, 128, 1);
    EXPECT_NEAR(at(14, 50).b, 128, 1);
    EXPECT_EQ(at(15, 50), BLACK);
}

TEST_F(WebGpuCanvasTest, DrawsTextInItsColor)
{
    canvas->text({5, 40}, 40, "Hill", RED);
    finish();
    EXPECT_GT(std::count(pixels.begin(), pixels.end(), RED), 100);
    for (auto& c : pixels) {
        ASSERT_EQ(c.g, 0);
        ASSERT_EQ(c.b, 0);
    }
}

TEST_F(WebGpuCanvasTest, ScalesUpForHighResolutionScreens)
{
    canvas->pushClip(10, 10, 20, 5, false);
    canvas->rect({0, 0}, 100, 60, TRANSPARENT, RED);
    canvas->popClip();
    canvas->line({50, 40}, {59, 40}, GREEN);
    finish(2);
    EXPECT_GE(numDrawn(), 40 * 10 + 10 * 4);
    EXPECT_LE(numDrawn(), (mustClipExactly() ? 40 * 10 : 41 * 11) + 10 * 4);
    EXPECT_EQ(at(20, 20), RED);
    EXPECT_EQ(at(59, 29), RED);
    EXPECT_EQ(at(100, 81), GREEN);
}

TEST_F(WebGpuCanvasTest, DrawsManyFramesOfDifferentSizes)
{
    finish();
    EXPECT_EQ(numDrawn(), 0);
    for (int count : {10, 5000, 1}) {
        canvas->beginFrame(100, 60);
        for (int i = 0; i < count; i++) {
            canvas->rect({i % 100, i / 100}, 1, 1, TRANSPARENT, WHITE);
        }
        finish();
        EXPECT_EQ(numDrawn(), count);
    }
}

TEST_F(WebGpuCanvasTest, UpdatesPartOfATexture)
{
    const Color colors[] = {RED, GREEN, BLUE, WHITE};
    auto texture = backend->createTexture(4, 2, TextureFormat::RGBA, TextureFilter::Sharp);
    backend->updateTexture(texture, {0, 0, 4, 1}, colors, 16);
    // From a picture 2 pixels wide, copy its left column over the right column
    backend->updateTexture(texture, {3, 0, 1, 2}, colors, 8);

    CanvasFrame frame;
    frame.width = 100;
    frame.height = 60;
    // Two triangles that cover the top left 4 x 2 pixels
    frame.vertices = {{0, 0, 0, 0, WHITE}, {4, 0, 1, 0, WHITE}, {4, 2, 1, 1, WHITE},
                      {0, 0, 0, 0, WHITE}, {4, 2, 1, 1, WHITE}, {0, 2, 0, 1, WHITE}};
    frame.draws = {{texture, {0, 0, 100, 60}, 0, 6}};
    OffscreenImage image(context, 100, 60);
    backend->setTarget(image.view(), 100, 60);
    backend->draw(frame);
    pixels = image.read();

    EXPECT_EQ(at(0, 0), RED);
    EXPECT_EQ(at(1, 0), GREEN);
    EXPECT_EQ(at(2, 0), BLUE);
    EXPECT_EQ(at(3, 0), RED);
    EXPECT_EQ(at(3, 1), BLUE);
    backend->destroyTexture(texture);
}

TEST_F(WebGpuCanvasTest, DrawsImagesSharpOrSmooth)
{
    // The same 2 x 1 image, half red and half blue, as made by an app and as loaded from a file
    CanvasImageLoader loader(*backend);
    Image sharp(loader, 2, 1, RED, true);
    sharp.setPixel(1, 0, BLUE);
    sharp.updatePixels();
    fs::path file = assets / "image.png";
    sharp.save(file.string());
    Image smooth(loader, file.string());

    canvas->image({0, 0}, 20, 10, sharp);
    canvas->image({0, 20}, 20, 10, smooth);
    canvas->image({40, 0}, 20, 10, sharp, 0.5);
    finish();
    EXPECT_EQ(at(0, 0), RED);
    EXPECT_EQ(at(9, 9), RED);
    EXPECT_EQ(at(10, 0), BLUE);
    EXPECT_EQ(at(19, 9), BLUE);
    EXPECT_EQ(at(20, 0), BLACK);
    EXPECT_EQ(at(0, 25), RED);
    EXPECT_EQ(at(19, 25), BLUE);
    EXPECT_NEAR(at(9, 25).r, 140, 15);
    EXPECT_NEAR(at(9, 25).b, 115, 15);
    EXPECT_NEAR(at(40, 5).r, 128, 1);
}

TEST_F(WebGpuCanvasTest, RefusesHugeImages)
{
    CanvasImageLoader loader(*backend);
    EXPECT_THROW(Image(loader, 1000000, 1, RED), std::runtime_error);
}

// In 3D, the camera is 10 in front of 0, 0, 0, where it sees 30 up and down and 50 left and
// right. So near z = 0, each pixel is 1 unit.
class WebGpuCanvas3dTest : public WebGpuCanvasTest
{
protected:
    mat4x4 model;

    void SetUp() override
    {
        WebGpuCanvasTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        mat4x4_identity(model);
        CameraParams camera;
        camera.camera = {0, 0, 10};
        camera.fov = 2 * std::atan(3.0);
        camera.near = 1;
        camera.far = 100;
        canvas->setCameraParams(camera);
        canvas->setLightParams({0, 0, 1000}, WHITE);
    }

    // Faces the camera
    static TriangularMesh<Vertex3dUV> square(double left, double bottom, double size, double z, Color color)
    {
        TriangularMesh<Vertex3dUV> mesh;
        Vec3d normal{0, 0, 1};
        auto add = [&](double x, double y, float u, float v) {
            mesh.vertices.push_back(Vertex3dUV{Vec3d{x, y, z}, normal, color, Vec2f{u, v}});
        };
        add(left, bottom, 0, 2);
        add(left + size, bottom, 2, 2);
        add(left + size, bottom + size, 2, 0);
        add(left, bottom + size, 0, 0);
        mesh.indices = {0, 1, 2, 0, 2, 3};
        return mesh;
    }

    void drawSquare(double left, double bottom, double size, double z, Color color)
    {
        auto mesh = square(left, bottom, size, z, color);
        auto writer = canvas->getTriangleWriter(2);
        for (auto index : mesh.indices) {
            writer->push(mesh.vertices[index]);
        }
        writer->finish();
    }
};

TEST_F(WebGpuCanvas3dTest, DrawsMeshInTheRightPlace)
{
    CanvasMeshLoader loader{*backend};
    StaticMesh mesh{loader, square(0, 0, 10, 0, RED)};
    mat4x4_translate(model, 20, 10, 0);
    canvas->drawMesh(mesh, model); // 20 to 30 right of the middle, and 10 to 20 above it
    finish();
    EXPECT_EQ(numDrawn(), 100);
    EXPECT_GT(at(70, 10).r, 150);
    EXPECT_GT(at(79, 19).r, 150);
    EXPECT_EQ(at(70, 10).g, 0);
}

TEST_F(WebGpuCanvas3dTest, NearerShapeHidesFartherOneInAnyOrder)
{
    drawSquare(-10, -10, 20, 1, RED);
    drawSquare(-20, -20, 40, 0, GREEN);
    finish();
    EXPECT_GT(at(50, 30).r, 100);
    EXPECT_EQ(at(50, 30).g, 0);
    EXPECT_GT(at(35, 30).g, 100);
}

TEST_F(WebGpuCanvas3dTest, ShapesIn2dGoOnTopOfEarlierAndUnderLater3d)
{
    canvas->rect({30, 10}, 40, 40, TRANSPARENT, BLUE);
    drawSquare(-10, -10, 20, 0, RED); // 40 to 60 right, 20 to 40 down
    canvas->rect({40, 20}, 10, 20, TRANSPARENT, GREEN);
    finish();
    EXPECT_EQ(at(32, 30), BLUE);
    EXPECT_EQ(at(45, 30), GREEN);
    EXPECT_GT(at(55, 30).r, 100);
    EXPECT_EQ(at(55, 30).b, 0);
}

TEST_F(WebGpuCanvas3dTest, DrawsOnlyTheFrontOfATriangle)
{
    canvas->polygon3d({{0, 0, 0}, {0, 20, 0}, {20, 0, 0}}, TRANSPARENT, WHITE);
    finish();
    EXPECT_EQ(numDrawn(), 0);
}

TEST_F(WebGpuCanvas3dTest, TextureRepeatsAndIsUprightAndTinted)
{
    CanvasImageLoader images{*backend};
    CanvasMeshLoader loader{*backend};
    Image image(images, 8, 8, BLACK, true);
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            image.setPixel(x, y, y < 4 ? WHITE : x < 4 ? BLUE : BLACK);
        }
    }
    image.updatePixels();
    // 40 pixels for 2 images across and 2 down
    StaticMesh mesh{loader, square(-20, -20, 40, 0, Color(255, 0, 255)), image};
    canvas->drawMesh(mesh, model);
    finish();
    for (int right : {0, 20}) {
        for (int down : {0, 20}) {
            Color top = at(35 + right, 15 + down);
            EXPECT_GT(top.r, 100);
            EXPECT_EQ(top.g, 0);
            Color bottomLeft = at(35 + right, 25 + down);
            EXPECT_EQ(bottomLeft.r, 0);
            EXPECT_GT(bottomLeft.b, 100);
            EXPECT_EQ(at(45 + right, 25 + down), BLACK);
        }
    }
}

TEST_F(WebGpuCanvas3dTest, LightDependsOnAngleAndHasAColor)
{
    // Light from far to the right hits only surfaces that lean to the right. This
    // one leans half way, so it reflects the light straight ahead, just past the camera.
    canvas->setLightParams({100000, 0, 0}, Color(255, 0, 255));
    drawSquare(-20, 0, 10, 0, WHITE);
    canvas->polygon3d({{0, 0, 0}, {10, 0, -10}, {10, 10, -10}, {0, 10, 0}}, TRANSPARENT, WHITE);
    finish();
    EXPECT_NEAR(at(35, 25).r, 25, 1); // 0.1
    EXPECT_EQ(at(35, 25).g, 0);
    // The middle of this pixel is at 3.33, 2, -3.33
    double cosToCamera = 13.33 / std::hypot(3.33, 2, 13.33);
    EXPECT_NEAR(at(52, 28).r, 255 * (0.1 + 0.7 * std::sqrt(0.5) + std::pow(cosToCamera, 32)), 2);
}

TEST_F(WebGpuCanvas3dTest, LookChangesAMeshButNotLaterShapes)
{
    CanvasMeshLoader loader{*backend};
    canvas->setLightParams({0, 0, 100000}, GREEN);
    StaticMesh mesh{loader, square(-20, 0, 10, 0, Color(255, 100, 100))};
    canvas->drawMesh(mesh, model, {Color(255, 255, 0), true});
    mat4x4_translate(model, 20, 0, 0);
    canvas->drawMesh(mesh, model, {Color(255, 255, 0)});
    drawSquare(0, -20, 10, 0, Color(100, 100, 100));
    finish();
    EXPECT_EQ(at(35, 25), Color(255, 100, 0)); // glowing, so the green light doesn't matter
    EXPECT_EQ(at(55, 25).r, 0);
    EXPECT_GT(at(55, 25).g, 70);
    EXPECT_EQ(at(55, 25).b, 0);
    EXPECT_EQ(at(55, 45).r, 0);
    EXPECT_GT(at(55, 45).g, 70);
}

TEST_F(WebGpuCanvas3dTest, MeshBendsWithItsBones)
{
    // The bottom of the square belongs to one bone, and the top half to that and half to another
    TriangularMesh<SkinnedVertex> bent;
    auto flat = square(0, 0, 10, 0, WHITE);
    for (const auto& corner : flat.vertices) {
        bool isTop = corner.pos.y > 5;
        bent.vertices.push_back({corner, {0, 1, 0, 0}, {isTop ? 0.5f : 1.0f, isTop ? 0.5f : 0.0f, 0, 0}});
    }
    bent.indices = flat.indices;

    CanvasMeshLoader loader{*backend};
    CanvasImageLoader images{*backend};
    StaticMesh mesh{loader, bent, Image{images, 1, 1, RED}};
    StaticMesh plain{loader, flat};

    const BoneMatrix still{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    BoneMatrix       up = still;
    up[13] = 20;
    BoneMatrix right = still;
    right[12] = -40;

    canvas->drawMesh(plain, model);
    const BoneMatrix stretched[] = {still, up};
    canvas->drawMesh(mesh, model, {.bones = stretched}); // 10 wide and 20 high, over the plain one
    const BoneMatrix moved[] = {right, right};
    canvas->drawMesh(mesh, model, {.bones = moved});
    finish();
    EXPECT_EQ(numDrawn(), 200 + 100);
    EXPECT_GT(at(55, 11).r, 70);
    EXPECT_GT(at(15, 25).r, 70);
    EXPECT_EQ(at(15, 25).g, 0);
    EXPECT_EQ(at(55, 9), BLACK);
}

TEST_F(WebGpuCanvas3dTest, LightFromBehindASurfaceDoesntShineOnIt)
{
    // Both are almost level with the square. The camera is a bit in front of it on the right,
    // and the light is a bit behind it on the left.
    canvas->setCameraParams({10, 0, 1}, {0, 0, 0}, {0, 1, 0}, 0.1, 1000);
    canvas->setLightParams({-10, 0, -1}, WHITE);
    drawSquare(-20, -20, 40, 0, WHITE);
    finish();
    EXPECT_NEAR(at(50, 30).r, 25, 1); // 0.1
}

TEST_F(WebGpuCanvas3dTest, StretchedAndMirroredMeshesAreLitRight)
{
    CanvasMeshLoader loader{*backend};
    canvas->setLightParams({0, 0, 100000}, WHITE);
    StaticMesh mesh{loader, square(-10, -10, 20, 0, Color(100, 100, 100))};
    canvas->drawMesh(mesh, model);
    finish();
    Color plain = at(50, 30);
    EXPECT_GT(plain.r, 70);

    // Turned half way around by mirroring x and y, and 1000 times flatter
    canvas->beginFrame(100, 60);
    mat4x4_identity(model);
    model[0][0] = -1;
    model[1][1] = -1;
    model[2][2] = 0.001f;
    canvas->drawMesh(mesh, model);
    finish();
    EXPECT_NEAR(at(50, 30).r, plain.r, 1);

    // The front of a mirrored mesh is its back, which still has the light on its normal's side
    auto back = square(-10, -10, 20, 0, Color(100, 100, 100));
    back.indices = {0, 2, 1, 0, 3, 2};
    StaticMesh backMesh{loader, back};
    canvas->beginFrame(100, 60);
    mat4x4_identity(model);
    model[0][0] = -1;
    canvas->drawMesh(backMesh, model);
    finish();
    EXPECT_NEAR(at(50, 30).r, plain.r, 1);
}

TEST_F(WebGpuCanvas3dTest, LinesShowOnTheirSurfaceInPlainColor)
{
    drawSquare(-20, -20, 40, 0, RED);
    canvas->line3d({-30, 0.5, 0}, {30, 0.5, 0}, GREEN);
    canvas->line3d({-30, 5.5, -1}, {30, 5.5, -1}, GREEN); // behind the square
    finish();
    EXPECT_EQ(at(50, 29), GREEN);
    EXPECT_EQ(at(25, 29), GREEN);
    EXPECT_EQ(at(50, 24).g, 0);
    EXPECT_EQ(at(50, 25).g, 0);
}

TEST_F(WebGpuCanvas3dTest, ClipsToTheViewport)
{
    canvas->setViewport(50, 0, 50, 30);
    drawSquare(-100, -100, 200, 0, WHITE);
    canvas->resetViewport();
    finish(2);
    EXPECT_EQ(at(mustClipExactly() ? 99 : 98, 30), BLACK);
    EXPECT_GT(at(100, 30).r, 0);
    EXPECT_GT(at(199, 59).r, 0);
    EXPECT_EQ(at(150, 60), BLACK);
}

TEST_F(WebGpuCanvas3dTest, WorksWithMoreShapesAndAnotherSizeInALaterFrame)
{
    drawSquare(-10, -10, 20, 0, RED);
    finish();
    canvas->beginFrame(100, 60);
    for (int i = 0; i < 500; i++) {
        mat4x4_translate(model, static_cast<float>(i % 20), 0, 0);
        canvas->setModelMatrix(model);
        drawSquare(0, 0, 1, 0, WHITE);
    }
    finish(2);
    EXPECT_EQ(numDrawn(), 20 * 2 * 2);
    canvas->beginFrame(100, 60);
    canvas->rect({0, 0}, 10, 10, TRANSPARENT, RED);
    finish(2);
    EXPECT_EQ(numDrawn(), 400);
}
