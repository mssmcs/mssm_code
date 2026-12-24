#include "graphics3d.h"

#include "webgpugraphicsbackend.h"

mssm::Graphics3d::Graphics3d(std::string title, int width, int height)
    : SharedGraphics3d(title, width, height, [](std::string title, int width, int height) {
          return new WebGpuGraphicsBackend(title, width, height);
      })
{
}
