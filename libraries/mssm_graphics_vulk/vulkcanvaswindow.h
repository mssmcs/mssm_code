#ifndef VULKCANVASWINDOW_H
#define VULKCANVASWINDOW_H

#include <memory>
#include <string>

#include "canvasimageloader.h"
#include "canvasmeshloader.h"
#include "canvasrenderer.h"
#include "frametimes.h"
#include "vulkanwindowglfw.h"
#include "vulkcanvassurface.h"
#include "vulkdevice.h"
#include "vulkinstance.h"
#include "vulklastingbackend.h"
#include "vulksurface.h"

// A window with a canvas that Vulkan draws. Apps normally use mssm::Graphics instead.
class VulkCanvasWindow : public VulkanWindowGLFW
{
private:
    // Each of these uses the ones above it, so the order matters
    std::unique_ptr<VulkInstance>            instance;
    std::unique_ptr<VulkSurface>             windowSurface;
    std::unique_ptr<VulkDevice>              device;
    std::unique_ptr<VulkCanvasSurface>       surface;
    std::unique_ptr<VulkLastingBackend>      canvasBackend; // stays when it connects again
    std::unique_ptr<mssm::CanvasRenderer>    canvas;
    std::unique_ptr<mssm::CanvasImageLoader> imageLoader;
    std::unique_ptr<mssm::CanvasMeshLoader>  meshLoader;
    mssm::FrameTimes                         frameTimes;
    bool                                     wantsVsync{true};
    std::string                              gpuName;

    void connect(); // instance, device and surfaces
    void disconnect();
    void reconnect();
    std::unique_ptr<VulkCanvasBackend> createBackend();
public:
    VulkCanvasWindow(std::string title, int width, int height);

    // These are null until the first update()
    mssm::Canvas3d* getCanvas() { return canvas.get(); }
    mssm::ImageLoader* getImageLoader() { return imageLoader.get(); }
    MeshLoader* getMeshLoader() { return meshLoader.get(); }

    const mssm::FrameTimes& getFrameTimes() const { return frameTimes; }

    VulkDevice& getDevice() { return *device; } // another one after the graphics card was lost

    void measureDrawing() override { canvasBackend->measureDrawing(); }
    double getDrawingMs() const override { return canvasBackend->getDrawingMs(); }

    bool hasQualitySettings() const override { return true; }

protected:
    void configure() override;
    bool beginDrawing(bool wasResized) override;
    void endDrawing(bool isClosing) override;
    void handleVsync(bool vsync) override;
};

#endif // VULKCANVASWINDOW_H
