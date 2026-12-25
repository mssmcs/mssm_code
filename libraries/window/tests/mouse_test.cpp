#include "testwindow.h"

#include <gtest/gtest.h>

using namespace mssm;

namespace {

void expectMovement(const TestWindow& window, double x, double y)
{
    EXPECT_NEAR(window.mouseMovement().x, x, 1e-9);
    EXPECT_NEAR(window.mouseMovement().y, y, 1e-9);
}

} // namespace

TEST(MouseTest, MovementAddsUpDuringAFrame)
{
    TestWindow window;
    window.nextFrame();
    window.moveMouse(50, 60);
    expectMovement(window, 0, 0); // nobody knows where it was before
    window.moveMouse(50.25, 61);
    window.moveMouse(52.5, 58);
    expectMovement(window, 2.5, -2);
    window.nextFrame();
    expectMovement(window, 0, 0);
    window.moveMouse(51.5, 58);
    expectMovement(window, -1, 0);
}

TEST(MouseTest, CaptureStartsAndEndsWithAFrame)
{
    TestWindow window;
    window.captureMouse(true); // works before the window opens
    EXPECT_FALSE(window.isMouseCaptured());
    window.nextFrame();
    EXPECT_TRUE(window.isMouseCaptured());
    window.captureMouse(false);
    EXPECT_TRUE(window.isMouseCaptured());
    window.nextFrame();
    EXPECT_FALSE(window.isMouseCaptured());
}

TEST(MouseTest, CapturedMouseStaysInPlaceButStillMoves)
{
    TestWindow window;
    window.nextFrame();
    window.moveMouse(50, 60);
    window.captureMouse(true);
    window.nextFrame();

    window.moveMouse(5000, 5000); // the system is free to start anywhere
    expectMovement(window, 0, 0);
    window.moveMouse(5010, 4990);
    expectMovement(window, 10, -10);
    EXPECT_EQ(window.mousePosX(), 50);
    EXPECT_EQ(window.mousePosY(), 60);

    window.captureMouse(false);
    window.nextFrame();
    window.moveMouse(48, 60); // no jump back from 5010
    expectMovement(window, 0, 0);
    EXPECT_EQ(window.mousePosX(), 48);
}

TEST(MouseTest, QuickClicksAreNotLost)
{
    TestWindow window;
    window.nextFrameWith(EvtType::MousePress, 10, 10, MouseButton::Left);
    window.postEvent(10, 10, EvtType::MouseRelease, ModKey::None, MouseButton::Left); // in the same frame
    EXPECT_TRUE(window.onMousePress(MouseButton{MouseButton::Left}));
    EXPECT_TRUE(window.isMousePressed(MouseButton{MouseButton::Left}));
    EXPECT_TRUE(window.onMouseRelease(MouseButton{MouseButton::Left}));
    window.nextFrame();
    EXPECT_FALSE(window.onMousePress(MouseButton{MouseButton::Left}));
    EXPECT_FALSE(window.isMousePressed(MouseButton{MouseButton::Left}));
    EXPECT_FALSE(window.onMouseRelease(MouseButton{MouseButton::Left}));
}
