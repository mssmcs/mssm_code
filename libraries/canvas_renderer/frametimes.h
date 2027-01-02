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
        GpuWait,    // until the graphics card is done with an earlier frame
        ScreenWait, // until the screen is done with the window's next picture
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

    // How long a whole frame takes on average, in milliseconds. It changes twice per second, so that people
    // can read it, and is 0 until then.
    double averageMs() const { return average; }

private:
    std::array<double, NumParts> complete{};
    std::array<double, NumParts> current{};
    double average{0};
    double sumOfFrames{0}; // since the average changed
    int    numFrames{0};
    Clock::time_point last;
    bool hasStarted{false};
};

// Draws a bar at the top left with a color for each part: red, green, blue, yellow, cyan and
// orange. 20 pixels are a millisecond. The yellow box is as wide as a frame at 60 frames per second.
// The average and the number of frames per second are below it.
void drawFrameTimes(Canvas2d& canvas, const FrameTimes& times);

} // namespace mssm

#endif // FRAMETIMES_H
