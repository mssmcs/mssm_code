#include <chrono>
#include <gtest/gtest.h>
#include <thread>

#include "sleep_notice.h"

using namespace mssm;
using namespace std::chrono_literals;

TEST(SleepNotice, LetsTheProgramFinishBeforeTheComputerSleeps)
{
    SleepNotice notice;
    EXPECT_FALSE(notice.isSleeping());

    bool isFinished = false;
    bool wasFinished = false;
    std::thread system([&] {
        notice.fallAsleep();
        wasFinished = isFinished;
        std::this_thread::sleep_for(50ms);
        notice.wakeUp();
    });
    while (!notice.isSleeping()) {
        std::this_thread::sleep_for(1ms);
    }
    isFinished = true;
    const auto start = std::chrono::steady_clock::now();
    notice.waitUntilAwake();
    EXPECT_GE(std::chrono::steady_clock::now() - start, 40ms);
    system.join();

    EXPECT_TRUE(wasFinished);
    EXPECT_FALSE(notice.isSleeping());
}

TEST(SleepNotice, DoesNotWaitForever)
{
    SleepNotice notice;
    notice.fallAsleep(); // nobody is ready
    EXPECT_TRUE(notice.isSleeping());
    notice.waitUntilAwake(10ms);
    EXPECT_FALSE(notice.isSleeping());
}
