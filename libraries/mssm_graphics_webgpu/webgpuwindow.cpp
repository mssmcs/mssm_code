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

    connect();
    canvasBackend = std::make_unique<WebGpuLastingBackend>(context, surface->getFormat());
    canvas = std::make_unique<CanvasRenderer>(*canvasBackend);
    imageLoader = std::make_unique<CanvasImageLoader>(*canvasBackend);
    meshLoader = std::make_unique<CanvasMeshLoader>(*canvasBackend);

    gpuName = context.description();
    std::cerr << "WebGPU is using " << gpuName << std::endl;
}

void WebGpuWindow::connect()
{
    auto windowSurface = createWebGpuSurface(context.getInstance(), getWindow());
    context.connect(windowSurface.get());
    surface = std::make_unique<WebGpuSurface>(context, std::move(windowSurface));
    surface->setVsync(wantsVsync);
}

void WebGpuWindow::disconnect()
{
    canvasBackend->disconnect();
    surface.reset();
    context.disconnect();
}

// The graphics card can take some time to wake up. At first, there may be only a slower one.
void WebGpuWindow::reconnect()
{
    using namespace std::chrono_literals;

    const auto start = std::chrono::steady_clock::now();
    while (true) {
        const auto waited = std::chrono::steady_clock::now() - start;
        try {
            connect();
            if (context.description() == gpuName || waited > 5s) {
                canvasBackend->reconnect(context, surface->getFormat());
                if (!context.isLost()) {
                    break;
                }
                throw std::runtime_error("WebGPU: the graphics card stopped working");
            }
        }
        catch (const std::runtime_error&) {
            if (waited > 30s) {
                throw;
            }
        }
        disconnect();
        std::this_thread::sleep_for(250ms);
    }
    gpuName = context.description();
    std::cerr << "WebGPU is connected again, to " << gpuName << std::endl;
}

bool WebGpuWindow::beginDrawing(bool /*wasResized*/)
{
    if (sleepNotice.isSleeping()) {
        // A connection rarely survives this, and wgpu-native would end the program if it's lost
        // while it waits for a frame. So close it before, and make a new one after.
        disconnect();
        sleepNotice.waitUntilAwake();
        reconnect();
    }
    else if (context.isLost()) {
        std::cerr << "WebGPU lost its connection to the graphics card" << std::endl;
#ifdef _WIN32
        if (surface->isStuck()) {
            throw std::runtime_error("WebGPU: the graphics card stopped working in the middle of a frame");
        }
#endif
        disconnect();
        reconnect();
    }

    frameTimes.startFrame();

    // Do this even if there is no frame to draw to, because the app draws either way
    canvas->setShadowMapSize(static_cast<int>(settings().shadows));
    canvas->setSmoothEdges(settings().smoothEdges);
    canvas->setGlowAllowed(settings().glow);
    canvas->setOcclusionAllowed(settings().ambientOcclusion);
    canvas->setFarDetail(static_cast<int>(settings().farDetail) / 100.0);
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
    wantsVsync = vsync;
    surface->setVsync(vsync);
}
