#include "timer.h"

#include <gtest/gtest.h>
#include <stdexcept>

using namespace mssm;

TEST(TimerTest, AfterGoesOffOnce)
{
    Timer timer = Timer::after(1);
    EXPECT_FALSE(timer.update(0.5));
    EXPECT_DOUBLE_EQ(timer.secondsLeft(), 0.5);
    EXPECT_FALSE(timer.isDone());
    EXPECT_TRUE(timer.update(0.75));
    EXPECT_TRUE(timer.isDone());
    EXPECT_EQ(timer.secondsLeft(), 0);
    EXPECT_FALSE(timer.update(5));

    timer.restart();
    EXPECT_FALSE(timer.isDone());
    EXPECT_TRUE(timer.update(1));
}

TEST(TimerTest, EveryKeepsTime)
{
    Timer timer = Timer::every(1);
    int count = 0;
    for (int i = 0; i < 40; i++) { // 30 seconds
        count += timer.update(0.75);
    }
    EXPECT_EQ(count, 30);
}

TEST(TimerTest, EveryGoesOffOnceAfterLongFrame)
{
    Timer timer = Timer::every(1);
    EXPECT_TRUE(timer.update(10.25));
    EXPECT_DOUBLE_EQ(timer.secondsLeft(), 0.75);
    EXPECT_FALSE(timer.update(0.5));
    EXPECT_THROW(Timer::every(0), std::runtime_error);
}
