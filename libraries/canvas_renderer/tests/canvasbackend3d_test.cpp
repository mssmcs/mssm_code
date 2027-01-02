#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "canvasbackendtest.h"
#include "softwarebackend.h"
#include "testshapes.h"
#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "stb_image_write.h"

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
        setCamera();
        canvas->setLightParams({0, 0, 1000}, WHITE);
    }

    void setCamera()
    {
        CameraParams camera;
        camera.camera = {0, 0, 10};
        camera.fov = 2 * std::atan(3.0);
        camera.near = 1;
        camera.far = 100;
        canvas->setCameraParams(camera);
    }

    // Faces the camera
    static TriangularMesh<Vertex3dUV> square(double left, double bottom, double size, double z, Color color, float numPictures = 2)
    {
        TriangularMesh<Vertex3dUV> mesh;
        Vec3d normal{0, 0, 1};
        auto add = [&](double x, double y, float u, float v) {
            mesh.vertices.push_back(Vertex3dUV{Vec3d{x, y, z}, normal, color, Vec2f{u, v}});
        };
        add(left, bottom, 0, numPictures);
        add(left + size, bottom, numPictures, numPictures);
        add(left + size, bottom + size, numPictures, 0);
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

TEST_F(CanvasBackend3dTest, MeshesAndTheirShadowsMoveToTheNextShape)
{
    // A canvas without a GPU makes the frame. Only the square has a next shape, 12 to the right.
    SoftwareBackend  software;
    CanvasMeshLoader loader{software};
    const auto       wall = square(-50, -50, 100, 0, WHITE);
    const auto       small = square(-5, -5, 10, 4, RED);
    StaticMesh       wallMesh{loader, wall};
    StaticMesh       smallMesh{loader, small};
    canvas = std::make_unique<CanvasRenderer>(software);
    canvas->beginFrame(100, 60);
    setCamera();
    canvas->setLightParams({-40, 0, 20}, WHITE);
    canvas->setShadowDistance(60);
    canvas->drawMesh(wallMesh, model);
    canvas->drawMesh(smallMesh, model);
    canvas->endFrame();
    CanvasFrame frame = software.frame;
    ASSERT_EQ(frame.draws3d.size(), 2u);
    ASSERT_FALSE(frame.shadows.casters.empty());

    const MeshId wallId = backend().createMesh(wall.vertices, wall.indices);
    const MeshId smallId = backend().createMesh(small.vertices, small.indices);
    auto         next = small.vertices;
    for (auto& vertex : next) {
        vertex.pos.x += 12;
    }
    backend().setNextShape(smallId, next);
    const MeshId firstOfSoftware = frame.draws3d[0].mesh;
    for (auto& drawn : frame.draws3d) {
        drawn.mesh = drawn.mesh == firstOfSoftware ? wallId : smallId;
    }
    for (auto& caster : frame.shadows.casters) {
        caster.mesh = caster.mesh == firstOfSoftware ? wallId : smallId;
    }
    for (float part : {0.0f, 0.5f, 1.0f}) {
        for (auto& instance : frame.instances) {
            instance.toNextShape = part;
        }
        pixels = screen->draw(100, 60, [&] { backend().draw(frame); });
        int left = 100, shadowEnd = 0;
        for (int x = 0; x < 100; x++) {
            if (at(x, 30).r > 2 * at(x, 30).g + 20) {
                left = std::min(left, x);
            }
            else if (at(x, 30).r < 40) {
                shadowEnd = x + 1;
            }
        }
        EXPECT_NEAR(left, 41.7 + 20 * part, 1) << part;
        EXPECT_NEAR(shadowEnd, 66.2 + 15 * part, 3) << part;
        EXPECT_GT(at(1, 30).r, 40); // the wall stays
        EXPECT_GT(at(98, 30).r, 40);
    }
    backend().destroyMesh(wallId);
    backend().destroyMesh(smallId);
    canvas.reset(); // before its back end
}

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

TEST_F(CanvasBackend3dTest, AddedLightsFadeAndAddUp)
{
    // The main light only makes it a little red. The square and the light are to the side, so the
    // camera doesn't see the light's shine.
    canvas->setLightParams({0, 0, -100}, Color(100, 0, 0));
    drawSquare(-40, -10, 20, 0, WHITE);
    canvas->line3d({-45, 4.95, 1}, {-15, 4.95, 1}, Color(0, 50, 0));
    canvas->addLight({-29.5, -0.5, 5}, Color(0, 255, 0), 10); // these also shine on what is already there
    canvas->addLight({-29.5, -0.5, 5}, Color(0, 0, 255), 6);
    canvas->addLight({-29.5, -0.5, 5}, Color(0, 0, 51), 10);
    canvas->addLight({-29.5, -0.5, -1}, WHITE, 10); // behind the square
    finish();

    // The one at 6 away has faded much more
    auto brightness = [](double side, double distance) {
        double length = std::hypot(side, 5);
        double fade = std::max(0.0, 1 - length * length / (distance * distance));
        Vec3d  toLight = Vec3d{side, 0, 5}.unit();
        Vec3d  toCamera = Vec3d{29.5 + side, 0.5, 10}.unit();
        Vec3d  reflected{-toLight.x, 0, toLight.z};
        double shine = std::pow(std::max(0.0, toCamera.x * reflected.x + toCamera.z * reflected.z), 32);
        return 255 * fade * fade * (0.7 * toLight.z + shine);
    };
    for (int side : {0, 2, 4, 6}) {
        Color color = at(20 + side, 30);
        EXPECT_NEAR(color.r, 10, 1);
        EXPECT_NEAR(color.g, brightness(-side, 10), 2) << side;
        EXPECT_NEAR(color.b, brightness(-side, 6) + 0.2 * brightness(-side, 10), 2) << side;
    }
    EXPECT_GT(at(20, 30).g, 90);
    EXPECT_EQ(at(29, 30).g, 0); // too far away
    EXPECT_EQ(at(20, 24), Color(0, 50, 0)); // light doesn't change lines
}

TEST_F(CanvasBackend3dTest, ExposureKeepsTheColorOfStrongLight)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-50, -30, 100, 0, Color(200, 120, 60))};
    // The color of the middle with this many lamps, that each add 0.7 times the mesh's color
    auto draw = [&](int numLamps, double exposure) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 0, 1000}, BLACK);
        canvas->setExposure(exposure);
        for (int i = 0; i < numLamps; i++) {
            canvas->addLight({0.5, -0.5, 100}, WHITE, 1e6);
        }
        canvas->drawMesh(mesh, model, {.roughness = 1});
        finish();
        return at(50, 30);
    };

    // Without it, strong light turns orange into yellow and then white
    Color cutOff = draw(6, 0);
    EXPECT_EQ(cutOff.r, 255);
    EXPECT_EQ(cutOff.g, 255);

    // What isn't very bright stays the same
    Color one = draw(1, 0);
    EXPECT_GT(one.r, 130);
    EXPECT_EQ(draw(1, 1), one);

    // Twice as much is the same as twice the light, and less is the same as less
    EXPECT_EQ(draw(1, 2), draw(2, 1));
    EXPECT_EQ(draw(4, 0.5), draw(2, 1));
    EXPECT_EQ(draw(4, 0.25), one);

    // More light is always brighter, and slowly turns white
    Color last = one;
    for (int numLamps : {2, 3, 5, 9, 20}) {
        Color color = draw(numLamps, 1);
        EXPECT_GT(color.r, last.r) << numLamps;
        EXPECT_GT(color.g, last.g) << numLamps;
        EXPECT_GT(color.b, last.b) << numLamps;
        EXPECT_LT(color.r, 255) << numLamps;
        EXPECT_GT(color.r, color.g + 10) << numLamps;
        EXPECT_GT(color.g, color.b + 10) << numLamps;
        last = color;
    }
    Color blinding = draw(20, 1000);
    EXPECT_GE(blinding.r, 254);
    EXPECT_GE(blinding.b, 250);
}

TEST_F(CanvasBackend3dTest, ExposureOnlyChangesWhatIsLit)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-50, 10, 20, 0, WHITE)};
    auto draw = [&](double exposure) {
        canvas->beginFrame(100, 60);
        canvas->setExposure(exposure);
        canvas->drawMesh(mesh, model, {.glows = true});               // 0 to 20 across, 0 to 20 down
        canvas->line3d({-20, 20.5, 0}, {0, 20.5, 0}, WHITE);          // 30 to 50 across, 9 down
        canvas->rect({60, 0}, 20, 20, TRANSPARENT, WHITE);
        drawSquare(-50, -30, 20, 0, WHITE);                           // 0 to 20 across, 40 to 60 down
        finish();
    };
    draw(0);
    Color lit = at(10, 50);
    Color line = at(40, 9);
    draw(0.5);
    EXPECT_EQ(at(10, 10), WHITE);
    EXPECT_EQ(at(40, 9), line);
    EXPECT_EQ(at(70, 10), WHITE);
    EXPECT_EQ(at(90, 50), BLACK); // the background
    EXPECT_NEAR(at(10, 50).r, lit.r / 2.0, 1);
}

TEST_F(CanvasBackend3dTest, SpotLightsShineInACone)
{
    canvas->setLightParams({0, 0, -100}, BLACK);
    drawSquare(-40, -20, 40, 0, WHITE);
    // 10 in front of the square. So its light is 5.5 wide to each side there.
    canvas->addSpotLight({-19.5, 0.5, 10}, {0, 0, -3}, std::atan(0.55), GREEN, 40);
    canvas->addSpotLight({-19.5, 0.5, 10}, {0, 0, 1}, 1, RED, 40); // the other way
    finish();
    EXPECT_GT(at(30, 29).g, 100);
    EXPECT_GT(at(34, 29).g, 100);
    EXPECT_GT(at(30, 32).g, 100);
    EXPECT_GT(at(35, 29).g, 0); // the edge is soft
    EXPECT_LT(at(35, 29).g, at(34, 29).g - 20);
    EXPECT_EQ(at(36, 29).g, 0);
    EXPECT_EQ(at(24, 29).g, 0);
    EXPECT_EQ(at(30, 23).g, 0);
    EXPECT_EQ(at(30, 29).r, 0);
}

TEST_F(CanvasBackend3dTest, AddedLightsShineOnMeshesButNotIfTheyGlow)
{
    CanvasMeshLoader loader{backend()};
    canvas->setLightParams({0, 0, -100}, BLACK);
    StaticMesh mesh{loader, square(-20, 0, 10, 0, Color(255, 100, 100))};
    canvas->drawMesh(mesh, model, {WHITE, true});
    mat4x4_translate(model, 20, 0, 0);
    canvas->drawMesh(mesh, model);
    canvas->addLight({-5, 5, 20}, GREEN, 1000);
    finish();
    EXPECT_EQ(at(35, 25), Color(255, 100, 100));
    EXPECT_EQ(at(55, 25).r, 0);
    EXPECT_GT(at(55, 25).g, 60);
}

TEST_F(CanvasBackend3dTest, NumberOfLightsCanChange)
{
    // The first frames fit into the memory that lights have at first, and the third one doesn't
    for (int numLights : {0, 3, 2000, 1, 0}) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 0, -100}, BLACK);
        drawSquare(-50, -30, 100, 0, WHITE);
        for (int i = 0; i < numLights; i++) {
            bool isLast = i == numLights - 1;
            canvas->addLight({isLast ? 30.5 : -30.5, 0.5, 2}, isLast ? GREEN : Color(1, 0, 0), 5);
        }
        finish();
        EXPECT_EQ(at(80, 29).g > 100, numLights > 0) << numLights;
        EXPECT_EQ(at(19, 29).r > 100, numLights > 1000) << numLights;
    }
}

// What a gray, white or metal point should look like, with the usual formulas (GGX). The point
// faces the camera's side, and has light from the main light and the surroundings.
double brightnessWithMaterial(double color, double roughness, double metal, Vec3d point, Vec3d camera, Vec3d light)
{
    auto   mix = [](double a, double b, double t) { return a + (b - a) * t; };
    Vec3d  toCamera = (camera - point).unit();
    Vec3d  toLight = (light - point).unit();
    Vec3d  halfway = (toCamera + toLight).unit();
    double shine = mix(0.04, color, metal);
    double a2 = std::pow(roughness, 4);
    double highlight = a2 / std::pow(halfway.z * halfway.z * (a2 - 1) + 1, 2);
    auto   hidden = [&](double cosine) { return (std::sqrt(1 + a2 * (1 / (cosine * cosine) - 1)) - 1) / 2; }; // by its own bumps
    double visible = 1 / (1 + hidden(toLight.z) + hidden(toCamera.z)) / (4 * toLight.z * toCamera.z);
    double cosine = toCamera.x * halfway.x + toCamera.y * halfway.y + toCamera.z * halfway.z;
    double fresnel = shine + (1 - shine) * std::pow(1 - cosine, 5);
    double scattered = color * (1 - metal);
    double direct = 0.7 * toLight.z * (scattered + highlight * visible * fresnel);

    double up = -toCamera.y; // a mirror that faces z turns x and y around
    double blur = mix(0.04, 1, roughness);
    double t = std::clamp((up + blur) / (2 * blur), 0.0, 1.0);
    double around = mix(0.15, mix(0.95, 0.5, std::max(up, 0.0)), t * t * (3 - 2 * t));
    double x = 1 - roughness;
    double edge = std::min(x * x, std::exp2(-9.28 * toCamera.z)) * x + 0.0425 - 0.0275 * roughness;
    double amount = shine * (1.04 - 0.572 * roughness - 1.04 * edge) + 0.022 * roughness - 0.04 + 1.04 * edge;
    return std::min(1.0, 0.1 * scattered + direct + around * amount);
}

TEST_F(CanvasBackend3dTest, MaterialsChangeHowTheLightIsReflected)
{
    // The light is where the camera is in a mirror near the middle of the picture
    const Vec3d light{8, 6, 10};
    canvas->setLightParams(light, WHITE);
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-50, -30, 100, 0, Color(204, 204, 204))};
    for (auto [roughness, metal] : {std::pair{0.0, 0.0}, {0.2, 0.0}, {0.5, 0.0}, {1.0, 0.0}, {0.2, 1.0}, {0.5, 1.0}, {1.0, 1.0}, {0.4, 0.5}}) {
        canvas->beginFrame(100, 60);
        canvas->drawMesh(mesh, model, {.roughness = roughness, .metal = metal});
        finish();
        for (auto [x, y] : {std::pair{4, 3}, {8, 5}, {-20, -10}, {-5, 12}, {30, -25}}) {
            double expected = 255 * brightnessWithMaterial(0.8, std::max(roughness, 0.08), metal, {x + 0.5, y + 0.5, 0}, {0, 0, 10}, light);
            // Where a smooth surface reflects the light, each part of a pixel is very different
            if (roughness > 0.1 || x != 4) {
                EXPECT_NEAR(at(50 + x, 29 - y).r, expected, 2) << roughness << " " << metal << " at " << x << " " << y;
            }
        }
    }
}

TEST_F(CanvasBackend3dTest, MaterialsReflectMoreFromALowAngle)
{
    const Vec3d light{-90, 0, 10};
    canvas->setLightParams(light, WHITE);
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-50, -30, 100, 0, Color(51, 51, 51))};
    canvas->drawMesh(mesh, model, {.roughness = 1});
    finish();
    EXPECT_NEAR(at(5, 29).r, 255 * brightnessWithMaterial(0.2, 1, 0, {-44.5, 0.5, 0}, {0, 0, 10}, light), 1);
}

TEST_F(CanvasBackend3dTest, ShineHasTheColorOfMetalButNotOfPlastic)
{
    canvas->setLightParams({0, 0, 10}, WHITE);
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-10, -10, 20, 0, RED)};
    canvas->drawMesh(mesh, model, {.roughness = 0.3});
    finish();
    EXPECT_GT(at(50, 30).g, 70);

    canvas->beginFrame(100, 60);
    canvas->drawMesh(mesh, model, {.roughness = 0.3, .metal = 1});
    finish();
    EXPECT_EQ(at(50, 30).r, 255);
    EXPECT_LT(at(50, 30).g, 10);

    // Without a material, it's as it always was
    canvas->beginFrame(100, 60);
    canvas->drawMesh(mesh, model);
    finish();
    EXPECT_EQ(at(50, 30), RED);
}

TEST_F(CanvasBackend3dTest, MaterialsWorkWithAddedLightsAndBones)
{
    canvas->setLightParams({0, 0, -100}, BLACK);
    TriangularMesh<SkinnedVertex> bent;
    auto flat = square(-10, -10, 20, 0, WHITE);
    for (const auto& corner : flat.vertices) {
        bent.vertices.push_back({corner, {0, 0, 0, 0}, {1, 0, 0, 0}});
    }
    bent.indices = flat.indices;
    CanvasMeshLoader loader{backend()};
    CanvasImageLoader images{backend()};
    StaticMesh mesh{loader, bent, Image{images, 1, 1, RED}};
    const BoneMatrix bones[] = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

    canvas->drawMesh(mesh, model, {.roughness = 0.4, .metal = 0, .bones = bones});
    canvas->addLight({0, 0, 10}, GREEN, 1000);
    finish();
    EXPECT_EQ(at(50, 30).r, 0);
    // Red paint only reflects green in its shine. The middle of the pixel is a bit to the side of the light.
    double a2 = std::pow(0.4, 4);
    double sideways = 0.5 / 100;
    EXPECT_NEAR(at(50, 30).g, 255 * 0.7 * 0.04 / 4 * a2 / std::pow(a2 + sideways, 2), 3);
    EXPECT_EQ(at(50, 30).b, 0);
    EXPECT_LT(at(56, 30).g, at(50, 30).g / 2);
}

// A picture with one color
static Image plain(ImageLoader& images, Color color)
{
    return Image{images, 4, 4, color};
}

TEST_F(CanvasBackend3dTest, BumpsLeanTheSurface)
{
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    // These lean 0.6 to the right and to the top of the picture
    StaticMesh right{loader, square(-10, -10, 20, 0, WHITE), plain(images, WHITE), {.bumps = plain(images, Color(204, 128, 230))}};
    StaticMesh up{loader, square(-10, -10, 20, 0, WHITE), plain(images, WHITE), {.bumps = plain(images, Color(128, 204, 230))}};
    auto swapped = square(-10, -10, 20, 0, WHITE);
    for (auto& vertex : swapped.vertices) {
        vertex.uv = {-vertex.uv.x, vertex.uv.y}; // the picture is mirrored
    }
    StaticMesh left{loader, swapped, plain(images, WHITE), {.bumps = plain(images, Color(204, 128, 230))}};
    mat4x4 turned; // a quarter to the left, so its right is up
    mat4x4_rotate_Z(turned, model, static_cast<float>(std::acos(0.0)));

    const Vec3d toRight{1, 0, 0};
    const Vec3d toLeft{-1, 0, 0};
    const Vec3d toTop{0, 1, 0};
    const Vec3d toBottom{0, -1, 0};
    auto brightnessOf = [&](const StaticMesh& mesh, const mat4x4& matrix, Vec3d toLight) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams(toLight * 100000, WHITE);
        canvas->drawMesh(mesh, matrix);
        finish();
        return static_cast<int>(at(50, 30).r);
    };
    // A surface that leans 0.6 toward the light reflects it mostly to the camera, but 0.28 back
    // from there. The middle of the pixel is at 0.5, -0.5, 0.
    auto lit = [](Vec3d toLight) {
        Vec3d  reflected = Vec3d{0, 0, 0.96} - toLight * 0.28;
        Vec3d  toCamera = Vec3d{-0.5, 0.5, 10}.unit();
        double shine = std::pow(reflected.x * toCamera.x + reflected.y * toCamera.y + reflected.z * toCamera.z, 32);
        return 255 * (0.1 + 0.7 * 0.6 + shine);
    };
    EXPECT_NEAR(brightnessOf(right, model, toRight), lit(toRight), 5);
    EXPECT_NEAR(brightnessOf(right, model, toLeft), 25, 1);
    EXPECT_NEAR(brightnessOf(right, model, toTop), 25, 2);
    EXPECT_NEAR(brightnessOf(up, model, toTop), lit(toTop), 5);
    EXPECT_NEAR(brightnessOf(up, model, toBottom), 25, 1);
    EXPECT_NEAR(brightnessOf(left, model, toLeft), lit(toLeft), 5);
    EXPECT_NEAR(brightnessOf(left, model, toRight), 25, 1);
    EXPECT_NEAR(brightnessOf(right, turned, toTop), lit(toTop), 5);
    EXPECT_NEAR(brightnessOf(right, turned, toRight), 25, 2);
}

TEST_F(CanvasBackend3dTest, PicturesOfRoughnessAndMetalAreLikeTheNumbers)
{
    canvas->setLightParams({5, 3, 10}, WHITE);
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    const Color brown(200, 120, 60);
    auto shape = square(-15, -15, 30, 0, brown);
    auto draw = [&](const SurfaceMaps& maps, const MeshLook& look) {
        StaticMesh mesh{loader, shape, plain(images, WHITE), maps};
        canvas->beginFrame(100, 60);
        canvas->drawMesh(mesh, model, look);
        finish();
        std::vector<Color> pixels;
        for (int y = 20; y < 40; y++) {
            for (int x = 40; x < 60; x++) {
                pixels.push_back(at(x, y));
            }
        }
        return pixels;
    };
    auto expectSame = [](const std::vector<Color>& a, const std::vector<Color>& b, const char* what) {
        for (size_t i = 0; i < a.size(); i++) {
            ASSERT_NEAR(a[i].r, b[i].r, 1) << what << i;
            ASSERT_NEAR(a[i].g, b[i].g, 1) << what << i;
            ASSERT_NEAR(a[i].b, b[i].b, 1) << what << i;
        }
    };
    const Color gray(102, 102, 102); // 0.4
    expectSame(draw({.roughness = plain(images, gray)}, {}), draw({}, {.roughness = 0.4}), "roughness ");
    expectSame(draw({.metal = plain(images, gray)}, {}), draw({}, {.roughness = 0.5, .metal = 0.4}), "metal ");
    expectSame(draw({.roughness = plain(images, gray)}, {.roughness = 0.5, .metal = 1}), draw({}, {.roughness = 0.2, .metal = 1}), "times ");
    // One picture for both, as in glTF files
    Image both = plain(images, Color(255, 102, 153));
    expectSame(draw({.roughness = both, .metal = both}, {}), draw({}, {.roughness = 0.4, .metal = 0.6}), "both ");
}

TEST_F(CanvasBackend3dTest, MapsInTheDistanceAreAveragesAndCanChange)
{
    canvas->setLightParams({0, 0, 1000}, WHITE);
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    Image checkered(images, 256, 256, BLACK, true);
    fillCheckerboard(checkered, WHITE, BLACK);
    StaticMesh withMap{loader, square(-10, -10, 20, 0, ORANGE), plain(images, WHITE), {.metal = checkered}};
    StaticMesh withNumber{loader, square(-10, -10, 20, 0, ORANGE)};
    for (double metal : {0.5, 1.0, 0.0}) {
        if (metal != 0.5) {
            Color color = metal == 1 ? WHITE : BLACK;
            fillCheckerboard(checkered, color, color);
        }
        canvas->beginFrame(100, 60);
        canvas->drawMesh(withMap, model);
        finish();
        Color mapped = at(50, 30);
        canvas->beginFrame(100, 60);
        canvas->drawMesh(withNumber, model, {.metal = metal});
        finish();
        EXPECT_NEAR(mapped.r, at(50, 30).r, 2) << metal;
        EXPECT_NEAR(mapped.g, at(50, 30).g, 2) << metal;
        EXPECT_NEAR(mapped.b, at(50, 30).b, 2) << metal;
    }
}

TEST_F(CanvasBackend3dTest, MapsStayWithTheirOwnMesh)
{
    canvas->setLightParams({100000, 0, 0}, WHITE);
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    TriangularMesh<SkinnedVertex> bent;
    auto shape = square(-5, -5, 10, 0, WHITE);
    for (const auto& corner : shape.vertices) {
        bent.vertices.push_back({corner, {0, 0, 0, 0}, {1, 0, 0, 0}});
    }
    bent.indices = shape.indices;
    const BoneMatrix bones[] = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 20, 0, 0, 1}}; // 20 to the right
    StaticMesh without{loader, shape};

    // The pictures are new in each round, and the old ones are gone
    for (int round = 0; round < 5; round++) {
        Color lean = round % 2 == 0 ? Color(204, 128, 230) : Color(52, 128, 230); // to the right, or to the left
        StaticMesh bumpy{loader, shape, plain(images, WHITE), {.bumps = plain(images, lean)}};
        StaticMesh bumpyWithBones{loader, bent, plain(images, WHITE), {.bumps = plain(images, lean)}};
        canvas->beginFrame(100, 60);
        canvas->drawMesh(bumpy, model);
        canvas->rect({0, 0}, 10, 10, TRANSPARENT, BLUE);
        canvas->drawMesh(bumpyWithBones, model, {.bones = bones});
        mat4x4 left;
        mat4x4_translate(left, -20, 0, 0);
        canvas->drawMesh(without, left);
        canvas->line3d({-20, 20, 0}, {20, 20, 0}, GREEN);
        finish();
        EXPECT_EQ(at(50, 30).r > 100, round % 2 == 0) << round;
        EXPECT_EQ(at(70, 30).r > 100, round % 2 == 0) << round;
        EXPECT_NEAR(at(30, 30).r, 25, 1) << round;
        EXPECT_EQ(at(5, 5), BLUE);
    }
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

TEST_F(CanvasBackend3dTest, SimplerVersionsOfMeshesLookAlmostTheSame)
{
    CanvasImageLoader images{backend()};
    auto drawBall = [&](CanvasMeshLoader& loader, bool hasBones, bool isSimple) {
        auto triangles = ballTriangles(12, Color(250, 150, 50));
        std::unique_ptr<StaticMesh> mesh;
        std::vector<BoneMatrix> bones(hasBones ? 1 : 0, BoneMatrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
        if (hasBones) {
            TriangularMesh<SkinnedVertex> skinned;
            for (auto& vertex : triangles.vertices) {
                skinned.vertices.push_back({vertex, {0, 0, 0, 0}, {1, 0, 0, 0}});
            }
            skinned.indices = triangles.indices;
            mesh = std::make_unique<StaticMesh>(loader, skinned, Image{images, 1, 1, WHITE});
        }
        else {
            mesh = std::make_unique<StaticMesh>(loader, triangles);
        }
        if (isSimple) {
            loader.finishSimplifying();
        }
        canvas->beginFrame(100, 60);
        CameraParams camera;
        camera.camera = {0, 0, 100};
        camera.target = {0, 0, 0};
        camera.up = {0, 1, 0};
        camera.fov = 0.4;
        camera.near = 1;
        camera.far = 1000;
        canvas->setCameraParams(camera);
        canvas->setLightParams({500, 500, 1000}, WHITE);
        canvas->drawMesh(*mesh, model, {.bones = bones});
        finish();
        std::vector<Color> pixels;
        for (int y = 0; y < 60; y++) {
            for (int x = 0; x < 100; x++) {
                pixels.push_back(at(x, y));
            }
        }
        return pixels;
    };
    for (bool hasBones : {false, true}) {
        CanvasMeshLoader loader{backend()};
        auto simple = drawBall(loader, hasBones, true);
        EXPECT_GT(numDrawn(), 800);

        // The simplifier is busy with these until long after the frame, so only the full mesh is there
        CanvasMeshLoader busy{backend()};
        std::vector<StaticMesh> others;
        for (int i = 0; i < 100; i++) {
            others.emplace_back(busy, ballTriangles(1, WHITE, 128));
        }
        auto full = drawBall(busy, hasBones, false);

        int numDifferent = 0;
        int numVeryDifferent = 0;
        for (size_t i = 0; i < full.size(); i++) {
            int difference = std::max({std::abs(full[i].r - simple[i].r), std::abs(full[i].g - simple[i].g), std::abs(full[i].b - simple[i].b)});
            numDifferent += difference > 0;
            numVeryDifferent += difference > 25;
        }
        EXPECT_GT(numDifferent, 0) << hasBones; // otherwise it was the full mesh
        EXPECT_LT(numVeryDifferent, 40) << hasBones; // at its edge
    }
}

TEST_F(CanvasBackend3dTest, CopiesWithOneCallLookLikeSeparateOnes)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh ball{loader, ballTriangles(3, WHITE, 16)};
    StaticMesh ground{loader, square(-30, -30, 60, -8, WHITE)};
    loader.finishSimplifying(); // so both pictures have the same versions
    std::vector<MeshCopy> copies(60);
    std::vector<CopiesArea> areas;
    std::mt19937 random{3};
    std::uniform_real_distribution<float> any{-1, 1};
    for (size_t i = 0; i < copies.size(); i++) {
        float side = i < 30 ? -20.0f : 20.0f;
        mat4x4_translate(copies[i].modelMatrix, side + 15 * any(random), 20 * any(random), 4 * any(random));
        copies[i].tint = Color(static_cast<int>(i * 4), 255 - static_cast<int>(i * 4), 100);
    }
    areas.push_back({.numCopies = 30, .center = {-20, 0, 0}, .halfSize = {18, 23, 7}, .largestScale = 1, .isOpaque = true});
    areas.push_back({.numCopies = 30, .center = {20, 0, 0}, .halfSize = {18, 23, 7}, .largestScale = 1, .isOpaque = true});

    std::vector<std::vector<Color>> pictures;
    for (bool isTogether : {false, true}) {
        canvas->beginFrame(100, 60);
        setCamera();
        canvas->setLightParams({50, 80, 200}, WHITE);
        canvas->setShadowDistance(60);
        canvas->drawMesh(ground, model);
        MeshLook look{.roughness = 0.3, .metal = 0.5};
        if (isTogether) {
            canvas->drawCopies(ball, copies, areas, look);
        }
        else {
            for (auto& copy : copies) {
                look.tint = copy.tint;
                canvas->drawMesh(ball, copy.modelMatrix, look);
            }
        }
        finish();
        auto& pixels = pictures.emplace_back();
        for (int y = 0; y < 60; y++) {
            for (int x = 0; x < 100; x++) {
                pixels.push_back(at(x, y));
            }
        }
    }
    int numDifferent = 0;
    for (size_t i = 0; i < pictures[0].size(); i++) {
        numDifferent += !(pictures[0][i] == pictures[1][i]);
    }
    EXPECT_EQ(numDifferent, 0);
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

// ----------------------------------------------------------------- shadows

// A lamp, 20 pixels wide and high, in the middle of a window of 400 x 240 pixels. See CanvasFrame::glow.
TEST_F(CanvasBackend3dTest, MeasuresHowLongTheGraphicsCardDraws)
{
    auto drawFrames = [&](int numShapes) {
        std::vector<double> times;
        screen->draw(100, 60, [&] {
            for (int i = 0; i < 9; i++) {
                canvas->beginFrame(100, 60);
                for (int j = 0; j < numShapes; j++) {
                    canvas->rect({0, 0}, 100, 60, TRANSPARENT, Color(255, 0, 0, 10));
                }
                canvas->endFrame();
                times.push_back(backend().getDrawingMs());
            }
        });
        std::ranges::sort(times);
        return times[times.size() / 2];
    };
    EXPECT_EQ(drawFrames(1), 0) << "nobody asked for it";
    backend().measureDrawing();
    drawFrames(1);
    double few = drawFrames(1);
    if (few == 0) {
        GTEST_SKIP() << "this graphics card can't measure it";
    }
    const int numShapes = 40; // some graphics cards that are only software need 7 ms for each
    drawFrames(numShapes);
    double many = drawFrames(numShapes);
    EXPECT_GT(many, 2 * few);
}

class CanvasBackendGlowTest : public CanvasBackend3dTest
{
protected:
    static constexpr int Scale = 4;
    static constexpr Color LampColor{255, 120, 0};

    std::optional<CanvasMeshLoader> loader;
    std::optional<StaticMesh> lamp;

    void SetUp() override
    {
        CanvasBackend3dTest::SetUp();
        if (!IsSkipped()) {
            loader.emplace(backend());
            lamp.emplace(*loader, square(-2.5, -2.5, 5, 0, LampColor));
        }
    }

    void TearDown() override
    {
        lamp.reset();
        loader.reset();
    }

    void drawLamp(const MeshLook& look = {.glows = true}) { canvas->drawMesh(*lamp, model, look); }

    // How bright it is this many pixels to the right of the lamp
    Color besideLamp(int distance) const { return at(210 + distance, 120); }

    // The next frame, with whatever drawScene draws
    std::vector<Color> frameWith(const std::function<void()>& drawScene, int scale = Scale)
    {
        canvas->beginFrame(100, 60);
        drawScene();
        finish(scale);
        return pixels;
    }
};

TEST_F(CanvasBackendGlowTest, HaloHasTheColorOfTheShapeAndFades)
{
    for (bool smooth : {true, false}) {
        canvas->setSmoothEdges(smooth);
        frameWith([&] { drawLamp(); });
        for (int x : {191, 200, 208}) {
            EXPECT_EQ(at(x, 120), LampColor) << smooth; // the halo doesn't change the lamp itself
        }
        EXPECT_GT(besideLamp(1).r, 60) << smooth;
        EXPECT_LT(besideLamp(1).r, 255) << smooth;
        for (int distance = 1; distance < 40; distance++) {
            const Color color = besideLamp(distance);
            EXPECT_GE(color.r, besideLamp(distance + 1).r) << distance;
            EXPECT_NEAR(color.g, color.r * 120.0 / 255, 1.5) << distance;
            EXPECT_EQ(color.b, 0) << distance;
        }
        EXPECT_GT(besideLamp(1).r, 2 * besideLamp(20).r) << smooth;
        EXPECT_GT(besideLamp(20).r, 0) << smooth;
        EXPECT_EQ(at(0, 0), BLACK) << smooth;

        // The same on every side
        for (int distance : {2, 10, 30}) {
            const int right = besideLamp(distance).r;
            EXPECT_NEAR(at(189 - distance, 120).r, right, 3) << distance;
            EXPECT_NEAR(at(200, 130 + distance).r, right, 3) << distance;
            EXPECT_NEAR(at(200, 109 - distance).r, right, 3) << distance;
        }
    }
}

TEST_F(CanvasBackendGlowTest, SmoothEdgesAreNotDarkerThanBothSides)
{
    frameWith([&] {
        mat4x4 middle;
        mat4x4_identity(middle);
        mat4x4_rotate_Z(model, middle, 0.5f);
        drawLamp();
    });
    for (int y : {115, 118, 121, 124}) {
        for (int x = 200; x < 260; x++) { // from the lamp to the right, it only gets darker
            EXPECT_GE(at(x, y).r + 4, at(x + 1, y).r) << x << " " << y;
            EXPECT_GE(at(x, y).g + 14, at(x + 1, y).g) << x << " " << y;
        }
    }
}

TEST_F(CanvasBackendGlowTest, WithoutGlowNothingChanges)
{
    auto drawScene = [&](const MeshLook& look) {
        return frameWith([&] {
            canvas->rect({10, 10}, 30, 20, WHITE, BLUE);
            drawSquare(-20, -20, 15, -1, GREEN);
            drawLamp(look);
            canvas->ellipse({52, 32}, 6, 6, RED);
        });
    };
    canvas->setGlowAllowed(false);
    const auto without = drawScene({.glows = true});
    canvas->setGlowAllowed(true);
    EXPECT_TRUE(drawScene({.glows = true, .glowAmount = 0}) == without);
    EXPECT_FALSE(drawScene({.glows = true}) == without);
    canvas->setGlow(0);
    EXPECT_TRUE(drawScene({.glows = true}) == without);
    canvas->setGlow(1);
    drawScene({}); // a shape that light shines on has no halo
    EXPECT_EQ(besideLamp(15), BLACK);
}

TEST_F(CanvasBackendGlowTest, AmountMakesItStrongerButNeverBrighterThanTheShape)
{
    int before = 0;
    for (double amount : {0.25, 1.0, 4.0}) {
        frameWith([&] { drawLamp({.glows = true, .glowAmount = amount}); });
        const Color ofTheLamp = besideLamp(10);
        EXPECT_GT(ofTheLamp.r, before + 5) << amount;
        before = ofTheLamp.r;
        canvas->setGlow(amount);
        frameWith([&] { drawLamp(); });
        EXPECT_EQ(besideLamp(10), ofTheLamp) << amount;
        canvas->setGlow(1);
    }
    frameWith([&] { drawLamp({.glows = true, .glowAmount = 1e9}); });
    EXPECT_NEAR(besideLamp(3).r, 255, 1);
    EXPECT_NEAR(besideLamp(3).g, 120, 2);
    EXPECT_EQ(besideLamp(3).b, 0);
    EXPECT_EQ(at(200, 120), LampColor);
}

TEST_F(CanvasBackendGlowTest, DarkShapesHaveMuchWeakerHalos)
{
    frameWith([&] { drawLamp(); });
    const double bright = besideLamp(5).r;
    frameWith([&] { drawLamp({.tint = Color(128, 128, 128), .glows = true}); });
    EXPECT_GT(besideLamp(5).r, 0);
    EXPECT_NEAR(besideLamp(5).r / bright, 0.125, 0.06);
}

TEST_F(CanvasBackendGlowTest, WhatIsInFrontHidesTheLampAndItsHalo)
{
    for (bool wallIsFirst : {true, false}) {
        frameWith([&] {
            if (wallIsFirst) {
                drawSquare(-5, -5, 10, 1, BLUE);
            }
            drawLamp();
            if (!wallIsFirst) {
                drawSquare(-5, -5, 10, 1, BLUE);
            }
        });
        for (int x = 0; x < pixelWidth; x++) {
            ASSERT_EQ(at(x, 120).r, 0) << x;
        }
    }

    // Half of it still has one, that also shines over what hides the other half
    frameWith([&] {
        drawLamp();
        drawSquare(0, -10, 20, 1, BLUE);
    });
    EXPECT_GT(at(205, 120).r, 40);
    EXPECT_GT(at(205, 120).b, 100);
    EXPECT_GT(at(185, 120).r, 60);
}

TEST_F(CanvasBackendGlowTest, ShinesOnWhatIsBehindButNotOnLater2d)
{
    frameWith([&] {
        canvas->rect({0, 0}, 100, 30, TRANSPARENT, Color(100, 100, 100));
        drawLamp();
        canvas->rect({54, 27}, 10, 10, TRANSPARENT, GREEN);
        canvas->ellipse({46, 37}, 4, 4, GREEN, GREEN);
    });
    EXPECT_EQ(at(217, 112), GREEN);
    EXPECT_EQ(at(217, 125), GREEN);
    EXPECT_EQ(at(184, 148), GREEN);
    const Color gray = at(200, 100);
    EXPECT_GT(gray.r, 110);
    EXPECT_LT(gray.r, 255);
    EXPECT_GE(gray.g, 100);
    EXPECT_EQ(gray.b, 100);
}

TEST_F(CanvasBackendGlowTest, EffectsBeforeAndAfterItAreInOrder)
{
    if (!canvas->hasEffects()) {
        GTEST_SKIP() << "This back end has no effects";
    }
    const std::string code = "@group(1) @binding(0) var<uniform> color: vec4f;\nfn effect(uv: vec2f) -> vec4f { return color; }";
    Effect plain = Effect::fromText(*canvas, code);
    Effect light = Effect::fromText(*canvas, code, EffectBlend::light);
    for (bool smooth : {true, false}) {
        canvas->setSmoothEdges(smooth);
        const Color halo = frameWith([&] { drawLamp(); }).at(120 * 400 + 212);
        frameWith([&] {
            canvas->effect({0, 0}, 100, 60, plain, {}, {0.0f, 0.0f, 1.0f, 1.0f});
            drawLamp();
            canvas->effect({0, 0}, 10, 10, plain, {}, {0.0f, 1.0f, 0.0f, 1.0f});
            canvas->effect({50, 0}, 50, 60, light, {}, {0.5f, 0.5f, 0.5f, 1.0f}); // half as bright
        });
        EXPECT_EQ(at(20, 20), GREEN) << smooth;
        EXPECT_EQ(at(195, 120), LampColor) << smooth;
        EXPECT_NEAR(at(205, 120).r, LampColor.r / 2, 1) << smooth;
        EXPECT_NEAR(at(212, 120).r, halo.r / 2, 3) << smooth; // the halo is on the first effect and below the last
        EXPECT_GT(at(212, 120).b, 60) << smooth;
        EXPECT_NEAR(at(390, 230).b, 128, 3) << smooth;
    }
}

TEST_F(CanvasBackendGlowTest, CopiesOfAMeshHaveTheirOwn)
{
    frameWith([&] {
        mat4x4_translate(model, -30, 0, 0);
        drawLamp({.tint = GREEN});
        mat4x4_translate(model, 30, 0, 0);
        drawLamp({.tint = Color(0, 255, 0), .glows = true, .glowAmount = 0});
        mat4x4_identity(model);
        drawLamp();
    });
    EXPECT_GT(besideLamp(5).r, 40);
    EXPECT_EQ(at(320, 120), Color(0, 120, 0));
    for (int x : {60, 330, 345}) {
        EXPECT_LT(at(x, 120).r, 5) << x;
        EXPECT_LT(at(x, 120).g, 5) << x;
    }
}

TEST_F(CanvasBackendGlowTest, SeeThroughShapesHaveWeakerOnes)
{
    frameWith([&] { drawLamp(); });
    const int solid = besideLamp(5).r;
    frameWith([&] { drawLamp({.tint = Color(255, 255, 255, 100), .glows = true}); });
    EXPECT_LT(besideLamp(5).r, 0.6 * solid);
    EXPECT_GT(besideLamp(5).r, 0.2 * solid);
}

TEST_F(CanvasBackendGlowTest, BentMeshesHaveThemInTheRightPlace)
{
    TriangularMesh<SkinnedVertex> bent;
    auto flat = square(-2.5, -2.5, 5, 0, LampColor);
    for (const auto& corner : flat.vertices) {
        bent.vertices.push_back({corner, {0, 0, 0, 0}, {1, 0, 0, 0}});
    }
    bent.indices = flat.indices;
    CanvasImageLoader images{backend()};
    StaticMesh mesh{*loader, bent, Image{images, 1, 1, WHITE}};
    const auto wanted = frameWith([&] {
        mat4x4_translate(model, 20, 0, 0);
        drawLamp();
        mat4x4_identity(model);
    });
    const BoneMatrix right[] = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 20, 0, 0, 1}};
    EXPECT_TRUE(frameWith([&] { canvas->drawMesh(mesh, model, {.glows = true, .bones = right}); }) == wanted);
    EXPECT_GT(at(300, 120).r, 30);
}

TEST_F(CanvasBackendGlowTest, LooksTheSameInEveryWindowAndAfterChanges)
{
    std::map<std::pair<int, bool>, std::vector<Color>> earlier;
    for (int round = 0; round < 2; round++) {
        for (int scale : {4, 8, 4, 1}) {
            for (bool smooth : {true, false}) {
                canvas->setSmoothEdges(smooth);
                frameWith([&] { drawSquare(0, 0, 10, 0, GREEN); }, scale); // none in this one
                auto pixels = frameWith([&] { drawLamp(); }, scale);
                auto [found, isNew] = earlier.try_emplace({scale, smooth}, pixels);
                EXPECT_TRUE(isNew || found->second == pixels) << scale << " " << smooth;
            }
        }
    }
    auto& small = earlier.at({4, true});
    auto& large = earlier.at({8, true});
    for (int x : {215, 220, 230, 240}) {
        EXPECT_NEAR(small[120 * 400 + x].r, large[240 * 800 + 2 * x].r, 14) << x;
    }
}

// The same square, but with ordinary light, which can be much brighter than white
class CanvasBackendBrightGlowTest : public CanvasBackendGlowTest
{
protected:
    // With an exposure, the color in full light is multiplied by it
    std::vector<Color> frameWithLight(double exposure, double brightGlow, const std::function<void()>& drawMore = [] {})
    {
        return frameWith([&] {
            canvas->setLightParams({0, 0, 1000}, WHITE);
            canvas->setExposure(exposure);
            canvas->setBrightGlow(brightGlow);
            drawLamp({});
            drawMore();
        });
    }
};

TEST_F(CanvasBackendBrightGlowTest, OnlyWhatIsBrighterThanWhiteHasAHalo)
{
    for (bool smooth : {true, false}) {
        canvas->setSmoothEdges(smooth);
        const auto without = frameWithLight(8, 0);
        EXPECT_EQ(besideLamp(3), BLACK) << smooth;

        const auto with = frameWithLight(8, 1);
        const Color near = besideLamp(3);
        EXPECT_GT(near.r, 60) << smooth;
        EXPECT_GT(near.r, near.g) << smooth; // the color of the square
        EXPECT_EQ(near.b, 0) << smooth;
        EXPECT_LT(besideLamp(30).r, near.r) << smooth;
        EXPECT_GT(besideLamp(30).r, 0) << smooth;

        // The camera is where the square reflects the light to, so without an exposure it's a little
        // brighter than white
        EXPECT_TRUE(frameWithLight(0.7, 1) == frameWithLight(0.7, 0)) << smooth;
        frameWithLight(0, 1);
        EXPECT_LT(besideLamp(3).r, 10) << smooth;
        EXPECT_GT(besideLamp(3).r, 0) << smooth;
        frameWithLight(1.5, 1); // a little brighter
        EXPECT_LT(besideLamp(3).r, near.r / 2) << smooth;
        EXPECT_GT(besideLamp(3).r, 0) << smooth;
        EXPECT_TRUE(frameWithLight(8, 0) == without) << smooth; // nothing is left of it
        EXPECT_TRUE(frameWithLight(8, 1) == with) << smooth;
    }
}

TEST_F(CanvasBackendBrightGlowTest, AmountAndBrightnessMakeItStrongerWithALimit)
{
    std::vector<int> halos;
    for (double exposure : {1.5, 3.0, 9.0, 1000.0}) {
        frameWithLight(exposure, 0.3);
        halos.push_back(besideLamp(10).r);
    }
    EXPECT_TRUE(std::ranges::is_sorted(halos, std::less_equal{})) << testing::PrintToString(halos);
    EXPECT_GT(halos[0], 0);
    EXPECT_LT(halos[3], 3 * halos[2]);
    frameWithLight(3, 1);
    EXPECT_GT(besideLamp(10).r, halos[1]);
}

TEST_F(CanvasBackendBrightGlowTest, WhatIsInFrontHidesIt)
{
    frameWithLight(8, 1);
    const Color free = besideLamp(3);

    // A dark square in front of it, then one that lets half of it through
    auto cover = [&](int alpha) {
        StaticMesh front{*loader, square(-5, -5, 10, 1, Color(0, 0, 0))};
        frameWithLight(8, 1, [&] { canvas->drawMesh(front, model, {.tint = Color(255, 255, 255, alpha)}); });
        return at(225, 120);
    };
    frameWithLight(8, 1);
    const Color open = at(225, 120);
    EXPECT_GT(open.r, 20);
    EXPECT_EQ(cover(255), BLACK);
    const Color half = cover(128);
    EXPECT_GT(half.r, open.r / 4);
    EXPECT_LT(half.r, open.r);

    // One that glows hides it too, and only has its own halo
    frameWithLight(8, 1, [&] {
        StaticMesh front{*loader, square(-5, -5, 10, 1, Color(0, 0, 255))};
        canvas->drawMesh(front, model, {.glows = true, .glowAmount = 0});
    });
    EXPECT_EQ(at(200, 120), BLUE);
    EXPECT_EQ(at(225, 120), BLACK);
    EXPECT_GT(free.r, 0);
}

TEST_F(CanvasBackendBrightGlowTest, WorksWithGlowingShapesAnd2d)
{
    // A glowing square looks the same with it on, because it's never brighter than white
    auto glowing = [&](double brightGlow) {
        return frameWith([&] {
            canvas->setExposure(8);
            canvas->setBrightGlow(brightGlow);
            drawLamp();
        });
    };
    EXPECT_TRUE(glowing(1) == glowing(0));

    // 2D shapes below, between and above the 3D shapes, and a line
    auto draw = [&](double brightGlow) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 0, 1000}, WHITE);
        canvas->setExposure(8);
        canvas->setBrightGlow(brightGlow);
        canvas->rect({0, 0}, 100, 60, TRANSPARENT, Color(0, 0, 100));
        drawLamp({});
        canvas->rect({0, 0}, 10, 10, TRANSPARENT, GREEN);
        canvas->line3d({-40, 20, 1}, {-30, 20, 1}, WHITE);
        canvas->rect({60, 25}, 5, 10, TRANSPARENT, GREEN);
        finish(Scale);
    };
    draw(0);
    EXPECT_EQ(at(212, 120), Color(0, 0, 100));
    draw(1);
    EXPECT_GT(at(212, 120).r, 60);
    EXPECT_NEAR(at(212, 120).b, 100, 1);
    EXPECT_EQ(at(250, 120), GREEN); // drawn after the last 3D shape
    EXPECT_GT(at(20, 20).g, 250);
    EXPECT_LT(at(20, 20).r, 20);

    // Without 3D shapes, there is nothing to have a halo
    canvas->beginFrame(100, 60);
    canvas->rect({0, 0}, 100, 60, TRANSPARENT, WHITE);
    finish(Scale);
    EXPECT_EQ(at(212, 120), WHITE);
}

TEST_F(CanvasBackendBrightGlowTest, WorksWithEffects)
{
    if (!canvas->hasEffects()) {
        GTEST_SKIP() << "This back end has no effects";
    }
    Effect blue = Effect::fromText(*canvas, "fn effect(uv: vec2f) -> vec4f { return vec4f(0.0, 0.0, 1.0, 1.0); }");
    for (bool smooth : {true, false}) {
        canvas->setSmoothEdges(smooth);
        frameWith([&] {
            canvas->setLightParams({0, 0, 1000}, WHITE);
            canvas->setExposure(8);
            canvas->setBrightGlow(1);
            canvas->effect({0, 0}, 100, 60, blue);
            drawLamp({});
            canvas->effect({60, 25}, 5, 10, blue);
        });
        EXPECT_GT(at(212, 120).r, 60) << smooth;
        EXPECT_EQ(at(212, 120).b, 255) << smooth;
        EXPECT_EQ(at(250, 120), BLUE) << smooth;
    }
}

TEST_F(CanvasBackendGlowTest, WorksInATinyWindow)
{
    for (auto [width, height] : {std::pair{1, 1}, {300, 2}, {3, 50}}) {
        canvas->beginFrame(100, 60);
        drawLamp();
        EXPECT_EQ(screen->draw(width, height, [&] { canvas->endFrame(); }).size(), static_cast<size_t>(width * height));
    }
}

// ------------------------------------------------------- ambient occlusion

// A white wall behind a block, in a window of 400 x 240 pixels. The block covers 50 x 50 pixels in
// the middle, and the wall gets darker around it, up to about 20 pixels away. See CanvasOcclusion.
class CanvasBackendOcclusionTest : public CanvasBackend3dTest
{
protected:
    static constexpr double Reach = 5;
    static constexpr Color Light{100, 100, 100};

    std::optional<CanvasImageLoader> images;
    std::optional<CanvasMeshLoader> loader;
    std::optional<StaticMesh> wall;
    std::optional<StaticMesh> block;

    void SetUp() override
    {
        CanvasBackend3dTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        images.emplace(backend());
        loader.emplace(backend());
        wall.emplace(*loader, square(-60, -60, 120, 0, Color(200, 200, 200)));
        block.emplace(*loader, square(-5, -5, 10, 2, RED));
        canvas->setAmbientOcclusion(Reach);
        canvas->setLightParams({0, 0, 1000}, Light); // so the shiny spot in the middle isn't cut off at white
    }

    void TearDown() override
    {
        wall.reset();
        block.reset();
        loader.reset();
        images.reset();
    }

    std::vector<Color> frameWith(const std::function<void()>& drawScene, int scale = 4)
    {
        canvas->beginFrame(100, 60);
        drawScene();
        finish(scale);
        return pixels;
    }

    std::vector<Color> withoutOcclusion(const std::function<void()>& drawScene, int scale = 4)
    {
        canvas->setAmbientOcclusion(0);
        auto result = frameWith(drawScene, scale);
        canvas->setAmbientOcclusion(Reach);
        return result;
    }

    void drawScene(const MeshLook& wallLook = {}, const MeshLook& blockLook = {})
    {
        canvas->drawMesh(*wall, model, wallLook);
        canvas->drawMesh(*block, model, blockLook);
    }

    // All of this light gets darker
    void useOnlySkyLight()
    {
        canvas->setSky(Image{*images, 64, 32, WHITE, true});
        canvas->setSkyLight(2);
        canvas->setLightParams({0, 0, 1000}, BLACK);
    }

    // The wall this many pixels to the right of the block
    Color besideBlock(int distance) const { return at(225 + distance, 120); }

    // How bright this pixel is now, as a part of the red it had in another picture
    double partOf(const std::vector<Color>& other, int x, int y) const { return at(x, y).r / static_cast<double>(other.at(y * 400 + x).r); }

    static int numDifferent(const std::vector<Color>& a, const std::vector<Color>& b, int tolerance = 0)
    {
        EXPECT_EQ(a.size(), b.size());
        int count = 0;
        for (size_t i = 0; i < a.size(); i++) {
            count += std::abs(a[i].r - b[i].r) > tolerance || std::abs(a[i].g - b[i].g) > tolerance || std::abs(a[i].b - b[i].b) > tolerance;
        }
        return count;
    }
};

TEST_F(CanvasBackendOcclusionTest, IsDarkerNextToOthersAndFades)
{
    for (bool smooth : {true, false}) {
        canvas->setSmoothEdges(smooth);
        const auto without = withoutOcclusion([&] { drawScene(); });
        frameWith([&] { drawScene(); });
        const double next = partOf(without, 227, 120);
        EXPECT_LT(next, 0.95) << smooth;
        EXPECT_GT(next, 0.5) << smooth;
        EXPECT_LT(next + 0.03, partOf(without, 237, 120)) << smooth;
        for (auto [x, y] : {std::pair{255, 120}, {145, 120}, {200, 180}, {200, 60}, {5, 5}, {394, 234}}) {
            EXPECT_EQ(partOf(without, x, y), 1) << smooth << " " << x << " " << y;
        }
        // Nothing is in front of the block
        for (int across : {180, 200, 220}) {
            EXPECT_EQ(partOf(without, across, 120), 1) << smooth << " " << across;
        }
        // The same on every side
        for (int distance : {3, 8}) {
            const double right = partOf(without, 225 + distance, 120);
            EXPECT_NEAR(partOf(without, 174 - distance, 120), right, 0.05) << distance;
            EXPECT_NEAR(partOf(without, 200, 145 + distance), right, 0.05) << distance;
            EXPECT_NEAR(partOf(without, 200, 94 - distance), right, 0.05) << distance;
        }
    }
}

TEST_F(CanvasBackendOcclusionTest, WithoutItNothingChanges)
{
    auto draw = [&] { drawScene(); };
    const auto with = frameWith(draw);
    const auto without = withoutOcclusion(draw);
    EXPECT_GT(numDifferent(with, without), 1000);
    EXPECT_TRUE(frameWith(draw) == with);
    canvas->setAmbientOcclusion(Reach, 0);
    EXPECT_TRUE(frameWith(draw) == without);
    canvas->setAmbientOcclusion(Reach);
    canvas->setOcclusionAllowed(false);
    EXPECT_TRUE(frameWith(draw) == without);
    canvas->setOcclusionAllowed(true);
    EXPECT_TRUE(frameWith(draw) == with);
}

TEST_F(CanvasBackendOcclusionTest, AmountAndDistanceMakeItDarkerAndWider)
{
    useOnlySkyLight();
    int before = 255;
    for (double amount : {0.5, 1.0, 2.0}) {
        canvas->setAmbientOcclusion(Reach, amount);
        frameWith([&] { drawScene(); });
        EXPECT_LT(besideBlock(4).r + 5, before) << amount;
        before = besideBlock(4).r;
    }
    canvas->setAmbientOcclusion(Reach);
    frameWith([&] { drawScene(); });
    const int narrow = besideBlock(12).r;
    canvas->setAmbientOcclusion(3 * Reach);
    frameWith([&] { drawScene(); });
    EXPECT_LT(besideBlock(12).r + 5, narrow);
    canvas->setAmbientOcclusion(1e30, 1e30); // still a picture, whatever it looks like
    frameWith([&] { drawScene(); });
    EXPECT_GT(at(200, 120).r, 100);
}

// Light from everywhere becomes as much darker as the place is, and that of lights a third as much
TEST_F(CanvasBackendOcclusionTest, TakesAwayLessOfTheLightFromLights)
{
    Image white{*images, 64, 32, WHITE, true};
    // How bright the wall is next to the block, without and with it
    auto draw = [&](Color light, double skyLight, bool hasLamp) {
        canvas->setLightParams({0, 0, 1000}, light);
        canvas->setSkyLight(skyLight);
        auto drawFrame = [&] {
            if (hasLamp) {
                canvas->addLight({10, 0, 100}, Light, 1000);
            }
            drawScene();
        };
        withoutOcclusion(drawFrame);
        const double without = besideBlock(3).g;
        frameWith(drawFrame);
        return std::pair{without, double(besideBlock(3).g)};
    };
    canvas->setSky(white);
    const auto [fromSky, openSky] = draw(BLACK, 2, false);
    const double open = openSky / fromSky;
    const double openForLights = 1 - 0.35 * (1 - open);
    EXPECT_GT(open, 0.2);
    EXPECT_LT(open, 0.9);
    const auto [fromLamp, openLamp] = draw(BLACK, 0, true);
    EXPECT_NEAR(openLamp, openForLights * fromLamp, 1.5);
    const double ambient = 0.1 * 200 * 100 / 255; // a part of the light comes from everywhere
    for (bool hasSky : {true, false}) {
        const auto [fromLight, openLight] = draw(Light, 0, false);
        EXPECT_NEAR(openLight, open * ambient + openForLights * (fromLight - ambient), 1.5) << hasSky;
        canvas->clearSky();
    }
}

TEST_F(CanvasBackendOcclusionTest, ReflectionsGetDarkerToo)
{
    Image white{*images, 64, 32, WHITE, true};
    canvas->setSky(white);
    canvas->setLightParams({0, 0, 1000}, BLACK);
    const MeshLook metal{.roughness = 0.5, .metal = 1};
    withoutOcclusion([&] { drawScene(metal); });
    const int without = besideBlock(3).g;
    frameWith([&] { drawScene(metal); });
    EXPECT_LT(besideBlock(3).g, 0.9 * without);
    EXPECT_NEAR(besideBlock(30).g, without, 1);
}

TEST_F(CanvasBackendOcclusionTest, OnlySolidShapesHaveIt)
{
    const MeshLook seeThrough{.tint = Color(255, 255, 255, 128)};
    const MeshLook glowing{.glows = true};
    auto isTheSame = [&](const std::function<void()>& draw) { return numDifferent(frameWith(draw), withoutOcclusion(draw)) == 0; };
    canvas->setGlow(0);
    EXPECT_FALSE(isTheSame([&] { drawScene(); }));
    for (auto& look : {seeThrough, glowing}) {
        EXPECT_TRUE(isTheSame([&] { drawScene({}, look); }));
        EXPECT_TRUE(isTheSame([&] { drawScene(look, {}); }));
    }
    EXPECT_TRUE(isTheSame([&] {
        canvas->drawMesh(*wall, model);
        for (int i = -20; i < 20; i++) {
            canvas->line3d({i * 0.25, -5, 2}, {i * 0.25, 5, 2}, RED);
        }
    }));

    // Copies of the same mesh, of which one glows and one doesn't
    mat4x4 right;
    mat4x4_translate(right, 25, 0, 0);
    auto drawBoth = [&] {
        canvas->drawMesh(*wall, model);
        canvas->drawMesh(*block, model, glowing);
        canvas->drawMesh(*block, right);
    };
    const auto without = withoutOcclusion(drawBoth);
    frameWith(drawBoth);
    EXPECT_EQ(partOf(without, 174 - 3, 120), 1);
    EXPECT_LT(partOf(without, 200 + 100 - 3, 120), 1);
}

TEST_F(CanvasBackendOcclusionTest, WorksForEveryKindOfShape)
{
    const auto wanted = frameWith([&] { drawScene(); });

    TriangularMesh<SkinnedVertex> bent;
    auto flat = square(-5, -5, 10, 2, RED);
    for (auto& corner : flat.vertices) {
        corner.pos.x -= 40; // the bone moves it back
        bent.vertices.push_back({corner, {0, 0, 0, 0}, {1, 0, 0, 0}});
    }
    bent.indices = flat.indices;
    StaticMesh bentBlock{*loader, bent, Image{*images, 1, 1, WHITE}};
    const BoneMatrix right[] = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 40, 0, 0, 1}};
    EXPECT_EQ(numDifferent(wanted, frameWith([&] {
        canvas->drawMesh(*wall, model);
        canvas->drawMesh(bentBlock, model, {.bones = right});
    }), 1), 0);

    EXPECT_EQ(numDifferent(wanted, frameWith([&] {
        drawSquare(-5, -5, 10, 2, RED); // before the wall
        drawSquare(-60, -60, 120, 0, Color(200, 200, 200));
    }), 1), 0);

    // From far away, and as the second copy
    mat4x4 far;
    mat4x4_translate(far, 0, 500, 0);
    EXPECT_EQ(numDifferent(wanted, frameWith([&] {
        canvas->drawMesh(*block, far);
        canvas->drawMesh(*wall, model);
        canvas->drawMesh(*block, model);
        canvas->drawMesh(*block, model);
    })), 0);
}

TEST_F(CanvasBackendOcclusionTest, WhatIsHiddenMakesNothingDarker)
{
    // Its back faces the camera, so it doesn't show
    mat4x4 turned;
    mat4x4_rotate_Y(turned, model, static_cast<float>(M_PI));
    turned[3][2] = 4;
    const auto onlyWall = withoutOcclusion([&] { canvas->drawMesh(*wall, model); });
    EXPECT_TRUE(frameWith([&] {
        canvas->drawMesh(*wall, model);
        canvas->drawMesh(*block, turned);
    }) == onlyWall);

    // Only the left half of the block shows
    frameWith([&] {
        canvas->drawMesh(*wall, model);
        canvas->pushClip(0, 0, 50, 60, false);
        canvas->drawMesh(*block, model);
        canvas->popClip();
    });
    EXPECT_LT(partOf(onlyWall, 174 - 3, 120), 0.97);
    EXPECT_LT(partOf(onlyWall, 203, 120), 0.97);
    EXPECT_EQ(partOf(onlyWall, 225 + 3, 120), 1);
}

TEST_F(CanvasBackendOcclusionTest, OnlyTheFirstCameraHasIt)
{
    auto drawBoth = [&] {
        canvas->setViewport(0, 0, 50, 60);
        drawScene();
        canvas->setViewport(50, 0, 50, 60);
        drawScene();
        canvas->resetViewport();
    };
    const auto without = withoutOcclusion(drawBoth);
    const auto with = frameWith(drawBoth);
    int numDarker[2]{};
    for (size_t i = 0; i < with.size(); i++) {
        numDarker[i % 400 < 200 ? 0 : 1] += with[i].r < without[i].r;
    }
    EXPECT_GT(numDarker[0], 500);
    EXPECT_EQ(numDarker[1], 0);
}

TEST_F(CanvasBackendOcclusionTest, EdgesOfTheWindowDontMix)
{
    mat4x4 left;
    mat4x4_translate(left, -45, 0, 0);
    // From farther away, but it still sees 50 to the left and right
    CameraParams camera;
    camera.camera = {0, 0, 100};
    camera.fov = 2 * std::atan(0.3);
    camera.near = 1;
    camera.far = 200;
    canvas->setCameraParams(camera);
    useOnlySkyLight();
    auto draw = [&] {
        canvas->drawMesh(*wall, model);
        canvas->drawMesh(*block, left);
    };
    const auto without = withoutOcclusion(draw);
    canvas->setAmbientOcclusion(Reach, 4);
    frameWith(draw);
    EXPECT_LT(partOf(without, 0, 95), 0.7); // above the block
    EXPECT_EQ(partOf(without, 399, 95), 1);
}

// The depths are the least exact if the camera sees things that are very near
TEST_F(CanvasBackendOcclusionTest, FlatSurfacesDontDarkenThemselves)
{
    CameraParams camera;
    camera.camera = {0, 0, 10};
    camera.fov = 2 * std::atan(3.0);
    camera.near = 0.002;
    camera.far = 1000;
    canvas->setCameraParams(camera);
    useOnlySkyLight();
    std::mt19937 random{1};
    std::uniform_real_distribution<float> angle{-1.3f, 1.3f};
    for (int i = 0; i < 60; i++) {
        mat4x4 turned;
        mat4x4_rotate_X(turned, model, angle(random));
        mat4x4_rotate_Y(turned, turned, angle(random));
        auto draw = [&] { canvas->drawMesh(*wall, turned); };
        const auto without = withoutOcclusion(draw);
        EXPECT_EQ(numDifferent(frameWith(draw), without, 1), 0) << "picture " << i;
    }
}

TEST_F(CanvasBackendOcclusionTest, WorksFarFromTheMiddleOfTheWorld)
{
    frameWith([&] { drawScene(); });
    const Color wanted = besideBlock(4);
    canvas->setCameraParams({5000, 3000, 10}, {5000, 3000, 0}, {0, 1, 0}, 1, 100);
    canvas->setLightParams({5000, 3000, 1000}, Light);
    mat4x4 there;
    mat4x4_translate(there, 5000, 3000, 0);
    frameWith([&] {
        canvas->drawMesh(*wall, there);
        canvas->drawMesh(*block, there);
    });
    EXPECT_NEAR(besideBlock(4).r, wanted.r, 3);
}

TEST_F(CanvasBackendOcclusionTest, LooksTheSameInEveryWindowAndAfterChanges)
{
    std::map<std::pair<int, bool>, std::vector<Color>> earlier;
    for (int round = 0; round < 2; round++) {
        for (int scale : {4, 8, 4, 1}) {
            for (bool smooth : {true, false}) {
                canvas->setSmoothEdges(smooth);
                withoutOcclusion([&] { drawScene(); }, scale);
                auto pixels = frameWith([&] { drawScene(); }, scale);
                auto [found, isNew] = earlier.try_emplace({scale, smooth}, pixels);
                EXPECT_TRUE(isNew || found->second == pixels) << scale << " " << smooth;
            }
        }
    }
    auto& small = earlier.at({4, true});
    auto& large = earlier.at({8, true});
    for (int x : {228, 232, 236, 250}) {
        EXPECT_NEAR(small[120 * 400 + x].r, large[240 * 800 + 2 * x].r, 8) << x;
    }
    // Every frame in flight sees the new size, also if the last ones had nothing in 3D
    for (int i = 0; i < 6; i++) {
        const int scale = i % 3 == 2 ? 8 : 4;
        if (i % 2 == 0) {
            frameWith([] {});
        }
        EXPECT_TRUE(frameWith([&] { drawScene(); }, scale) == earlier.at({scale, false})) << i;
    }
}

TEST_F(CanvasBackendOcclusionTest, WorksInATinyOrOddWindow)
{
    for (auto [width, height] : {std::pair{1, 1}, {300, 1}, {3, 50}}) {
        canvas->beginFrame(100, 60);
        drawScene();
        EXPECT_EQ(screen->draw(width, height, [&] { canvas->endFrame(); }).size(), static_cast<size_t>(width * height));
    }
    // The right and bottom edges of the wall are as bright as the rest
    canvas->beginFrame(100, 60);
    canvas->drawMesh(*wall, model);
    auto odd = screen->draw(401, 241, [&] { canvas->endFrame(); });
    EXPECT_NEAR(odd.back().r, odd.front().r, 1);
}

TEST_F(CanvasBackendOcclusionTest, WorksTogetherWithShadowsAndGlow)
{
    auto draw = [&] {
        drawScene();
        mat4x4 right;
        mat4x4_translate(right, 30, 0, 0);
        canvas->drawMesh(*block, right, {.glows = true});
    };
    canvas->setShadowDistance(100);
    canvas->setLightParams({-30, 0, 30}, Light); // so the block's shadow is to its right
    const auto without = withoutOcclusion(draw);
    const auto with = frameWith(draw);
    EXPECT_GT(numDifferent(with, without), 1000);
    EXPECT_EQ(at(200 + 150, 120), RED);
    EXPECT_LT(partOf(without, 171, 120), 0.97); // left of the block, without its shadow
}

// Its sky has a color for each direction: red to the right, green up and blue to the back
class CanvasBackendSkyTest : public CanvasBackend3dTest
{
protected:
    std::unique_ptr<CanvasImageLoader> images;
    std::unique_ptr<CanvasMeshLoader> loader;
    std::unique_ptr<Image> sky;

    void SetUp() override
    {
        CanvasBackend3dTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        images = std::make_unique<CanvasImageLoader>(backend());
        loader = std::make_unique<CanvasMeshLoader>(backend());
        sky = std::make_unique<Image>(*images, 512, 256, BLACK, true);
        fillSky([](Vec3d toward) { return toward; });
    }

    void fillSky(const std::function<Vec3d(Vec3d)>& colorOf)
    {
        for (int y = 0; y < 256; y++) {
            for (int x = 0; x < 512; x++) {
                double across = ((x + 0.5) / 512 - 0.5) * 2 * M_PI;
                double down = (y + 0.5) / 256 * M_PI;
                sky->setPixel(x, y, toColor(colorOf({std::sin(down) * std::sin(across), std::cos(down), -std::sin(down) * std::cos(across)})));
            }
        }
        sky->updatePixels();
    }

    static Color toColor(Vec3d v)
    {
        auto part = [](double value) { return static_cast<int>(std::lround(127.5 + 127.5 * value)); };
        return {part(v.x), part(v.y), part(v.z)};
    }

    static void expectNear(Color actual, Vec3d expected, double tolerance, const std::string& what)
    {
        EXPECT_NEAR(actual.r, 127.5 + 127.5 * expected.x, tolerance) << what;
        EXPECT_NEAR(actual.g, 127.5 + 127.5 * expected.y, tolerance) << what;
        EXPECT_NEAR(actual.b, 127.5 + 127.5 * expected.z, tolerance) << what;
    }

    // Where the camera of setCamera looks at a pixel
    static Vec3d towardPixel(int x, int y) { return Vec3d{x + 0.5 - 50, 30 - y - 0.5, -10}.unit(); }

    // Turns the front of a square around the y axis (across) and then up, in radians
    static void turn(mat4x4& matrix, double across, double up)
    {
        mat4x4 turned;
        mat4x4_identity(turned);
        mat4x4_rotate_Y(matrix, turned, static_cast<float>(across));
        mat4x4_rotate_X(matrix, matrix, static_cast<float>(-up));
    }

    // What a metal square with this roughness has in the middle, where it reflects what is behind the camera
    Color reflectedAt(int x, int y, double roughness)
    {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 0, 1000}, BLACK);
        StaticMesh mesh{*loader, square(-50, -30, 100, 0, WHITE)};
        canvas->drawMesh(mesh, model, {.roughness = roughness, .metal = 1});
        finish();
        return at(x, y);
    }
};

TEST_F(CanvasBackendSkyTest, IsInTheRightDirectionBehindEverything)
{
    canvas->setBackground(YELLOW);
    canvas->rect({0, 0}, 10, 60, TRANSPARENT, BLACK);
    canvas->setSky(*sky);
    drawSquare(-10, -10, 20, -80, BLACK); // almost as far as the camera sees
    canvas->rect({90, 0}, 10, 60, TRANSPARENT, BLACK);
    finish();
    EXPECT_EQ(at(50, 30), BLACK);
    EXPECT_EQ(at(5, 30), BLACK);
    EXPECT_EQ(at(95, 30), BLACK);
    for (int y = 0; y < 60; y += 7) {
        for (int x = 11; x < 90; x += 6) {
            if (std::abs(x - 50) > 3 || std::abs(y - 30) > 3) {
                expectNear(at(x, y), towardPixel(x, y), 3, std::to_string(x) + ", " + std::to_string(y));
            }
        }
    }
}

TEST_F(CanvasBackendSkyTest, ExposureChangesItLikeItsReflection)
{
    fillSky([](Vec3d) { return Vec3d{0.6, 0.2, -0.2}; }); // 204, 153, 102
    canvas->setSky(*sky);
    auto draw = [&](double exposure) {
        canvas->beginFrame(100, 60);
        canvas->setExposure(exposure);
        finish();
        return at(50, 30);
    };
    EXPECT_NEAR(draw(0.5).r, 102, 1);
    EXPECT_NEAR(at(50, 30).b, 51, 1);

    Color bright = draw(2); // 1.6, 1.2 and 0.8 without the limit
    double shown = 1 - 0.24 * 0.24 / (1.6 - 0.52);
    double white = 1 - 1 / (0.15 * (1.6 - shown) + 1);
    EXPECT_NEAR(bright.r, 255 * shown, 1);
    EXPECT_NEAR(bright.g, 255 * shown * (0.75 * (1 - white) + white), 1);
    EXPECT_NEAR(bright.b, 255 * shown * (0.5 * (1 - white) + white), 1);

    canvas->setExposure(0.5);
    EXPECT_NEAR(reflectedAt(50, 30, 0).r, 102 * (1 - 0.55 * 0.08), 2);
}

TEST_F(CanvasBackendSkyTest, HdrFileKeepsWhatIsBrighterThanWhite)
{
    // Blue, with a white sun that is 8 times as bright, 0.2 to the right of the middle
    auto file = std::filesystem::temp_directory_path() / ("bright_sky_" + std::to_string(std::random_device{}()) + ".hdr");
    std::vector<float> values;
    int numSunny = 0;
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 512; x++) {
            bool isSun = std::hypot(x + 0.5 - 256 - 0.2 * 512 / (2 * M_PI), y + 0.5 - 128) < 24;
            numSunny += isSun;
            float sun = std::pow(8.0f, 2.2f);
            float blue = std::pow(0.4f, 2.2f);
            values.insert(values.end(), {isSun ? sun : 0, isSun ? sun : 0, isSun ? sun : blue});
        }
    }
    ASSERT_TRUE(stbi_write_hdr(file.string().c_str(), 512, 256, 3, values.data()));
    Image bright{*images, file.string()};
    Image colors{*images, file.string(), true}; // the same, cut off at white
    std::filesystem::remove(file);

    auto draw = [&](const Image& image, double exposure) {
        canvas->beginFrame(100, 60);
        canvas->setSky(image);
        canvas->setExposure(exposure);
        finish();
    };
    draw(bright, 0);
    const int sunX = 52; // 50 + 10 * tan(0.2)
    EXPECT_EQ(at(sunX, 30), WHITE);
    EXPECT_NEAR(at(20, 30).b, 102, 1);
    EXPECT_EQ(at(20, 30).r, 0);

    draw(colors, 0.1);
    EXPECT_NEAR(at(sunX, 30).r, 25.5, 1);
    draw(bright, 0.1); // 8 * 0.1 is a little over where the soft limit starts
    EXPECT_NEAR(at(sunX, 30).r, 255 * 0.794, 3);

    // A blurry reflection of it too
    canvas->setSky(bright, M_PI); // behind the camera
    EXPECT_GT(reflectedAt(47, 30, 0.25).r, 100);
    canvas->setSky(colors, M_PI);
    EXPECT_LT(reflectedAt(47, 30, 0.25).r, 26);

    // The sun has a halo, but not if it was cut off at white
    for (auto* image : {&bright, &colors}) {
        canvas->setBrightGlow(1);
        draw(*image, 0);
        const int beside = at(sunX + 8, 30).r; // the sky is blue there
        canvas->setBrightGlow(0);
        draw(*image, 0);
        EXPECT_EQ(at(sunX + 8, 30).r, 0);
        EXPECT_EQ(beside > 40, image == &bright) << beside;
        EXPECT_EQ(beside > 0, image == &bright);
    }

    // The blurriest copy is the average of about half of the sky, so the sun gives a surface that
    // faces it a lot more light
    auto lightOn = [&](const Image& image) {
        canvas->beginFrame(100, 60);
        canvas->setSky(image, M_PI); // behind the camera
        canvas->setExposure(0);
        canvas->setLightParams({0, 0, 1000}, BLACK);
        StaticMesh mesh{*loader, square(-50, -30, 100, 0, WHITE)};
        canvas->drawMesh(mesh, model);
        finish();
        return at(50, 30).r;
    };
    // Facing the sun, the average has the sun's part of the sphere (2 pi / 512 squared for each pixel)
    // divided by pi, times 8 and the sky's 0.4
    double expected = 255 * 0.4 * 8 * numSunny * std::pow(2 * M_PI / 512, 2) / M_PI;
    EXPECT_NEAR(lightOn(bright), expected, 0.2 * expected); // the roughest reflection is only about the same as a dull surface
    EXPECT_NEAR(lightOn(colors), expected / 8, 2);
}

TEST_F(CanvasBackendSkyTest, TurnsToTheLeftAndHasNoSeam)
{
    for (double turn : {0.0, 0.5, M_PI, -M_PI / 2, 20.0}) {
        canvas->beginFrame(100, 60);
        canvas->setSky(*sky, turn);
        finish();
        for (int x = 0; x < 100; x += 3) {
            Vec3d toward = towardPixel(x, 20);
            // The picture's direction, before the sky was turned
            Vec3d before{toward.x * std::cos(turn) - toward.z * std::sin(turn), toward.y, toward.x * std::sin(turn) + toward.z * std::cos(turn)};
            expectNear(at(x, 20), before, 3, std::to_string(x) + " turned by " + std::to_string(turn));
        }
    }
}

TEST_F(CanvasBackendSkyTest, CameraCanLookAnywhereFromAnywhere)
{
    for (Vec3d toward : {Vec3d{0, 1, 0.001}, Vec3d{0, -1, 0.001}, Vec3d{1, 0, 0}, Vec3d{0, 0, 1}, Vec3d{-3, 2, 1}}) {
        canvas->beginFrame(100, 60);
        Vec3d eye{50000, 300, -20000};
        canvas->setCameraParams(eye, eye + toward, {0, 1, 0}, 1, 100);
        canvas->setSky(*sky);
        finish();
        // Half a pixel to the right and down, which is 0.07, and the average of what the pixel shows
        expectNear(at(50, 30), toward.unit(), 12, "toward " + std::to_string(toward.x) + " " + std::to_string(toward.y) + " " + std::to_string(toward.z));
    }
}

TEST_F(CanvasBackendSkyTest, TopAndBottomDontMix)
{
    fillSky([](Vec3d toward) { return toward.y > 0 ? Vec3d{1, 1, 1} : Vec3d{-1, -1, -1}; });
    canvas->setSky(*sky);
    for (double up : {1.0, -1.0}) {
        canvas->beginFrame(100, 60);
        canvas->setCameraParams({0, 0, 0}, {0, up, 0}, {0, 0, 1}, 1, 100);
        finish(4);
        for (int x = 190; x < 210; x++) {
            for (int y = 110; y < 130; y++) {
                EXPECT_EQ(at(x, y), up > 0 ? WHITE : BLACK) << up << " at " << x << " " << y;
            }
        }
    }
}

TEST_F(CanvasBackendSkyTest, PolishedMetalReflectsIt)
{
    canvas->setSky(*sky);
    reflectedAt(50, 30, 0);
    for (int y = 5; y < 60; y += 10) {
        for (int x = 5; x < 100; x += 10) {
            Vec3d toward = towardPixel(x, y);
            double amount = 1 - 0.55 * 0.08; // of the formula for something white
            Color expected = toColor({toward.x, toward.y, -toward.z});
            EXPECT_NEAR(at(x, y).r, amount * expected.r, 3) << x << " " << y;
            EXPECT_NEAR(at(x, y).g, amount * expected.g, 3) << x << " " << y;
            EXPECT_NEAR(at(x, y).b, amount * expected.b, 3) << x << " " << y;
        }
    }
}

TEST_F(CanvasBackendSkyTest, RoughMetalReflectsAnAverage)
{
    // Half of the directions are white, to the right of a line behind the camera
    fillSky([](Vec3d toward) { return toward.x > 0 ? Vec3d{1, 1, 1} : Vec3d{-1, -1, -1}; });
    canvas->setSky(*sky);

    // How much of what a surface with this roughness reflects is less than an angle to the side
    auto brightness = [](double roughness, double angle) {
        double a2 = std::pow(roughness, 4);
        double sum = 0;
        double white = 0;
        for (int i = 0; i < 400; i++) {
            double tilt = (i + 0.5) / 400 * M_PI / 4; // of a tiny mirror
            double c = std::cos(tilt);
            double spread = c * c * (a2 - 1) + 1;
            double weight = std::cos(2 * tilt) * a2 / (spread * spread) * c * std::sin(tilt);
            for (int j = 0; j < 100; j++) {
                double around = (j + 0.5) / 100 * 2 * M_PI;
                double x = std::cos(2 * tilt) * std::sin(angle) + std::sin(2 * tilt) * std::cos(around) * std::cos(angle);
                sum += weight;
                white += x > 0 ? weight : 0;
            }
        }
        return white / sum;
    };
    for (double roughness : {0.125, 0.25, 0.4, 0.5, 0.7, 1.0}) {
        double full = reflectedAt(99, 30, roughness).r / brightness(roughness, std::atan(4.95));
        for (int x : {50, 51, 52, 54, 57}) {
            double angle = std::atan((x + 0.5 - 50) / 10);
            EXPECT_NEAR(at(x, 30).r / full, brightness(roughness, angle), 0.05) << roughness << " at " << x;
            EXPECT_NEAR(at(99 - x, 30).r / full, brightness(roughness, -angle), 0.05) << roughness << " at " << 99 - x;
        }
    }
}

TEST_F(CanvasBackendSkyTest, ReflectionIsAsBrightAsThePicture)
{
    fillSky([](Vec3d) { return Vec3d{0.6, 0.2, -0.2}; }); // 204, 153, 102
    canvas->setSky(*sky);
    for (double roughness : {0.0, 0.1, 0.3, 1.0}) { // the light is black
        Color color = reflectedAt(50, 30, roughness);
        double amount = 1 - 0.55 * std::max(roughness, 0.08); // of the formula, when seen from the front
        EXPECT_NEAR(color.r, 204 * amount, 2) << roughness;
        EXPECT_NEAR(color.g, 153 * amount, 2) << roughness;
        EXPECT_NEAR(color.b, 102 * amount, 2) << roughness;
    }
}

TEST_F(CanvasBackendSkyTest, ChangesWithItsImageAndCanBeRemoved)
{
    canvas->setSky(*sky);
    reflectedAt(50, 30, 0.5);
    fillSky([](Vec3d) { return Vec3d{1, -1, -1}; });
    Color red = reflectedAt(50, 30, 0.5);
    EXPECT_GT(red.r, 150);
    EXPECT_EQ(red.g, 0);

    Image blue(*images, 2, 1, BLUE);
    canvas->setSky(blue);
    EXPECT_EQ(reflectedAt(50, 30, 0.5).r, 0);
    EXPECT_GT(at(50, 30).b, 150);

    canvas->clearSky();
    EXPECT_EQ(reflectedAt(50, 30, 0.5), BLACK); // the light is black, and so is the made-up sky
}

TEST_F(CanvasBackendSkyTest, LightComesFromWhereASurfaceFaces)
{
    // The average of what a surface faces, by how much it faces each direction, is two thirds as far
    // from gray as the color straight ahead
    canvas->setSky(*sky);
    canvas->setLightParams({0, 0, 1000}, BLACK);
    StaticMesh mesh{*loader, square(-5, -5, 10, 0, Color(255, 204, 153))};
    for (double across : {0.0, 0.7, -1.2}) {
        for (double up : {0.0, 0.9, -0.9}) {
            canvas->beginFrame(100, 60);
            turn(model, across, up);
            canvas->drawMesh(mesh, model);
            finish();
            Vec3d toward{std::sin(across) * std::cos(up), std::sin(up), std::cos(across) * std::cos(up)};
            Color color = at(50, 30);
            std::string what = std::to_string(across) + " across, " + std::to_string(up) + " up";
            EXPECT_NEAR(color.r, 0.4 * 127.5 * (1 + toward.x * 2 / 3), 3) << what;
            EXPECT_NEAR(color.g, 0.8 * 0.4 * 127.5 * (1 + toward.y * 2 / 3), 3) << what;
            EXPECT_NEAR(color.b, 0.6 * 0.4 * 127.5 * (1 + toward.z * 2 / 3), 3) << what;
        }
    }
}

TEST_F(CanvasBackendSkyTest, LightIsAddedToTheOthers)
{
    fillSky([](Vec3d) { return Vec3d{0.6, 0.2, -0.2}; }); // 204, 153, 102
    StaticMesh mesh{*loader, square(-50, -30, 100, 0, Color(100, 100, 100))};
    auto draw = [&](double amount, const MeshLook& look) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 0, 1000}, Color(128, 128, 128));
        canvas->setSkyLight(amount);
        canvas->drawMesh(mesh, model, look);
        finish();
        return at(70, 30);
    };
    canvas->setSky(*sky);
    for (const MeshLook& look : {MeshLook{}, MeshLook{.roughness = 0.6}, MeshLook{.roughness = 0.6, .metal = 0.5}}) {
        Color without = draw(0, look);
        for (double amount : {0.5, 1.0, 2.0}) {
            double part = 0.4 * amount * 100 / 255 * (1 - look.metal.value_or(0));
            Color with = draw(amount, look);
            EXPECT_NEAR(with.r - without.r, 204 * part, 1.5) << amount;
            EXPECT_NEAR(with.g - without.g, 153 * part, 1.5) << amount;
            EXPECT_NEAR(with.b - without.b, 102 * part, 1.5) << amount;
        }
    }

    // It has no light without a sky. Without a material, no light is the same as no sky.
    Color noLight = draw(0, {});
    canvas->clearSky();
    EXPECT_EQ(draw(1, {}), noLight);
}

TEST_F(CanvasBackendSkyTest, OnlyMaterialsReflectIt)
{
    canvas->setSkyLight(0);
    StaticMesh mesh{*loader, square(-50, -30, 100, 0, Color(128, 128, 128))};
    auto draw = [&](bool hasSky, bool glows) {
        canvas->beginFrame(100, 60);
        if (hasSky) {
            canvas->setSky(*sky);
        }
        else {
            canvas->clearSky();
        }
        canvas->drawMesh(mesh, model, {.glows = glows});
        finish();
        return pixels;
    };
    for (bool glows : {false, true}) {
        auto without = draw(false, glows);
        EXPECT_TRUE(draw(true, glows) == without) << glows;
    }
}

TEST_F(CanvasBackendSkyTest, EachPartOfTheWindowHasItsOwn)
{
    canvas->setSky(*sky);
    canvas->setViewport(0, 0, 50, 60);
    drawSquare(0, 0, 1, 0, BLACK);
    canvas->setViewport(50, 0, 50, 60);
    canvas->setCameraParams({0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 1, 100);
    drawSquare(0, 0, 1, -50, BLACK);
    finish();
    // The picture is squeezed to half of its width
    expectNear(at(24, 32), Vec3d{-1, -2.5, -10}.unit(), 4, "left");
    expectNear(at(75, 32), Vec3d{10, -2.5, 1}.unit(), 4, "right");
}

// The light comes from the left. It moves the shadow of a small square in front of a wall to the
// right, where it's from 5 to 15 right of the middle and from 5 below it to 5 above.
class CanvasBackendShadowTest : public CanvasBackend3dTest
{
protected:
    void SetUp() override
    {
        CanvasBackend3dTest::SetUp();
        if (!IsSkipped()) {
            canvas->setLightParams({-40, 0, 20}, WHITE);
            canvas->setShadowDistance(60);
        }
    }

    void drawWall() { drawSquare(-50, -50, 100, 0, WHITE); }

    // How bright the wall is where the shadow should be
    int inShadow() const { return at(61, 30).r; }

    void expectShadow()
    {
        EXPECT_NEAR(inShadow(), 25, 1); // 0.1
        EXPECT_NEAR(at(61, 27).r, 25, 1);
        EXPECT_NEAR(at(61, 33).r, 25, 1);
        for (auto [x, y] : {std::pair{40, 30}, {69, 30}, {61, 22}, {61, 38}}) {
            EXPECT_GT(at(x, y).r, 60) << x << ", " << y;
        }
    }

    std::vector<Color> pictureWith(double shadowDistance, const std::function<void()>& drawShapes)
    {
        canvas->beginFrame(100, 60);
        canvas->setShadowDistance(shadowDistance);
        drawShapes();
        finish();
        return pixels;
    }
};

TEST_F(CanvasBackendShadowTest, TrianglesAndMeshesCastShadowsInAnyOrder)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-4, -4, 8, 4, RED)};
    StaticMesh wall{loader, square(-50, -50, 100, 0, WHITE)};
    drawSquare(-4, -4, 8, 4, RED);
    drawWall();
    finish();
    expectShadow();
    EXPECT_GT(at(50, 30).r, 60); // no shadow on itself

    canvas->beginFrame(100, 60);
    canvas->drawMesh(wall, model);
    canvas->drawMesh(mesh, model);
    finish();
    expectShadow();
    EXPECT_GT(at(50, 30).r, 60);
}

TEST_F(CanvasBackendShadowTest, LightFromAboveMakesThemLower)
{
    canvas->setLightParams({0, 40, 20}, WHITE);
    drawWall();
    drawSquare(-4, -4, 8, 4, RED);
    finish();
    EXPECT_NEAR(at(50, 41).r, 25, 1);
    EXPECT_GT(at(50, 19).r, 60);
    EXPECT_GT(at(39, 30).r, 60);
    EXPECT_GT(at(61, 30).r, 60);
}

TEST_F(CanvasBackendShadowTest, OnlyIfTheProgramTurnsThemOn)
{
    auto drawShapes = [&] {
        drawWall();
        drawSquare(-4, -4, 8, 4, RED);
    };
    pictureWith(0, drawShapes);
    EXPECT_GT(inShadow(), 60);
    pictureWith(60, drawShapes);
    EXPECT_NEAR(inShadow(), 25, 1);
    pictureWith(0, drawShapes);
    EXPECT_GT(inShadow(), 60);
}

TEST_F(CanvasBackendShadowTest, MapSizeCanChange)
{
    auto drawShapes = [&] {
        drawWall();
        drawSquare(-4, -4, 8, 4, RED);
    };
    for (int size : {ShadowMapSize / 2, ShadowMapSize, 0, ShadowMapSize / 2}) {
        canvas->setShadowMapSize(size);
        pictureWith(60, drawShapes);
        if (size > 0) {
            expectShadow();
        }
        else {
            EXPECT_GT(inShadow(), 60);
        }
    }
}

TEST_F(CanvasBackendShadowTest, WorksWithoutSmoothEdges)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-4, -4, 8, 4, RED)};
    for (bool smooth : {true, false, true, false}) {
        canvas->setSmoothEdges(smooth);
        pictureWith(60, [&] {
            canvas->rect({0, 0}, 100, 60, TRANSPARENT, BLUE); // the wall is in front of it
            drawWall();
            canvas->drawMesh(mesh, model);
            canvas->rect({0, 0}, 5, 5, TRANSPARENT, GREEN);
        });
        expectShadow();
        EXPECT_GT(at(50, 30).r, 60);
        EXPECT_EQ(at(50, 30).b, 0);
        EXPECT_EQ(at(2, 2), GREEN);
    }
}

TEST_F(CanvasBackendShadowTest, TheBackOfAShapeBlocksLightToo)
{
    auto away = square(-4, -4, 8, 4, RED);
    std::swap(away.indices[1], away.indices[2]);
    std::swap(away.indices[4], away.indices[5]);
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, away};
    drawWall();
    canvas->drawMesh(mesh, model);
    finish();
    EXPECT_GT(at(50, 30).b, 60); // the camera doesn't see it
    expectShadow();
}

TEST_F(CanvasBackendShadowTest, OnlySolidShapesWithoutGlowCastShadows)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-4, -4, 8, 4, RED)};
    for (auto& look : {MeshLook{.tint = Color(255, 255, 255, 200)}, MeshLook{.glows = true}}) {
        canvas->beginFrame(100, 60);
        drawWall();
        canvas->drawMesh(mesh, model, look);
        finish();
        EXPECT_GT(inShadow(), 60);
    }
    canvas->beginFrame(100, 60);
    drawWall();
    drawSquare(-4, -4, 8, 4, Color(255, 0, 0, 200));
    canvas->line3d({0, -4, 4}, {0, 4, 4}, RED);
    finish();
    EXPECT_GT(inShadow(), 60);
}

TEST_F(CanvasBackendShadowTest, NoShadowFallsOnGlowingShapes)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh wall{loader, square(-50, -50, 100, 0, WHITE)};
    canvas->drawMesh(wall, model, {.glows = true});
    drawSquare(-4, -4, 8, 4, RED);
    finish();
    EXPECT_EQ(inShadow(), 255);
}

TEST_F(CanvasBackendShadowTest, ShapesOutOfViewCastShadows)
{
    // It is behind the camera, but between the light and the wall
    canvas->setLightParams({0, 0, 40}, WHITE);
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-4, -4, 8, 20, RED)}; // its shadow is twice as large
    drawWall();
    canvas->drawMesh(mesh, model);
    finish();
    EXPECT_NEAR(at(50, 30).r, 25, 1);
    EXPECT_NEAR(at(56, 24).r, 25, 1);
    EXPECT_GT(at(60, 30).r, 100);
    EXPECT_GT(at(50, 20).r, 100);
}

TEST_F(CanvasBackendShadowTest, BentMeshesCastTheirOwnShadows)
{
    TriangularMesh<SkinnedVertex> bent;
    auto flat = square(-4, -4, 8, 4, RED);
    for (auto& corner : flat.vertices) {
        bent.vertices.push_back({corner, {0, 0, 0, 0}, {1, 0, 0, 0}});
    }
    bent.indices = flat.indices;
    CanvasImageLoader images{backend()};
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, bent, Image{images, 1, 1, WHITE}};

    // The first copy moves out of the way
    BoneMatrix stays{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    BoneMatrix away = stays;
    away[12] = -30;
    drawWall();
    canvas->drawMesh(mesh, model, {.bones = std::span{&away, 1}});
    canvas->drawMesh(mesh, model, {.bones = std::span{&stays, 1}});
    finish();
    expectShadow();
}

TEST_F(CanvasBackendShadowTest, ShadowsEndAtTheirDistance)
{
    auto drawShapes = [&] {
        drawWall();
        drawSquare(-4, -4, 8, 4, RED);
    };
    pictureWith(0, drawShapes);
    int lit = inShadow();
    pictureWith(14, drawShapes); // the shadow is 15 from the camera
    EXPECT_EQ(inShadow(), lit);
    pictureWith(15.7, drawShapes);
    EXPECT_GT(inShadow(), 30);
    EXPECT_LT(inShadow(), lit - 5);
}

// The map isn't as fine as the picture, so a surface could end up with stripes from its own shadow
TEST_F(CanvasBackendShadowTest, SurfacesDontShadeThemselves)
{
    CanvasMeshLoader loader{backend()};
    StaticMesh mesh{loader, square(-30, -30, 60, 0, WHITE)};
    std::mt19937 random{1};
    std::uniform_real_distribution<float> angle{-1.4f, 1.4f};
    std::uniform_real_distribution<double> place{-60, 60};
    for (int i = 0; i < 100; i++) {
        mat4x4 turned;
        mat4x4_rotate_X(turned, model, angle(random));
        mat4x4_rotate_Y(turned, turned, angle(random));
        Vec3d light{place(random), place(random), 70 + place(random)};
        auto drawShapes = [&] {
            canvas->setLightParams(light, WHITE);
            canvas->drawMesh(mesh, turned);
        };
        auto without = pictureWith(0, drawShapes);
        auto with = pictureWith(100, drawShapes);
        int numDarker = 0;
        for (size_t p = 0; p < with.size(); p++) {
            numDarker += with[p].r + 2 < without[p].r;
        }
        EXPECT_EQ(numDarker, 0) << "picture " << i;
    }
}

TEST_F(CanvasBackendShadowTest, StaySharpNearTheCameraWithALargeDistance)
{
    canvas->setLightParams({-8000, 0, 4000}, WHITE);
    auto drawShapes = [&] {
        drawWall();
        drawSquare(-4, -1, 2, 4, RED); // its shadow is from 4 to 6 right of the middle
    };
    for (double distance : {60, 800}) {
        pictureWith(distance, drawShapes);
        EXPECT_NEAR(at(54, 30).r, 25, 5) << distance;
        EXPECT_GT(at(58, 30).r, 60) << distance;
    }
}

// The light has three views, and shadows go on from one to the next without a gap
TEST_F(CanvasBackendShadowTest, HaveNoGapsFromNearToFar)
{
    CameraParams camera;
    camera.camera = {0, 5, 0};
    camera.target = {0, 5, -10};
    camera.near = 1;
    camera.far = 1000;
    canvas->setCameraParams(camera);
    canvas->setLightParams({-2000, 1000, 0}, WHITE);
    pictureWith(400, [&] {
        // A floor, and a wall to the left whose shadow is 16 wide
        canvas->polygon3d({{-200, 0, 10}, {200, 0, 10}, {200, 0, -600}, {-200, 0, -600}}, TRANSPARENT, WHITE);
        canvas->polygon3d({{-8, 0, 10}, {-8, 0, -600}, {-8, 8, -600}, {-8, 8, 10}}, TRANSPARENT, WHITE);
    });
    double scale = 30 / std::tan(camera.fov / 2);
    int lit = at(static_cast<int>(50 + scale * 40 / 80), static_cast<int>(30 + scale * 5 / 80)).r;
    EXPECT_GT(lit, 60);
    // The views end at about 33 and 114 from the camera
    int numRows = 0;
    for (int y = 59; y > 30; y--) {
        double away = scale * 5 / (y + 0.5 - 30);
        if (away < 200) {
            EXPECT_NEAR(at(50, y).r, 25, 1) << away << " from the camera";
            numRows++;
        }
    }
    EXPECT_GT(numRows, 20);
}

TEST_F(CanvasBackendShadowTest, OnlyTheFirstCameraAndLightHaveShadows)
{
    drawWall();
    drawSquare(-4, -4, 8, 4, RED);
    canvas->setLightParams({-40, 0, 21}, WHITE);
    drawSquare(5, -10, 20, 0.1, WHITE); // on the wall where the shadow is
    finish();
    EXPECT_GT(inShadow(), 60);
}

// A light 5 in front of a square, which is 5 in front of a wall. The camera is as far from the wall
// as the light, but to the side, so it sees the shadow next to the square. All of that is turned
// and moved together, so the light shines in every direction.
class CanvasBackendLampTest : public CanvasBackendShadowTest
{
protected:
    enum class Kind { Triangles, Mesh, BentMesh };
    std::unique_ptr<CanvasImageLoader> images;
    std::unique_ptr<CanvasMeshLoader> loader;

    void SetUp() override
    {
        CanvasBackendShadowTest::SetUp();
        if (!IsSkipped()) {
            images = std::make_unique<CanvasImageLoader>(backend());
            loader = std::make_unique<CanvasMeshLoader>(backend());
        }
    }

    static Vec3d turned(const mat4x4& turn, Vec3d p)
    {
        const vec4 from = {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z), 1};
        vec4 to;
        mat4x4_mul_vec4(to, turn, from);
        return {to[0], to[1], to[2]};
    }

    void drawScene(const mat4x4& turn, Kind kind)
    {
        StaticMesh wall{*loader, square(-30, -30, 60, -10, WHITE)};
        auto blocker = square(-2, -2, 4, -5, RED);
        canvas->beginFrame(100, 60);
        CameraParams camera;
        camera.camera = turned(turn, {12, 0, 0});
        camera.target = turned(turn, {0, 0, -10});
        camera.up = turned(turn, {0, 1, 0}) - turned(turn, {0, 0, 0});
        camera.fov = 1;
        camera.near = 1;
        camera.far = 100;
        canvas->setCameraParams(camera);
        canvas->setLightParams(turned(turn, {0, 0, 0}), WHITE);
        canvas->drawMesh(wall, turn);
        switch (kind) {
        case Kind::Triangles: {
            auto writer = canvas->getTriangleWriter(2);
            for (auto index : blocker.indices) {
                auto corner = blocker.vertices[index];
                corner.pos = Vec3f{turned(turn, Vec3d{corner.pos})};
                writer->push(corner);
            }
            writer->finish();
            finish();
            break;
        }
        case Kind::Mesh: {
            StaticMesh mesh{*loader, blocker};
            canvas->drawMesh(mesh, turn);
            finish();
            break;
        }
        case Kind::BentMesh: {
            // Its bones move it from a place that is far away
            TriangularMesh<SkinnedVertex> bent;
            for (auto corner : blocker.vertices) {
                corner.pos.x += 200;
                bent.vertices.push_back({corner, {0, 0, 0, 0}, {1, 0, 0, 0}});
            }
            bent.indices = blocker.indices;
            StaticMesh mesh{*loader, bent, Image{*images, 1, 1, RED}};
            const BoneMatrix back{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -200, 0, 0, 1};
            canvas->drawMesh(mesh, turn, {.bones = std::span{&back, 1}});
            finish();
            break;
        }
        }
    }

    // The shadow goes 4 to each side of the wall's middle
    void expectShadowOnWall()
    {
        const Vec3d forward = Vec3d{-12, 0, -10}.unit();
        const Vec3d right{-forward.z, 0, forward.x};
        const double scale = 30 / std::tan(0.5); // pixels for a slope of 1
        int numDark = 0;
        for (int x = -6; x <= 14; x++) { // the square is in front of what is farther left
            for (int y = -9; y <= 9; y++) {
                if (std::max(std::abs(x), std::abs(y)) == 4) {
                    continue; // the edge
                }
                Vec3d fromCamera = Vec3d{static_cast<double>(x), static_cast<double>(y), -10} - Vec3d{12, 0, 0};
                double ahead = fromCamera.dot(forward);
                auto pixelX = static_cast<int>(50 + fromCamera.dot(right) / ahead * scale);
                auto pixelY = static_cast<int>(30 - y / ahead * scale);
                if (pixelX < 0 || pixelX >= 100 || pixelY < 0 || pixelY >= 60) {
                    continue;
                }
                bool isDark = std::max(std::abs(x), std::abs(y)) < 4;
                numDark += isDark;
                int brightness = at(pixelX, pixelY).b; // the square has none
                if (isDark) {
                    ASSERT_NEAR(brightness, 25, 1) << x << ", " << y;
                }
                else {
                    ASSERT_GT(brightness, 60) << x << ", " << y;
                }
            }
        }
        ASSERT_EQ(numDark, 49);
    }
};

TEST_F(CanvasBackendLampTest, CastsShadowsInEveryDirection)
{
    mat4x4 moved;
    mat4x4_translate(moved, 3, -2, 5);
    // Along each axis, and then in other directions, where the shadow is in several views
    std::vector<std::pair<float, float>> turns{{0, 0}, {0, 1.5708f}, {0, 3.1416f}, {0, -1.5708f}, {1.5708f, 0}, {-1.5708f, 0}, {0, 0.7854f}, {0.6155f, 0.7854f}};
    std::mt19937 random{1};
    std::uniform_real_distribution<float> angle{-3.1f, 3.1f};
    for (int i = 0; i < 40; i++) {
        turns.push_back({angle(random), angle(random)});
    }
    for (auto [x, y] : turns) {
        mat4x4 turn;
        mat4x4_rotate_X(turn, moved, x);
        mat4x4_rotate_Y(turn, turn, y);
        for (Kind kind : {Kind::Triangles, Kind::Mesh, Kind::BentMesh}) {
            SCOPED_TRACE(testing::Message() << x << ", " << y << ", kind " << static_cast<int>(kind));
            drawScene(turn, kind);
            expectShadowOnWall();
            if (HasFatalFailure()) {
                return;
            }
        }
    }
}

TEST_F(CanvasBackendLampTest, TakesTurnsWithALightOutside)
{
    auto drawWithLightOutside = [&] {
        canvas->beginFrame(100, 60);
        setCamera();
        canvas->setLightParams({-40, 0, 20}, WHITE);
        canvas->setShadowDistance(20);
        drawWall();
        drawSquare(-4, -4, 8, 4, RED);
        finish();
        expectShadow();
        return pixels;
    };
    auto before = drawWithLightOutside();
    canvas->setShadowDistance(60);
    drawScene(model, Kind::Mesh);
    expectShadowOnWall();
    EXPECT_EQ(drawWithLightOutside(), before);
}

class CanvasBackendCutOutTest : public CanvasBackendShadowTest
{
protected:
    std::optional<CanvasImageLoader> images;
    std::optional<CanvasMeshLoader>  loader;

    void SetUp() override
    {
        CanvasBackendShadowTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        if (!backend().hasCutOuts()) {
            GTEST_SKIP() << "it blends them";
        }
        images.emplace(backend());
        loader.emplace(backend());
        canvas->setShadowDistance(0);
        canvas->setLightParams({0, 0, 1000}, WHITE);
    }

    void TearDown() override
    {
        loader.reset();
        images.reset();
    }

    // The left half is there. What isn't has a color that should never show.
    Image half(int size = 8, Color there = WHITE)
    {
        Image image(*images, size, size, there, true);
        for (int y = 0; y < size; y++) {
            for (int x = size / 2; x < size; x++) {
                image.setPixel(x, y, Color(255, 0, 255, 0));
            }
        }
        image.updatePixels();
        return image;
    }

    // With the picture once instead of twice
    static TriangularMesh<Vertex3dUV> card(double left, double bottom, double size, double z, Color color = WHITE)
    {
        auto mesh = square(left, bottom, size, z, color);
        for (auto& vertex : mesh.vertices) {
            vertex.uv = Vec2f{vertex.uv.x / 2, vertex.uv.y / 2};
        }
        return mesh;
    }

    StaticMesh cutOut(const TriangularMesh<Vertex3dUV>& mesh, const Image& image, double cutOut = 0.5)
    {
        return StaticMesh{*loader, mesh, image, SurfaceMaps{.cutOut = cutOut}};
    }
};

TEST_F(CanvasBackendCutOutTest, OnlyWhatIsThereShowsAndHidesOthers)
{
    auto leaf = cutOut(card(-10, -10, 20, 1), half());
    for (bool smooth : {true, false}) {
        for (bool bright : {false, true}) {
            canvas->beginFrame(100, 60);
            canvas->setSmoothEdges(smooth);
            canvas->setBrightGlow(bright ? 1 : 0);
            canvas->drawMesh(leaf, model); // first, so it would hide the red square if it were blended
            drawSquare(-20, -20, 40, 0, RED);
            finish();
            EXPECT_GT(at(42, 30).g, 100) << smooth << bright;
            EXPECT_LE(at(57, 30).g, 5) << smooth << bright; // there can be a weak halo
            EXPECT_LE(at(57, 30).b, 5) << smooth << bright;
            EXPECT_GT(at(57, 30).r, 100) << smooth << bright;
            EXPECT_GT(at(32, 30).r, 100) << smooth << bright;
        }
        canvas->setBrightGlow(0);
    }
}

TEST_F(CanvasBackendCutOutTest, BothSidesShowWithTheLightThatFallsOnThem)
{
    canvas->setLightParams({0, 0, 1000}, WHITE); // behind the camera
    auto sheet = card(-10, -10, 20, 0);
    auto leaf = cutOut(sheet, half());
    canvas->drawMesh(leaf, model);
    finish();
    const int front = at(42, 30).r;
    EXPECT_GT(front, 200);

    // The same from behind: the light is on the side that the camera sees
    mat4x4 turned;
    mat4x4_rotate_Y(turned, model, 3.14159265f);
    canvas->beginFrame(100, 60);
    canvas->drawMesh(leaf, turned);
    finish();
    EXPECT_NEAR(at(57, 30).r, front, 2);
    EXPECT_EQ(at(42, 30), BLACK);

    // Some of the light comes through
    for (auto& matrix : {std::ref(model), std::ref(turned)}) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 0, -1000}, WHITE);
        canvas->drawMesh(leaf, matrix.get());
        finish();
        const int behind = at(&matrix.get() == &model ? 42 : 57, 30).r;
        EXPECT_LT(behind, front * 3 / 4);
        EXPECT_GT(behind, front / 4);
    }
}

TEST_F(CanvasBackendCutOutTest, NormalsAlongTheSurfaceStayTheSameOnBothSides)
{
    auto grass = card(-10, -10, 20, 0);
    for (auto& vertex : grass.vertices) {
        vertex.normal = Vec3f{0, 1, 0};
    }
    auto leaf = cutOut(grass, half());
    int front = 0;
    for (float turn : {0.0f, 3.14159265f}) {
        mat4x4 turned;
        mat4x4_rotate_Y(turned, model, turn);
        canvas->beginFrame(100, 60);
        canvas->setLightParams({0, 1000, 0}, WHITE);
        canvas->drawMesh(leaf, turned);
        finish();
        const int now = at(turn == 0 ? 42 : 57, 30).r;
        EXPECT_GT(now, 150);
        EXPECT_NEAR(now, turn == 0 ? now : front, 2);
        front = now;
    }
}

TEST_F(CanvasBackendCutOutTest, ShadowHasTheShapeOfThePicture)
{
    // The part that is there is as large as the other tests' square, and as much again isn't there
    auto leaf = cutOut(card(-4, -8, 16, 4, RED), half());
    canvas->setLightParams({-40, 0, 20}, WHITE);
    for (bool isThere : {true, false}) {
        canvas->beginFrame(100, 60);
        canvas->setShadowDistance(60);
        drawWall();
        if (isThere) {
            canvas->drawMesh(leaf, model);
        }
        finish();
        if (isThere) {
            EXPECT_NEAR(inShadow(), 25, 1);
        }
        else {
            EXPECT_GT(inShadow(), 60);
        }
        for (int x : {69, 74, 80}) { // from the part that isn't there
            EXPECT_GT(at(x, 30).r, 60) << isThere << " " << x;
        }
    }
}

TEST_F(CanvasBackendCutOutTest, ColorOfWhatIsNotThereDoesNotShowInTheDistance)
{
    // Every second pixel is there, so far away all of them are mixed
    Image image(*images, 256, 256, GREEN, true);
    fillCheckerboard(image, GREEN, Color(255, 0, 255, 0));
    auto leaf = cutOut(card(-10, -10, 20, 0), image, 0.4);
    canvas->drawMesh(leaf, model, {.glows = true});
    finish();
    EXPECT_GT(at(50, 30).g, 250);
    EXPECT_LT(at(50, 30).r, 3);
    EXPECT_LT(at(50, 30).b, 3);
}

TEST_F(CanvasBackendCutOutTest, WorksWithBonesHalosAndOcclusion)
{
    auto sheet = card(-10, -10, 20, 1);
    TriangularMesh<SkinnedVertex> bent;
    for (auto& vertex : sheet.vertices) {
        bent.vertices.push_back({vertex, {0, 0, 0, 0}, {1, 0, 0, 0}});
    }
    bent.indices = sheet.indices;
    auto image = half();
    StaticMesh skinned{*loader, bent, image, SurfaceMaps{.cutOut = 0.5}};
    auto plain = cutOut(sheet, image);
    const std::vector<BoneMatrix> bones{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

    auto pictureOf = [&](bool isSkinned) {
        canvas->beginFrame(100, 60);
        canvas->setLightParams({-40, 0, 20}, WHITE);
        canvas->setShadowDistance(60);
        canvas->setAmbientOcclusion(3);
        drawWall();
        MeshLook look{.tint = ORANGE, .glows = true};
        if (isSkinned) {
            look.bones = bones;
        }
        canvas->drawMesh(isSkinned ? skinned : plain, model, look);
        finish();
        return pixels;
    };
    auto withPlain = pictureOf(false);
    const Color nextToIt = at(54, 45);
    EXPECT_GT(nextToIt.r, nextToIt.b + 5); // the halo is around what is there
    EXPECT_GT(at(54, 30).r, at(58, 30).r - 5);
    EXPECT_EQ(withPlain, pictureOf(true));
}

TEST_F(CanvasBackendCutOutTest, CopiesInOneDrawLookLikeSeparateOnes)
{
    auto image = half();
    auto first = cutOut(card(-5, -5, 10, 0), image);
    auto second = cutOut(card(-5, -5, 10, 0, YELLOW), image, 0.8);
    StaticMesh solid{*loader, card(-5, -5, 10, 0, BLUE)};
    auto drawAll = [&](bool isSeparate) {
        canvas->beginFrame(100, 60);
        std::mt19937 random{5};
        for (int i = 0; i < 200; i++) {
            auto next = [&](int limit) { return static_cast<int>(random() % limit); };
            mat4x4_translate(model, static_cast<float>(next(100) - 50), static_cast<float>(next(60) - 30), -0.01f * static_cast<float>(next(1000)));
            const int which = next(3);
            canvas->drawMesh(which == 0 ? first : which == 1 ? second : solid, model);
            if (isSeparate) {
                canvas->resetClip(); // so the next one can't join
            }
        }
        finish();
        return pixels;
    };
    EXPECT_EQ(drawAll(true), drawAll(false));
}

class CanvasBackendHazeTest : public CanvasBackendSkyTest
{
protected:
    static constexpr Color Haze{0, 0, 200};

    void SetUp() override
    {
        CanvasBackendSkyTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        if (!backend().hasCutOuts()) {
            GTEST_SKIP() << "it has no haze yet"; // both came with the same back end
        }
        canvas->setBackground(Haze);
    }

    // The middle of a glowing square that is this far from the camera and fills the view
    Color middleAt(double distance, Color color = RED)
    {
        StaticMesh mesh{*loader, square(-400, -400, 800, 10 - distance, color)};
        canvas->drawMesh(mesh, model, {.glows = true});
        finish();
        return at(50, 30);
    }

    static void expectColor(Color actual, double r, double g, double b, const std::string& what = "")
    {
        EXPECT_NEAR(actual.r, r, 3) << what;
        EXPECT_NEAR(actual.g, g, 3) << what;
        EXPECT_NEAR(actual.b, b, 3) << what;
    }
};

TEST_F(CanvasBackendHazeTest, HalfIsLeftAtItsDistance)
{
    canvas->setHaze(30);
    for (double distance : {5, 30, 60, 90}) {
        canvas->beginFrame(100, 60);
        const double left = std::exp2(-distance / 30);
        expectColor(middleAt(distance), 255 * left, 0, 200 * (1 - left), std::to_string(distance));
    }
    canvas->beginFrame(100, 60);
    canvas->setHaze(0);
    EXPECT_EQ(middleAt(60), RED);
}

TEST_F(CanvasBackendHazeTest, IsThinnerHigherUp)
{
    // How much is left 40 away, with the camera and the shape this high
    auto leftAt = [&](double from, double to) {
        canvas->beginFrame(100, 60);
        canvas->setHaze(40, 20);
        CameraParams camera;
        camera.camera = {0, from, 0};
        camera.target = {0, to, -40};
        camera.up = {0, 1, 0};
        camera.fov = 0.01;
        camera.near = 1;
        camera.far = 1000;
        canvas->setCameraParams(camera);
        StaticMesh mesh{*loader, square(-50, to - 50, 100, -40, RED)};
        canvas->drawMesh(mesh, model, {.glows = true});
        finish();
        return at(50, 30).r / 255.0;
    };
    EXPECT_NEAR(leftAt(0, 0), 0.5, 0.01);
    EXPECT_NEAR(leftAt(20, 20), std::exp2(-0.5), 0.01);
    EXPECT_NEAR(leftAt(40, 40), std::exp2(-0.25), 0.01);
    EXPECT_NEAR(leftAt(-20, -20), 0.25, 0.01);
    EXPECT_NEAR(leftAt(-1e5, -1e5), 0, 0.01);
    EXPECT_NEAR(leftAt(1e5, 1e5), 1, 0.01);

    // Up a hill, step by step, and it's the same way down
    double haze = 0;
    for (int i = 0; i < 1000; i++) {
        haze += std::exp2(-(i + 0.5) * 30 / 1000 / 20) / 1000;
    }
    const double expected = std::exp2(-haze * std::hypot(30, 40) / 40);
    EXPECT_NEAR(leftAt(0, 30), expected, 0.01);
    EXPECT_NEAR(leftAt(30, 0), expected, 0.01);
}

TEST_F(CanvasBackendHazeTest, HasTheColorOfTheSkyBehindIt)
{
    canvas->setSky(*sky);
    canvas->setHaze(1); // so nothing of the shapes is left
    middleAt(50);
    for (int x : {10, 30, 50, 70, 90}) {
        const Vec3d above = towardPixel(x, 12);
        expectNear(at(x, 12), Vec3d{above.x, above.y + 0.12, above.z}.unit(), 5, "above the horizon");
        const Vec3d below = towardPixel(x, 35);
        expectNear(at(x, 35), Vec3d{below.x, 0.12, below.z}.unit(), 5, "below the horizon");
    }

    // The same with an exposure, which doesn't change the background color
    canvas->beginFrame(100, 60);
    canvas->setExposure(0.5);
    middleAt(50);
    const Vec3d above = towardPixel(50, 12);
    EXPECT_NEAR(at(50, 12).g, (127.5 + 127.5 * Vec3d{above.x, above.y + 0.12, above.z}.unit().y) / 2, 4);
    canvas->beginFrame(100, 60);
    canvas->clearSky();
    expectColor(middleAt(50), Haze.r, Haze.g, Haze.b);
}

TEST_F(CanvasBackendHazeTest, WorksForEveryKindOfShape)
{
    canvas->setHaze(1);
    canvas->setLightParams({0, 0, 1000}, WHITE);
    Image leaf{*images, 1, 1, ORANGE};
    const StaticMesh meshes[] = {StaticMesh{*loader, square(-10, -10, 20, -40, ORANGE)},
                                 StaticMesh{*loader, square(-10, -10, 20, -40, WHITE), leaf, SurfaceMaps{.cutOut = 0.5}}};
    for (bool smooth : {true, false}) {
        for (double brightGlow : {0, 1}) {
            for (auto& mesh : meshes) {
                for (auto& look : {MeshLook{}, MeshLook{.glows = true}, MeshLook{.roughness = 0.2, .metal = 1}, MeshLook{.tint = Color(255, 255, 255, 100)}}) {
                    canvas->setSmoothEdges(smooth);
                    canvas->beginFrame(100, 60);
                    canvas->setBrightGlow(brightGlow);
                    canvas->drawMesh(mesh, model, look);
                    canvas->line3d({-30, 5, -40}, {30, 5, -40}, YELLOW);
                    finish();
                    for (auto& pixel : pixels) {
                        ASSERT_NEAR(pixel.r, Haze.r, 1);
                        ASSERT_NEAR(pixel.g, Haze.g, 1);
                        ASSERT_NEAR(pixel.b, Haze.b, 1);
                    }
                }
            }
        }
    }
}

class CanvasBackendLayersTest : public CanvasBackendShadowTest
{
protected:
    std::optional<CanvasImageLoader> images;
    std::optional<CanvasMeshLoader>  loader;

    void SetUp() override
    {
        CanvasBackendShadowTest::SetUp();
        if (IsSkipped()) {
            return;
        }
        if (!backend().hasLayers()) {
            GTEST_SKIP() << "it only shows the first picture";
        }
        images.emplace(backend());
        loader.emplace(backend());
        canvas->setShadowDistance(0);
    }

    void TearDown() override
    {
        loader.reset();
        images.reset();
    }

    Image plain(Color color) { return Image(*images, 1, 1, color); }

    // The middle of a square with this much of each layer
    Color middleOf(const Image& first, const std::vector<Image>& layers, Vec4f amounts, const MeshLook& look = {.glows = true})
    {
        auto mesh = square(-20, -20, 40, 0, WHITE);
        for (auto& vertex : mesh.vertices) {
            vertex.color = amounts;
        }
        SurfaceMaps maps;
        std::ranges::copy(layers, maps.layers.begin());
        StaticMesh ground{*loader, mesh, first, maps};
        canvas->beginFrame(100, 60);
        canvas->drawMesh(ground, model, look);
        finish();
        return at(50, 30);
    }

    static void expectColor(Color actual, Color expected, const std::string& what = "")
    {
        EXPECT_NEAR(actual.r, expected.r, 3) << what;
        EXPECT_NEAR(actual.g, expected.g, 3) << what;
        EXPECT_NEAR(actual.b, expected.b, 3) << what;
    }
};

TEST_F(CanvasBackendLayersTest, EachShowsWhereItIs)
{
    Image first = plain(RED);
    std::vector<Image> layers{plain(GREEN), plain(BLUE), plain(Color(200, 200, 0))};
    expectColor(middleOf(first, layers, Vec4f{0.0f, 0.0f, 0.0f, 1.0f}), RED);
    expectColor(middleOf(first, layers, Vec4f{1.0f, 0.0f, 0.0f, 1.0f}), GREEN);
    expectColor(middleOf(first, layers, Vec4f{0.0f, 1.0f, 0.0f, 1.0f}), BLUE);
    expectColor(middleOf(first, layers, Vec4f{0.0f, 0.0f, 1.0f, 1.0f}), Color(200, 200, 0));
    expectColor(middleOf(first, {layers[0]}, Vec4f{0.0f, 0.0f, 0.0f, 1.0f}), RED, "the others can be missing");
}

TEST_F(CanvasBackendLayersTest, TheBrighterOneShowsFirst)
{
    expectColor(middleOf(plain(RED), {plain(BLUE)}, Vec4f{0.5f, 0.0f, 0.0f, 1.0f}), Color(128, 0, 128), "equally bright");
    Image dark = plain(Color(40, 40, 40));
    Image bright = plain(WHITE);
    expectColor(middleOf(dark, {bright}, Vec4f{0.5f, 0.0f, 0.0f, 1.0f}), WHITE);
    expectColor(middleOf(bright, {dark}, Vec4f{0.5f, 0.0f, 0.0f, 1.0f}), WHITE);
    expectColor(middleOf(bright, {dark}, Vec4f{1.0f, 0.0f, 0.0f, 1.0f}), Color(40, 40, 40), "but not where there is none of it");
}

TEST_F(CanvasBackendLayersTest, ABrightOneStartsWithoutAnEdge)
{
    // Between two dark ones, where neither is much higher than the bright one
    Image dark = plain(BLACK);
    expectColor(middleOf(dark, {dark, plain(WHITE)}, Vec4f{0.5f, 0.0f, 0.0f, 1.0f}), BLACK);
    expectColor(middleOf(dark, {dark, plain(WHITE)}, Vec4f{0.49f, 0.02f, 0.0f, 1.0f}), BLACK);
}

TEST_F(CanvasBackendLayersTest, TheTintChangesTheColorAndNotTheAmounts)
{
    const Color gray(100, 100, 100);
    expectColor(middleOf(plain(RED), {plain(WHITE)}, Vec4f{1.0f, 0.0f, 0.0f, 1.0f}, {.tint = gray, .glows = true}), gray);
    expectColor(middleOf(plain(WHITE), {plain(RED)}, Vec4f{0.0f, 0.0f, 0.0f, 1.0f}, {.tint = gray, .glows = true}), gray);

    // And light falls on them as on any other color
    canvas->setLightParams({0, 0, 1000}, WHITE);
    const Color lit = middleOf(plain(RED), {plain(WHITE)}, Vec4f{1.0f, 0.0f, 0.0f, 1.0f}, {});
    EXPECT_GT(lit.r, 200);
    EXPECT_EQ(lit.r, lit.g);
}

TEST_F(CanvasBackendLayersTest, APictureIsMixedWithALargerCopyOfItself)
{
    // Stripes that are only a few pixels wide. Without the larger copy, all of them would look the same.
    Image stripes(*images, 8, 8, WHITE, true);
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 4; x++) {
            stripes.setPixel(x, y, BLACK);
        }
    }
    stripes.updatePixels();
    auto mesh = square(-20, -20, 40, 0, WHITE);
    for (auto& vertex : mesh.vertices) {
        vertex.color = Vec4f{0.0f, 0.0f, 0.0f, 1.0f};
        vertex.uv = Vec2f{(vertex.pos.x + 20) / 4, (vertex.pos.y + 20) / 4}; // 10 copies
    }
    auto howUneven = [&](const SurfaceMaps& maps) {
        StaticMesh ground{*loader, mesh, stripes, maps};
        canvas->beginFrame(100, 60);
        canvas->drawMesh(ground, model, {.glows = true});
        finish();
        // The average of each copy of the picture
        int darkest = 255, brightest = 0;
        for (int left = 34; left + 8 <= 66; left++) {
            int sum = 0;
            for (int x = left; x < left + 8; x++) {
                sum += at(x, 30).r;
            }
            darkest = std::min(darkest, sum / 8);
            brightest = std::max(brightest, sum / 8);
        }
        return brightest - darkest;
    };
    SurfaceMaps layered;
    layered.layers[0] = stripes;
    EXPECT_GT(howUneven(layered), howUneven({}) + 20);
}

// A white pole that is 4 wide and 40 high, and bends in the wind
class CanvasBackendWindTest : public CanvasBackend3dTest
{
protected:
    std::unique_ptr<CanvasMeshLoader> loader;
    std::optional<StaticMesh> pole;
    MeshLook look{.glows = true, .glowAmount = 0, .sway = 1};

    void SetUp() override
    {
        CanvasBackend3dTest::SetUp();
        if (!IsSkipped()) {
            loader = std::make_unique<CanvasMeshLoader>(backend());
            pole.emplace(*loader, poleAt(0, 0));
        }
    }
    void TearDown() override
    {
        pole.reset();
        loader.reset();
        CanvasBackend3dTest::TearDown();
    }

    static TriangularMesh<Vertex3dUV> poleAt(double x, double z)
    {
        TriangularMesh<Vertex3dUV> mesh;
        for (uint32_t row = 0; row <= 20; row++) {
            for (double side : {-2, 2}) {
                mesh.vertices.push_back(Vertex3dUV{Vec3d{x + side, -20.0 + 2 * row, z}, Vec3d{0, 0, 1}, WHITE, Vec2f{0.5f, 0.5f}});
            }
            if (row > 0) {
                const uint32_t i = 2 * row;
                mesh.indices.insert(mesh.indices.end(), {i - 2, i - 1, i + 1, i - 2, i + 1, i});
            }
        }
        return mesh;
    }

    std::vector<Color> pictureOf(const StaticMesh& mesh, double seconds = 0)
    {
        canvas->beginFrame(100, 60, seconds);
        canvas->drawMesh(mesh, model, look);
        finish();
        return pixels;
    }

    // The first column where a row of the picture is white, or dark for a shadow
    int firstIn(int y, bool isDark = false) const
    {
        for (int x = 0; x < 100; x++) {
            if (isDark ? at(x, y).r < 40 : at(x, y).r > 128) {
                return x;
            }
        }
        return 100;
    }
};

TEST_F(CanvasBackendWindTest, BendsThingsButNotTheirFeet)
{
    constexpr int Top = 15, Middle = 30, Foot = 49;
    const auto still = pictureOf(*pole);
    EXPECT_EQ(firstIn(Top), 48);

    for (double speed : {40, -40}) {
        canvas->setWind({speed, 100, 0}); // up does nothing
        int least = 100, most = 0, mostInMiddle = 0;
        for (int i = 0; i < 20; i++) {
            pictureOf(*pole, 0.5);
            const int top = (firstIn(Top) - 48) * (speed > 0 ? 1 : -1);
            const int middle = (firstIn(Middle) - 48) * (speed > 0 ? 1 : -1);
            least = std::min(least, top);
            most = std::max(most, top);
            mostInMiddle = std::max(mostInMiddle, middle);
            EXPECT_GE(top, middle);
            EXPECT_GE(middle, 0);
            EXPECT_NEAR(firstIn(Foot), 48, 1);
        }
        EXPECT_GE(least, 1);
        EXPECT_LE(most, 13);
        EXPECT_GE(most, least + 2); // it swings
        EXPECT_GT(most, 2 * mostInMiddle);
    }

    look.sway = 0;
    EXPECT_EQ(pictureOf(*pole), still);
    look.sway = 1;
    canvas->setWind({0, 0, 0});
    EXPECT_EQ(pictureOf(*pole), still);
}

TEST_F(CanvasBackendWindTest, GoesOnWithoutAJumpWhenTheTimeStartsOver)
{
    canvas->setWind({10, 0, -20});
    const auto before = pictureOf(*pole, 3);
    pictureOf(*pole, 20);
    EXPECT_NE(pixels, before);
    EXPECT_EQ(pictureOf(*pole, CanvasWind::TimePeriod - 20), before);
}

TEST_F(CanvasBackendWindTest, ShowsWhatBendsIntoTheView)
{
    // Out of view without wind, because it's just left of where the view ends
    StaticMesh outside{*loader, poleAt(-53, 0)};
    pictureOf(outside);
    EXPECT_EQ(firstIn(15), 100);
    canvas->setWind({60, 0, 0});
    pictureOf(outside);
    EXPECT_LT(firstIn(15), 20);
    EXPECT_EQ(firstIn(49), 100);
}

TEST_F(CanvasBackendWindTest, ShadowsMoveToo)
{
    StaticMesh near{*loader, poleAt(0, 4)};
    StaticMesh wall{*loader, square(-50, -50, 100, 0, WHITE)};
    look.glows = false;
    canvas->setLightParams({-40, 0, 20}, WHITE);
    canvas->setShadowDistance(60);
    auto shadowAt = [&](int y) {
        canvas->beginFrame(100, 60);
        canvas->drawMesh(wall, model);
        canvas->drawMesh(near, model, look);
        finish();
        return firstIn(y, true);
    };
    const int top = shadowAt(15);
    const int foot = shadowAt(49);
    EXPECT_LT(top, 100);
    canvas->setWind({20, 0, 0});
    EXPECT_GE(shadowAt(15), top + 2);
    EXPECT_NEAR(shadowAt(49), foot, 1);
}

TEST_F(CanvasBackendWindTest, LeavesAlsoShake)
{
    if (!backend().hasCutOuts()) {
        GTEST_SKIP() << "it has no cut-outs yet";
    }
    CanvasImageLoader images{backend()};
    const Image white(images, 4, 4, WHITE);
    StaticMesh plain{*loader, poleAt(0, 0), white};
    StaticMesh leaf{*loader, poleAt(0, 0), white, SurfaceMaps{.cutOut = 0.5}};
    EXPECT_EQ(pictureOf(leaf), pictureOf(plain));
    canvas->setWind({60, 0, 0});
    EXPECT_NE(pictureOf(leaf), pictureOf(plain));
}

// ------------------------------------------------------------ flat pictures

class CanvasBackendFarPictureTest : public CanvasBackend3dTest
{
protected:
    static constexpr int   Size = 16; // of all pictures together
    static constexpr float Radius = 10;

    std::unique_ptr<CanvasImageLoader> images;
    std::unique_ptr<CanvasMeshLoader>  loader;
    MeshLook look{.glows = true, .glowAmount = 0, .farPicture = {.radius = Radius, .isThis = true}};

    void SetUp() override
    {
        CanvasBackend3dTest::SetUp();
        if (!IsSkipped()) {
            if (!backend().hasCutOuts()) {
                GTEST_SKIP() << "it has no cut-outs yet";
            }
            images = std::make_unique<CanvasImageLoader>(backend());
            loader = std::make_unique<CanvasMeshLoader>(backend());
        }
    }
    void TearDown() override
    {
        loader.reset();
        images.reset();
        CanvasBackend3dTest::TearDown();
    }

    // colorOf says what color each of the 16 pictures is
    Image pictures(const std::function<Color(int)>& colorOf)
    {
        std::vector<Color> colors;
        for (int y = 0; y < Size; y++) {
            for (int x = 0; x < Size; x++) {
                colors.push_back(colorOf(y / 4 * 4 + x / 4));
            }
        }
        return {*images, Size, Size, colors, true};
    }

    StaticMesh card(const Image& colors, std::optional<Image> bumps = {})
    {
        return {*loader, square(-Radius, -Radius, 2 * Radius, 0, WHITE, 1), colors, SurfaceMaps{.bumps = bumps, .cutOut = 0.5}};
    }

    void lookFrom(double angle)
    {
        CameraParams camera;
        camera.camera = {10 * std::sin(angle), 0, 10 * std::cos(angle)};
        camera.fov = 2 * std::atan(3.0);
        camera.near = 1;
        camera.far = 100;
        canvas->setCameraParams(camera);
    }

    void drawCopy(const StaticMesh& mesh)
    {
        MeshCopy copy;
        mat4x4_dup(copy.modelMatrix, model);
        const CopiesArea area{.numCopies = 1, .center = {0, 0, 0}, .halfSize = {2 * Radius, 2 * Radius, 2 * Radius}, .largestScale = 1};
        canvas->drawCopies(mesh, std::span{&copy, 1}, std::span{&area, 1}, look);
    }
};

TEST_F(CanvasBackendFarPictureTest, TurnsToTheCameraAndShowsThatSide)
{
    auto colorOf = [](int number) { return Color(15 * number, 255 - 15 * number, 100); };
    StaticMesh mesh = card(pictures(colorOf));
    auto expectSide = [&](int number) {
        for (int x : {42, 50, 57}) {
            EXPECT_NEAR(at(x, 30).r, colorOf(number).r, 2) << number;
            EXPECT_NEAR(at(x, 30).g, colorOf(number).g, 2) << number;
        }
        EXPECT_EQ(at(38, 30), at(0, 0));
        EXPECT_EQ(at(62, 30), at(0, 0));
    };
    for (int number = 0; number < 16; number++) {
        for (double nextTo : {-0.15, 0.0, 0.15}) {
            canvas->beginFrame(100, 60);
            lookFrom(number * std::numbers::pi / 8 + nextTo);
            drawCopy(mesh);
            finish();
            expectSide(number);
        }
    }

    // It's the same if the copy is turned the other way
    canvas->beginFrame(100, 60);
    lookFrom(0);
    mat4x4 still;
    mat4x4_dup(still, model);
    mat4x4_rotate_Y(model, still, static_cast<float>(std::numbers::pi / 2));
    drawCopy(mesh);
    finish();
    expectSide(12);
}

TEST_F(CanvasBackendFarPictureTest, ShadowIsFromThePictureThatTheLightSees)
{
    // The light comes from the right, and only that picture isn't empty
    StaticMesh mesh = card(pictures([](int number) { return number == 3 ? WHITE : Color(0, 0, 0, 0); }));
    StaticMesh wall{*loader, square(-50, -50, 100, -12, WHITE)};
    canvas->setLightParams({400, 0, 120}, WHITE);
    canvas->setShadowDistance(90);
    look.glows = false;
    auto draw = [&](bool hasCard) {
        canvas->beginFrame(100, 60);
        lookFrom(0);
        canvas->drawMesh(wall, model);
        if (hasCard) {
            drawCopy(mesh);
        }
        finish();
        return pixels;
    };
    const auto without = draw(false);
    const auto with = draw(true);
    int        numDark = 0;
    for (size_t i = 0; i < with.size(); i++) {
        numDark += with[i].r < without[i].r / 2 ? 1 : 0;
    }
    EXPECT_GT(numDark, 30);
}

TEST_F(CanvasBackendFarPictureTest, OnlyWhatIsInFrontGetsLight)
{
    const Image white = pictures([](int) { return WHITE; });
    StaticMesh  front = card(white, pictures([](int) { return Color(128, 128, 255, 255); }));
    StaticMesh  back = card(white, pictures([](int) { return Color(128, 128, 255, 0); }));
    canvas->setLightParams({300, 0, 300}, WHITE);
    canvas->setShadowDistance(90);
    look.glows = false;
    auto brightness = [&](const StaticMesh& mesh) {
        canvas->beginFrame(100, 60);
        lookFrom(0);
        drawCopy(mesh);
        finish();
        return int{at(50, 30).r};
    };
    EXPECT_GT(brightness(front), 2 * brightness(back));
}

TEST_F(CanvasBackendFarPictureTest, FadesInWithoutAGap)
{
    StaticMesh solid{*loader, square(-Radius, -Radius, 2 * Radius, 0, RED)};
    StaticMesh mesh = card(pictures([](int) { return BLUE; }));
    for (bool isSmooth : {true, false}) {
        canvas->setSmoothEdges(isSmooth);
        double before = 0;
        for (double detail : {4.65, 4.25, 3.9}) { // as if they were 93, 85 and 78 pixels wide
            canvas->setFarDetail(detail);
            canvas->beginFrame(100, 60);
            lookFrom(0);
            for (bool isThis : {false, true}) {
                look.farPicture.isThis = isThis;
                drawCopy(isThis ? mesh : solid);
            }
            finish();
            double blue = 0;
            for (int y = 22; y < 38; y++) {
                for (int x = 42; x < 58; x++) {
                    EXPECT_GE(at(x, y).r + at(x, y).b, 250);
                    EXPECT_EQ(at(x, y).g, 0);
                    blue += at(x, y).b / 255.0 / (16 * 16);
                }
            }
            const double part = (1 / (20 * detail) - 1.0 / 96) / (1.0 / 76 - 1.0 / 96);
            EXPECT_NEAR(blue, part, 0.06) << isSmooth;
            EXPECT_GT(blue, before);
            before = blue;
        }
    }
}

// Its own shadow in the map is flat, and would make everything behind its middle dark
TEST_F(CanvasBackendFarPictureTest, GetsDarkerWithTheWayThroughIt)
{
    StaticMesh mesh = card(pictures([](int) { return WHITE; }), pictures([](int) { return Color(128, 128, 255, 128); }));
    canvas->setLightParams({400, 0, 120}, WHITE); // from the right
    canvas->setShadowDistance(90);
    look.glows = false;
    canvas->beginFrame(100, 60);
    lookFrom(0);
    drawCopy(mesh);
    finish();
    EXPECT_GT(at(58, 30).r, 2 * at(42, 30).r);
    for (int x = 42; x < 58; x++) {
        EXPECT_GE(at(x + 1, 30).r + 1, at(x, 30).r) << x;
        EXPECT_LT(at(x + 1, 30).r - at(x, 30).r, 40) << x; // without a line
    }

    // Something else between it and the light still makes it dark
    StaticMesh wall{*loader, square(-25, -25, 50, 0, WHITE)};
    const int  without = at(55, 30).r;
    mat4x4     turned;
    mat4x4_translate(turned, 30, 0, 9);
    mat4x4_rotate_Y(turned, turned, 1.28f);
    canvas->beginFrame(100, 60);
    lookFrom(0);
    canvas->drawMesh(wall, turned);
    drawCopy(mesh);
    finish();
    EXPECT_LT(at(55, 30).r, without / 2);
}

TEST_F(CanvasBackendFarPictureTest, MarkerIsAboveItAndBehindWhatIsInFront)
{
    StaticMesh  mesh = card(pictures([](int) { return BLUE; }));
    StaticMesh  wall{*loader, square(-20, -20, 40, 5, RED, 1)};
    const Color yellow = DetailMarkers::colorOf(DetailMarkers::FarPicture);
    auto        numYellow = [&](bool isShown, bool hasWall) {
        canvas->setShowDetail(isShown);
        canvas->beginFrame(100, 60);
        canvas->setHaze(3); // it doesn't change the marker's color
        lookFrom(0);
        drawCopy(mesh);
        if (hasWall) {
            canvas->drawMesh(wall, model);
        }
        canvas->rect({0, 0}, 49, 60, GREEN, GREEN); // what is drawn later covers its left half
        finish();
        int number = 0;
        for (int y = 0; y < 30; y++) {
            for (int x = 0; x < 100; x++) {
                if (at(x, y) == yellow) {
                    EXPECT_GE(x, 49);
                    EXPECT_LT(y, 21); // the card's top is at 20
                    number++;
                }
            }
        }
        return number;
    };
    EXPECT_EQ(numYellow(false, false), 0);
    EXPECT_GT(numYellow(true, false), 5);
    EXPECT_EQ(numYellow(true, true), 0);
}
