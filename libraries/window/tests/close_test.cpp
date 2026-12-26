#include "testwindow.h"

#include <gtest/gtest.h>

namespace {

// Counts the frames until the window closes, and gives up at the limit
int framesUntilClosed(TestWindow& window, int limit = 100)
{
    int frames = 0;
    while (frames < limit && window.update(true)) {
        frames++;
    }
    return frames;
}

} // namespace

TEST(CloseAfterFrames, StaysOpenByDefault)
{
    TestWindow window;
    EXPECT_EQ(framesUntilClosed(window), 100);
}

TEST(CloseAfterFrames, ClosesAfterThatManyFrames)
{
    TestWindow window;
    window.setCloseAfterFrames(3);
    EXPECT_EQ(framesUntilClosed(window), 3);
}

TEST(CloseAfterFrames, StaysClosed)
{
    TestWindow window;
    window.setCloseAfterFrames(3);
    framesUntilClosed(window);
    EXPECT_FALSE(window.update(true));
}
