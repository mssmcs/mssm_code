#ifndef VULKCANVASWINDOW_H
#define VULKCANVASWINDOW_H

#include <memory>
#include <string>

#include "canvasbackend.h"
#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "canvasrenderer.h"
#include "frametimes.h"
#include "vulkanwindowglfw.h"
#include "vulkcanvassurface.h"
#include "vulkdevice.h"
#include "vulkdrawer.h"
#include "vulkinstance.h"
#include "vulksurface.h"

// A window with a canvas that Vulkan draws. Apps normally use mssm::Graphics instead.
class VulkCanvasWindow : public VulkanWindowGLFW
{
private:
    // Each of these uses the ones above it, so the order matters
    VulkInstance                             instance;
    std::unique_ptr<VulkSurface>             windowSurface;
    std::unique_ptr<VulkDevice>              device;
    std::unique_ptr<VulkCanvasSurface>       surface;
    std::unique_ptr<mssm::CanvasBackend>     canvasBackend;
    VulkDrawer*                              drawer{nullptr}; // the same one
    std::unique_ptr<mssm::CanvasRenderer>    canvas;
    std::unique_ptr<mssm::CanvasImageLoader> imageLoader;
    std::unique_ptr<mssm::CanvasMeshLoader>  meshLoader;
    mssm::FrameTimes                         frameTimes;
public:
    VulkCanvasWindow(std::string title, int width, int height);

    // These are null until the first update()
    mssm::Canvas3d* getCanvas() { return canvas.get(); }
    mssm::ImageLoader* getImageLoader() { return imageLoader.get(); }
    MeshLoader* getMeshLoader() { return meshLoader.get(); }

    const mssm::FrameTimes& getFrameTimes() const { return frameTimes; }

    void measureDrawing() override { canvasBackend->measureDrawing(); }
    double getDrawingMs() const override { return canvasBackend->getDrawingMs(); }

    bool hasQualitySettings() const override { return true; }

private:
    template <typename TBackend>
    void createBackend();

protected:
    void configure() override;
    bool beginDrawing(bool wasResized) override;
    void endDrawing(bool isClosing) override;
    void handleVsync(bool vsync) override;
};

#endif // VULKCANVASWINDOW_H
