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

    std::cerr << "WebGPU is using " << context.description() << std::endl;
}

bool WebGpuWindow::beginDrawing(bool /*wasResized*/)
{
    // The size in pixels, which is larger than width() and height() on some high resolution screens
    int pixelWidth{};
    int pixelHeight{};
    glfwGetFramebufferSize(getWindow(), &pixelWidth, &pixelHeight);

    frameView = surface->beginFrame(pixelWidth, pixelHeight);
    if (!frameView) {
        // Nothing waits for the monitor's refresh when there is no frame (such as when
        // minimized), so rest a little instead of using a whole CPU core
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return frameView != nullptr;
}

void WebGpuWindow::endDrawing(bool /*isClosing*/)
{
    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};

    WGPURenderPassColorAttachment color{};
    color.view = frameView;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue = {background.rD(), background.gD(), background.bD(), 1.0};

    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;

    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder.get(), &descriptor)};
    wgpuRenderPassEncoderEnd(pass.get());
    pass.reset();

    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
    WGPUCommandBuffer commandList = commands.get();
    wgpuQueueSubmit(context.getQueue(), 1, &commandList);

    surface->present();
    frameView = nullptr;
}
