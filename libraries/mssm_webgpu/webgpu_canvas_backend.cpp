#include "webgpu_canvas_backend.h"

namespace mssm {

WebGpuCanvasBackend::WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat)
    : GpuCanvasBackend{std::make_unique<WebGpuLayer>(context, targetFormat)}, context{context}, layer{static_cast<WebGpuLayer&>(getDevice())}
{
}

void WebGpuCanvasBackend::setTarget(WGPUTextureView view, uint32_t width, uint32_t height)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
}

void WebGpuCanvasBackend::measureDrawing()
{
    if (!timer && context.canMeasureDrawing()) {
        timer.emplace(context);
    }
}

void WebGpuCanvasBackend::draw(const CanvasFrame& frame)
{
    if (!target) {
        return;
    }
    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};
    if (timer) {
        timer->start(encoder.get());
    }
    layer.setEncoder(encoder.get());
    drawFrame(frame, *WebGpuLayer::createTarget(target), targetWidth, targetHeight);
    layer.setEncoder(nullptr);
    if (timer) {
        timer->finish(encoder.get());
    }
    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
    WGPUCommandBuffer commandList = commands.get();
    if (context.isLost()) {
        return;
    }
    wgpuQueueSubmit(context.getQueue(), 1, &commandList);
    if (timer) {
        timer->wasSubmitted();
    }
}

} // namespace mssm
