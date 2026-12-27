#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "sharedgraphics.h"
#include "vulkcanvaswindow.h"

namespace mssm {

class Graphics : public SharedGraphics<VulkCanvasWindow, Canvas3d, Canvas2dWrapper>
{
public:
    Graphics(std::string title, int width, int height);
};

} // namespace mssm

#endif // GRAPHICS_H
