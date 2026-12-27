#ifndef VULKCANVASGRAPHICSBACKEND_H
#define VULKCANVASGRAPHICSBACKEND_H

#include "graphicsbackend.h"
#include "vulkcanvaswindow.h"

class VulkCanvasGraphicsBackend : public GraphicsBackend<VulkCanvasWindow, mssm::Canvas3d>
{
public:
    VulkCanvasGraphicsBackend(std::string title, int width, int height);
    ~VulkCanvasGraphicsBackend() override;

    void setCursor(mssm::CoreWindowCursor cursor) override;
    mssm::ImageLoader* getImageLoader() override;
    MeshLoader* getMeshLoader() override;
};

#endif // VULKCANVASGRAPHICSBACKEND_H
