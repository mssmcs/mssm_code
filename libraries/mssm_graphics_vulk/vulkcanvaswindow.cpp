#include "vulkcanvaswindow.h"

#include <chrono>
#include <stdexcept>
#include <thread>
#include <vector>

#include "paths.h"

using namespace mssm;

// VulkShaders needs this to find the compiled shaders
std::string findVulkanShader(const std::string& filename)
{
    return Paths::findAsset("vulkan/" + filename);
}

VulkCanvasWindow::VulkCanvasWindow(std::string title, int width, int height)
    : VulkanWindowGLFW(title, width, height), instance(getRequiredExtensions())
{
}

void VulkCanvasWindow::configure()
{
    VulkanWindowGLFW::configure(); // creates the window
    if (!getWindow()) {
        throw std::runtime_error("Could not create the window");
    }

    windowSurface = std::make_unique<VulkSurface>(instance, createSurface(instance));
    device = std::make_unique<VulkDevice>(instance, *windowSurface, std::vector<const char*>{VK_KHR_SWAPCHAIN_EXTENSION_NAME});
    auto size = getExtent();
    surface = std::make_unique<VulkCanvasSurface>(*device, *windowSurface, size.width, size.height);
    canvasBackend = std::make_unique<VulkCanvasBackend>(*device, surface->getFormat(), VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    canvas = std::make_unique<CanvasRenderer>(*canvasBackend);
    imageLoader = std::make_unique<CanvasImageLoader>(*canvasBackend);
    meshLoader = std::make_unique<CanvasMeshLoader>(*canvasBackend);
}

// For CanvasRenderer::setShadowMapSize
static int shadowMapSize(ShadowQuality quality)
{
    switch (quality) {
    case ShadowQuality::Off: return 0;
    case ShadowQuality::Low: return ShadowMapSize / 2;
    case ShadowQuality::High: break;
    }
    return ShadowMapSize;
}

bool VulkCanvasWindow::beginDrawing(bool /*wasResized*/)
{
    frameTimes.startFrame();
    canvasBackend->waitForNextFrame(); // the surface does it too, but then it can't be measured
    frameTimes.finish(FrameTimes::GpuWait);

    // Do this even if there is no frame to draw to, because the app draws either way
    canvas->setShadowMapSize(shadowMapSize(settings().shadows));
    canvas->setSmoothEdges(settings().smoothEdges);
    canvas->beginFrame(width(), height());

    auto size = getExtent(); // in pixels, which can be more than width() and height()
    if (!surface->beginFrame(*canvasBackend, size.width, size.height)) {
        // The app can still change images, and those changes have to go to the GPU at some time
        canvasBackend->draw({});
        // Nothing waits for the monitor's refresh when there is no frame (such as when
        // minimized), so rest a little instead of using a whole CPU core
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return false;
    }
    frameTimes.finish(FrameTimes::ScreenWait);
    return true;
}

void VulkCanvasWindow::endDrawing(bool /*isClosing*/)
{
    frameTimes.finish(FrameTimes::Program);
    if (settings().showFrameTimes) {
        canvas->resetClip();
        canvas->resetViewport();
        drawFrameTimes(*canvas, frameTimes);
    }
    canvas->endFrame();
    frameTimes.finish(FrameTimes::Engine);
    surface->present();
    frameTimes.finish(FrameTimes::Present);
}

void VulkCanvasWindow::handleVsync(bool vsync)
{
    surface->setVsync(vsync);
}
