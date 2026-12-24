#include "expectnear.h"
#include "orbitcamera.h"
#include "windowbase.h"

#include <chrono>
#include <numbers>
#include <thread>

using namespace mssm;
using std::numbers::pi;

namespace {

// A window that isn't on the screen. It gets its mouse and controllers from the test.
class TestWindow : public CoreWindow
{
public:
    std::vector<GamepadState> devices = std::vector<GamepadState>(1);

    TestWindow() : CoreWindow{"Test", 100, 100} {}
    void nextFrame() { update(true); }
    void nextFrameWith(EvtType type, int x, int y, int arg = 0)
    {
        nextFrame();
        setMousePos(x, y);
        postEvent(x, y, type, ModKey::None, arg);
    }
    void setCursor(CoreWindowCursor) override {}
protected:
    void configure() override { CoreWindow::configure(); }
    bool shouldClose() const override { return false; }
    void handleToggleFullScreen() override {}
    void pollEvents() override { updateGamepads(devices); }
    bool beginDrawing(bool) override { return true; }
    void endDrawing(bool) override {}
};

} // namespace

TEST(OrbitCameraTest, LooksAtItsTargetFromItsDistance)
{
    TestWindow window;
    OrbitCamera camera({1, 2, 3}, 10);
    EXPECT_NEAR((camera.camera - Vec3d{1, 2, 3}).magnitude(), 10, 1e-9); // even before update
    camera.yaw = 0;
    camera.pitch = 0;
    camera.update(window);
    expectNear(camera.camera, {1, 2, 13});
    expectNear(camera.target, {1, 2, 3});
    camera.yaw = pi / 2;
    camera.target = {0, 0, 0};
    camera.update(window);
    expectNear(camera.camera, {10, 0, 0});
    camera.pitch = 0.5;
    camera.update(window);
    EXPECT_GT(camera.camera.y, 1);
}

TEST(OrbitCameraTest, TurnsWhileTheLeftButtonIsDown)
{
    TestWindow window;
    OrbitCamera camera;
    double yaw = camera.yaw;
    double pitch = camera.pitch;

    window.nextFrameWith(EvtType::MouseMove, 50, 50);
    camera.update(window);
    EXPECT_EQ(camera.yaw, yaw); // no button

    window.nextFrameWith(EvtType::MousePress, 20, 20, MouseButton::Left);
    camera.update(window);
    EXPECT_EQ(camera.yaw, yaw); // it doesn't jump, even if the mouse did
    EXPECT_EQ(camera.pitch, pitch);

    window.nextFrameWith(EvtType::MouseMove, 30, 25, 1);
    camera.update(window);
    EXPECT_NEAR(camera.yaw, yaw - 0.1, 1e-9); // the camera goes left, so the scene turns right
    EXPECT_NEAR(camera.pitch, pitch + 0.05, 1e-9);

    window.nextFrameWith(EvtType::MouseRelease, 30, 25, MouseButton::Left);
    camera.update(window);
    window.nextFrameWith(EvtType::MouseMove, 90, 90);
    camera.update(window);
    EXPECT_NEAR(camera.yaw, yaw - 0.1, 1e-9);
}

TEST(OrbitCameraTest, WheelZooms)
{
    TestWindow window;
    OrbitCamera camera({0, 0, 0}, 11);
    window.nextFrameWith(EvtType::MouseWheel, 0, 0, 1);
    camera.update(window);
    EXPECT_NEAR(camera.distance, 10, 1e-9);
    EXPECT_NEAR(camera.camera.magnitude(), 10, 1e-9);
}

TEST(OrbitCameraTest, RightStickTurnsIt)
{
    TestWindow window;
    OrbitCamera camera;
    double yaw = camera.yaw;
    double pitch = camera.pitch;
    window.devices[0].isConnected = true;
    window.devices[0].rightStick = {1, -0.5}; // right and up
    window.nextFrame();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    window.nextFrame();
    camera.update(window);
    EXPECT_GT(camera.yaw, yaw);
    EXPECT_GT(camera.pitch, pitch);
}

TEST(OrbitCameraTest, StaysOffTheTopAndAwayFromTheTarget)
{
    TestWindow window;
    OrbitCamera camera({0, 0, 0}, 10);
    camera.pitch = 100;
    camera.distance = 0;
    camera.update(window);
    EXPECT_LT(camera.pitch, pi / 2);
    EXPECT_GT(camera.distance, camera.near);
    EXPECT_GT(std::hypot(camera.camera.x, camera.camera.z), 0);
}
