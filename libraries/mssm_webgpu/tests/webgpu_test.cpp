#include <gtest/gtest.h>
#include <iostream>
#include <stdexcept>

#include "offscreenimage.h"
#include "webgpu_context.h"

using namespace mssm;

// Fills a small picture with a color, without a window, and reads it back.
// This checks that the WebGPU library links, loads and can use a GPU (or a software one).
TEST(WebGpu, ClearsAPictureToAColor)
{
    WebGpuContext context;
    try {
        context.connect();
    }
    catch (const std::runtime_error& e) {
        GTEST_SKIP() << e.what();
    }
    std::cout << "GPU: " << context.description() << std::endl;

    OffscreenImage image(context, 64, 64);

    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};
    WGPURenderPassColorAttachment color{};
    color.view = image.view();
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue = {1.0, 0.0, 0.2, 1.0};
    WGPURenderPassDescriptor passDesc{};
    passDesc.colorAttachmentCount = 1;
    passDesc.colorAttachments = &color;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder.get(), &passDesc)};
    wgpuRenderPassEncoderEnd(pass.get());
    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
    WGPUCommandBuffer commandList = commands.get();
    wgpuQueueSubmit(context.getQueue(), 1, &commandList);

    EXPECT_EQ(image.read()[32 * 64 + 32], Color(255, 0, 51));
}
