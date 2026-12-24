#ifndef GRAPHICS3D_H
#define GRAPHICS3D_H

#include "sharedgraphics.h"
#include "webgpuwindow.h"

namespace mssm {

class Graphics3d : public SharedGraphics3d<WebGpuWindow, Canvas3d, Canvas3dWrapper>
{
public:
    Graphics3d(std::string title, int width, int height);
};

} // namespace mssm

#endif // GRAPHICS3D_H
