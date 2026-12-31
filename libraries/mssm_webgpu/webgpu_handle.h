#ifndef WEBGPU_HANDLE_H
#define WEBGPU_HANDLE_H

#include <memory>
#include <type_traits>

#include <webgpu/webgpu.h>

namespace mssm {

// Smart pointers for WebGPU objects, so they release themselves.
// Use get() to pass one to a wgpu function.
template <auto Release>
struct WebGpuRelease {
    template <typename T>
    void operator()(T* object) const { Release(object); }
};

template <typename Handle, auto Release>
using WebGpuHandle = std::unique_ptr<std::remove_pointer_t<Handle>, WebGpuRelease<Release>>;

using WebGpuInstance       = WebGpuHandle<WGPUInstance, wgpuInstanceRelease>;
using WebGpuAdapter        = WebGpuHandle<WGPUAdapter, wgpuAdapterRelease>;
using WebGpuDevice         = WebGpuHandle<WGPUDevice, wgpuDeviceRelease>;
using WebGpuQueue          = WebGpuHandle<WGPUQueue, wgpuQueueRelease>;
using WebGpuSurfaceHandle  = WebGpuHandle<WGPUSurface, wgpuSurfaceRelease>;
using WebGpuTexture        = WebGpuHandle<WGPUTexture, wgpuTextureRelease>;
using WebGpuTextureView    = WebGpuHandle<WGPUTextureView, wgpuTextureViewRelease>;
using WebGpuBuffer         = WebGpuHandle<WGPUBuffer, wgpuBufferRelease>;
using WebGpuSampler        = WebGpuHandle<WGPUSampler, wgpuSamplerRelease>;
using WebGpuShader         = WebGpuHandle<WGPUShaderModule, wgpuShaderModuleRelease>;
using WebGpuBindLayout     = WebGpuHandle<WGPUBindGroupLayout, wgpuBindGroupLayoutRelease>;
using WebGpuBindGroup      = WebGpuHandle<WGPUBindGroup, wgpuBindGroupRelease>;
using WebGpuPipelineLayout = WebGpuHandle<WGPUPipelineLayout, wgpuPipelineLayoutRelease>;
using WebGpuPipeline       = WebGpuHandle<WGPURenderPipeline, wgpuRenderPipelineRelease>;
using WebGpuCommandEncoder = WebGpuHandle<WGPUCommandEncoder, wgpuCommandEncoderRelease>;
using WebGpuCommandBuffer  = WebGpuHandle<WGPUCommandBuffer, wgpuCommandBufferRelease>;
using WebGpuRenderPass     = WebGpuHandle<WGPURenderPassEncoder, wgpuRenderPassEncoderRelease>;
using WebGpuComputePass    = WebGpuHandle<WGPUComputePassEncoder, wgpuComputePassEncoderRelease>;
using WebGpuQuerySet       = WebGpuHandle<WGPUQuerySet, wgpuQuerySetRelease>;

} // namespace mssm

#endif // WEBGPU_HANDLE_H
