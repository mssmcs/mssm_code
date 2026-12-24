#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <iostream>
#include <stdexcept>
#include <thread>

#include "webgpu_context.h"

using namespace mssm;

// Fills a small texture with a color, without a window, and reads one pixel back.
// This checks that the WebGPU library links, loads and can use a GPU (or a software one).
TEST(WebGpu, ClearsATextureToAColor)
{
    WebGpuContext context;
    try {
        context.connect();
    }
    catch (const std::runtime_error& e) {
        GTEST_SKIP() << e.what();
    }
    std::cout << "GPU: " << context.description() << std::endl;

    constexpr uint32_t size = 64;
    constexpr uint32_t bytesPerRow = 256; // WebGPU needs a multiple of 256

    WGPUTextureDescriptor textureDesc{};
    textureDesc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    textureDesc.dimension = WGPUTextureDimension_2D;
    textureDesc.size = {size, size, 1};
    textureDesc.format = WGPUTextureFormat_RGBA8Unorm;
    textureDesc.mipLevelCount = 1;
    textureDesc.sampleCount = 1;
    WebGpuTexture texture{wgpuDeviceCreateTexture(context.getDevice(), &textureDesc)};
    WebGpuTextureView view{wgpuTextureCreateView(texture.get(), nullptr)};

    WGPUBufferDescriptor bufferDesc{};
    bufferDesc.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
    bufferDesc.size = bytesPerRow * size;
    WebGpuBuffer buffer{wgpuDeviceCreateBuffer(context.getDevice(), &bufferDesc)};

    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};

    WGPURenderPassColorAttachment color{};
    color.view = view.get();
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue = {1.0, 0.0, 0.2, 1.0};
    WGPURenderPassDescriptor passDesc{};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &color;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder.get(), &passDesc)};
    wgpuRenderPassEncoderEnd(pass.get());

    WGPUTexelCopyTextureInfo source{};
    source.texture = texture.get();
    source.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo destination{};
    destination.buffer = buffer.get();
    destination.layout.bytesPerRow = bytesPerRow;
    destination.layout.rowsPerImage = size;
    wgpuCommandEncoderCopyTextureToBuffer(encoder.get(), &source, &destination, &textureDesc.size);

    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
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
    ASSERT_EQ(status, WGPUMapAsyncStatus_Success);

    auto* pixels = static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(buffer.get(), 0, bufferDesc.size));
    ASSERT_NE(pixels, nullptr);
    auto* middle = pixels + size / 2 * bytesPerRow + size / 2 * 4;
    EXPECT_EQ(middle[0], 255);
    EXPECT_EQ(middle[1], 0);
    EXPECT_EQ(middle[2], 51);
    EXPECT_EQ(middle[3], 255);
}
