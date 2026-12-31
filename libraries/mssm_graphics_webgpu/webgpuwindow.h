#ifndef WEBGPUWINDOW_H
#define WEBGPUWINDOW_H

#include <memory>
#include <string>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "canvasrenderer.h"
#include "frametimes.h"
#include "glfwindow.h"
#include "sleep_notice.h"
#include "webgpu_context.h"
#include "webgpu_lasting_backend.h"
#include "webgpu_surface.h"

// A window with a canvas that WebGPU draws. Apps normally use mssm::Graphics instead.
class WebGpuWindow : public mssm::CoreWindowGLFW
{
private:
    // Each of these uses the ones above it, so the order matters
    mssm::WebGpuContext                        context;
    std::unique_ptr<mssm::WebGpuSurface>       surface;
    std::unique_ptr<mssm::WebGpuLastingBackend> canvasBackend; // stays when it connects again
    std::unique_ptr<mssm::CanvasRenderer>      canvas;
    std::unique_ptr<mssm::CanvasImageLoader>   imageLoader;
    std::unique_ptr<mssm::CanvasMeshLoader>    meshLoader;
    mssm::FrameTimes                           frameTimes;
    mssm::SleepNotice                          sleepNotice;
    bool                                       wantsVsync{true};
    std::string                                gpuName;

    void connect(); // context and surface
    void disconnect();
    void reconnect();
public:
    WebGpuWindow(std::string title, int width, int height);

    // These are null until the first update()
    mssm::Canvas3d* getCanvas() { return canvas.get(); }
    mssm::ImageLoader* getImageLoader() { return imageLoader.get(); }
    MeshLoader* getMeshLoader() { return meshLoader.get(); }

    // GpuWait is always 0, because WebGPU does all of its waiting in one call. It's in ScreenWait.
    const mssm::FrameTimes& getFrameTimes() const { return frameTimes; }

    void measureDrawing() override { canvasBackend->measureDrawing(); }
    double getDrawingMs() const override { return canvasBackend->getDrawingMs(); }

    bool hasQualitySettings() const override { return true; }

protected:
    void configure() override;
    bool beginDrawing(bool wasResized) override;
    void endDrawing(bool isClosing) override;
    void handleVsync(bool vsync) override;
};

#endif // WEBGPUWINDOW_H
