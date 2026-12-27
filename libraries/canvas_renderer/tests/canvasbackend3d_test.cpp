#include <cmath>
#include <gtest/gtest.h>
#include <random>
#include <vector>

#include "canvasbackendtest.h"
#include "canvasimageloader.h"
#include "canvasmeshloader.h"

using namespace mssm;

// In 3D, the camera is 10 in front of 0, 0, 0, where it sees 30 up and down and 50 left and
// right. So near z = 0, each pixel is 1 unit.
class CanvasBackend3dTest : public CanvasBackendTest
{
protected:
    mat4x4 model;

    void SetUp() override
    {
        CanvasBackendTest::SetUp();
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

TEST_F(CanvasBackend3dTest, DrawsMeshInTheRightPlace)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(0, 0, 10, 0, RED)};
    mat4x4_translate(model, 20, 10, 0);
    canvas->drawMesh(mesh, model); // 20 to 30 right of the middle, and 10 to 20 above it
    finish();
    EXPECT_EQ(numDrawn(), 100);
    EXPECT_GT(at(70, 10).r, 150);
    EXPECT_GT(at(79, 19).r, 150);
    EXPECT_EQ(at(70, 10).g, 0);
}

TEST_F(CanvasBackend3dTest, NearerShapeHidesFartherOneInAnyOrder)
{
    drawSquare(-10, -10, 20, 1, RED);
    drawSquare(-20, -20, 40, 0, GREEN);
    finish();
    EXPECT_GT(at(50, 30).r, 100);
    EXPECT_EQ(at(50, 30).g, 0);
    EXPECT_GT(at(35, 30).g, 100);
}

TEST_F(CanvasBackend3dTest, ShapesIn2dGoOnTopOfEarlierAndUnderLater3d)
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

TEST_F(CanvasBackend3dTest, DrawsOnlyTheFrontOfATriangle)
{
    canvas->polygon3d({{0, 0, 0}, {0, 20, 0}, {20, 0, 0}}, TRANSPARENT, WHITE);
    finish();
    EXPECT_EQ(numDrawn(), 0);
}

TEST_F(CanvasBackend3dTest, TextureRepeatsAndIsUprightAndTinted)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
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

// A checkerboard in which every pixel is a square, too small to see on the screen
static void fillCheckerboard(Image& image, Color a, Color b)
{
    for (int y = 0; y < image.height(); y++) {
        for (int x = 0; x < image.width(); x++) {
            image.setPixel(x, y, (x + y) % 2 == 0 ? a : b);
        }
    }
    image.updatePixels();
}

TEST_F(CanvasBackend3dTest, TextureInTheDistanceIsTheAverageOfItsPixels)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    // The second isn't a power of 2, and much wider than it's high
    Image square(images, 256, 256, BLACK, true);
    Image wide(images, 300, 20, BLACK, true);
    fillCheckerboard(square, WHITE, BLACK);
    fillCheckerboard(wide, RED, BLUE);
    StaticMesh squareMesh{loader, CanvasBackend3dTest::square(-30, -10, 20, 0, WHITE), square};
    StaticMesh wideMesh{loader, CanvasBackend3dTest::square(10, -10, 20, 0, WHITE), wide};
    canvas->drawMesh(squareMesh, model, {.glows = true});
    canvas->drawMesh(wideMesh, model, {.glows = true});
    finish();
    for (int y = 21; y < 39; y++) {
        for (int x = 21; x < 39; x++) {
            ASSERT_NEAR(at(x, y).r, 127, 3) << x << ", " << y;
            ASSERT_NEAR(at(x + 40, y).r, 127, 12) << x << ", " << y;
            ASSERT_NEAR(at(x + 40, y).b, 127, 12) << x << ", " << y;
        }
    }
}

TEST_F(CanvasBackend3dTest, TextureInTheDistanceChangesWithItsImage)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    Image image(images, 256, 256, RED, true);
    StaticMesh mesh{loader, square(-10, -10, 20, 0, WHITE), image};
    canvas->drawMesh(mesh, model, {.glows = true});
    finish();
    EXPECT_EQ(at(50, 30), RED);

    for (Color color : {GREEN, BLUE}) {
        canvas->beginFrame(100, 60);
        fillCheckerboard(image, color, color);
        canvas->drawMesh(mesh, model, {.glows = true});
        canvas->image({0, 0}, 20, 20, image);
        finish();
        EXPECT_EQ(at(50, 30), color);
        EXPECT_EQ(at(10, 10), color);
    }
}

// With only the smaller copies, the stripes would run into each other
TEST_F(CanvasBackend3dTest, TextureOnAFloorIsSharpAcrossFromALowAngle)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    Image stripes(images, 64, 64, BLACK, true);
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            stripes.setPixel(x, y, x % 32 < 16 ? WHITE : BLACK);
        }
    }
    stripes.updatePixels();
    // The far end is only a few pixels high, but each stripe is wide
    TriangularMesh<Vertex3dUV> floor = square(-20, -20, 40, 0, WHITE);
    StaticMesh mesh{loader, floor, stripes};
    mat4x4_rotate_X(model, model, static_cast<float>(-1.45));
    canvas->drawMesh(mesh, model, {.glows = true});
    finish();
    int numGray = 0;
    for (int x = 40; x < 60; x++) {
        int brightness = at(x, 31).r;
        numGray += brightness > 20 && brightness < 235;
    }
    EXPECT_LE(numGray, 4); // only at the edges of the stripes
}

TEST_F(CanvasBackend3dTest, LightDependsOnAngleAndHasAColor)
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

TEST_F(CanvasBackend3dTest, LookChangesAMeshButNotLaterShapes)
{
    CanvasMeshLoader loader{backend()};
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

TEST_F(CanvasBackend3dTest, MeshBendsWithItsBones)
{
    // The bottom of the square belongs to one bone, and the top half to that and half to another
    TriangularMesh<SkinnedVertex> bent;
    auto flat = square(0, 0, 10, 0, WHITE);
    for (const auto& corner : flat.vertices) {
        bool isTop = corner.pos.y > 5;
        bent.vertices.push_back({corner, {0, 1, 0, 0}, {isTop ? 0.5f : 1.0f, isTop ? 0.5f : 0.0f, 0, 0}});
    }
    bent.indices = flat.indices;

    CanvasMeshLoader loader{backend()};
    CanvasImageLoader images{backend()};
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

TEST_F(CanvasBackend3dTest, LightFromBehindASurfaceDoesntShineOnIt)
{
    // Both are almost level with the square. The camera is a bit in front of it on the right,
    // and the light is a bit behind it on the left.
    canvas->setCameraParams({10, 0, 1}, {0, 0, 0}, {0, 1, 0}, 0.1, 1000);
    canvas->setLightParams({-10, 0, -1}, WHITE);
    drawSquare(-20, -20, 40, 0, WHITE);
    finish();
    EXPECT_NEAR(at(50, 30).r, 25, 1); // 0.1
}

TEST_F(CanvasBackend3dTest, StretchedAndMirroredMeshesAreLitRight)
{
    CanvasMeshLoader loader{backend()};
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

TEST_F(CanvasBackend3dTest, LinesShowOnTheirSurfaceInPlainColor)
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

TEST_F(CanvasBackend3dTest, ClipsToTheViewport)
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

TEST_F(CanvasBackend3dTest, WorksWithMoreShapesAndAnotherSizeInALaterFrame)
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

TEST_F(CanvasBackend3dTest, CameraAndViewportChangeWhatIsDrawnAfterThem)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(0, 0, 10, 0, RED)};
    canvas->drawMesh(mesh, model); // 50 to 60 right, 20 to 30 down
    canvas->setCameraParams({30, 0, 10}, {30, 0, 0}, {0, 1, 0}, 1, 100);
    canvas->drawMesh(mesh, model); // 20 to 30 right
    canvas->setViewport(50, 0, 50, 60);
    canvas->drawMesh(mesh, model); // 60 to 65 right
    finish();
    EXPECT_GT(at(55, 25).r, 100);
    EXPECT_GT(at(25, 25).r, 100);
    EXPECT_GT(at(62, 25).r, 100);
    EXPECT_EQ(numDrawn(), 100 + 100 + 50);
}

TEST_F(CanvasBackend3dTest, MixesMeshesTexturesAndOtherShapes)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    Image green{images, 1, 1, GREEN};
    StaticMesh plain{loader, square(0, 0, 10, 0, WHITE)};
    StaticMesh textured{loader, square(0, 0, 10, 0, WHITE), green};

    // From left to right, each one after a different kind of shape
    auto drawAt = [&](const StaticMesh& mesh, float x) {
        mat4x4_translate(model, x, 0, 0);
        canvas->drawMesh(mesh, model);
    };
    drawAt(textured, -50);
    canvas->rect({10, 20}, 10, 10, TRANSPARENT, BLUE);
    drawAt(textured, -30);
    drawSquare(-20, 0, 10, 0, RED);
    drawAt(textured, -10);
    drawAt(plain, 0);
    drawAt(plain, 10);
    canvas->rect({70, 20}, 10, 10, TRANSPARENT, BLUE);
    drawAt(plain, 30);
    finish();

    auto isOnly = [&](int x, bool r, bool g, bool b) {
        Color c = at(x, 25);
        return (c.r > 0) == r && (c.g > 0) == g && (c.b > 0) == b;
    };
    for (int x : {5, 25, 45}) {
        EXPECT_TRUE(isOnly(x, false, true, false)) << x;
    }
    EXPECT_TRUE(isOnly(35, true, false, false));
    for (int x : {55, 65, 85}) {
        EXPECT_TRUE(isOnly(x, true, true, true)) << x;
    }
    EXPECT_TRUE(isOnly(15, false, false, true));
    EXPECT_TRUE(isOnly(75, false, false, true));
    EXPECT_EQ(numDrawn(), 900);
}

TEST_F(CanvasBackend3dTest, CopiesInOneDrawLookLikeSeparateOnes)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    Image green{images, 1, 1, GREEN};
    std::vector<StaticMesh> meshes;
    meshes.emplace_back(loader, square(0, 0, 15, 0, WHITE));
    meshes.emplace_back(loader, square(0, 0, 10, 0, WHITE), green);
    meshes.emplace_back(loader, square(0, 0, 12, 0, Color(0, 0, 255, 128)));

    // Many overlap. The same numbers come out each time.
    auto drawAll = [&](bool isSeparate) {
        std::mt19937 random{5};
        for (int i = 0; i < 300; i++) {
            auto next = [&](int limit) { return static_cast<int>(random() % limit); };
            const StaticMesh& mesh = meshes[next(10) == 0 ? 2 : next(2)];
            mat4x4_translate(model, static_cast<float>(next(100) - 55), static_cast<float>(next(60) - 35), -0.01f * static_cast<float>(next(1000)));
            Color tint(100 + next(150), 100 + next(150), 100 + next(150), next(10) == 0 ? 100 : 255);
            canvas->drawMesh(mesh, model, {tint, next(3) == 0});
            if (isSeparate) {
                canvas->resetClip(); // so the next one can't join
            }
        }
        finish();
        std::vector<Color> pixels;
        for (int y = 0; y < 60; y++) {
            for (int x = 0; x < 100; x++) {
                pixels.push_back(at(x, y));
            }
        }
        return pixels;
    };
    auto separate = drawAll(true);
    canvas->beginFrame(100, 60);
    auto together = drawAll(false);
    int numDifferent = 0;
    for (size_t i = 0; i < separate.size(); i++) {
        numDifferent += !(separate[i] == together[i]);
    }
    EXPECT_EQ(numDifferent, 0);
    EXPECT_GT(numDrawn(), 4000);
}

TEST_F(CanvasBackend3dTest, EllipsesGoOnTopOfEarlierAndUnderLater3d)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(0, 0, 10, 0, RED)};
    canvas->drawMesh(mesh, model); // 50 to 60 right, 20 to 30 down
    canvas->ellipse({55, 25}, 40, 40, TRANSPARENT, BLUE);
    mat4x4_translate(model, 10, 0, 0);
    canvas->drawMesh(mesh, model); // 60 to 70 right
    canvas->ellipse({65, 25}, 4, 4, TRANSPARENT, GREEN);
    canvas->rect({0, 0}, 5, 5, TRANSPARENT, WHITE);
    finish();
    EXPECT_EQ(at(55, 25), BLUE);
    EXPECT_GT(at(61, 21).r, 100);
    EXPECT_EQ(at(61, 21).b, 0);
    EXPECT_EQ(at(65, 25), GREEN);
    EXPECT_EQ(at(2, 2), WHITE);
}
