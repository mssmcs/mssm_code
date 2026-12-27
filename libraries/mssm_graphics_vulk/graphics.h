#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "sharedgraphics.h"
#include "vulkcanvaswindow.h"

namespace mssm {

class Graphics : public SharedGraphics<VulkCanvasWindow, Canvas3d, Canvas2dWrapper>
{
public:
    Graphics(std::string title, int width, int height);

    // Draws a bar that shows where the last frame's time went, for finding out what is slow. Call
    // it in every frame, after everything else. frametimes.h says what its colors mean.
    void drawTimeStats() { drawFrameTimes(*window->getCanvas(), window->getFrameTimes()); }
};

} // namespace mssm

#endif // GRAPHICS_H
