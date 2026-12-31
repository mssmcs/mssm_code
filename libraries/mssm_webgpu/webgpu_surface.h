#ifndef WEBGPU_SURFACE_H
#define WEBGPU_SURFACE_H

#include <cstdint>

#include "webgpu_context.h"

namespace mssm {

// The part of a window that WebGPU draws to. It works the same on every platform;
// only creating the WGPUSurface differs (see webgpu_glfw_surface.h).
//
// For each frame: call beginFrame, draw to the view it returns, then call present.
class WebGpuSurface {
private:
    WebGpuContext&      context;
    WebGpuSurfaceHandle surface;
    WGPUTextureFormat   format{WGPUTextureFormat_Undefined};
    WGPUPresentMode     presentMode{WGPUPresentMode_Fifo};
    uint32_t            width{0};
    uint32_t            height{0};
    WebGpuTexture       frameTexture;
    WebGpuTextureView   frameView;

    void configure(uint32_t newWidth, uint32_t newHeight);
public:
    // The context must already be connected, and must outlive this object
    WebGpuSurface(WebGpuContext& context, WebGpuSurfaceHandle surface);
    ~WebGpuSurface();
    WebGpuSurface(const WebGpuSurface&) = delete;
    WebGpuSurface& operator=(const WebGpuSurface&) = delete;

    // Width and height are in pixels. Returns null if there is nothing to draw to
    // this time, for example because the window is minimized, or the GPU is lost
    // (see WebGpuContext::isLost).
    WGPUTextureView beginFrame(uint32_t newWidth, uint32_t newHeight);

    // Shows the frame. This waits for the monitor's refresh, unless vsync is off.
    void present();

    // Whether the GPU was lost in the middle of a frame. Then this surface can't let go of the window,
    // and on Windows no other surface can draw to it.
    bool isStuck() const { return frameTexture && context.isLost(); }

    // Whether present waits for the monitor's refresh, as it does at first. Without that, a frame can
    // replace the one before while the monitor shows it. Call this between frames.
    void setVsync(bool vsync);

    WGPUTextureFormat getFormat() const { return format; }
};

} // namespace mssm

#endif // WEBGPU_SURFACE_H
