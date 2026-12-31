#include "webgpu_context.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#include <webgpu/wgpu.h>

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

std::string adapterDescription(WGPUAdapter adapter)
{
    WGPUAdapterInfo info{};
    if (wgpuAdapterGetInfo(adapter, &info) != WGPUStatus_Success) {
        return "unknown";
    }
    std::string text = toString(info.device) + " (" + backendName(info.backendType) + ")";
    wgpuAdapterInfoFreeMembers(info);
    return text;
}

bool canDrawTo(WGPUAdapter adapter, WGPUSurface surface)
{
    if (!surface) {
        return true;
    }
    WGPUSurfaceCapabilities capabilities{};
    bool canDraw = wgpuSurfaceGetCapabilities(surface, adapter, &capabilities) == WGPUStatus_Success && capabilities.formatCount > 0;
    wgpuSurfaceCapabilitiesFreeMembers(capabilities);
    return canDraw;
}

} // namespace

std::string toString(WGPUStringView text)
{
    if (text.data == nullptr) {
        return {};
    }
    return text.length == WGPU_STRLEN ? std::string(text.data) : std::string(text.data, text.length);
}

// WebGPU calls this for mistakes such as a bad shader. It can't throw, because
// it is called from inside the WebGPU library.
void WebGpuContext::onError(WGPUDevice const*, WGPUErrorType, WGPUStringView message, void* context, void*)
{
    // wgpu-native reports most calls on a lost device as mistakes, instead of with onLost
    std::string text = toString(message);
    bool&       lost = static_cast<WebGpuContext*>(context)->lost;
    lost = lost || text.find("device is lost") != std::string::npos;
    if (!lost) { // otherwise there can be many, and they all come from that
        std::cerr << "WebGPU error: " << text << std::endl;
    }
}

void WebGpuContext::onLost(WGPUDevice const*, WGPUDeviceLostReason, WGPUStringView, void* context, void*)
{
    static_cast<WebGpuContext*>(context)->lost = true;
}

WebGpuContext::WebGpuContext()
{
    createInstance();
}

WebGpuContext::~WebGpuContext()
{
    if (isLost()) {
        static_cast<void>(device.release()); // see disconnect
    }
}

void WebGpuContext::createInstance()
{
    instance.reset(wgpuCreateInstance(nullptr));
    if (!instance) {
        throw std::runtime_error("WebGPU: could not create an instance");
    }
}

// With D3D12, a frame that is still being drawn keeps the window, so nothing else could draw to it
void WebGpuContext::finishWork()
{
    using namespace std::chrono_literals;

    auto isDone = std::make_unique<bool>(false);
    WGPUQueueWorkDoneCallbackInfo onDone{};
    onDone.mode = WGPUCallbackMode_AllowProcessEvents;
    onDone.userdata1 = isDone.get();
    onDone.callback = [](WGPUQueueWorkDoneStatus, WGPUStringView, void* done, void*) { *static_cast<bool*>(done) = true; };
    wgpuQueueOnSubmittedWorkDone(queue.get(), onDone);

    const auto deadline = std::chrono::steady_clock::now() + 500ms; // a lost GPU may never finish
    wgpuInstanceProcessEvents(instance.get());
    while (!*isDone && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
        wgpuInstanceProcessEvents(instance.get());
    }
    if (!*isDone) {
        static_cast<void>(isDone.release()); // the callback could still come
    }
}

void WebGpuContext::disconnect()
{
    if (isLost()) {
        finishWork();

        // Releasing a lost device ends the program, because wgpu-native waits for its work first.
        // Some of its memory stays in use because of that.
        static_cast<void>(device.release());
    }
    probe.reset();
    queue.reset();
    device.reset();
    adapter.reset();
    lost = false;
    createInstance();
}

bool WebGpuContext::isLost()
{
    if (device && !lost) {
        // The first call notices it if the driver says so, and the second one reports it. It writes nothing.
        wgpuInstanceProcessEvents(instance.get());
        wgpuQueueWriteBuffer(queue.get(), probe.get(), 0, nullptr, 0);
    }
    return lost;
}

WebGpuAdapter WebGpuContext::requestAdapter(WGPUSurface surface)
{
    Request<WebGpuAdapter> adapterRequest;

    WGPURequestAdapterOptions options{};
    options.featureLevel = WGPUFeatureLevel_Core;
    options.powerPreference = WGPUPowerPreference_HighPerformance;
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
    return std::move(adapterRequest.result);
}

WebGpuAdapter WebGpuContext::findAdapter(const std::string& name, WGPUSurface surface)
{
    std::vector<WGPUAdapter> found(wgpuInstanceEnumerateAdapters(instance.get(), nullptr, nullptr));
    found.resize(wgpuInstanceEnumerateAdapters(instance.get(), nullptr, found.data()));
    std::vector<WebGpuAdapter> adapters(found.begin(), found.end()); // so they release themselves

    std::string names;
    for (auto& candidate : adapters) {
        std::string candidateName = adapterDescription(candidate.get());
        names += "\n  " + candidateName;
        if (candidateName.find(name) != std::string::npos && canDrawTo(candidate.get(), surface)) {
            return std::move(candidate);
        }
    }
    throw std::runtime_error("MSSM_GPU is set to \"" + name + "\", but the graphics cards are:" + names);
}

void WebGpuContext::connect(WGPUSurface surface)
{
    const char* wanted = std::getenv("MSSM_GPU");
    adapter = wanted ? findAdapter(wanted, surface) : requestAdapter(surface);

    Request<WebGpuDevice> deviceRequest;

    WGPUDeviceDescriptor descriptor{};
    descriptor.uncapturedErrorCallbackInfo.callback = onError;
    descriptor.uncapturedErrorCallbackInfo.userdata1 = this;
    descriptor.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
    descriptor.deviceLostCallbackInfo.callback = onLost;
    descriptor.deviceLostCallbackInfo.userdata1 = this;

    const WGPUFeatureName timestamps = WGPUFeatureName_TimestampQuery;
    canMeasure = wgpuAdapterHasFeature(adapter.get(), timestamps);
    if (canMeasure) {
        descriptor.requiredFeatureCount = 1;
        descriptor.requiredFeatures = &timestamps;
    }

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

    WGPUBufferDescriptor probeDesc{};
    probeDesc.usage = WGPUBufferUsage_CopyDst;
    probeDesc.size = 4;
    probe.reset(wgpuDeviceCreateBuffer(device.get(), &probeDesc));
}

std::string WebGpuContext::description() const
{
    return adapter ? adapterDescription(adapter.get()) : "not connected";
}

} // namespace mssm
