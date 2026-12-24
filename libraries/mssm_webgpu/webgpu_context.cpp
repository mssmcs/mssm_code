#include "webgpu_context.h"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace mssm {

namespace {

template <typename Handle>
struct Request {
    bool        done{false};
    Handle      result;
    std::string error;
};

template <typename Handle>
void waitFor(WGPUInstance instance, Request<Handle>& request, const std::string& name)
{
    using namespace std::chrono_literals;

    auto deadline = std::chrono::steady_clock::now() + 10s;
    wgpuInstanceProcessEvents(instance);
    while (!request.done && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
        wgpuInstanceProcessEvents(instance);
    }

    if (!request.done) {
        throw std::runtime_error("WebGPU: timed out waiting for " + name);
    }
    if (!request.result) {
        throw std::runtime_error("WebGPU: could not get " + name + ": " + request.error);
    }
}

// WebGPU calls this for mistakes such as a bad shader. It can't throw, because
// it is called from inside the WebGPU library.
void onError(WGPUDevice const*, WGPUErrorType, WGPUStringView message, void*, void*)
{
    std::cerr << "WebGPU error: " << toString(message) << std::endl;
}

const char* backendName(WGPUBackendType backend)
{
    switch (backend) {
    case WGPUBackendType_D3D11:    return "D3D11";
    case WGPUBackendType_D3D12:    return "D3D12";
    case WGPUBackendType_Metal:    return "Metal";
    case WGPUBackendType_Vulkan:   return "Vulkan";
    case WGPUBackendType_OpenGL:   return "OpenGL";
    case WGPUBackendType_OpenGLES: return "OpenGL ES";
    default:                       return "unknown API";
    }
}

} // namespace

std::string toString(WGPUStringView text)
{
    if (text.data == nullptr) {
        return {};
    }
    return text.length == WGPU_STRLEN ? std::string(text.data) : std::string(text.data, text.length);
}

WebGpuContext::WebGpuContext()
    : instance{wgpuCreateInstance(nullptr)}
{
    if (!instance) {
        throw std::runtime_error("WebGPU: could not create an instance");
    }
}

void WebGpuContext::connect(WGPUSurface surface)
{
    Request<WebGpuAdapter> adapterRequest;

    WGPURequestAdapterOptions options{};
    options.featureLevel = WGPUFeatureLevel_Core;
    options.compatibleSurface = surface;

    WGPURequestAdapterCallbackInfo onAdapter{};
    onAdapter.mode = WGPUCallbackMode_AllowProcessEvents;
    onAdapter.userdata1 = &adapterRequest;
    onAdapter.callback = [](WGPURequestAdapterStatus, WGPUAdapter result, WGPUStringView message, void* userdata, void*) {
        auto& request = *static_cast<Request<WebGpuAdapter>*>(userdata);
        request.result.reset(result);
        request.error = toString(message);
        request.done = true;
    };

    wgpuInstanceRequestAdapter(instance.get(), &options, onAdapter);
    waitFor(instance.get(), adapterRequest, "a GPU");
    adapter = std::move(adapterRequest.result);

    Request<WebGpuDevice> deviceRequest;

    WGPUDeviceDescriptor descriptor{};
    descriptor.uncapturedErrorCallbackInfo.callback = onError;

    WGPURequestDeviceCallbackInfo onDevice{};
    onDevice.mode = WGPUCallbackMode_AllowProcessEvents;
    onDevice.userdata1 = &deviceRequest;
    onDevice.callback = [](WGPURequestDeviceStatus, WGPUDevice result, WGPUStringView message, void* userdata, void*) {
        auto& request = *static_cast<Request<WebGpuDevice>*>(userdata);
        request.result.reset(result);
        request.error = toString(message);
        request.done = true;
    };

    wgpuAdapterRequestDevice(adapter.get(), &descriptor, onDevice);
    waitFor(instance.get(), deviceRequest, "a GPU device");
    device = std::move(deviceRequest.result);

    queue.reset(wgpuDeviceGetQueue(device.get()));
}

std::string WebGpuContext::description() const
{
    WGPUAdapterInfo info{};
    if (!adapter || wgpuAdapterGetInfo(adapter.get(), &info) != WGPUStatus_Success) {
        return "not connected";
    }
    std::string text = toString(info.device) + " (" + backendName(info.backendType) + ")";
    wgpuAdapterInfoFreeMembers(info);
    return text;
}

} // namespace mssm
