#ifndef GRAPHICS3D_H
#define GRAPHICS3D_H

#include "sharedgraphics.h"
#include "webgpuwindow.h"

namespace mssm {

class Graphics3d : public SharedGraphics3d<WebGpuWindow, Canvas3d, Canvas3dWrapper>
{
public:
    Graphics3d(std::string title, int width, int height);

    // Draws a bar that shows where the last frame's time went, for finding out what is slow. Call
    // it in every frame, after everything else. frametimes.h says what its colors mean.
    void drawTimeStats() { drawFrameTimes(*window->getCanvas(), window->getFrameTimes()); }
};

} // namespace mssm

#endif // GRAPHICS3D_H
