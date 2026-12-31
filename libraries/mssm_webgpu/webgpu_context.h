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
    WebGpuBuffer   probe; // see isLost
    bool           lost{false};
    bool           canMeasure{false};

    static void onError(WGPUDevice const*, WGPUErrorType, WGPUStringView message, void* context, void*);
    static void onLost(WGPUDevice const*, WGPUDeviceLostReason, WGPUStringView message, void* context, void*);
    void createInstance();
    void finishWork();
    WebGpuAdapter requestAdapter(WGPUSurface surface);
    WebGpuAdapter findAdapter(const std::string& name, WGPUSurface surface);
public:
    WebGpuContext();
    ~WebGpuContext();
    WebGpuContext(const WebGpuContext&) = delete;
    WebGpuContext& operator=(const WebGpuContext&) = delete;

    // Picks a GPU that can draw to the surface, or any GPU if there is no surface. It prefers a
    // separate graphics card to one that is built into the processor. The environment variable
    // MSSM_GPU can choose one by a part of its name, as with Vulkan.
    void connect(WGPUSurface surface = nullptr);

    // Lets go of the GPU, so connect can be called again. Everything that was made with the
    // device must be gone by then, and surfaces need the new instance.
    void disconnect();

    // Whether the GPU stopped working for this program, such as when the computer slept or the
    // driver was restarted. That's for good: only a new device works again. wgpu-native ends the
    // whole program if it gets a frame or commands after that, so ask right before.
    bool isLost();

    // Whether it can measure how long it works on something
    bool canMeasureDrawing() const { return canMeasure; }

    // The GPU's name and the graphics API in use, such as "GeForce RTX 3060 (D3D12)"
    std::string description() const;

    WGPUInstance getInstance() const { return instance.get(); }
    WGPUAdapter  getAdapter() const { return adapter.get(); }
    WGPUDevice   getDevice() const { return device.get(); }
    WGPUQueue    getQueue() const { return queue.get(); }
};

} // namespace mssm

#endif // WEBGPU_CONTEXT_H
