#include "canvasrenderer.h"
#include "frametimes.h"
#include "softwarebackend.h"

#include <gtest/gtest.h>

using namespace mssm;
using std::chrono::milliseconds;

namespace {

// The parts take 1, 2, 3, 4, 5 and 6 ms
void measureFrame(FrameTimes& times, FrameTimes::Clock::time_point& now)
{
    times.startFrame(now);
    for (int part = 0; part < FrameTimes::Between; part++) {
        now += milliseconds(part + 1);
        times.finish(static_cast<FrameTimes::Part>(part), now);
    }
    now += milliseconds(6);
}

} // namespace

TEST(FrameTimesTest, HasThePartsOfTheLastCompleteFrame)
{
    FrameTimes                    times;
    FrameTimes::Clock::time_point now;
    measureFrame(times, now);
    EXPECT_EQ(times.ms(FrameTimes::GpuWait), 0) << "the frame isn't over yet";

    times.startFrame(now);
    now += milliseconds(50); // belongs to the next one
    times.finish(FrameTimes::GpuWait, now);
    for (int part = 0; part < FrameTimes::NumParts; part++) {
        EXPECT_NEAR(times.ms(static_cast<FrameTimes::Part>(part)), part + 1, 1e-6);
    }
    times.startFrame(now);
    EXPECT_NEAR(times.ms(FrameTimes::GpuWait), 50, 1e-6);
    EXPECT_EQ(times.ms(FrameTimes::Program), 0);
}

TEST(FrameTimesTest, AverageChangesTwicePerSecond)
{
    FrameTimes                    times;
    FrameTimes::Clock::time_point now;
    auto run = [&](int numFrames, int ms) {
        for (int i = 0; i < numFrames; i++) {
            times.startFrame(now);
            now += milliseconds(ms);
        }
        times.startFrame(now);
    };
    run(49, 10);
    EXPECT_EQ(times.averageMs(), 0) << "too early";
    run(25, 10);
    EXPECT_NEAR(times.averageMs(), 10, 0.5); // run starts some frames twice, and those take no time
    run(1, 30);
    EXPECT_NEAR(times.averageMs(), 10, 0.5) << "it stays readable";
    run(60, 20);
    EXPECT_NEAR(times.averageMs(), 20, 1);
}

TEST(FrameTimesTest, ShowsTheAverageBelowTheBar)
{
    FrameTimes                    times;
    FrameTimes::Clock::time_point now;
    SoftwareBackend               backend;
    CanvasRenderer                canvas(backend);
    for (bool isKnown : {false, true}) {
        times.startFrame(now);
        now += milliseconds(isKnown ? 600 : 10);
        times.startFrame(now);
        canvas.beginFrame(500, 60);
        canvas.rect({0, 0}, 500, 60, WHITE, WHITE);
        drawFrameTimes(canvas, times);
        canvas.endFrame();
        EXPECT_EQ(backend.at(3, 26) != WHITE, isKnown) << "behind the text";
    }
}

TEST(FrameTimesTest, DrawsEachPartInItsColor)
{
    FrameTimes                    times;
    FrameTimes::Clock::time_point now;
    measureFrame(times, now);
    times.startFrame(now);

    SoftwareBackend backend;
    CanvasRenderer  canvas(backend);
    canvas.beginFrame(500, 30);
    drawFrameTimes(canvas, times);
    canvas.endFrame();

    // 20 pixels for each ms, so the parts end at 20, 60, 120, 200, 300 and 420
    const std::pair<int, Color> places[] = {{10, RED}, {21, GREEN}, {59, GREEN}, {61, BLUE}, {121, YELLOW},
                                            {201, CYAN}, {301, ORANGE}, {419, ORANGE}, {421, BLACK}};
    for (auto& [x, color] : places) {
        EXPECT_EQ(backend.at(x, 12), color) << "at " << x;
    }
    EXPECT_EQ(backend.at(332, 2), YELLOW) << "the end of 1/60 of a second";
    EXPECT_EQ(backend.at(340, 2), BLACK);
}
