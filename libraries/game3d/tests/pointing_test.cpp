#include "canvasrenderer.h"
#include "expectnear.h"
#include "paths.h"
#include "pointing.h"
#include "softwarebackend.h"

#include <filesystem>
#include <memory>

using namespace mssm;
namespace fs = std::filesystem;

class PointingTest : public ::testing::Test
{
protected:
    fs::path assets = fs::path(Paths::executablePath()).parent_path() / "assets";
    SoftwareBackend backend;
    std::unique_ptr<CanvasRenderer> canvas; // 400 x 200
    CameraParams    camera; // at {0, 0, 20}, looks at {0, 0, 0}, and sees 90 degrees

    void SetUp() override
    {
        fs::remove_all(assets);
        fs::create_directories(assets);
        fs::copy(SHARED_FONTS_DIR, assets / "fonts");
        canvas = std::make_unique<CanvasRenderer>(backend);
        canvas->beginFrame(400, 200);
    }
    void TearDown() override { fs::remove_all(assets); }
};

TEST_F(PointingTest, RaysGoThroughTheScreen)
{
    Ray middle = rayThrough(*canvas, camera, {200, 100});
    expectNear(middle.start, {0, 0, 20});
    expectNear(middle.direction, {0, 0, -1});

    // The window is twice as wide as it's high, so it sees twice as far to the sides
    expectNear(rayThrough(*canvas, camera, {200, 0}).direction, Vec3d{0, 1, -1}.unit());
    expectNear(rayThrough(*canvas, camera, {400, 100}).direction, Vec3d{2, 0, -1}.unit());
}

TEST_F(PointingTest, FindsPositionsOnTheScreen)
{
    auto pos = toScreen(*canvas, camera, {10, 10, 10});
    ASSERT_TRUE(pos);
    EXPECT_NEAR(pos->x, 300, 1e-6);
    EXPECT_NEAR(pos->y, 0, 1e-6);
    EXPECT_FALSE(toScreen(*canvas, camera, {0, 0, 21})); // behind the camera
    EXPECT_FALSE(toScreen(*canvas, camera, {0, 0, 20}));
}

TEST_F(PointingTest, BothAgreeWithEveryCamera)
{
    camera.camera = {3, -5, 8};
    camera.target = {-4, 2, 1};
    camera.up = {0.2, 1, 0.1};
    camera.fov = 0.9;
    for (Vec2d screen : {Vec2d{20, 30}, Vec2d{390, 10}, Vec2d{150, 199}}) {
        Ray  ray = rayThrough(*canvas, camera, screen);
        auto back = toScreen(*canvas, camera, ray.start + ray.direction * 7);
        ASSERT_TRUE(back);
        EXPECT_NEAR(back->x, screen.x, 1e-6);
        EXPECT_NEAR(back->y, screen.y, 1e-6);
    }
}

// The renderer has its own math, so make sure that a picture has things in the same place
TEST_F(PointingTest, AgreesWithTheRenderer)
{
    camera.camera = {3, 5, 8};
    camera.target = {-1, 2, 1};
    camera.fov = 0.9;
    canvas->setCameraParams(camera);
    Vec3d pos{0, 3, 0};
    canvas->line3d(pos, pos + Vec3d{0, 1, 0}, WHITE);
    canvas->endFrame();

    vec4 point = {0, 3, 0, 1};
    vec4 drawn;
    mat4x4_mul_vec4(drawn, backend.frame.draws3d.at(0).viewProjection, point);
    auto calculated = toScreen(*canvas, camera, pos);
    ASSERT_TRUE(calculated);
    EXPECT_NEAR(calculated->x, (1 + drawn[0] / drawn[3]) * 200, 0.001);
    EXPECT_NEAR(calculated->y, (1 - drawn[1] / drawn[3]) * 100, 0.001);
}
