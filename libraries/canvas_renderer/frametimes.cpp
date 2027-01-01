#include "frametimes.h"

#include <iomanip>
#include <numeric>
#include <sstream>

namespace mssm {

void FrameTimes::startFrame(Clock::time_point now)
{
    if (hasStarted) {
        finish(Between, now);
        complete = current;
        sumOfFrames += std::accumulate(complete.begin(), complete.end(), 0.0);
        numFrames++;
        if (sumOfFrames >= 500) {
            average = sumOfFrames / numFrames;
            sumOfFrames = 0;
            numFrames = 0;
        }
    }
    current = {};
    last = now;
    hasStarted = true;
}

void FrameTimes::finish(Part part, Clock::time_point now)
{
    current[part] += std::chrono::duration<double, std::milli>(now - last).count();
    last = now;
}

void drawFrameTimes(Canvas2d& canvas, const FrameTimes& times)
{
    constexpr double PixelsPerMs = 20;
    const Color colors[FrameTimes::NumParts] = {RED, GREEN, BLUE, YELLOW, CYAN, ORANGE};

    double x = 0;
    for (int i = 0; i < FrameTimes::NumParts; i++) {
        double width = times.ms(static_cast<FrameTimes::Part>(i)) * PixelsPerMs;
        canvas.rect({x, 5}, width, 15, TRANSPARENT, colors[i]);
        x += width;
    }
    canvas.rect({0, 0}, 1000.0 / 60 * PixelsPerMs, 20, YELLOW, TRANSPARENT);

    if (times.averageMs() > 0) {
        std::ostringstream text;
        text << std::fixed << std::setprecision(1) << times.averageMs() << " ms, " << std::setprecision(0) << 1000 / times.averageMs() << " fps";
        constexpr int Size = 18;
        canvas.rect({0, 22}, canvas.textWidth(Size, text.str()) + 10, 24, TRANSPARENT, Color(0, 0, 0, 170));
        canvas.text({5, 34}, Size, text.str(), WHITE, HAlign::left, VAlign::center);
    }
}

} // namespace mssm
