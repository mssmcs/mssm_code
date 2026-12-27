#include "graphics.h"

#include "vulkcanvasgraphicsbackend.h"

mssm::Graphics::Graphics(std::string title, int width, int height)
    : SharedGraphics(title, width, height, [](std::string title, int width, int height) {
          return new VulkCanvasGraphicsBackend(title, width, height);
      })
{
}
