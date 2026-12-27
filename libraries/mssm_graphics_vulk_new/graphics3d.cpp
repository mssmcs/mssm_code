#include "graphics3d.h"

#include "vulkcanvasgraphicsbackend.h"

mssm::Graphics3d::Graphics3d(std::string title, int width, int height)
    : SharedGraphics3d(title, width, height, [](std::string title, int width, int height) {
          return new VulkCanvasGraphicsBackend(title, width, height);
      })
{
}
