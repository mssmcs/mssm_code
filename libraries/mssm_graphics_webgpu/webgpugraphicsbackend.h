#ifndef WEBGPUGRAPHICSBACKEND_H
#define WEBGPUGRAPHICSBACKEND_H

#include "graphicsbackend.h"
#include "webgpuwindow.h"

class WebGpuGraphicsBackend : public GraphicsBackend<WebGpuWindow, mssm::Canvas2d>
{
public:
    WebGpuGraphicsBackend(std::string title, int width, int height);
    ~WebGpuGraphicsBackend() override;

    void setCursor(mssm::CoreWindowCursor cursor) override;
    mssm::ImageLoader* getImageLoader() override;
    MeshLoader* getMeshLoader() override;
};

#endif // WEBGPUGRAPHICSBACKEND_H
