#include "expectnear.h"
#include "firstpersoncamera.h"
#include "testwindow.h"

#include <chrono>
#include <cmath>
#include <numbers>
#include <thread>

using namespace mssm;
using std::numbers::pi;

class FirstPersonCameraTest : public ::testing::Test
{
protected:
    TestWindow        window;
    FirstPersonCamera camera;

    void moveMouse(double x, double y)
    {
        window.nextFrame();
        window.moveMouse(0, 0);
        window.nextFrame();
        window.moveMouse(x, y);
    }
};

TEST_F(FirstPersonCameraTest, LooksAheadFromTheEyes)
{
    expectNear(camera.ForwardDir(), {0, 0, -1}); // even before update
    camera.lookFrom({1, 2, 3});
    expectNear(camera.camera, {1, 2, 3});
    expectNear(camera.ForwardDir(), {0, 0, -1});
    camera.yaw = pi / 2;
    camera.update(window);
    expectNear(camera.camera, {1, 2, 3});
    expectNear(camera.ForwardDir(), {-1, 0, 0});
}

TEST_F(FirstPersonCameraTest, CapturedMouseTurnsIt)
{
    camera.turnSpeed = 0.01;
    window.captureMouse(true);
    moveMouse(20, -10); // right and up
    camera.update(window);
    EXPECT_NEAR(camera.yaw, -0.2, 1e-9);
    EXPECT_NEAR(camera.pitch, 0.1, 1e-9);
    EXPECT_GT(camera.ForwardDir().x, 0);
    EXPECT_GT(camera.ForwardDir().y, 0);
}

TEST_F(FirstPersonCameraTest, FreeMouseDoesNotTurnIt)
{
    moveMouse(20, -10);
    camera.update(window);
    EXPECT_EQ(camera.yaw, 0);
    EXPECT_EQ(camera.pitch, 0);
}

TEST_F(FirstPersonCameraTest, RightStickTurnsIt)
{
    window.devices[0].isConnected = true;
    window.devices[0].rightStick = {1, -0.5}; // right and up
    window.nextFrame();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    window.nextFrame();
    camera.update(window);
    EXPECT_LT(camera.yaw, 0);
    EXPECT_GT(camera.pitch, 0);
}

TEST_F(FirstPersonCameraTest, DoesNotTipOver)
{
    window.captureMouse(true);
    moveMouse(0, -100000);
    camera.update(window);
    EXPECT_LT(camera.pitch, pi / 2);
    EXPECT_GT(camera.UpDir().y, 0);
    expectNear(walkDirection(window, camera), {0, 0, 0}); // no key
    window.press('W');
    expectNear(walkDirection(window, camera), {0, 0, -1}); // full speed, even when looking up
}

TEST_F(FirstPersonCameraTest, WalksWhereTheCameraLooks)
{
    camera.yaw = pi / 2; // toward negative x
    camera.pitch = -0.5;
    camera.update(window);
    window.nextFrame();
    window.press(Key{Key::Up});
    expectNear(walkDirection(window, camera), {-1, 0, 0});
    window.press(Key{Key::Right});
    expectNear(walkDirection(window, camera), {-std::sqrt(0.5), 0, -std::sqrt(0.5)});
}

TEST_F(FirstPersonCameraTest, WalkingWorksWithACameraStraightAbove)
{
    CameraParams above;
    above.camera = {0, 10, 0};
    above.up = {0, 0, -1};
    window.nextFrame();
    window.press('W');
    expectNear(walkDirection(window, above), {0, 0, -1}); // up on the screen
    above.up = {0, 1, 0};
    expectNear(walkDirection(window, above), {0, 0, 0}); // and not a NaN
}
