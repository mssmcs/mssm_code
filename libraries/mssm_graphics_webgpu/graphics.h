#ifndef GRAPHICS_H
#define GRAPHICS_H

#include "graphics2d.h"
#include "webgpuwindow.h"

namespace mssm {

class Graphics : public Graphics2d<WebGpuWindow, Canvas2d>
{
public:
    Graphics(std::string title, int width, int height);
};

} // namespace mssm

#endif // GRAPHICS_H
