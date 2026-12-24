#include "graphics.h"

#include "webgpugraphicsbackend.h"

mssm::Graphics::Graphics(std::string title, int width, int height)
    : SharedGraphics(title, width, height, [](std::string title, int width, int height) {
          return new WebGpuGraphicsBackend(title, width, height);
      })
{
}
