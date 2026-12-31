#include "vulkcanvasbackend.h"

#include <algorithm>
#include <concepts>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "vulkmemory.h"
#include "vulkshaders.h"

using namespace mssm;

namespace {

// A frame that copies more than this to the GPU doesn't keep the memory for the next one
constexpr VkDeviceSize MaxKeptUploadSize = 16 * 1024 * 1024;

constexpr VkFormat DepthFormat = VK_FORMAT_D32_SFLOAT;
constexpr VkFormat BlurredSkyFormat = VK_FORMAT_R16G16B16A16_SFLOAT; // a sky can be brighter than white
constexpr VkFormat HaloShapesFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkFormat HaloFormat = VK_FORMAT_R16G16B16A16_SFLOAT; // halos fade out over many pixels

constexpr VkImageSubresourceRange WholeImage{VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, 1};

// Keeps floors sharp that are seen from a low angle. More than this hardly looks better.
constexpr float MaxAnisotropy = 8;

struct PushConstants2d {
    float canvasWidth;
    float canvasHeight;
};

// The same as Settings in the 3D shaders. Vulkan puts each vec3 and matrix at a
// multiple of 16 bytes.
// Where each draw's settings start has to be a multiple of up to 256, depending on the GPU.
struct alignas(256) Settings3d {
    mat4x4 viewProjection;
    alignas(16) float cameraPosition[3];
    float shadowDistance;
    alignas(16) float lightPosition[3];
    alignas(16) float lightColor[3];
    float shadowViewSize;
    float skyLight;
    int32_t numLights;
    int32_t flags;
    float skyTurn;
    float exposure;
    float brightHalo;
    alignas(16) mat4x4 lightViews[6];
};
// The same as Occlusion in the shaders
struct OcclusionConstants {
    mat4x4 toPlace;
    float distance;
    float strength;
    float scale;
};
constexpr VkFormat OcclusionFormat = VK_FORMAT_R8_UNORM;

constexpr uint32_t InstanceBinding = 1; // where the 3D pipelines get their instances from
constexpr VkDeviceSize SettingsSize = offsetof(Settings3d, lightViews) + sizeof(Settings3d::lightViews);

void check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS) {
        debugVkCall(what, result); // throws
    }
}

VkFramebuffer createFramebuffer(VulkDevice& device, VkRenderPass renderPass, std::span<const VkImageView> views, uint32_t width, uint32_t height)
{
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = renderPass;
    info.attachmentCount = static_cast<uint32_t>(views.size());
    info.pAttachments = views.data();
    info.width = width;
    info.height = height;
    info.layers = 1;
    VkFramebuffer framebuffer{};
    check(device.fn.vkCreateFramebuffer(device, &info, nullptr, &framebuffer), "vkCreateFramebuffer");
    return framebuffer;
}

// Memory that the CPU writes and the GPU reads. It grows when needed.
struct FrameBuffer {
    std::unique_ptr<VulkRawBuffer> buffer;

    // Only call these when the GPU isn't using it. They return whether there is a new buffer.
    bool reserve(VulkDevice& device, VkBufferUsageFlags usage, VkDeviceSize numBytes)
    {
        bool mustGrow = !buffer || buffer->sizeBytes() < numBytes;
        if (mustGrow) {
            // Leave room to grow, so this doesn't happen every frame
            buffer.reset();
            buffer = std::make_unique<VulkRawBuffer>(device, std::max<VkDeviceSize>(numBytes * 2, 20000), usage);
        }
        return mustGrow;
    }

    bool write(VulkDevice& device, VkBufferUsageFlags usage, const void* data, VkDeviceSize numBytes)
    {
        if (numBytes == 0) {
            return false;
        }
        bool isNew = reserve(device, usage, numBytes);
        std::memcpy(buffer->mapRaw<std::byte>(), data, numBytes);
        return isNew;
    }
};

} // namespace

struct VulkCanvasBackend::Image {
    VulkMemory memory;
    VulkHandle<VkImage> image;
    VulkHandle<VkImageView> view;
    const uint32_t width;
    const uint32_t height;
    const uint32_t numSizes; // its own, and those of its smaller copies

    Image(VulkDevice& device, uint32_t width, uint32_t height, VkFormat format, VkSampleCountFlagBits numSamples, VkImageUsageFlags usage, uint32_t numSizes = 1)
        : image{device}, view{device}, width{width}, height{height}, numSizes{numSizes}
    {
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = format;
        imageInfo.extent = {width, height, 1};
        imageInfo.mipLevels = numSizes;
        imageInfo.arrayLayers = 1;
        imageInfo.samples = numSamples;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.usage = usage;
        VkImage newImage{};
        check(device.fn.vkCreateImage(device, &imageInfo, nullptr, &newImage), "vkCreateImage");
        image.setHandle(newImage);

        VkMemoryRequirements needs{};
        device.fn.vkGetImageMemoryRequirements(device, image, &needs);
        memory.initMemory(device, needs.size, needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(device.fn.vkBindImageMemory(device, image, memory, 0), "vkBindImageMemory");

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange = WholeImage;
        if (format == DepthFormat) {
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        }
        VkImageView newView{};
        check(device.fn.vkCreateImageView(device, &viewInfo, nullptr, &newView), "vkCreateImageView");
        view.setHandle(newView);
    }
};

// Each texture has a descriptor set, which tells the shader about it, and so do the maps of a
// surface. They are made many at a time, and used again when their texture is gone. So there is no
// limit to how many textures there are.
class VulkCanvasBackend::TextureSets
{
    static constexpr uint32_t SetsPerPool = 100;

    VulkDevice& device;
    VkDescriptorSetLayout layout;
    uint32_t texturesPerSet;
    std::vector<VulkHandle<VkDescriptorPool>> pools;
    std::vector<VkDescriptorSet> freeSets;

public:
    TextureSets(VulkDevice& device, VkDescriptorSetLayout layout, uint32_t texturesPerSet) : device{device}, layout{layout}, texturesPerSet{texturesPerSet} {}

    VkDescriptorSet take()
    {
        if (freeSets.empty()) {
            addPool();
        }
        VkDescriptorSet set = freeSets.back();
        freeSets.pop_back();
        return set;
    }

    void giveBack(VkDescriptorSet set) { freeSets.push_back(set); }

private:
    void addPool()
    {
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SetsPerPool * texturesPerSet};
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = SetsPerPool;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &size;
        VkDescriptorPool pool{};
        check(device.fn.vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool), "vkCreateDescriptorPool");
        pools.emplace_back(device, pool);

        const std::vector<VkDescriptorSetLayout> layouts(SetsPerPool, layout);
        VkDescriptorSetAllocateInfo setInfo{};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        setInfo.descriptorPool = pool;
        setInfo.descriptorSetCount = SetsPerPool;
        setInfo.pSetLayouts = layouts.data();
        std::vector<VkDescriptorSet> sets(SetsPerPool);
        check(device.fn.vkAllocateDescriptorSets(device, &setInfo, sets.data()), "vkAllocateDescriptorSets");
        freeSets = std::move(sets);
    }
};

// A descriptor set with several pictures: those of a 2D draw or a CanvasMaps, or a sky and its blurred copies
struct VulkCanvasBackend::PictureSet {
    TextureSets& sets;
    const VkDescriptorSet set;

    PictureSet(VulkDevice& device, std::initializer_list<VkImageView> views, VkSampler sampler, TextureSets& sets)
        : PictureSet{device, withSampler(views, sampler), sets}
    {
    }
    PictureSet(VulkDevice& device, const std::vector<VkDescriptorImageInfo>& images, TextureSets& sets) : sets{sets}, set{sets.take()}
    {
        VkWriteDescriptorSet write{}; // starts at binding 0, and goes on with the next ones
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.descriptorCount = static_cast<uint32_t>(images.size());
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = images.data();
        device.fn.vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
    ~PictureSet() { sets.giveBack(set); }

    PictureSet(const PictureSet&) = delete;
    PictureSet& operator=(const PictureSet&) = delete;

private:
    static std::vector<VkDescriptorImageInfo> withSampler(std::initializer_list<VkImageView> views, VkSampler sampler)
    {
        std::vector<VkDescriptorImageInfo> images;
        for (VkImageView view : views) {
            images.push_back({sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
        }
        return images;
    }
};

struct VulkCanvasBackend::PictureSet2d {
    std::shared_ptr<PictureSet> set;
    bool isInUse{false}; // whether this frame has drawn it
};

// How far the light gets: 1 is right at the light, and 0 is as far away as possible. Also used for
// the depths that ambient occlusion is made from, which are 0 at the camera.
struct VulkCanvasBackend::ShadowMap {
    Image image;
    VulkHandle<VkFramebuffer> framebuffer;
    bool isReady{false}; // the shaders can only read it after it was drawn once

    ShadowMap(VulkDevice& device, uint32_t width, uint32_t height, VkRenderPass renderPass)
        : image{device, width, height, DepthFormat, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT},
          framebuffer{device}
    {
        const VkImageView view = image.view;
        framebuffer.setHandle(createFramebuffer(device, renderPass, {&view, 1}, width, height));
    }
};

// See NumBlurredSkies
struct VulkCanvasBackend::BlurredSky {
    Image image;
    VulkHandle<VkFramebuffer> framebuffer;
    PictureSet set; // the sharp sky and this one

    BlurredSky(VulkDevice& device, VkImageView sky, VkRenderPass renderPass, VkSampler sampler, TextureSets& sets)
        : image{device, BlurredSkyWidth, NumBlurredSkies * BlurredSkyHeight, BlurredSkyFormat, VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT},
          framebuffer{device}, set{device, {sky, image.view}, sampler, sets}
    {
        const VkImageView view = image.view;
        framebuffer.setHandle(createFramebuffer(device, renderPass, {&view, 1}, image.width, image.height));
    }
};

// They are made for numSamples, like those for the target
struct VulkCanvasBackend::HaloPasses {
    VulkHandle<VkRenderPass> beforeHalos; // see FramePart
    VulkHandle<VkRenderPass> afterHalos;
    VulkHandle<VkRenderPass> shapesPass;
    VulkHandle<VkRenderPass> shrinkPass;
    VulkHandle<VkRenderPass> growPass;
    VulkHandle<VkPipelineLayout> copyLayout;
    VulkHandle<VkPipelineLayout> addLayout;
    VulkHandle<VkPipeline> shapesPipeline;
    VulkHandle<VkPipeline> skinnedShapesPipeline;
    VulkHandle<VkPipeline> shrinkPipeline;
    VulkHandle<VkPipeline> addShrunkPipeline; // the same, but adds to what is there
    VulkHandle<VkPipeline> growPipeline;
    VulkHandle<VkPipeline> addPipeline;

    explicit HaloPasses(VulkDevice& device)
        : beforeHalos{device}, afterHalos{device}, shapesPass{device}, shrinkPass{device}, growPass{device}, copyLayout{device}, addLayout{device},
          shapesPipeline{device}, skinnedShapesPipeline{device}, shrinkPipeline{device}, addShrunkPipeline{device}, growPipeline{device}, addPipeline{device}
    {
    }
};

// For the first part of a frame with CanvasFrame::hasBrightHalos
struct VulkCanvasBackend::BrightPass {
    Pass pass;
    Pipelines3d pipelines3d;
    explicit BrightPass(VulkDevice& device) : pass{device}, pipelines3d{device} {}
};

// What the halos of a frame are made in. See numHaloSizes.
struct VulkCanvasBackend::Halos {
    struct Picture {
        Image image;
        VulkHandle<VkFramebuffer> framebuffer; // of the shapes, or for shrinkPass and growPass
        PictureSet set;

        Picture(VulkDevice& device, uint32_t width, uint32_t height, VkFormat format, VkSampler sampler, TextureSets& sets)
            : image{device, width, height, format, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT},
              framebuffer{device}, set{device, {image.view}, sampler, sets}
        {
        }
    };

    std::shared_ptr<Image> depth;   // the one of the frame
    std::unique_ptr<Image> samples; // null without smooth edges
    std::vector<std::unique_ptr<Picture>> pictures; // the shapes themselves, then the smaller and smaller copies

    // How much brighter than white each pixel is. Null until a frame has CanvasFrame::hasBrightHalos.
    std::unique_ptr<Image> brightSamples; // also null without smooth edges
    std::unique_ptr<Picture> bright;      // without a framebuffer, because the target is in it too

    Halos(VulkDevice& device, HaloPasses& passes, std::shared_ptr<Image> frameDepth, VkSampleCountFlagBits numSamples, VkSampler sampler, TextureSets& sets)
        : depth{std::move(frameDepth)}
    {
        const uint32_t numSizes = numHaloSizes(depth->height);
        for (uint32_t size = 0; size <= numSizes; size++) {
            const uint32_t width = std::max(depth->width >> size, 1u);
            const uint32_t height = std::max(depth->height >> size, 1u);
            auto& picture = *pictures.emplace_back(std::make_unique<Picture>(device, width, height, size == 0 ? HaloShapesFormat : HaloFormat, sampler, sets));
            std::vector<VkImageView> views;
            if (size == 0) { // in the same order as in createHaloShapesPass
                if (numSamples != VK_SAMPLE_COUNT_1_BIT) {
                    samples = std::make_unique<Image>(device, width, height, HaloShapesFormat, numSamples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
                    views.push_back(samples->view);
                }
                views.push_back(picture.image.view);
                views.push_back(depth->view);
            }
            else {
                views.push_back(picture.image.view);
            }
            picture.framebuffer.setHandle(createFramebuffer(device, size == 0 ? passes.shapesPass : passes.shrinkPass, views, width, height));
        }
    }
};

struct VulkCanvasBackend::Texture {
    Image image;
    const TextureFormat format;
    TextureSets& sets;
    const VkSampler sampler; // for 2D
    const VkDescriptorSet repeatingSet; // for 3D
    bool canBeDrawn{false}; // from the first upload on
    bool hasOldCopies{true}; // whether it changed since its smaller copies were made
    std::unique_ptr<BlurredSky> blurred; // only for the picture of a sky, from when it's first drawn
    bool hasOldBlur{true};

    Texture(VulkDevice& device, uint32_t width, uint32_t height, TextureFormat format, VkSampler sampler, VkSampler repeatingSampler, TextureSets& sets)
        : image{device, width, height, pixelFormat(format),
                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                format == TextureFormat::Alpha ? 1 : numTextureSizes(width, height)},
          format{format}, sets{sets}, sampler{sampler}, repeatingSet{sets.take()}
    {
        const VkDescriptorImageInfo imageInfo{repeatingSampler, image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = repeatingSet;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imageInfo;
        device.fn.vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
    ~Texture() { sets.giveBack(repeatingSet); }

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    int bytesPerPixel() const { return format == TextureFormat::Alpha ? 1 : 4; }

private:
    static VkFormat pixelFormat(TextureFormat format)
    {
        switch (format) {
        case TextureFormat::Alpha: return VK_FORMAT_R8_UNORM;
        case TextureFormat::Bright: return VK_FORMAT_E5B9G9R9_UFLOAT_PACK32; // every graphics card has it
        default: return VK_FORMAT_R8G8B8A8_UNORM;
        }
    }
};

struct VulkCanvasBackend::Mesh {
    std::shared_ptr<VulkRawBuffer> vertices; // simpler versions of the mesh have the same ones
    VulkRawBuffer indices;
    const uint32_t indexCount;
    const bool hasBones;

    // Both are in the GPU's own memory, which is the fastest to draw from
    Mesh(VulkDevice& device, std::shared_ptr<VulkRawBuffer> vertices, uint32_t indexCount, bool hasBones)
        : vertices{std::move(vertices)},
          indices{device, indexCount * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT},
          indexCount{indexCount}, hasBones{hasBones}
    {
    }
};

struct VulkCanvasBackend::TextureUpload {
    std::shared_ptr<Texture> texture;
    uint32_t copy;             // 0 for the texture itself, or which one of its smaller copies
    CanvasRect rect;           // empty for a new texture, which only has to get ready
    VkDeviceSize firstByte{0}; // in uploadBytes, where the rows follow each other without gaps
};

struct VulkCanvasBackend::MeshUpload {
    std::shared_ptr<Mesh> mesh;
    bool hasNewVertices;
    VkDeviceSize firstVertexByte{0}; // in uploadBytes
    VkDeviceSize firstIndexByte{0};
};

// What one frame needs until the GPU has finished it

// These don't depend on numSamples
struct VulkCanvasBackend::OcclusionPasses {
    VulkHandle<VkRenderPass> openPass;
    VulkHandle<VkPipelineLayout> openLayout;
    VulkHandle<VkPipeline> openPipeline;
    VulkHandle<VkPipeline> smoothPipeline;
    VulkHandle<VkPipeline> occluderPipeline; // draws the depths, in the shadowPass
    VulkHandle<VkPipeline> skinnedOccluderPipeline;

    explicit OcclusionPasses(VulkDevice& device)
        : openPass{device}, openLayout{device}, openPipeline{device}, smoothPipeline{device}, occluderPipeline{device}, skinnedOccluderPipeline{device}
    {
    }
};

// What the ambient occlusion of a frame is made in. See CanvasOcclusion.
struct VulkCanvasBackend::OcclusionPictures {
    struct Picture {
        Image image;
        VulkHandle<VkFramebuffer> framebuffer;

        Picture(VulkDevice& device, uint32_t width, uint32_t height, VkRenderPass renderPass)
            : image{device, width, height, OcclusionFormat, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT},
              framebuffer{device}
        {
            const VkImageView view = image.view;
            framebuffer.setHandle(createFramebuffer(device, renderPass, {&view, 1}, width, height));
        }
    };

    ShadowMap  depths;
    Picture    rough; // how open each pixel is, still with the pattern
    Picture    openness;
    PictureSet forRough; // what each of them is made from
    PictureSet forOpenness;

    OcclusionPictures(VulkDevice& device, uint32_t width, uint32_t height, VkRenderPass depthPass, VkRenderPass openPass, VkSampler sampler, VkImageView white, TextureSets& sets)
        : depths{device, width, height, depthPass}, rough{device, width, height, openPass}, openness{device, width, height, openPass},
          forRough{device, withDepths(sampler, white), sets}, // the shader doesn't read the white one
          forOpenness{device, withDepths(sampler, rough.image.view), sets}
    {
    }

private:
    std::vector<VkDescriptorImageInfo> withDepths(VkSampler sampler, VkImageView other)
    {
        return {VkDescriptorImageInfo{sampler, depths.image.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
                VkDescriptorImageInfo{sampler, other, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    }
};

struct VulkCanvasBackend::Flight {
    VulkCommandBuffer commands;
    VulkHandle<VkFence> isDone;
    VulkHandle<VkSemaphore> targetIsFree; // only for a window
    FrameBuffer vertices;
    FrameBuffer ellipses;
    VkDescriptorSet ellipsesSet{};
    FrameBuffer uploads;
    FrameBuffer vertices3d;
    FrameBuffer instances;          // of the 3D draws
    FrameBuffer settings;           // a Settings3d for each 3D draw
    FrameBuffer bones;
    FrameBuffer lights;
    VkDescriptorSet settingsSet{};  // tells the shaders about settings, bones, lights, the shadow map and ambient occlusion
    const ShadowMap* shadowMap{};   // the one that the set has
    std::shared_ptr<OcclusionPictures> occlusion; // also the ones that the set has. Null for a white texture.
    std::vector<std::shared_ptr<void>> garbage; // freed when the frame is done
    VulkHandle<VkQueryPool> times;  // when drawing started and ended, if that is measured
    bool hasTimes{false};

    explicit Flight(VulkCommandPool& commandPool) : commands{commandPool}, isDone{commandPool.device()}, targetIsFree{commandPool.device()}, times{commandPool.device()}
    {
        auto& device = commandPool.device();
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkFence fence{};
        check(device.fn.vkCreateFence(device, &fenceInfo, nullptr, &fence), "vkCreateFence");
        isDone.setHandle(fence);

        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkSemaphore semaphore{};
        check(device.fn.vkCreateSemaphore(device, &semaphoreInfo, nullptr, &semaphore), "vkCreateSemaphore");
        targetIsFree.setHandle(semaphore);
    }
};

// What the shapes of a frame have in common, and what the GPU was told last
struct VulkCanvasBackend::Drawing {
    VkCommandBuffer commands;
    const CanvasFrame& frame;
    Flight& flight;
    bool hasDepth{false};  // whether the pass has one
    bool hasBright{false}; // whether it has a picture for what is brighter than white
    bool isHalo{false};    // draws only what the halos are made from
    VkPipeline pipeline{};
    CanvasRect clip;       // empty until the first shape
    bool isReadyFor2d{false};
    const PictureSet* textures2d{};
    Mesh* mesh{};          // whose vertices and indices are in use
    Texture* texture3d{};
    const PictureSet* maps3d{};
    const PictureSet* sky3d{};
};

struct VulkCanvasBackend::PipelineSettings {
    const char* vertexShader;
    const char* fragmentShader; // null for a caster
    VkPipelineLayout layout;
    VkRenderPass renderPass;
    uint32_t vertexSize;
    std::vector<VkVertexInputAttributeDescription> attributes;
    bool is3d{false};
    bool isLines{false};
    bool isCaster{false}; // only draws the depth, into the shadow map
    bool isOccluder{false}; // the same, but for ambient occlusion
    bool isCopy{false};   // draws one triangle without vertices, to fill a texture
    bool isHalo{false};   // draws what the halos are made from. It doesn't change the depths.
    std::optional<VkBlendFactor> addFactor{}; // adds this much of the color to what is there, instead of mixing them
    bool hasBright{false};     // whether the pass has a second picture, for what is brighter than white
    bool drawsToTarget{false}; // for a copy that has as many samples as the target
};

VulkCanvasBackend::VulkCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout)
    : device{device}, targetFormat{targetFormat}, targetLayout{targetLayout}, commandPool{device},
      smoothSampler{device}, sharpSampler{device}, repeatingSampler{device}, textureLayout{device}, texturesLayout2d{device}, ellipsesLayout{device}, ellipsesPool{device}, layout2d{device},
      passWithoutDepth{device}, passWithDepth{device}, settingsLayout{device}, settingsPool{device}, mapsLayout{device}, skyLayout{device}, layout3d{device},
      pipelines3d{device},
      shadowPass{device}, casterPipeline{device}, skinnedCasterPipeline{device}, shadowSampler{device},
      blurPass{device}, blurLayout{device}, blurPipeline{device}
{
    createSampler(smoothSampler, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    createSampler(sharpSampler, VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    createSampler(repeatingSampler, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, true);
    createSetLayout(textureLayout, {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}});
    createSetLayout(texturesLayout2d, {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MaxCanvasTextures, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}});
    createSetLayout(ellipsesLayout, {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}});
    createPipelineLayout(layout2d, {texturesLayout2d, ellipsesLayout}, sizeof(PushConstants2d));
    createPass(passWithoutDepth, false);

    textureSets = std::make_unique<TextureSets>(device, textureLayout, 1);
    setsFor2d = std::make_unique<TextureSets>(device, texturesLayout2d, MaxCanvasTextures);
    for (auto& flight : flights) {
        flight = std::make_unique<Flight>(commandPool);
    }
    const auto ellipsesSets = createFlightSets(ellipsesPool, ellipsesLayout, {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NumFlights}});
    for (size_t i = 0; i < NumFlights; i++) {
        flights[i]->ellipsesSet = ellipsesSets[i];
    }

    white = createTexture(1, 1, TextureFormat::RGBA, TextureFilter::Sharp);
    updateTexture(white, {0, 0, 1, 1}, &WHITE, sizeof(Color));
}

void VulkCanvasBackend::measureDrawing()
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device, &properties);
    if (nsPerTick > 0 || !properties.limits.timestampComputeAndGraphics) {
        return;
    }
    for (auto& flight : flights) {
        VkQueryPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = 2;
        VkQueryPool pool{};
        check(device.fn.vkCreateQueryPool(device, &info, nullptr, &pool), "vkCreateQueryPool");
        flight->times.setHandle(pool);
    }
    nsPerTick = properties.limits.timestampPeriod;
}

// Only after the flight is done
void VulkCanvasBackend::readDrawingTime(Flight& flight)
{
    if (!flight.hasTimes) {
        return;
    }
    flight.hasTimes = false;
    uint64_t ticks[2]{};
    check(device.fn.vkGetQueryPoolResults(device, flight.times, 0, 2, sizeof(ticks), ticks, sizeof(ticks[0]), VK_QUERY_RESULT_64_BIT), "vkGetQueryPoolResults");
    if (ticks[1] > ticks[0]) { // the clock can start over
        drawingMs = static_cast<double>(ticks[1] - ticks[0]) * nsPerTick / 1e6;
    }
}

VulkCanvasBackend::~VulkCanvasBackend()
{
    device.waitForIdle();
}

void VulkCanvasBackend::createSampler(VulkHandle<VkSampler>& sampler, VkFilter filter, VkSamplerAddressMode outside, bool usesSmallerCopies)
{
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = filter;
    info.minFilter = filter;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = outside;
    info.addressModeV = outside;
    info.addressModeW = outside;
    if (usesSmallerCopies) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(device, &properties);
        info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        info.maxLod = VK_LOD_CLAMP_NONE;
        info.anisotropyEnable = VK_TRUE;
        info.maxAnisotropy = std::min(MaxAnisotropy, properties.limits.maxSamplerAnisotropy);
    }
    VkSampler handle{};
    check(device.fn.vkCreateSampler(device, &info, nullptr, &handle), "vkCreateSampler");
    sampler.setHandle(handle);
}

void VulkCanvasBackend::createSetLayout(VulkHandle<VkDescriptorSetLayout>& layout, const std::vector<VkDescriptorSetLayoutBinding>& bindings)
{
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<uint32_t>(bindings.size());
    info.pBindings = bindings.data();
    VkDescriptorSetLayout handle{};
    check(device.fn.vkCreateDescriptorSetLayout(device, &info, nullptr, &handle), "vkCreateDescriptorSetLayout");
    layout.setHandle(handle);
}

void VulkCanvasBackend::createPipelineLayout(VulkHandle<VkPipelineLayout>& layout, const std::vector<VkDescriptorSetLayout>& sets, uint32_t pushConstantsSize, VkShaderStageFlags pushConstantsStage)
{
    const VkPushConstantRange constants{pushConstantsStage, 0, pushConstantsSize};
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = static_cast<uint32_t>(sets.size());
    info.pSetLayouts = sets.data();
    info.pushConstantRangeCount = pushConstantsSize > 0 ? 1 : 0;
    info.pPushConstantRanges = &constants;
    VkPipelineLayout handle{};
    check(device.fn.vkCreatePipelineLayout(device, &info, nullptr, &handle), "vkCreatePipelineLayout");
    layout.setHandle(handle);
}

// Makes a set for each flight. sizes: what all of them have together
std::array<VkDescriptorSet, VulkCanvasBackend::NumFlights> VulkCanvasBackend::createFlightSets(VulkHandle<VkDescriptorPool>& pool, VkDescriptorSetLayout layout, const std::vector<VkDescriptorPoolSize>& sizes)
{
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = NumFlights;
    poolInfo.poolSizeCount = static_cast<uint32_t>(sizes.size());
    poolInfo.pPoolSizes = sizes.data();
    VkDescriptorPool newPool{};
    check(device.fn.vkCreateDescriptorPool(device, &poolInfo, nullptr, &newPool), "vkCreateDescriptorPool");
    pool.setHandle(newPool);

    std::array<VkDescriptorSetLayout, NumFlights> layouts;
    layouts.fill(layout);
    VkDescriptorSetAllocateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool = newPool;
    setInfo.descriptorSetCount = NumFlights;
    setInfo.pSetLayouts = layouts.data();
    std::array<VkDescriptorSet, NumFlights> sets{};
    check(device.fn.vkAllocateDescriptorSets(device, &setInfo, sets.data()), "vkAllocateDescriptorSets");
    return sets;
}

void VulkCanvasBackend::createRenderPass(VulkHandle<VkRenderPass>& renderPass, bool hasDepth, FramePart part, bool hasBright)
{
    // Without smooth edges, the result is the first one, and there are no samples. Before the
    // halos there is no result yet.
    const bool goesOn = part == FramePart::BeforeHalos;
    const bool isSmooth = numSamples != VK_SAMPLE_COUNT_1_BIT && !goesOn;
    const uint32_t resultIndex = isSmooth ? 1 : 0;
    const uint32_t depthIndex = resultIndex + 1;
    const uint32_t brightIndex = depthIndex + 1; // only before the halos, and always with depths
    const bool isBrightSmooth = numSamples != VK_SAMPLE_COUNT_1_BIT;

    VkAttachmentDescription attachments[5]{};
    VkAttachmentDescription manySamples{};
    manySamples.format = targetFormat;
    manySamples.samples = numSamples;
    manySamples.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    manySamples.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; // only the smoothed result is needed
    manySamples.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    manySamples.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    manySamples.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    manySamples.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    auto& drawn = attachments[0];
    drawn = manySamples;
    if (part == FramePart::AfterHalos) {
        drawn.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        drawn.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    if (goesOn) {
        drawn.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    else {
        auto& result = attachments[resultIndex];
        if (isSmooth) {
            result = manySamples;
            result.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        }
        result.samples = VK_SAMPLE_COUNT_1_BIT;
        result.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        result.finalLayout = targetLayout;
    }

    auto& depths = attachments[depthIndex];
    depths = manySamples;
    depths.format = DepthFormat;
    depths.storeOp = goesOn ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depths.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    if (hasBright) {
        attachments[brightIndex] = manySamples;
        attachments[brightIndex].format = HaloFormat;
        auto& result = attachments[brightIndex + (isBrightSmooth ? 1 : 0)];
        if (isBrightSmooth) {
            result = attachments[brightIndex];
            result.samples = VK_SAMPLE_COUNT_1_BIT;
            result.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        }
        result.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        result.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    const VkAttachmentReference drawTo[] = {{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, {brightIndex, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
    const VkAttachmentReference resolveTo{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference resolveBrightTo[] = {{VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED}, {brightIndex + 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
    const VkAttachmentReference depthIn{depthIndex, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = hasBright ? 2 : 1;
    subpass.pColorAttachments = drawTo;
    subpass.pResolveAttachments = isSmooth ? &resolveTo : hasBright && isBrightSmooth ? resolveBrightTo : nullptr;
    subpass.pDepthStencilAttachment = hasDepth ? &depthIn : nullptr;

    // Two frames can be on their way, but they share the samples and depths. This also is the same
    // for every part, because Vulkan then allows the same pipelines in all of them.
    VkSubpassDependency dependencies[2]{};
    auto& afterEarlierFrame = dependencies[0];
    afterEarlierFrame.srcSubpass = VK_SUBPASS_EXTERNAL;
    afterEarlierFrame.dstSubpass = 0;
    afterEarlierFrame.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    afterEarlierFrame.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    afterEarlierFrame.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    afterEarlierFrame.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    if (hasDepth) {
        const VkPipelineStageFlags depthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        afterEarlierFrame.srcStageMask |= depthStages;
        afterEarlierFrame.srcAccessMask |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        afterEarlierFrame.dstStageMask |= depthStages;
        afterEarlierFrame.dstAccessMask |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    }

    if (hasBright) {
        // The frame before this one can still read the bright picture, and this one reads it later
        afterEarlierFrame.srcStageMask |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        auto& beforeHalos = dependencies[1];
        beforeHalos.srcSubpass = 0;
        beforeHalos.dstSubpass = VK_SUBPASS_EXTERNAL;
        beforeHalos.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        beforeHalos.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        beforeHalos.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        beforeHalos.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    }

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = resultIndex + (hasDepth ? 2 : 1) + (!hasBright ? 0 : isBrightSmooth ? 2 : 1);
    info.pAttachments = attachments;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = hasBright ? 2 : 1;
    info.pDependencies = dependencies;
    VkRenderPass handle{};
    check(device.fn.vkCreateRenderPass(device, &info, nullptr, &handle), "vkCreateRenderPass");
    renderPass.setHandle(handle);
}

void VulkCanvasBackend::createShadowPass()
{
    VkAttachmentDescription depths{};
    depths.format = DepthFormat;
    depths.samples = VK_SAMPLE_COUNT_1_BIT;
    depths.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depths.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depths.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depths.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depths.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depths.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    const VkAttachmentReference drawTo{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &drawTo;

    const VkPipelineStageFlags depthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkSubpassDependency dependencies[2]{};
    // The frame before this one can still use the map
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | depthStages;
    dependencies[0].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dstStageMask = depthStages;
    dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    // Shapes wait until it's done
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = depthStages;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &depths;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = dependencies;
    VkRenderPass handle{};
    check(device.fn.vkCreateRenderPass(device, &info, nullptr, &handle), "vkCreateRenderPass");
    shadowPass.setHandle(handle);
}

// To fill a texture, or to add something to it (keepsOld)
void VulkCanvasBackend::createCopyPass(VulkHandle<VkRenderPass>& renderPass, VkFormat format, bool keepsOld)
{
    VkAttachmentDescription picture{};
    picture.format = format;
    picture.samples = VK_SAMPLE_COUNT_1_BIT;
    picture.loadOp = keepsOld ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE; // otherwise every pixel is new
    picture.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    picture.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    picture.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    picture.initialLayout = keepsOld ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    picture.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    const VkAttachmentReference drawTo{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &drawTo;

    VkSubpassDependency dependencies[2]{};
    // The frame before this one can still use the picture
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    // What uses it waits until it's done
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &picture;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = dependencies;
    VkRenderPass handle{};
    check(device.fn.vkCreateRenderPass(device, &info, nullptr, &handle), "vkCreateRenderPass");
    renderPass.setHandle(handle);
}

// Draws what the halos are made from, behind the depths of the frame
void VulkCanvasBackend::createHaloShapesPass(VulkHandle<VkRenderPass>& renderPass)
{
    const bool isSmooth = numSamples != VK_SAMPLE_COUNT_1_BIT;
    const uint32_t resultIndex = isSmooth ? 1 : 0;
    const uint32_t depthIndex = resultIndex + 1;

    VkAttachmentDescription attachments[3]{};
    auto& drawn = attachments[0];
    drawn.format = HaloShapesFormat;
    drawn.samples = numSamples;
    drawn.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    drawn.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    drawn.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    drawn.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    drawn.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    drawn.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    auto& depths = attachments[depthIndex];
    depths = drawn;
    depths.format = DepthFormat;
    depths.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depths.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depths.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    auto& result = attachments[resultIndex];
    if (isSmooth) {
        result = drawn;
        result.samples = VK_SAMPLE_COUNT_1_BIT;
        result.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    }
    result.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    result.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    const VkAttachmentReference drawTo{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference resolveTo{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depthIn{depthIndex, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &drawTo;
    subpass.pResolveAttachments = isSmooth ? &resolveTo : nullptr;
    subpass.pDepthStencilAttachment = &depthIn;

    const VkPipelineStageFlags depthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkSubpassDependency dependencies[2]{};
    // It needs the depths, and the frame before this one can still use the picture
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | depthStages;
    dependencies[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | depthStages;
    dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    // The smaller copies wait until it's done
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = depthIndex + 1;
    info.pAttachments = attachments;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = dependencies;
    VkRenderPass handle{};
    check(device.fn.vkCreateRenderPass(device, &info, nullptr, &handle), "vkCreateRenderPass");
    renderPass.setHandle(handle);
}

void VulkCanvasBackend::createShadowSampler()
{
    // Almost every GPU can mix 4 lookups. Without that, the edges are a little rougher.
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(device, DepthFormat, &properties);
    bool canMix = properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;

    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = canMix ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    info.minFilter = info.magFilter;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.compareEnable = VK_TRUE;
    info.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; // nearer is larger
    VkSampler handle{};
    check(device.fn.vkCreateSampler(device, &info, nullptr, &handle), "vkCreateSampler");
    shadowSampler.setHandle(handle);
}

void VulkCanvasBackend::createPipeline(VulkHandle<VkPipeline>& pipeline, const PipelineSettings& settings)
{
    const bool hasOnlyDepth = settings.isCaster || settings.isOccluder;
    VulkShaders shaders{device};
    shaders.addVertStage(settings.vertexShader);
    if (settings.fragmentShader) {
        shaders.addFragStage(settings.fragmentShader);
    }

    std::vector<VkVertexInputBindingDescription> bindings;
    if (!settings.isCopy) {
        bindings.push_back({0, settings.vertexSize, VK_VERTEX_INPUT_RATE_VERTEX});
    }
    if (settings.is3d) {
        bindings.push_back({InstanceBinding, sizeof(CanvasInstance), VK_VERTEX_INPUT_RATE_INSTANCE});
    }
    VkPipelineVertexInputStateCreateInfo vertices{};
    vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertices.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
    vertices.pVertexBindingDescriptions = bindings.data();
    vertices.vertexAttributeDescriptionCount = static_cast<uint32_t>(settings.attributes.size());
    vertices.pVertexAttributeDescriptions = settings.attributes.data();

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = settings.isLines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    // Each frame sets these two
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = settings.is3d && !settings.isCaster ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE; // lines have no back, and that of a caster blocks light too
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = hasOnlyDepth || (settings.isCopy && !settings.drawsToTarget) ? VK_SAMPLE_COUNT_1_BIT : numSamples;

    // 2D shapes go on top of everything before them, and don't hide anything after them
    VkPipelineDepthStencilStateCreateInfo depthState{};
    depthState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthState.depthTestEnable = settings.is3d ? VK_TRUE : VK_FALSE;
    depthState.depthWriteEnable = settings.is3d && !settings.isHalo ? VK_TRUE : VK_FALSE;
    depthState.depthCompareOp = settings.isCaster ? VK_COMPARE_OP_GREATER : VK_COMPARE_OP_LESS_OR_EQUAL; // nearer is larger in the shadow map

    VkPipelineColorBlendAttachmentState blend{};
    // Mixing would also use what was there before, even if none of it should stay. That can be anything, such as NaN.
    blend.blendEnable = !settings.isCopy || settings.addFactor ? VK_TRUE : VK_FALSE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    if (settings.addFactor) {
        blend.srcColorBlendFactor = *settings.addFactor;
        blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    }
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending{};
    blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    // 2D shapes and lines leave the second one as it is
    VkPipelineColorBlendAttachmentState blends[2] = {blend, blend};
    if (!settings.is3d || settings.isLines) {
        blends[1].colorWriteMask = 0;
    }
    blending.attachmentCount = hasOnlyDepth ? 0 : settings.hasBright ? 2 : 1;
    blending.pAttachments = blends;

    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = shaders.numStages();
    info.pStages = shaders.pStages();
    info.pVertexInputState = &vertices;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &rasterization;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depthState;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = settings.layout;
    info.renderPass = settings.renderPass;
    VkPipeline handle{};
    check(device.fn.vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &handle), "vkCreateGraphicsPipelines");
    pipeline.setHandle(handle);
}

void VulkCanvasBackend::createPass(Pass& pass, bool hasDepth, bool hasBright)
{
    static_assert(sizeof(Color) == 4, "the shader reads a color as 4 bytes");

    createRenderPass(pass.renderPass, hasDepth, hasBright ? FramePart::BeforeHalos : FramePart::Whole, hasBright);

    PipelineSettings settings{.vertexShader = "canvas2d.vert.glsl.spv",
                              .fragmentShader = "canvas2d.frag.glsl.spv",
                              .layout = layout2d,
                              .renderPass = pass.renderPass,
                              .vertexSize = sizeof(CanvasVertex),
                              .attributes = {{0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(CanvasVertex, x)},
                                             {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(CanvasVertex, u)},
                                             {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(CanvasVertex, color)},
                                             {3, 0, VK_FORMAT_R32_UINT, offsetof(CanvasVertex, kind)}},
                              .hasBright = hasBright};
    createPipeline(pass.pipeline2d, settings);
}

// What every 3D shader reads for each instance. The validation layers warn about an attribute
// that a shader doesn't read, so the others are only for the shaders that need them.
static std::vector<VkVertexInputAttributeDescription> instanceAttributes()
{
    std::vector<VkVertexInputAttributeDescription> forEachInstance;
    for (uint32_t column = 0; column < 4; column++) {
        forEachInstance.push_back({6 + column, InstanceBinding, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(CanvasInstance, model) + column * sizeof(vec4))});
    }
    forEachInstance.push_back({10, InstanceBinding, VK_FORMAT_R8G8B8A8_UNORM, offsetof(CanvasInstance, tint)});
    return forEachInstance;
}

void VulkCanvasBackend::prepare3d()
{
    if (pipelines3d.lines.isHandleValid()) {
        return;
    }
    createSetLayout(settingsLayout, {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                     {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
                                     {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                     {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                     {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}});
    createSetLayout(mapsLayout, {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                 {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                 {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}});
    setsForMaps = std::make_unique<TextureSets>(device, mapsLayout, 3);
    createSetLayout(skyLayout, {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}});
    setsForSkies = std::make_unique<TextureSets>(device, skyLayout, 2);
    const VkImageView whiteView = textures.at(white)->image.view;
    noSky = std::make_unique<PictureSet>(device, std::initializer_list<VkImageView>{whiteView, whiteView}, repeatingSampler, *setsForSkies); // the shader doesn't read it
    createPipelineLayout(layout3d, {textureLayout, settingsLayout, mapsLayout, skyLayout}, 0);

    const auto settingsSets = createFlightSets(settingsPool, settingsLayout,
                                               {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, NumFlights}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 * NumFlights},
                                                {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * NumFlights}});
    for (size_t i = 0; i < NumFlights; i++) {
        flights[i]->settingsSet = settingsSets[i];
    }

    createPipelines3d(passWithDepth, pipelines3d, false);

    createShadowPass();
    createShadowSampler();
    shadowMap = std::make_shared<ShadowMap>(device, 1, 1, shadowPass); // most programs don't need more
    auto casters = depthSettings();
    casters.isCaster = true;
    createPipeline(casterPipeline, casters);
    createPipeline(skinnedCasterPipeline, withBones(casters, "canvas3dskinnedcaster.vert.glsl.spv"));

    createCopyPass(blurPass, BlurredSkyFormat, false);
    createPipelineLayout(blurLayout, {textureLayout}, 0);
    createPipeline(blurPipeline, {.vertexShader = "skyblur.vert.glsl.spv",
                                  .fragmentShader = "skyblur.frag.glsl.spv",
                                  .layout = blurLayout,
                                  .renderPass = blurPass,
                                  .vertexSize = 0,
                                  .attributes = {},
                                  .isCopy = true});
}

VulkCanvasBackend::PipelineSettings VulkCanvasBackend::triangleSettings()
{
    static_assert(offsetof(CanvasInstance, halo) == offsetof(CanvasInstance, glows) + sizeof(float));
    const auto forEachInstance = instanceAttributes();
    PipelineSettings settings{.vertexShader = "canvas3d.vert.glsl.spv",
                              .fragmentShader = "canvas3d.frag.glsl.spv",
                              .layout = layout3d,
                              .renderPass = passWithDepth.renderPass,
                              .vertexSize = sizeof(Vertex3dUV),
                              .attributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex3dUV, pos)},
                                             {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex3dUV, normal)},
                                             {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex3dUV, uv)},
                                             {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex3dUV, color)},
                                             {11, InstanceBinding, VK_FORMAT_R32G32_SFLOAT, offsetof(CanvasInstance, glows)},
                                             {13, InstanceBinding, VK_FORMAT_R32G32_SFLOAT, offsetof(CanvasInstance, roughness)}},
                              .is3d = true};
    settings.attributes.insert(settings.attributes.end(), forEachInstance.begin(), forEachInstance.end());
    return settings;
}

// To draw only the depth, in the shadowPass. That only needs the position.
VulkCanvasBackend::PipelineSettings VulkCanvasBackend::depthSettings()
{
    const auto forEachInstance = instanceAttributes();
    PipelineSettings settings{.vertexShader = "canvas3dcaster.vert.glsl.spv",
                              .fragmentShader = nullptr,
                              .layout = layout3d,
                              .renderPass = shadowPass,
                              .vertexSize = sizeof(Vertex3dUV),
                              .attributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex3dUV, pos)}},
                              .is3d = true};
    settings.attributes.insert(settings.attributes.end(), forEachInstance.begin(), forEachInstance.begin() + 4); // the model matrix
    return settings;
}

// The same for a mesh with bones
VulkCanvasBackend::PipelineSettings VulkCanvasBackend::withBones(PipelineSettings skinned, const char* vertexShader)
{
    // A vertex with bones starts with an ordinary one
    static_assert(offsetof(SkinnedVertex, corner) == 0);
    skinned.vertexShader = vertexShader;
    skinned.vertexSize = sizeof(SkinnedVertex);
    skinned.attributes.push_back({4, 0, VK_FORMAT_R16G16B16A16_UINT, offsetof(SkinnedVertex, bones)});
    skinned.attributes.push_back({5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SkinnedVertex, weights)});
    skinned.attributes.push_back({12, InstanceBinding, VK_FORMAT_R32_UINT, offsetof(CanvasInstance, firstBone)});
    return skinned;
}

void VulkCanvasBackend::createPipelines3d(Pass& pass, Pipelines3d& pipelines, bool hasBright)
{
    createPass(pass, true, hasBright);

    auto settings = triangleSettings();
    settings.renderPass = pass.renderPass;
    settings.hasBright = hasBright;
    createPipeline(pipelines.triangles, settings);
    createPipeline(pipelines.skinned, withBones(settings, "canvas3dskinned.vert.glsl.spv"));

    // Lines have no light, so only their position and color matter
    const auto forEachInstance = instanceAttributes();
    auto lines = settings;
    lines.vertexShader = "canvas3dline.vert.glsl.spv";
    lines.fragmentShader = "canvas3dline.frag.glsl.spv";
    lines.attributes = {settings.attributes[0], settings.attributes[3]};
    lines.attributes.insert(lines.attributes.end(), forEachInstance.begin(), forEachInstance.end());
    lines.isLines = true;
    createPipeline(pipelines.lines, lines);
}

// After the depth has the right size
void VulkCanvasBackend::prepareHalos(bool hasBright)
{
    if (!haloPasses) {
        haloPasses = std::make_unique<HaloPasses>(device);
        auto& passes = *haloPasses;
        createRenderPass(passes.beforeHalos, true, FramePart::BeforeHalos);
        createRenderPass(passes.afterHalos, false, FramePart::AfterHalos);
        createHaloShapesPass(passes.shapesPass);
        createCopyPass(passes.shrinkPass, HaloFormat, false);
        createCopyPass(passes.growPass, HaloFormat, true);
        createPipelineLayout(passes.copyLayout, {textureLayout}, 0);
        createPipelineLayout(passes.addLayout, {textureLayout, textureLayout}, sizeof(float), VK_SHADER_STAGE_FRAGMENT_BIT);

        auto shapes = triangleSettings();
        shapes.fragmentShader = "haloshapes.frag.glsl.spv";
        shapes.renderPass = passes.shapesPass;
        shapes.isHalo = true;
        createPipeline(passes.shapesPipeline, shapes);
        createPipeline(passes.skinnedShapesPipeline, withBones(shapes, "canvas3dskinned.vert.glsl.spv"));

        PipelineSettings copies{.vertexShader = "halo.vert.glsl.spv",
                                .fragmentShader = "haloshrink.frag.glsl.spv",
                                .layout = passes.copyLayout,
                                .renderPass = passes.shrinkPass,
                                .vertexSize = 0,
                                .attributes = {},
                                .isCopy = true};
        createPipeline(passes.shrinkPipeline, copies);
        copies.renderPass = passes.growPass;
        copies.addFactor = VK_BLEND_FACTOR_ONE;
        createPipeline(passes.addShrunkPipeline, copies);
        copies.fragmentShader = "halogrow.frag.glsl.spv";
        createPipeline(passes.growPipeline, copies);

        // Where the frame is already bright, a halo adds less, so the sum isn't more than white
        copies.fragmentShader = "haloadd.frag.glsl.spv";
        copies.layout = passes.addLayout;
        copies.renderPass = passes.afterHalos;
        copies.addFactor = VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        copies.drawsToTarget = true;
        createPipeline(passes.addPipeline, copies);
    }
    if (!halos || halos->depth != depth) {
        if (halos) {
            unused.push_back(std::move(halos));
        }
        halos = std::make_shared<Halos>(device, *haloPasses, depth, numSamples, smoothSampler, *textureSets);
    }
    if (hasBright && !brightPass) {
        brightPass = std::make_unique<BrightPass>(device);
        createPipelines3d(brightPass->pass, brightPass->pipelines3d, true);
    }
    if (hasBright && !halos->bright) {
        if (numSamples != VK_SAMPLE_COUNT_1_BIT) {
            halos->brightSamples = std::make_unique<Image>(device, targetWidth, targetHeight, HaloFormat, numSamples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        }
        halos->bright = std::make_unique<Halos::Picture>(device, targetWidth, targetHeight, HaloFormat, smoothSampler, *textureSets);
    }
}

void VulkCanvasBackend::prepareOcclusion()
{
    if (!occlusionPasses) {
        occlusionPasses = std::make_unique<OcclusionPasses>(device);
        auto& passes = *occlusionPasses;
        createCopyPass(passes.openPass, OcclusionFormat, false);
        createPipelineLayout(passes.openLayout, {skyLayout}, sizeof(OcclusionConstants), VK_SHADER_STAGE_FRAGMENT_BIT); // that also has two pictures
        PipelineSettings copies{.vertexShader = "halo.vert.glsl.spv",
                                .fragmentShader = "occlusion.frag.glsl.spv",
                                .layout = passes.openLayout,
                                .renderPass = passes.openPass,
                                .vertexSize = 0,
                                .attributes = {},
                                .isCopy = true};
        createPipeline(passes.openPipeline, copies);
        copies.fragmentShader = "occlusionsmooth.frag.glsl.spv";
        createPipeline(passes.smoothPipeline, copies);

        auto occluders = depthSettings();
        occluders.isOccluder = true;
        createPipeline(passes.occluderPipeline, occluders);
        createPipeline(passes.skinnedOccluderPipeline, withBones(occluders, "canvas3dskinnedcaster.vert.glsl.spv"));
    }
    const uint32_t width = (targetWidth + 1) / 2;
    const uint32_t height = (targetHeight + 1) / 2;
    auto& pictures = occlusionPictures;
    if (!pictures || pictures->depths.image.width != width || pictures->depths.image.height != height) {
        // The flights keep the old ones as long as they use them
        pictures = std::make_shared<OcclusionPictures>(device, width, height, shadowPass, occlusionPasses->openPass, sharpSampler, textures.at(white)->image.view, *setsForSkies);
    }
}

void VulkCanvasBackend::setSmoothEdges(bool smooth)
{
    const VkSampleCountFlagBits wanted = smooth ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT; // every GPU has both
    if (numSamples == wanted) {
        return;
    }
    device.waitForIdle(); // earlier frames use what this replaces
    numSamples = wanted;
    samples.reset();
    depth.reset();
    halos.reset();
    haloPasses.reset();
    brightPass.reset();
    createPass(passWithoutDepth, false);
    if (pipelines3d.lines.isHandleValid()) {
        createPipelines3d(passWithDepth, pipelines3d, false);
    }
}

void VulkCanvasBackend::setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
    targetIsDrawn = isDrawn;
}

VkSemaphore VulkCanvasBackend::waitForNextFrame()
{
    auto& flight = *flights[nextFlight];
    VkFence fence = flight.isDone;
    check(device.fn.vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
    return flight.targetIsFree;
}

TextureId VulkCanvasBackend::createTexture(int width, int height, TextureFormat format, TextureFilter filter)
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device, &properties);
    int maxSize = static_cast<int>(properties.limits.maxImageDimension2D);
    if (width > maxSize || height > maxSize) {
        throw std::runtime_error("Vulkan: an image can be at most " + std::to_string(maxSize) + " pixels wide and high");
    }

    VkSampler sampler = filter == TextureFilter::Smooth ? smoothSampler : sharpSampler;
    auto texture = std::make_shared<Texture>(device, static_cast<uint32_t>(width), static_cast<uint32_t>(height), format, sampler, repeatingSampler, *textureSets);
    textureUploads.push_back({texture, 0, {}, 0});
    textures.emplace(nextTextureId, std::move(texture));
    return nextTextureId++;
}

// Returns where to put them until the next frame
std::byte* VulkCanvasBackend::addUploadBytes(size_t numBytes, VkDeviceSize& firstByte)
{
    // Vulkan needs each copy to start at a whole pixel, which has up to 4 bytes
    firstByte = (uploadBytes.size() + 3) / 4 * 4;
    uploadBytes.resize(firstByte + numBytes);
    return uploadBytes.data() + firstByte;
}

void VulkCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    updateSmallerCopy(id, 0, rect, pixels, bytesPerRow);
}

void VulkCanvasBackend::updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    auto& texture = textures.at(id);
    if (rect.width <= 0 || rect.height <= 0) {
        return;
    }

    TextureUpload upload{texture, static_cast<uint32_t>(copy), rect};
    size_t rowSize = static_cast<size_t>(rect.width) * texture->bytesPerPixel();
    auto* from = static_cast<const std::byte*>(pixels);
    auto* to = addUploadBytes(rowSize * rect.height, upload.firstByte);
    for (int y = 0; y < rect.height; y++) {
        std::memcpy(to + y * rowSize, from + static_cast<ptrdiff_t>(y) * bytesPerRow, rowSize);
    }
    textureUploads.push_back(std::move(upload));
}

void VulkCanvasBackend::destroyTexture(TextureId id)
{
    if (auto texture = textures.extract(id)) {
        unused.push_back(std::move(texture.mapped()));
    }
    std::erase_if(mapsSets, [&](auto& maps) {
        bool isGone = maps.first.has(id);
        if (isGone) {
            unused.push_back(std::move(maps.second));
        }
        return isGone;
    });
    std::erase_if(sets2d, [&](auto& textures) {
        bool isGone = std::ranges::find(textures.first, id) != textures.first.end();
        if (isGone) {
            unused.push_back(std::move(textures.second.set));
        }
        return isGone;
    });
}

VulkCanvasBackend::PictureSet& VulkCanvasBackend::setOf(const CanvasTextures& ids)
{
    auto& [set, isInUse] = sets2d[ids];
    isInUse = true;
    if (!set) {
        std::vector<VkDescriptorImageInfo> images;
        for (TextureId id : ids) {
            auto found = textures.find(id);
            auto& texture = found == textures.end() ? *textures.at(white) : *found->second; // the shader doesn't read the white ones
            images.push_back({texture.sampler, texture.image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
        }
        set = std::make_shared<PictureSet>(device, images, *setsFor2d);
    }
    return *set;
}

VulkCanvasBackend::PictureSet& VulkCanvasBackend::setOf(const CanvasMaps& maps)
{
    auto& set = mapsSets[maps];
    if (!set) {
        auto viewOf = [&](TextureId id) -> VkImageView { return textures.at(id == NoTexture ? white : id)->image.view; }; // the shader doesn't read the white ones
        set = std::make_shared<PictureSet>(device, std::initializer_list<VkImageView>{viewOf(maps.bumps), viewOf(maps.roughness), viewOf(maps.metal)}, repeatingSampler, *setsForMaps);
    }
    return *set;
}

template <typename TVertex>
MeshId VulkCanvasBackend::addMesh(const std::vector<TVertex>& vertices, const std::vector<uint32_t>& indices)
{
    size_t verticesSize = vertices.size() * sizeof(TVertex);
    size_t indicesSize = indices.size() * sizeof(uint32_t);
    auto vertexBuffer = std::make_shared<VulkRawBuffer>(device, verticesSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    MeshUpload upload{std::make_shared<Mesh>(device, std::move(vertexBuffer), static_cast<uint32_t>(indices.size()), std::same_as<TVertex, SkinnedVertex>), true};
    std::memcpy(addUploadBytes(verticesSize, upload.firstVertexByte), vertices.data(), verticesSize);
    std::memcpy(addUploadBytes(indicesSize, upload.firstIndexByte), indices.data(), indicesSize);

    meshes.emplace(nextMeshId, upload.mesh);
    meshUploads.push_back(std::move(upload));
    return nextMeshId++;
}

MeshId VulkCanvasBackend::createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    return addMesh(vertices, indices);
}

MeshId VulkCanvasBackend::createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    return addMesh(vertices, indices);
}

MeshId VulkCanvasBackend::createSimplerMesh(MeshId original, const std::vector<uint32_t>& indices)
{
    auto& from = *meshes.at(original);
    size_t indicesSize = indices.size() * sizeof(uint32_t);
    MeshUpload upload{std::make_shared<Mesh>(device, from.vertices, static_cast<uint32_t>(indices.size()), from.hasBones), false};
    std::memcpy(addUploadBytes(indicesSize, upload.firstIndexByte), indices.data(), indicesSize);

    meshes.emplace(nextMeshId, upload.mesh);
    meshUploads.push_back(std::move(upload));
    return nextMeshId++;
}

void VulkCanvasBackend::destroyMesh(MeshId id)
{
    if (auto mesh = meshes.extract(id)) {
        unused.push_back(std::move(mesh.mapped()));
    }
}

// ------------------------------------------------------------- each frame

// Makes it as large as the target, with as many samples per pixel as the pipelines draw
void VulkCanvasBackend::resize(std::shared_ptr<Image>& image, VkFormat format, VkImageUsageFlags usage)
{
    if (image && image->width == targetWidth && image->height == targetHeight) {
        return;
    }
    if (image) {
        unused.push_back(std::move(image));
    }
    image = std::make_shared<Image>(device, targetWidth, targetHeight, format, numSamples, usage);
}

void VulkCanvasBackend::copyUploads(VkCommandBuffer commands, Flight& flight)
{
    flight.uploads.write(device, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, uploadBytes.data(), uploadBytes.size());

    for (auto& upload : textureUploads) {
        auto& texture = *upload.texture;

        // Wait until earlier shapes and copies are done with the texture
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = texture.image.image;
        barrier.subresourceRange = WholeImage;
        barrier.oldLayout = texture.canBeDrawn ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        device.fn.vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                       0, 0, nullptr, 0, nullptr, 1, &barrier);

        if (upload.rect.width > 0) {
            VkBufferImageCopy copy{};
            copy.bufferOffset = upload.firstByte;
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, upload.copy, 0, 1};
            copy.imageOffset = {upload.rect.x, upload.rect.y, 0};
            copy.imageExtent = {static_cast<uint32_t>(upload.rect.width), static_cast<uint32_t>(upload.rect.height), 1};
            device.fn.vkCmdCopyBufferToImage(commands, *flight.uploads.buffer, texture.image.image,
                                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        }

        // Shapes wait until the copy is done
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        device.fn.vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                       0, 0, nullptr, 0, nullptr, 1, &barrier);
        texture.canBeDrawn = true;
        texture.hasOldCopies = texture.format == TextureFormat::RGBA;
        texture.hasOldBlur = true;

        flight.garbage.push_back(std::move(upload.texture)); // it can be destroyed before the GPU is done
    }
    textureUploads.clear();

    // Meshes never change, so no earlier frame uses them
    for (auto& upload : meshUploads) {
        auto& mesh = *upload.mesh;
        if (upload.hasNewVertices) {
            const VkBufferCopy vertices{upload.firstVertexByte, 0, mesh.vertices->sizeBytes()};
            device.fn.vkCmdCopyBuffer(commands, *flight.uploads.buffer, *mesh.vertices, 1, &vertices);
        }
        const VkBufferCopy indices{upload.firstIndexByte, 0, mesh.indices.sizeBytes()};
        device.fn.vkCmdCopyBuffer(commands, *flight.uploads.buffer, mesh.indices, 1, &indices);
        flight.garbage.push_back(std::move(upload.mesh));
    }
    if (!meshUploads.empty()) {
        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        device.fn.vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                       0, 1, &barrier, 0, nullptr, 0, nullptr);
        meshUploads.clear();
    }
    uploadBytes = {}; // also frees the memory, because the first frame can have every image
}

// Only 3D uses them, so a program that keeps changing an image in 2D doesn't wait for this
void VulkCanvasBackend::makeSmallerCopies(VkCommandBuffer commands, const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        for (TextureId id : {draw.texture, draw.maps.bumps, draw.maps.roughness, draw.maps.metal, draw.sky}) {
            if (id != NoTexture) {
                makeSmallerCopies(commands, *textures.at(id));
            }
        }
    }
}

void VulkCanvasBackend::makeSmallerCopies(VkCommandBuffer commands, Texture& texture)
{
    if (!texture.hasOldCopies) {
        return;
    }
    texture.hasOldCopies = false;

    auto& image = texture.image;
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.image;
    barrier.subresourceRange = WholeImage;
    barrier.subresourceRange.levelCount = 1;
    auto change = [&](uint32_t size, VkImageLayout from, VkAccessFlags written, VkPipelineStageFlags after,
                      VkImageLayout to, VkAccessFlags access, VkPipelineStageFlags before) {
        barrier.subresourceRange.baseMipLevel = size;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcAccessMask = written;
        barrier.dstAccessMask = access;
        device.fn.vkCmdPipelineBarrier(commands, after, before, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    };
    auto size = [&](uint32_t level) {
        return VkOffset3D{static_cast<int32_t>(std::max(1u, image.width >> level)), static_cast<int32_t>(std::max(1u, image.height >> level)), 1};
    };

    // Each copy is made from the one before. Earlier frames can still use the old ones.
    change(0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    for (uint32_t level = 1; level < image.numSizes; level++) {
        change(level, VK_IMAGE_LAYOUT_UNDEFINED, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
        blit.srcOffsets[1] = size(level - 1);
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        blit.dstOffsets[1] = size(level);
        device.fn.vkCmdBlitImage(commands, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                 image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        change(level, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    }
    barrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    change(0, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, VK_PIPELINE_STAGE_TRANSFER_BIT,
           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

void VulkCanvasBackend::makeBlurredSkies(VkCommandBuffer commands, const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        if (draw.sky != NoTexture) {
            makeBlurredSkies(commands, *textures.at(draw.sky));
        }
    }
}

// After the smaller copies, because these are made from them
void VulkCanvasBackend::makeBlurredSkies(VkCommandBuffer commands, Texture& texture)
{
    if (!texture.hasOldBlur) {
        return;
    }
    texture.hasOldBlur = false;
    if (!texture.blurred) {
        texture.blurred = std::make_unique<BlurredSky>(device, texture.image.view, blurPass, repeatingSampler, *setsForSkies);
    }

    auto& blurred = *texture.blurred;
    fillTexture(commands, blurPass, blurred.framebuffer, blurred.image, blurPipeline, blurLayout, texture.repeatingSet);
}

// Draws one triangle that covers all of the image
void VulkCanvasBackend::fillTexture(VkCommandBuffer commands, VkRenderPass renderPass, VkFramebuffer framebuffer, const Image& image,
                                    VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet from)
{
    const VkRect2D area{{0, 0}, {image.width, image.height}};
    const VkViewport viewport{0, 0, static_cast<float>(area.extent.width), static_cast<float>(area.extent.height), 0, 1};
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = renderPass;
    info.framebuffer = framebuffer;
    info.renderArea = area;
    device.fn.vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    device.fn.vkCmdSetViewport(commands, 0, 1, &viewport);
    device.fn.vkCmdSetScissor(commands, 0, 1, &area);
    device.fn.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    device.fn.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &from, 0, nullptr);
    device.fn.vkCmdDraw(commands, 3, 1, 0, 0);
    device.fn.vkCmdEndRenderPass(commands);
}

void VulkCanvasBackend::upload2d(Flight& flight, const CanvasFrame& frame)
{
    flight.vertices.write(device, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, frame.vertices.data(), frame.vertices.size() * sizeof(CanvasVertex));

    // The set always has a buffer, so without any ellipse it needs one that isn't used
    const CanvasEllipse noEllipse{};
    auto ellipses = frame.ellipses.empty() ? std::span{&noEllipse, 1} : std::span{frame.ellipses};
    if (flight.ellipses.write(device, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, ellipses.data(), ellipses.size_bytes())) {
        const VkDescriptorBufferInfo info{*flight.ellipses.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = flight.ellipsesSet;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &info;
        device.fn.vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
}

void VulkCanvasBackend::upload3d(Flight& flight, const CanvasFrame& frame)
{
    flight.vertices3d.write(device, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, frame.vertices3d.data(), frame.vertices3d.size() * sizeof(Vertex3dUV));

    flight.instances.write(device, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, frame.instances.data(), frame.instances.size() * sizeof(CanvasInstance));

    auto& shadows = frame.shadows;
    bool hasShadows = shadows.distance > 0;
    auto mapWidth = static_cast<uint32_t>(shadows.mapWidth());
    auto mapHeight = static_cast<uint32_t>(shadows.mapHeight());
    if (hasShadows && (shadowMap->image.width < mapWidth || shadowMap->image.height < mapHeight)) {
        unused.push_back(std::move(shadowMap));
        shadowMap = std::make_shared<ShadowMap>(device, mapWidth, mapHeight, shadowPass);
    }

    size_t numDraws = frame.draws3d.size();
    size_t numViews = hasShadows ? shadows.numViews : 0; // they come after the draws
    bool hasNewSettings = flight.settings.reserve(device, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, (numDraws + numViews) * sizeof(Settings3d));
    auto* settings = flight.settings.buffer->mapRaw<Settings3d>();
    for (size_t i = 0; i < numDraws; i++) {
        auto& draw = frame.draws3d[i];
        Settings3d s{};
        mat4x4_dup(s.viewProjection, draw.viewProjection);
        auto copy = [](float (&to)[3], const Vec3f& from) {
            to[0] = from.x;
            to[1] = from.y;
            to[2] = from.z;
        };
        copy(s.cameraPosition, draw.cameraPosition);
        copy(s.lightPosition, draw.lightPosition);
        copy(s.lightColor, draw.lightColor.toRealVec3<Vec3f>());
        s.numLights = static_cast<int32_t>(frame.lights.size());
        s.flags = draw.flags() + (draw.hasShadows && shadows.numViews == 6 ? 32 : 0);
        s.skyLight = draw.skyLight;
        s.skyTurn = draw.skyTurn;
        s.exposure = draw.exposure;
        s.brightHalo = draw.brightHalo;
        if (draw.hasShadows) {
            std::memcpy(s.lightViews, shadows.lightViews, shadows.numViews * sizeof(mat4x4));
            s.shadowViewSize = static_cast<float>(shadows.viewSize());
            s.shadowDistance = shadows.distance;
        }
        std::memcpy(&settings[i], &s, SettingsSize); // the rest of it is empty
    }
    for (size_t view = 0; view < numViews; view++) {
        Settings3d s{};
        mat4x4_dup(s.viewProjection, shadows.lightViews[view]);
        std::memcpy(&settings[numDraws + view], &s, SettingsSize);
    }

    // The set always has buffers for bones and lights, so without any it needs one that isn't used
    const BoneMatrix noBone{};
    auto bones = frame.bones.empty() ? std::span{&noBone, 1} : std::span{frame.bones};
    bool hasNewBones = flight.bones.write(device, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bones.data(), bones.size_bytes());
    const CanvasLight noLight{};
    auto lights = frame.lights.empty() ? std::span{&noLight, 1} : std::span{frame.lights};
    bool hasNewLights = flight.lights.write(device, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, lights.data(), lights.size_bytes());
    if (hasNewBones || hasNewLights || hasNewSettings || flight.shadowMap != shadowMap.get() || flight.occlusion != occlusionPictures) {
        flight.shadowMap = shadowMap.get();
        flight.occlusion = occlusionPictures;
        const VkDescriptorImageInfo shadowInfo{shadowSampler, shadowMap->image.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo opennessInfo{smoothSampler, occlusionPictures ? occlusionPictures->openness.image.view : textures.at(white)->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorBufferInfo settingsInfo{*flight.settings.buffer, 0, SettingsSize};
        const VkDescriptorBufferInfo bonesInfo{*flight.bones.buffer, 0, VK_WHOLE_SIZE};
        const VkDescriptorBufferInfo lightsInfo{*flight.lights.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet writes[5]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = flight.settingsSet;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        writes[0].pBufferInfo = &settingsInfo;
        writes[1] = writes[0];
        writes[1].dstBinding = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &bonesInfo;
        writes[2] = writes[0];
        writes[2].dstBinding = 2;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[2].pBufferInfo = nullptr;
        writes[2].pImageInfo = &shadowInfo;
        writes[3] = writes[1];
        writes[3].dstBinding = 3;
        writes[3].pBufferInfo = &lightsInfo;
        writes[4] = writes[2];
        writes[4].dstBinding = 4;
        writes[4].pImageInfo = &opennessInfo;
        device.fn.vkUpdateDescriptorSets(device, 5, writes, 0, nullptr);
    }
}

void VulkCanvasBackend::drawShadowMap(Flight& flight, const CanvasFrame& frame)
{
    const VkCommandBuffer commands = flight.commands;
    const VkClearValue farthest{}; // 0
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = shadowPass;
    info.framebuffer = shadowMap->framebuffer;
    // The map can be larger than this frame needs
    info.renderArea.extent = {std::min(shadowMap->image.width, static_cast<uint32_t>(frame.shadows.mapWidth())),
                              std::min(shadowMap->image.height, static_cast<uint32_t>(frame.shadows.mapHeight()))};
    info.clearValueCount = 1;
    info.pClearValues = &farthest;
    device.fn.vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    shadowMap->isReady = true;

    auto lastView = static_cast<uint32_t>(-1);
    for (auto& caster : frame.shadows.casters) {
        if (caster.view != lastView) {
            lastView = caster.view;
            auto rect = frame.shadows.viewRect(caster.view);
            const VkViewport viewport{static_cast<float>(rect.x), static_cast<float>(rect.y), static_cast<float>(rect.width), static_cast<float>(rect.height), 0, 1};
            const VkRect2D scissor{{rect.x, rect.y}, {static_cast<uint32_t>(rect.width), static_cast<uint32_t>(rect.height)}};
            device.fn.vkCmdSetViewport(commands, 0, 1, &viewport);
            device.fn.vkCmdSetScissor(commands, 0, 1, &scissor);
            const auto settingsOffset = static_cast<uint32_t>((frame.draws3d.size() + caster.view) * sizeof(Settings3d));
            device.fn.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout3d, 1, 1, &flight.settingsSet, 1, &settingsOffset);
        }
        drawCopies(flight, caster, casterPipeline, skinnedCasterPipeline);
    }
    device.fn.vkCmdEndRenderPass(commands);
}

// Only the depth, of a CanvasDraw3d or CanvasCaster. The second pipeline is for meshes with bones.
template <typename TDraw>
void VulkCanvasBackend::drawCopies(Flight& flight, const TDraw& draw, VkPipeline pipeline, VkPipeline skinnedPipeline)
{
    const VkCommandBuffer commands = flight.commands;
    Mesh* mesh = draw.mesh == NoMesh ? nullptr : meshes.at(draw.mesh).get();
    device.fn.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, mesh && mesh->hasBones ? skinnedPipeline : pipeline);
    const VkBuffer buffers[] = {mesh ? VkBuffer{*mesh->vertices} : VkBuffer{*flight.vertices3d.buffer}, *flight.instances.buffer};
    const VkDeviceSize offsets[] = {0, 0};
    device.fn.vkCmdBindVertexBuffers(commands, 0, 2, buffers, offsets);
    if (mesh) {
        device.fn.vkCmdBindIndexBuffer(commands, mesh->indices, 0, VK_INDEX_TYPE_UINT32);
        device.fn.vkCmdDrawIndexed(commands, mesh->indexCount, draw.instanceCount, 0, 0, draw.firstInstance);
    }
    else {
        device.fn.vkCmdDraw(commands, draw.vertexCount, draw.instanceCount, draw.firstVertex, draw.firstInstance);
    }
}

void VulkCanvasBackend::makeOcclusion(Flight& flight, const CanvasFrame& frame)
{
    const VkCommandBuffer commands = flight.commands;
    auto& passes = *occlusionPasses;
    auto& pictures = *occlusionPictures;
    auto& depths = pictures.depths;

    VkClearValue farthest{};
    farthest.depthStencil.depth = 1;
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = shadowPass;
    info.framebuffer = depths.framebuffer;
    info.renderArea.extent = {depths.image.width, depths.image.height};
    info.clearValueCount = 1;
    info.pClearValues = &farthest;
    device.fn.vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{0, 0, static_cast<float>(depths.image.width), static_cast<float>(depths.image.height), 0, 1};
    device.fn.vkCmdSetViewport(commands, 0, 1, &viewport);
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        if (!draw.hasOcclusion) {
            continue;
        }
        const auto settingsOffset = static_cast<uint32_t>(i * sizeof(Settings3d));
        const auto clip = toPixels(draw.clip, frame, depths.image.width, depths.image.height);
        const VkRect2D scissor{{clip.x, clip.y}, {static_cast<uint32_t>(clip.width), static_cast<uint32_t>(clip.height)}};
        device.fn.vkCmdSetScissor(commands, 0, 1, &scissor);
        device.fn.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout3d, 1, 1, &flight.settingsSet, 1, &settingsOffset);
        drawCopies(flight, draw, passes.occluderPipeline, passes.skinnedOccluderPipeline);
    }
    device.fn.vkCmdEndRenderPass(commands);

    OcclusionConstants constants{};
    mat4x4_dup(constants.toPlace, frame.occlusion.toPlace);
    constants.distance = frame.occlusion.distance;
    constants.strength = frame.occlusion.strength;
    constants.scale = frame.occlusion.scale;
    device.fn.vkCmdPushConstants(commands, passes.openLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(constants), &constants);
    fillTexture(commands, passes.openPass, pictures.rough.framebuffer, pictures.rough.image, passes.openPipeline, passes.openLayout, pictures.forRough.set);
    fillTexture(commands, passes.openPass, pictures.openness.framebuffer, pictures.openness.image, passes.smoothPipeline, passes.openLayout, pictures.forOpenness.set);
}

std::shared_ptr<void> VulkCanvasBackend::beginRenderPass(VkCommandBuffer commands, const CanvasFrame& frame, FramePart part)
{
    bool hasDepth = !frame.draws3d.empty() && part != FramePart::AfterHalos;
    const bool hasBright = frame.hasBrightHalos && part == FramePart::BeforeHalos;
    VkRenderPass renderPass = hasBright ? brightPass->pass.renderPass
                              : part == FramePart::BeforeHalos ? haloPasses->beforeHalos
                              : part == FramePart::AfterHalos ? haloPasses->afterHalos
                              : hasDepth ? passWithDepth.renderPass : passWithoutDepth.renderPass;

    // In the same order as in createRenderPass
    std::vector<VkImageView> views;
    if (samples) {
        views.push_back(samples->view);
    }
    if (!samples || part != FramePart::BeforeHalos) {
        views.push_back(target);
    }
    if (hasDepth) {
        views.push_back(depth->view);
    }
    const size_t depthIndex = views.size() - 1;
    if (hasBright) {
        if (halos->brightSamples) {
            views.push_back(halos->brightSamples->view);
        }
        views.push_back(halos->bright->image.view);
    }
    VkFramebuffer framebuffer = createFramebuffer(device, renderPass, views, targetWidth, targetHeight);
    auto owner = std::make_shared<VulkHandle<VkFramebuffer>>(device, framebuffer);

    VkClearValue clear[4]{}; // the target doesn't need one if it gets the samples
    clear[0].color = {{static_cast<float>(frame.background.rD()), static_cast<float>(frame.background.gD()),
                         static_cast<float>(frame.background.bD()), 1.0f}};
    if (hasDepth) {
        clear[depthIndex].depthStencil.depth = 1.0f;
    }
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = renderPass;
    info.framebuffer = framebuffer;
    info.renderArea.extent = {targetWidth, targetHeight};
    info.clearValueCount = static_cast<uint32_t>(hasDepth ? views.size() : 1);
    info.pClearValues = clear;
    device.fn.vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    return owner;
}

void VulkCanvasBackend::setPipelineAndClip(Drawing& drawing, VkPipeline pipeline, const CanvasRect& clip)
{
    if (pipeline != drawing.pipeline) {
        device.fn.vkCmdBindPipeline(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        drawing.pipeline = pipeline;
    }
    if (clip == drawing.clip) {
        return;
    }
    drawing.clip = clip;
    auto rect = toPixels(clip, drawing.frame, targetWidth, targetHeight);
    const VkRect2D scissor{{rect.x, rect.y}, {static_cast<uint32_t>(rect.width), static_cast<uint32_t>(rect.height)}};
    device.fn.vkCmdSetScissor(drawing.commands, 0, 1, &scissor);
}

void VulkCanvasBackend::prepare2d(Drawing& drawing)
{
    if (drawing.isReadyFor2d) {
        return;
    }
    // These stay the same until the next 3D shape
    const PushConstants2d constants{static_cast<float>(drawing.frame.width), static_cast<float>(drawing.frame.height)};
    device.fn.vkCmdPushConstants(drawing.commands, layout2d, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(constants), &constants);
    device.fn.vkCmdBindDescriptorSets(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout2d, 1, 1, &drawing.flight.ellipsesSet, 0, nullptr);
    const VkBuffer vertices = *drawing.flight.vertices.buffer;
    const VkDeviceSize offset = 0;
    device.fn.vkCmdBindVertexBuffers(drawing.commands, 0, 1, &vertices, &offset);
    drawing.isReadyFor2d = true;
    drawing.textures2d = nullptr;
    drawing.mesh = nullptr;
    drawing.texture3d = nullptr;
    drawing.maps3d = nullptr;
    drawing.sky3d = nullptr;
}

void VulkCanvasBackend::draw2d(Drawing& drawing, const CanvasDraw& draw)
{
    auto& pass = drawing.hasBright ? brightPass->pass : drawing.hasDepth ? passWithDepth : passWithoutDepth;
    setPipelineAndClip(drawing, pass.pipeline2d, draw.clip);
    prepare2d(drawing);
    auto& textures = setOf(draw.textures);
    if (&textures != drawing.textures2d) {
        device.fn.vkCmdBindDescriptorSets(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout2d, 0, 1, &textures.set, 0, nullptr);
        drawing.textures2d = &textures;
    }
    device.fn.vkCmdDraw(drawing.commands, draw.vertexCount, 1, draw.firstVertex, 0);
}

void VulkCanvasBackend::draw3d(Drawing& drawing, size_t index)
{
    auto& draw = drawing.frame.draws3d[index];
    auto& texture = *textures.at(draw.texture == NoTexture ? white : draw.texture);
    Mesh* mesh = draw.mesh == NoMesh ? nullptr : meshes.at(draw.mesh).get();

    drawing.isReadyFor2d = false;
    bool hasBones = mesh && mesh->hasBones;
    auto& pipelines = drawing.hasBright ? brightPass->pipelines3d : pipelines3d;
    VkPipeline pipeline = drawing.isHalo ? (hasBones ? haloPasses->skinnedShapesPipeline : haloPasses->shapesPipeline)
                          : draw.isLines ? pipelines.lines : hasBones ? pipelines.skinned : pipelines.triangles;
    setPipelineAndClip(drawing, pipeline, draw.clip);

    // Many shapes in a row often have the same texture and mesh
    if (&texture != drawing.texture3d) {
        device.fn.vkCmdBindDescriptorSets(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout3d, 0, 1, &texture.repeatingSet, 0, nullptr);
        drawing.texture3d = &texture;
    }
    auto& maps = setOf(draw.maps);
    if (&maps != drawing.maps3d) {
        device.fn.vkCmdBindDescriptorSets(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout3d, 2, 1, &maps.set, 0, nullptr);
        drawing.maps3d = &maps;
    }
    auto& sky = draw.sky == NoTexture ? *noSky : textures.at(draw.sky)->blurred->set;
    if (&sky != drawing.sky3d) {
        device.fn.vkCmdBindDescriptorSets(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout3d, 3, 1, &sky.set, 0, nullptr);
        drawing.sky3d = &sky;
    }
    const auto settingsOffset = static_cast<uint32_t>(index * sizeof(Settings3d));
    device.fn.vkCmdBindDescriptorSets(drawing.commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout3d, 1, 1, &drawing.flight.settingsSet, 1, &settingsOffset);

    if (!mesh || mesh != drawing.mesh) {
        const VkBuffer vertices = mesh ? *mesh->vertices : *drawing.flight.vertices3d.buffer;
        const VkDeviceSize offset = 0;
        device.fn.vkCmdBindVertexBuffers(drawing.commands, 0, 1, &vertices, &offset);
        if (mesh) {
            device.fn.vkCmdBindIndexBuffer(drawing.commands, mesh->indices, 0, VK_INDEX_TYPE_UINT32);
        }
        drawing.mesh = mesh;
    }
    if (mesh) {
        device.fn.vkCmdDrawIndexed(drawing.commands, mesh->indexCount, draw.instanceCount, 0, 0, draw.firstInstance);
    }
    else {
        device.fn.vkCmdDraw(drawing.commands, draw.vertexCount, draw.instanceCount, draw.firstVertex, draw.firstInstance);
    }
}

void VulkCanvasBackend::setViewport(VkCommandBuffer commands)
{
    const VkViewport viewport{0, 0, static_cast<float>(targetWidth), static_cast<float>(targetHeight), 0, 1};
    device.fn.vkCmdSetViewport(commands, 0, 1, &viewport);
}

// All of the 3D shapes, and this many of the 2D draws
void VulkCanvasBackend::drawShapes(Drawing& drawing, size_t numDraws2d)
{
    setViewport(drawing.commands);

    auto& draws = drawing.frame.draws;
    auto& draws3d = drawing.frame.draws3d;
    if (!draws3d.empty()) {
        const VkBuffer instances = *drawing.flight.instances.buffer; // 2D shapes leave it in place
        const VkDeviceSize offset = 0;
        device.fn.vkCmdBindVertexBuffers(drawing.commands, InstanceBinding, 1, &instances, &offset);
    }
    size_t next3d = 0;
    for (size_t i = 0; i <= numDraws2d; i++) {
        while (next3d < draws3d.size() && draws3d[next3d].draws2dBefore <= i) {
            draw3d(drawing, next3d);
            next3d++;
        }
        if (i < numDraws2d) {
            draw2d(drawing, draws[i]);
        }
    }
}

void VulkCanvasBackend::drawFrame(Flight& flight, const CanvasFrame& frame)
{
    flight.garbage.push_back(beginRenderPass(flight.commands, frame, FramePart::Whole));
    Drawing drawing{.commands = flight.commands, .frame = frame, .flight = flight, .hasDepth = !frame.draws3d.empty()};
    drawShapes(drawing, frame.draws.size());
    device.fn.vkCmdEndRenderPass(flight.commands);
}

void VulkCanvasBackend::drawFrameWithHalos(Flight& flight, const CanvasFrame& frame)
{
    const VkCommandBuffer commands = flight.commands;
    flight.garbage.push_back(beginRenderPass(commands, frame, FramePart::BeforeHalos));
    Drawing before{.commands = commands, .frame = frame, .flight = flight, .hasDepth = true, .hasBright = frame.hasBrightHalos};
    drawShapes(before, frame.numDrawsUnder3d());
    device.fn.vkCmdEndRenderPass(commands);

    makeHalos(flight, frame);

    flight.garbage.push_back(beginRenderPass(commands, frame, FramePart::AfterHalos));
    addHalos(commands, frame);
    Drawing after{.commands = commands, .frame = frame, .flight = flight};
    for (size_t i = frame.numDrawsUnder3d(); i < frame.draws.size(); i++) {
        draw2d(after, frame.draws[i]);
    }
    device.fn.vkCmdEndRenderPass(commands);
}

void VulkCanvasBackend::makeHalos(Flight& flight, const CanvasFrame& frame)
{
    const VkCommandBuffer commands = flight.commands;
    auto& pictures = halos->pictures;

    const VkClearValue empty{};
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = haloPasses->shapesPass;
    info.framebuffer = pictures[0]->framebuffer;
    info.renderArea.extent = {targetWidth, targetHeight};
    info.clearValueCount = 1;
    info.pClearValues = &empty;
    device.fn.vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    setViewport(commands);
    const VkBuffer instances = *flight.instances.buffer;
    const VkDeviceSize offset = 0;
    device.fn.vkCmdBindVertexBuffers(commands, InstanceBinding, 1, &instances, &offset);
    Drawing shapes{.commands = commands, .frame = frame, .flight = flight, .hasDepth = true, .isHalo = true};
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        if (frame.draws3d[i].hasHalo) {
            draw3d(shapes, i);
        }
    }
    device.fn.vkCmdEndRenderPass(commands);

    auto fill = [&](size_t to, Halos::Picture& from, VkRenderPass renderPass, VkPipeline pipeline) {
        fillTexture(commands, renderPass, pictures[to]->framebuffer, pictures[to]->image, pipeline, haloPasses->copyLayout, from.set.set);
    };
    for (size_t i = 1; i < pictures.size(); i++) {
        fill(i, *pictures[i - 1], haloPasses->shrinkPass, haloPasses->shrinkPipeline);
        if (i == 1 && frame.hasBrightHalos) {
            fill(1, *halos->bright, haloPasses->growPass, haloPasses->addShrunkPipeline);
        }
    }
    for (size_t i = pictures.size() - 1; i > 1; i--) {
        fill(i - 1, *pictures[i], haloPasses->growPass, haloPasses->growPipeline);
    }
}

void VulkCanvasBackend::addHalos(VkCommandBuffer commands, const CanvasFrame& frame)
{
    auto& pictures = halos->pictures;
    const VkPipelineLayout layout = haloPasses->addLayout;
    const float strength = haloStrength(frame.glow, static_cast<uint32_t>(pictures.size() - 1));
    const VkDescriptorSet sets[] = {pictures[1]->set.set, pictures[0]->set.set};
    const VkRect2D everything{{0, 0}, {targetWidth, targetHeight}};
    setViewport(commands);
    device.fn.vkCmdSetScissor(commands, 0, 1, &everything);
    device.fn.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, haloPasses->addPipeline);
    device.fn.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
    device.fn.vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(strength), &strength);
    device.fn.vkCmdDraw(commands, 3, 1, 0, 0);
}

void VulkCanvasBackend::draw(const CanvasFrame& frame)
{
    // Without a target (when the window is minimized), images still have to go to the GPU.
    // Otherwise a program that keeps changing one would use more and more memory.
    bool hasTarget = target && targetWidth > 0 && targetHeight > 0;

    waitForNextFrame();
    auto& flight = *flights[nextFlight];
    readDrawingTime(flight);
    flight.garbage.clear();
    if (flight.uploads.buffer && flight.uploads.buffer->sizeBytes() > MaxKeptUploadSize) {
        flight.uploads.buffer.reset();
    }

    bool has3d = hasTarget && !frame.draws3d.empty();
    if (hasTarget) {
        setSmoothEdges(frame.smoothEdges);
        if (frame.smoothEdges) {
            resize(samples, targetFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        }
    }
    if (has3d) {
        prepare3d();
        resize(depth, DepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        if (frame.occlusion.distance > 0) {
            prepareOcclusion();
        }
        upload3d(flight, frame);
    }
    const bool hasHalos = has3d && frame.glow > 0;
    if (hasHalos) {
        prepareHalos(frame.hasBrightHalos);
    }
    // Earlier frames can use these. They are done before this one is.
    flight.garbage.swap(unused);

    flight.commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    const bool isMeasured = nsPerTick > 0;
    if (isMeasured) {
        device.fn.vkCmdResetQueryPool(flight.commands, flight.times, 0, 2);
        device.fn.vkCmdWriteTimestamp(flight.commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, flight.times, 0);
    }
    copyUploads(flight.commands, flight);
    if (has3d) {
        makeSmallerCopies(flight.commands, frame);
        makeBlurredSkies(flight.commands, frame);
        if (frame.shadows.distance > 0 || !shadowMap->isReady) {
            drawShadowMap(flight, frame);
        }
        if (frame.occlusion.distance > 0) {
            makeOcclusion(flight, frame);
        }
    }
    if (hasTarget) {
        upload2d(flight, frame);
        if (hasHalos) {
            drawFrameWithHalos(flight, frame);
        }
        else {
            drawFrame(flight, frame);
        }
    }
    if (isMeasured) {
        device.fn.vkCmdWriteTimestamp(flight.commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, flight.times, 1);
        flight.hasTimes = true;
    }
    flight.commands.end();

    VkFence fence = flight.isDone;
    check(device.fn.vkResetFences(device, 1, &fence), "vkResetFences");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = flight.commands.ptr();
    const VkSemaphore isFree = flight.targetIsFree;
    // Only drawing has to wait, but then the measured time would have some of the waiting in it
    const VkPipelineStageFlags waitingStage = isMeasured ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    if (hasTarget && targetIsDrawn) {
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &isFree;
        submit.pWaitDstStageMask = &waitingStage;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &targetIsDrawn;
    }
    check(device.fn.vkQueueSubmit(device.getGraphicsQueue(), 1, &submit, fence), "vkQueueSubmit");

    nextFlight = (nextFlight + 1) % NumFlights;

    // Most programs draw the same textures in every frame. Others could need new sets all the time.
    // This frame didn't use these, and the next one waits for those before it, so it can fill them again.
    static_assert(NumFlights == 2);
    std::erase_if(sets2d, [](auto& textures) { return !std::exchange(textures.second.isInUse, false); });
}
