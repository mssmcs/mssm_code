#ifndef WEBGPU_CONTEXT_H
#define WEBGPU_CONTEXT_H

#include <string>

#include "webgpu_handle.h"

namespace mssm {

std::string toString(WGPUStringView text);

// The connection to the GPU. Setup problems throw std::runtime_error.
//
// It connects in two steps, because a window's surface needs the instance,
// and choosing the right GPU needs the window's surface.
class WebGpuContext {
private:
    WebGpuInstance instance;
    WebGpuAdapter  adapter;
    WebGpuDevice   device;
    WebGpuQueue    queue;

    WebGpuAdapter requestAdapter(WGPUSurface surface);
    WebGpuAdapter findAdapter(const std::string& name, WGPUSurface surface);
public:
    WebGpuContext();

    // Picks a GPU that can draw to the surface, or any GPU if there is no surface. It prefers a
    // separate graphics card to one that is built into the processor. The environment variable
    // MSSM_GPU can choose one by a part of its name, as with Vulkan.
    void connect(WGPUSurface surface = nullptr);

    // The GPU's name and the graphics API in use, such as "GeForce RTX 3060 (D3D12)"
    std::string description() const;

    WGPUInstance getInstance() const { return instance.get(); }
    WGPUAdapter  getAdapter() const { return adapter.get(); }
    WGPUDevice   getDevice() const { return device.get(); }
    WGPUQueue    getQueue() const { return queue.get(); }
};

} // namespace mssm

#endif // WEBGPU_CONTEXT_H
