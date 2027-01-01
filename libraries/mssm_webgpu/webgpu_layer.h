#ifndef WEBGPU_LAYER_H
#define WEBGPU_LAYER_H

#include "gpudevice.h"
#include "webgpu_context.h"

namespace mssm {

// Lets the drawing code in gpu_canvas use WebGPU
class WebGpuLayer : public GpuDevice {
private:
    WebGpuContext&    context;
    WGPUTextureFormat windowFormat;

public:
    // The context must already be connected, and must outlive this object
    WebGpuLayer(WebGpuContext& context, WGPUTextureFormat windowFormat);

    std::unique_ptr<GpuTexture> createTexture(const GpuTextureInfo& info) override;
    void writeTexture(GpuTexture& texture, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    std::unique_ptr<GpuSampler> createSampler(const GpuSamplerInfo& info) override;
    std::unique_ptr<GpuBuffer> createBuffer(GpuBufferKind kind, size_t numBytes) override;
    void writeBuffer(GpuBuffer& buffer, const void* data, size_t numBytes) override;
    std::unique_ptr<GpuShader> createShader(const char* code) override;
    std::unique_ptr<GpuBindLayout> createBindLayout(std::span<const GpuBindKind> kinds) override;
    std::unique_ptr<GpuBindings> createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values) override;
    std::unique_ptr<GpuPipeline> createPipeline(const GpuPipelineInfo& info) override;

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
    void setBindings(uint32_t group, const GpuBindings& bindings) override;
    void setVertices(const GpuBuffer& buffer, size_t numBytes) override;
    void setClip(const CanvasRect& pixels) override;
    void draw(uint32_t firstVertex, uint32_t vertexCount) override;
};

} // namespace mssm

#endif // WEBGPU_LAYER_H
