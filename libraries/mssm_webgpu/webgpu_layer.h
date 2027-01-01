#ifndef WEBGPU_LAYER_H
#define WEBGPU_LAYER_H

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "gpudevice.h"
#include "webgpu_context.h"

namespace mssm {

// Lets the drawing code in gpu_canvas use WebGPU
class WebGpuLayer : public GpuDevice {
private:
    WebGpuContext&     context;
    WGPUTextureFormat  windowFormat;
    WGPUCommandEncoder encoder{nullptr};

public:
    // The context must already be connected, and must outlive this object
    WebGpuLayer(WebGpuContext& context, WGPUTextureFormat windowFormat);

    std::unique_ptr<GpuTexture> createTexture(const GpuTextureInfo& info) override;
    void writeTexture(GpuTexture& texture, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    std::unique_ptr<GpuSampler> createSampler(GpuSamplerKind kind) override;
    std::unique_ptr<GpuBuffer> createBuffer(GpuBufferKind kind, size_t numBytes) override;
    void writeBuffer(GpuBuffer& buffer, const void* data, size_t numBytes) override;
    std::unique_ptr<GpuShader> createShader(const GpuShaderCode& code) override;
    std::unique_ptr<GpuBindLayout> createBindLayout(std::span<const GpuBindKind> kinds) override;
    std::unique_ptr<GpuBindings> createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values) override;
    std::unique_ptr<GpuPipeline> createPipeline(const GpuPipelineInfo& info) override;
    std::optional<std::string> findMistake(const std::function<void()>& make) override;
    std::unique_ptr<GpuPass> beginPass(const GpuPassInfo& info) override;

    // Where beginPass puts its passes. It must be set for each frame, and isn't used after that.
    void setEncoder(WGPUCommandEncoder commands) { encoder = commands; }

    // For drawing to a window, or what is shown instead of one. The view must outlive this.
    static std::unique_ptr<GpuTexture> createTarget(WGPUTextureView view);
};

} // namespace mssm

#endif // WEBGPU_LAYER_H
