#include "windowbase.h"

#include <gtest/gtest.h>
#include <numbers>

using namespace mssm;

namespace {

// A window that isn't on the screen. It gets its keys and controllers from the test.
class TestWindow : public CoreWindow
{
public:
    std::vector<GamepadState> devices = std::vector<GamepadState>(16);

    TestWindow() : CoreWindow{"Test", 100, 100} {}
    void nextFrame() { update(true); }
    void press(Key key) { postEvent(0, 0, EvtType::KeyPress, ModKey::None, key); }
    void setCursor(CoreWindowCursor) override {}
protected:
    void configure() override { CoreWindow::configure(); }
    bool shouldClose() const override { return false; }
    void handleToggleFullScreen() override {}
    void pollEvents() override { updateGamepads(devices); }
    bool beginDrawing(bool) override { return true; }
    void endDrawing(bool) override {}
};

GamepadState connected()
{
    GamepadState state;
    state.isConnected = true;
    return state;
}

GamepadState holding(PadButton button)
{
    GamepadState state = connected();
    state.buttons[static_cast<int>(button)] = true;
    return state;
}

GamepadState leaning(Vec2d stick)
{
    GamepadState state = connected();
    state.leftStick = stick;
    return state;
}

void expectVec(Vec2d actual, Vec2d expected)
{
    EXPECT_NEAR(actual.x, expected.x, 1e-9);
    EXPECT_NEAR(actual.y, expected.y, 1e-9);
}

} // namespace

TEST(GamepadTest, NothingIsPressedWithoutController)
{
    TestWindow window;
    window.nextFrame();
    for (int number : {-1, 0, 3, 100}) {
        const Gamepad& pad = window.gamepad(number);
        EXPECT_FALSE(pad.isConnected());
        EXPECT_FALSE(pad.isPressed(PadButton::A));
        expectVec(pad.leftStick(), {0, 0});
        EXPECT_EQ(pad.leftTrigger(), 0);
    }
    expectVec(moveDirection(window), {0, 0});
}

TEST(GamepadTest, ButtonsWorkLikeKeys)
{
    TestWindow window;
    window.devices[0] = connected();
    window.nextFrame();
    const Gamepad& pad = window.gamepad();
    EXPECT_TRUE(pad.isConnected());
    EXPECT_FALSE(pad.isPressed(PadButton::B));

    window.devices[0] = holding(PadButton::B);
    window.nextFrame();
    EXPECT_TRUE(pad.onPress(PadButton::B));
    EXPECT_TRUE(pad.isPressed(PadButton::B));
    EXPECT_FALSE(pad.onPress(PadButton::A));

    window.nextFrame(); // still held
    EXPECT_FALSE(pad.onPress(PadButton::B));
    EXPECT_TRUE(pad.isPressed(PadButton::B));

    window.devices[0] = connected();
    window.nextFrame();
    EXPECT_FALSE(pad.isPressed(PadButton::B));
    EXPECT_TRUE(pad.onRelease(PadButton::B));

    window.nextFrame();
    EXPECT_FALSE(pad.onRelease(PadButton::B));
}

TEST(GamepadTest, StickIgnoresTheMiddle)
{
    TestWindow window;
    auto lean = [&](Vec2d stick) {
        window.devices[0] = leaning(stick);
        window.nextFrame();
        return window.gamepad().leftStick();
    };
    expectVec(lean({0.1, -0.1}), {0, 0});
    expectVec(lean({0.6, 0}), {0.5, 0});
    expectVec(lean({0, -1}), {0, -1});
    EXPECT_NEAR(lean({1, 1}).magnitude(), 1, 1e-9); // a worn stick can go past the edge
}

TEST(GamepadTest, ControllersKeepTheirNumbers)
{
    TestWindow window;
    window.devices[2] = holding(PadButton::X); // the system's numbers don't matter
    window.devices[5] = holding(PadButton::Y);
    window.nextFrame();
    EXPECT_TRUE(window.gamepad(0).isPressed(PadButton::X));
    EXPECT_TRUE(window.gamepad(1).isPressed(PadButton::Y));

    // The first one is unplugged, and the second one stays the second
    window.devices[2] = GamepadState{};
    window.nextFrame();
    EXPECT_FALSE(window.gamepad(0).isConnected());
    EXPECT_TRUE(window.gamepad(0).onRelease(PadButton::X));
    EXPECT_TRUE(window.gamepad(1).isPressed(PadButton::Y));

    // It's plugged in somewhere else, and is the first one again
    window.devices[7] = holding(PadButton::X);
    window.nextFrame();
    EXPECT_TRUE(window.gamepad(0).isPressed(PadButton::X));
    EXPECT_FALSE(window.gamepad(2).isConnected());
}

TEST(GamepadTest, FifthControllerWaitsForAPlace)
{
    TestWindow window;
    for (int i = 0; i < 4; i++) {
        window.devices[i] = connected();
    }
    window.devices[4] = holding(PadButton::Start);
    window.nextFrame();
    EXPECT_FALSE(window.gamepad(3).isPressed(PadButton::Start));

    window.devices[1] = GamepadState{};
    window.nextFrame();
    EXPECT_TRUE(window.gamepad(1).isPressed(PadButton::Start));
}

TEST(MoveDirectionTest, UsesKeysArrowsAndStick)
{
    TestWindow window;
    window.nextFrame();
    window.press(Key::Right);
    expectVec(moveDirection(window), {1, 0});
    window.press(Key('W'));
    double diagonal = 1 / std::numbers::sqrt2;
    expectVec(moveDirection(window), {diagonal, -diagonal});
    window.press(Key('A')); // left and right cancel out
    expectVec(moveDirection(window), {0, -1});

    TestWindow other;
    other.devices[0] = holding(PadButton::Down);
    other.nextFrame();
    expectVec(moveDirection(other), {0, 1});
    other.devices[0] = leaning({-0.6, 0});
    other.nextFrame();
    expectVec(moveDirection(other), {-0.5, 0}); // leaning halfway is slower
}
