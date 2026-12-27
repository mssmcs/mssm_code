#include "frametimes.h"

namespace mssm {

void FrameTimes::startFrame(Clock::time_point now)
{
    if (hasStarted) {
        finish(Between, now);
        complete = current;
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
}

} // namespace mssm
