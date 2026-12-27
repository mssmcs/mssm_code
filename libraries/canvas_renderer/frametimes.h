#ifndef FRAMETIMES_H
#define FRAMETIMES_H

#include <array>
#include <chrono>

#include "canvas2d.h"

namespace mssm {

// Measures where a frame's time goes. A window calls startFrame, and then finish after each part.
class FrameTimes
{
public:
    // In the order in which they happen
    enum Part {
        GpuWait,    // until the graphics card is done with an earlier frame. It often waits for the
                    // screen itself, so this can be long even if there is little to draw.
        ScreenWait, // until the window has a free picture
        Program,    // the program's own code, with its calls to the canvas
        Engine,     // from the canvas to the graphics card
        Present,    // showing the frame. Some drivers wait for the screen here.
        Between,    // until the next frame starts, such as for the window's events
        NumParts
    };
    using Clock = std::chrono::steady_clock;

    void startFrame(Clock::time_point now = Clock::now());
    void finish(Part part, Clock::time_point now = Clock::now());

    // Of the last complete frame, in milliseconds
    double ms(Part part) const { return complete[part]; }

private:
    std::array<double, NumParts> complete{};
    std::array<double, NumParts> current{};
    Clock::time_point last;
    bool hasStarted{false};
};

// Draws a bar at the top left with a color for each part: red, green, blue, yellow, cyan and
// orange. 20 pixels are a millisecond. The yellow box is as wide as a frame at 60 frames per second.
void drawFrameTimes(Canvas2d& canvas, const FrameTimes& times);

} // namespace mssm

#endif // FRAMETIMES_H
