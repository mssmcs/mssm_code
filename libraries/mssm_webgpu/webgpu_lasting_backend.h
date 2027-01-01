#ifndef WEBGPU_LASTING_BACKEND_H
#define WEBGPU_LASTING_BACKEND_H

#include <memory>

#include "gpulastingbackend.h"
#include "webgpu_canvas_backend.h"
#include "webgpu_context.h"

namespace mssm {

// A WebGpuCanvasBackend that can move to a new connection to the GPU. See GpuLastingBackend.
class WebGpuLastingBackend : public GpuLastingBackend {
public:
    // The context must already be connected, and must outlive this object
    WebGpuLastingBackend(WebGpuContext& context, WGPUTextureFormat targetFormat)
        : GpuLastingBackend{std::make_unique<WebGpuCanvasBackend>(context, targetFormat)}
    {
    }

    void reconnect(WebGpuContext& context, WGPUTextureFormat targetFormat)
    {
        GpuLastingBackend::reconnect(std::make_unique<WebGpuCanvasBackend>(context, targetFormat));
    }

    // See WebGpuCanvasBackend
    void setTarget(WGPUTextureView view, uint32_t width, uint32_t height)
    {
        static_cast<WebGpuCanvasBackend&>(connected()).setTarget(view, width, height);
    }
};

} // namespace mssm

#endif // WEBGPU_LASTING_BACKEND_H
