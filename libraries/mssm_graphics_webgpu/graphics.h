#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "sharedgraphics.h"
#include "webgpuwindow.h"

namespace mssm {

class Graphics : public SharedGraphics<WebGpuWindow, Canvas3d, Canvas2dWrapper>
{
public:
    Graphics(std::string title, int width, int height);
};

} // namespace mssm

#endif // GRAPHICS_H
