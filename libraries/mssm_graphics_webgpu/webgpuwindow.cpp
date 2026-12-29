#include "webgpuwindow.h"

#include <chrono>
#include <stdexcept>
#include <thread>

#include <GLFW/glfw3.h>

#include "webgpu_glfw_surface.h"

using namespace mssm;

WebGpuWindow::WebGpuWindow(std::string title, int width, int height)
    : CoreWindowGLFW(title, width, height, false)
{
}

void WebGpuWindow::configure()
{
    CoreWindowGLFW::configure(); // creates the window
    if (!getWindow()) {
        throw std::runtime_error("Could not create the window");
    }

    auto windowSurface = createWebGpuSurface(context.getInstance(), getWindow());
    context.connect(windowSurface.get());
    surface = std::make_unique<WebGpuSurface>(context, std::move(windowSurface));
    canvasBackend = std::make_unique<WebGpuCanvasBackend>(context, surface->getFormat());
    canvas = std::make_unique<CanvasRenderer>(*canvasBackend);
    imageLoader = std::make_unique<CanvasImageLoader>(*canvasBackend);
    meshLoader = std::make_unique<CanvasMeshLoader>(*canvasBackend);

    std::cerr << "WebGPU is using " << context.description() << std::endl;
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

bool WebGpuWindow::beginDrawing(bool /*wasResized*/)
{
    frameTimes.startFrame();

    // Do this even if there is no frame to draw to, because the app draws either way
    canvas->setShadowMapSize(shadowMapSize(settings().shadows));
    canvas->setSmoothEdges(settings().smoothEdges);
    canvas->beginFrame(width(), height());

    // The size in pixels, which is larger than width() and height() on some high resolution screens
    int pixelWidth{};
    int pixelHeight{};
    glfwGetFramebufferSize(getWindow(), &pixelWidth, &pixelHeight);

    WGPUTextureView frameView = surface->beginFrame(pixelWidth, pixelHeight);
    if (!frameView) {
        // Nothing waits for the monitor's refresh when there is no frame (such as when
        // minimized), so rest a little instead of using a whole CPU core
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return false;
    }
    frameTimes.finish(FrameTimes::ScreenWait);
    canvasBackend->setTarget(frameView, pixelWidth, pixelHeight);
    return true;
}

void WebGpuWindow::endDrawing(bool /*isClosing*/)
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

void WebGpuWindow::handleVsync(bool vsync)
{
    surface->setVsync(vsync);
}
