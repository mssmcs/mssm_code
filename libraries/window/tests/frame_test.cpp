#include "testwindow.h"

#include <chrono>
#include <thread>

#include <gtest/gtest.h>

using namespace mssm;

namespace {

// Waits for the monitor in beginDrawing, and the player presses a key during the wait
class WaitingWindow : public TestWindow
{
protected:
    void pollEventsAfterWait() override { press(Key::Space); }
};

// sleep_for can end a little early by the clock that the window uses
void pauseFor(std::chrono::milliseconds time)
{
    auto end = std::chrono::steady_clock::now() + time;
    while (std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

} // namespace

TEST(ElapsedTime, IsTheTimeSinceTheLastFrame)
{
    TestWindow window;
    window.nextFrame();
    pauseFor(std::chrono::milliseconds(20));
    window.nextFrame();
    EXPECT_GE(window.elapsedMs(), 20);
    EXPECT_LE(window.elapsedMs(), 100);
}

TEST(ElapsedTime, IsLimitedAfterAPause)
{
    TestWindow window;
    window.nextFrame();
    double before = window.timeMs();
    pauseFor(std::chrono::milliseconds(150));
    window.nextFrame();
    EXPECT_EQ(window.elapsedMs(), 100);
    EXPECT_EQ(window.elapsedMicros(), 100000);
    EXPECT_EQ(window.elapsedSeconds(), 0.1);
    EXPECT_GE(window.timeMs() - before, 150); // the clock doesn't skip the pause
}

TEST(EventsAfterWait, ReachTheSameFrame)
{
    WaitingWindow window;
    window.nextFrame();
    EXPECT_TRUE(window.onKeyPress(Key::Space));
}
