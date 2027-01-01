#ifndef WEBGPU_LAYER_H
#define WEBGPU_LAYER_H

#include <optional>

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
    std::unique_ptr<GpuShader> createShader(const char* code) override;
    std::unique_ptr<GpuBindLayout> createBindLayout(std::span<const GpuBindKind> kinds) override;
    std::unique_ptr<GpuBindings> createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values) override;
    std::unique_ptr<GpuPipeline> createPipeline(const GpuPipelineInfo& info) override;
    std::unique_ptr<GpuPass> beginPass(const GpuPassInfo& info) override;

    // Where beginPass puts its passes. It must be set for each frame, and isn't used after that.
    void setEncoder(WGPUCommandEncoder commands) { encoder = commands; }

    // For the code that still uses WebGPU itself. The objects must be from a WebGpuLayer, and keep what this returns.
    static WGPUTexture get(const GpuTexture& texture);
    static WGPUBuffer get(const GpuBuffer& buffer);
    static WGPUBindGroupLayout get(const GpuBindLayout& layout);
    static WGPUBindGroup get(const GpuBindings& bindings);
};

// A pass that WebGPU has already started. Whoever started it also ends it.
class WebGpuPass : public GpuPass {
private:
    WGPURenderPassEncoder pass;

public:
    explicit WebGpuPass(WGPURenderPassEncoder pass) : pass{pass} {}

    void setPipeline(const GpuPipeline& pipeline) override;
    void setBindings(uint32_t group, const GpuBindings& bindings, std::optional<size_t> offset = std::nullopt) override;
    void setVertices(uint32_t slot, const GpuBuffer& buffer) override;
    void setIndices(const GpuBuffer& buffer) override;
    void setClip(const CanvasRect& pixels) override;
    void setViewport(const CanvasRect& pixels) override;
    void draw(const GpuRange& vertices, const GpuRange& instances = {0, 1}) override;
    void drawIndexed(uint32_t indexCount, const GpuRange& instances) override;
};

} // namespace mssm

#endif // WEBGPU_LAYER_H
