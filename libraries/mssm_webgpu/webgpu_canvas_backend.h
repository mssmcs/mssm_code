#ifndef WEBGPU_CANVAS_BACKEND_H
#define WEBGPU_CANVAS_BACKEND_H

#include <memory>
#include <optional>

#include "gpucanvasbackend.h"
#include "webgpu_context.h"
#include "webgpu_drawing_timer.h"
#include "webgpu_layer.h"

namespace mssm {

// Draws a CanvasRenderer's frames with WebGPU
class WebGpuCanvasBackend : public GpuCanvasBackend {
private:
    WebGpuContext&                    context;
    WebGpuLayer&                      layer; // GpuCanvasBackend keeps it
    std::optional<WebGpuDrawingTimer> timer; // see measureDrawing

    WGPUTextureView target{nullptr};
    uint32_t        targetWidth{0};
    uint32_t        targetHeight{0};

public:
    // The context must already be connected, and must outlive this object
    WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat);

    // Where to draw the next frame. The size is in pixels.
    void setTarget(WGPUTextureView view, uint32_t width, uint32_t height);

    void draw(const CanvasFrame& frame) override;
    void measureDrawing() override;
    double getDrawingMs() const override { return timer ? timer->getMs() : 0; }
};

} // namespace mssm

#endif // WEBGPU_CANVAS_BACKEND_H
