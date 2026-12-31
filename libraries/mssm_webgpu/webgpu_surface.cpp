#include "webgpu_surface.h"

#include <algorithm>
#include <span>
#include <stdexcept>

namespace mssm {

namespace {

// Prefers a format that stores colors unchanged, because an sRGB format
// would make them brighter than on the other graphics back ends.
WGPUTextureFormat chooseFormat(WGPUSurface surface, WGPUAdapter adapter)
{
    WGPUSurfaceCapabilities capabilities{};
    if (wgpuSurfaceGetCapabilities(surface, adapter, &capabilities) != WGPUStatus_Success
        || capabilities.formatCount == 0) {
        throw std::runtime_error("WebGPU: this GPU can't draw to the window");
    }

    std::span formats(capabilities.formats, capabilities.formatCount);
    WGPUTextureFormat chosen = formats.front();
    for (auto format : formats) {
        if (format == WGPUTextureFormat_BGRA8Unorm || format == WGPUTextureFormat_RGBA8Unorm) {
            chosen = format;
            break;
        }
    }

    wgpuSurfaceCapabilitiesFreeMembers(capabilities);
    return chosen;
}

// The fastest one that doesn't wait for the monitor, if there is one
WGPUPresentMode choosePresentModeWithoutVsync(WGPUSurface surface, WGPUAdapter adapter)
{
    WGPUSurfaceCapabilities capabilities{};
    if (wgpuSurfaceGetCapabilities(surface, adapter, &capabilities) != WGPUStatus_Success) {
        return WGPUPresentMode_Fifo;
    }
    std::span modes(capabilities.presentModes, capabilities.presentModeCount);
    WGPUPresentMode chosen = WGPUPresentMode_Fifo;
    for (auto wanted : {WGPUPresentMode_Mailbox, WGPUPresentMode_Immediate}) {
        if (std::ranges::find(modes, wanted) != modes.end()) {
            chosen = wanted; // the last one is the best
        }
    }
    wgpuSurfaceCapabilitiesFreeMembers(capabilities);
    return chosen;
}

} // namespace

WebGpuSurface::WebGpuSurface(WebGpuContext& context, WebGpuSurfaceHandle surface)
    : context{context}, surface{std::move(surface)}
{
    format = chooseFormat(this->surface.get(), context.getAdapter());
}

WebGpuSurface::~WebGpuSurface()
{
    if (frameTexture && context.isLost()) {
        // The GPU was lost in the middle of a frame. Then wgpu-native can't let go of either of
        // these, and would end the program.
        static_cast<void>(frameTexture.release());
        static_cast<void>(surface.release());
    }
}

void WebGpuSurface::setVsync(bool vsync)
{
    presentMode = vsync ? WGPUPresentMode_Fifo : choosePresentModeWithoutVsync(surface.get(), context.getAdapter());
    width = 0; // so the next frame configures it again
}

void WebGpuSurface::configure(uint32_t newWidth, uint32_t newHeight)
{
    WGPUSurfaceConfiguration config{};
    config.device = context.getDevice();
    config.format = format;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = newWidth;
    config.height = newHeight;
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    config.presentMode = presentMode;
    wgpuSurfaceConfigure(surface.get(), &config);

    width = newWidth;
    height = newHeight;
}

WGPUTextureView WebGpuSurface::beginFrame(uint32_t newWidth, uint32_t newHeight)
{
    if (newWidth == 0 || newHeight == 0 || context.isLost()) {
        return nullptr;
    }
    if (newWidth != width || newHeight != height) {
        configure(newWidth, newHeight);
    }

    WGPUSurfaceTexture current{};
    wgpuSurfaceGetCurrentTexture(surface.get(), &current);
    frameTexture.reset(current.texture);

    if (current.status == WGPUSurfaceGetCurrentTextureStatus_Outdated
        || current.status == WGPUSurfaceGetCurrentTextureStatus_Lost) {
        // The window changed since it was configured, so configure it again and retry once
        frameTexture.reset();
        configure(newWidth, newHeight);
        wgpuSurfaceGetCurrentTexture(surface.get(), &current);
        frameTexture.reset(current.texture);
    }

    if (current.status == WGPUSurfaceGetCurrentTextureStatus_Error) {
        throw std::runtime_error("WebGPU: could not get a frame to draw to");
    }
    if (current.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal
        && current.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        frameTexture.reset();
        return nullptr;
    }

    frameView.reset(wgpuTextureCreateView(frameTexture.get(), nullptr));
    return frameView.get();
}

void WebGpuSurface::present()
{
    frameView.reset();
    if (context.isLost()) {
        return; // the destructor needs to know that there still is a frame
    }
    if (wgpuSurfacePresent(surface.get()) != WGPUStatus_Success) {
        // Releasing a texture that wasn't shown ends the program if the GPU is lost
        static_cast<void>(frameTexture.release());
    }
    frameTexture.reset();
}

} // namespace mssm
