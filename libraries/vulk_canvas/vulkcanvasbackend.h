#ifndef VULKCANVASBACKEND_H
#define VULKCANVASBACKEND_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "canvasbackend.h"
#include "vulkbuffer.h"
#include "vulkcommandbuffers.h"
#include "vulkdevice.h"

// Draws a CanvasRenderer's frames with Vulkan. Only the tests use it so far, and only for 2D.
// VulkCanvas is what programs use.
class VulkCanvasBackend : public mssm::CanvasBackend
{
    struct Image;
    struct Texture;
    struct Upload;
    struct Flight;
    class TextureSets;

    // The program works on one frame while the GPU still draws the one before
    static constexpr size_t NumFlights = 2;

    VulkDevice& device;
    const VkFormat targetFormat;
    const VkImageLayout targetLayout;

    VkImageView target{};
    uint32_t targetWidth{0};
    uint32_t targetHeight{0};

    VulkCommandPool commandPool;

    VulkHandle<VkSampler> smoothSampler;
    VulkHandle<VkSampler> sharpSampler;

    VulkHandle<VkDescriptorSetLayout> textureLayout;
    VulkHandle<VkPipelineLayout> layout2d;
    VulkHandle<VkRenderPass> renderPass;
    VulkHandle<VkPipeline> colorPipeline;
    VulkHandle<VkPipeline> alphaPipeline;

    std::unique_ptr<TextureSets> textureSets;

    // With 4 samples per pixel, which the GPU then turns into the target's pixels
    std::shared_ptr<Image> samples;

    std::unordered_map<mssm::TextureId, std::shared_ptr<Texture>> textures;
    mssm::TextureId nextTextureId{1};
    mssm::TextureId white{mssm::NoTexture};

    // What the program changed since the last frame. The next one starts by copying it to the GPU.
    std::vector<Upload> uploads;
    std::vector<std::byte> uploadBytes;

    // What isn't needed any more, but that frames which the GPU hasn't finished can use
    std::vector<std::shared_ptr<void>> unused;

    std::array<std::unique_ptr<Flight>, NumFlights> flights;
    size_t nextFlight{0};

public:
    // targetLayout: what the target is used for after drawing, such as
    // VK_IMAGE_LAYOUT_PRESENT_SRC_KHR for a window
    VulkCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout);
    ~VulkCanvasBackend() override;

    // Where to draw the next frames. Without a target (nullptr), nothing is drawn.
    void setTarget(VkImageView view, uint32_t width, uint32_t height);

    // Implement CanvasBackend
    mssm::TextureId createTexture(int width, int height, mssm::TextureFormat format, mssm::TextureFilter filter) override;
    void updateTexture(mssm::TextureId texture, const mssm::CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void destroyTexture(mssm::TextureId texture) override;
    void draw(const mssm::CanvasFrame& frame) override;

private:
    void createSampler(VulkHandle<VkSampler>& sampler, VkFilter filter);
    void createLayouts();
    void createRenderPass();
    void createPipeline2d(VulkHandle<VkPipeline>& pipeline, const char* fragmentShader);

    void createSamples();
    std::shared_ptr<void> beginRenderPass(VkCommandBuffer commands, const mssm::CanvasFrame& frame);
    void copyUploads(VkCommandBuffer commands, Flight& flight);
    void drawShapes(VkCommandBuffer commands, const mssm::CanvasFrame& frame, VkBuffer vertices);
};

#endif // VULKCANVASBACKEND_H
