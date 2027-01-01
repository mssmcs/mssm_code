#ifndef VULKLAYER_H
#define VULKLAYER_H

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gpudevice.h"
#include "vulkcommandbuffers.h"
#include "vulkdevice.h"

// Lets the drawing code in gpu_canvas use Vulkan. That code has the model of WebGPU, so this takes care
// of what Vulkan leaves to the program:
//
// - The program works on one frame while the GPU still draws the one before. What is destroyed is kept
//   until the GPU is done with it.
// - Everything that is written to textures and buffers is copied at the start of the next frame, before
//   its passes. So a frame before it never sees the changes.
// - Between passes, each texture is in the layout for what it's used for next, which is reading, except
//   if it can only be drawn to. Each pass changes it and changes it back.
class VulkLayer : public mssm::GpuDevice
{
public:
    // The program is ahead of the GPU by at most this many frames
    static constexpr size_t NumFlights = 2;

private:
    struct Flight;
    struct StagingBuffer;
    struct Write;
    struct PassKind;
    struct RenderPass;

    VulkDevice&         device;
    const VkFormat      windowFormat;
    const VkImageLayout targetLayout;
    size_t              maxBufferSize;
    int                 maxTextureSize;
    VulkCommandPool     commandPool;

    // What isn't needed any more, but that frames which the GPU hasn't finished can use
    std::vector<std::shared_ptr<void>> unused;

    std::vector<std::unique_ptr<RenderPass>> renderPasses; // one for each kind that was needed so far

    // What was created and written since the last frame
    std::vector<std::shared_ptr<void>>          newTextures;
    std::vector<Write>                          writes;
    std::vector<std::unique_ptr<StagingBuffer>> filled; // has the bytes for the writes
    std::vector<std::unique_ptr<StagingBuffer>> free;

    std::array<std::unique_ptr<Flight>, NumFlights> flights;
    size_t                                          nextFlight{0};

    double nsPerTick{0}; // of the graphics card's clock, or 0 if drawing isn't measured
    double drawingMs{0};

public:
    // The device must outlive this object. targetLayout: what a target is used for after drawing, such as
    // VK_IMAGE_LAYOUT_PRESENT_SRC_KHR for a window.
    VulkLayer(VulkDevice& device, VkFormat windowFormat, VkImageLayout targetLayout);
    ~VulkLayer() override;

    std::unique_ptr<mssm::GpuTexture> createTexture(const mssm::GpuTextureInfo& info) override;
    void writeTexture(mssm::GpuTexture& texture, int size, const mssm::CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    std::unique_ptr<mssm::GpuSampler> createSampler(mssm::GpuSamplerKind kind) override;
    std::unique_ptr<mssm::GpuBuffer> createBuffer(mssm::GpuBufferKind kind, size_t numBytes) override;
    void writeBuffer(mssm::GpuBuffer& buffer, const void* data, size_t numBytes) override;
    std::unique_ptr<mssm::GpuShader> createShader(const mssm::GpuShaderCode& code) override;
    std::unique_ptr<mssm::GpuBindLayout> createBindLayout(std::span<const mssm::GpuBindKind> kinds) override;
    std::unique_ptr<mssm::GpuBindings> createBindings(const mssm::GpuBindLayout& layout, std::span<const mssm::GpuBindValue> values) override;
    std::unique_ptr<mssm::GpuPipeline> createPipeline(const mssm::GpuPipelineInfo& info) override;
    std::optional<std::string> findMistake(const std::function<void()>& make) override;
    std::unique_ptr<mssm::GpuPass> beginPass(const mssm::GpuPassInfo& info) override;

    // For drawing to a window, or what is shown instead of one. The view must outlive this.
    std::unique_ptr<mssm::GpuTexture> createTarget(VkImageView view, uint32_t width, uint32_t height);

    // Waits until the GPU is done with an earlier frame, so there is room for another one. Returns the
    // semaphore that the next frame can wait for.
    VkSemaphore waitForNextFrame();

    // All passes must be between these two. With a semaphore in isDrawn, drawing waits for the one that
    // waitForNextFrame returned, and signals this one when it's done.
    void startFrame();
    void finishFrame(VkSemaphore isDrawn);

    // See CanvasBackend
    void measureDrawing();
    double getDrawingMs() const { return drawingMs; }

private:
    std::byte* addWrite(Write write, size_t numBytes);
    void copyWrites(VkCommandBuffer commands);
    VkRenderPass renderPassFor(const PassKind& kind);
    void readDrawingTime(Flight& flight);
};

#endif // VULKLAYER_H
