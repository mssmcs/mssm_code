#ifndef OFFSCREENIMAGE_H
#define OFFSCREENIMAGE_H

#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <thread>
#include <vector>

#include "color.h"
#include "webgpu_context.h"

// A picture that WebGPU can draw to without a window, for tests
class OffscreenImage
{
    mssm::WebGpuContext&    context;
    mssm::WebGpuTexture     texture;
    mssm::WebGpuTextureView textureView;
public:
    static constexpr WGPUTextureFormat Format = WGPUTextureFormat_RGBA8Unorm;
    const uint32_t width;
    const uint32_t height;

    OffscreenImage(mssm::WebGpuContext& context, uint32_t width, uint32_t height)
        : context{context}, width{width}, height{height}
    {
        WGPUTextureDescriptor descriptor{};
        descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
        descriptor.dimension = WGPUTextureDimension_2D;
        descriptor.size = {width, height, 1};
        descriptor.format = Format;
        descriptor.mipLevelCount = 1;
        descriptor.sampleCount = 1;
        texture.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
        textureView.reset(wgpuTextureCreateView(texture.get(), nullptr));
    }

    WGPUTextureView view() const { return textureView.get(); }

    // Copies the pixels back from the GPU, one row after the other
    std::vector<mssm::Color> read()
    {
        uint32_t bytesPerRow = (width * 4 + 255) / 256 * 256; // WebGPU needs a multiple of 256

        WGPUBufferDescriptor bufferDesc{};
        bufferDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
        bufferDesc.size = uint64_t{bytesPerRow} * height;
        mssm::WebGpuBuffer buffer{wgpuDeviceCreateBuffer(context.getDevice(), &bufferDesc)};

        mssm::WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};
        WGPUTexelCopyTextureInfo source{};
        source.texture = texture.get();
        source.aspect = WGPUTextureAspect_All;
        WGPUTexelCopyBufferInfo destination{};
        destination.buffer = buffer.get();
        destination.layout.bytesPerRow = bytesPerRow;
        destination.layout.rowsPerImage = height;
        WGPUExtent3D size{width, height, 1};
        wgpuCommandEncoderCopyTextureToBuffer(encoder.get(), &source, &destination, &size);
        mssm::WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
        WGPUCommandBuffer commandList = commands.get();
        wgpuQueueSubmit(context.getQueue(), 1, &commandList);

        WGPUMapAsyncStatus status{};
        WGPUBufferMapCallbackInfo onMapped{};
        onMapped.mode = WGPUCallbackMode_AllowProcessEvents;
        onMapped.userdata1 = &status;
        onMapped.callback = [](WGPUMapAsyncStatus result, WGPUStringView, void* userdata, void*) {
            *static_cast<WGPUMapAsyncStatus*>(userdata) = result;
        };
        wgpuBufferMapAsync(buffer.get(), WGPUMapMode_Read, 0, bufferDesc.size, onMapped);
        for (int i = 0; i < 5000 && status == WGPUMapAsyncStatus{}; i++) {
            wgpuInstanceProcessEvents(context.getInstance());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (status != WGPUMapAsyncStatus_Success) {
            throw std::runtime_error("could not read the picture back from the GPU");
        }

        auto* bytes = static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(buffer.get(), 0, bufferDesc.size));
        std::vector<mssm::Color> pixels;
        for (uint32_t y = 0; y < height; y++) {
            for (uint32_t x = 0; x < width; x++) {
                auto* p = bytes + y * bytesPerRow + x * 4;
                pixels.push_back({p[0], p[1], p[2], p[3]});
            }
        }
        return pixels;
    }
};

#endif // OFFSCREENIMAGE_H
