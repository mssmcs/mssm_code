#include "graphics.h"

#include "webgpugraphicsbackend.h"

mssm::Graphics::Graphics(std::string title, int width, int height)
    : Graphics2d(title, width, height, [](std::string title, int width, int height) {
          return new WebGpuGraphicsBackend(title, width, height);
      })
{
}
