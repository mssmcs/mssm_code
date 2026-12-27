#include "vulkcanvasbackend.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

#include "vulkmemory.h"
#include "vulkshaders.h"

using namespace mssm;

namespace {

constexpr VkSampleCountFlagBits NumSamples = VK_SAMPLE_COUNT_4_BIT; // every GPU has this

// A frame that copies more than this to the GPU doesn't keep the memory for the next one
constexpr VkDeviceSize MaxKeptUploadSize = 16 * 1024 * 1024;

constexpr VkImageSubresourceRange WholeImage{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

struct PushConstants2d {
    float canvasWidth;
    float canvasHeight;
};

void check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS) {
        debugVkCall(what, result); // throws
    }
}

// Memory that the CPU writes and the GPU reads. It grows when needed.
struct FrameBuffer {
    std::unique_ptr<VulkRawBuffer> buffer;

    // Only call this when the GPU isn't using it
    void write(VulkDevice& device, VkBufferUsageFlags usage, const void* data, VkDeviceSize numBytes)
    {
        if (numBytes == 0) {
            return;
        }
        if (!buffer || buffer->sizeBytes() < numBytes) {
            // Leave room to grow, so this doesn't happen every frame
            buffer.reset();
            buffer = std::make_unique<VulkRawBuffer>(device, std::max<VkDeviceSize>(numBytes * 2, 20000), usage);
        }
        std::memcpy(buffer->mapRaw<std::byte>(), data, numBytes);
    }
};

} // namespace

struct VulkCanvasBackend::Image {
    VulkMemory memory;
    VulkHandle<VkImage> image;
    VulkHandle<VkImageView> view;
    const uint32_t width;
    const uint32_t height;

    Image(VulkDevice& device, uint32_t width, uint32_t height, VkFormat format, VkSampleCountFlagBits numSamples, VkImageUsageFlags usage)
        : image{device}, view{device}, width{width}, height{height}
    {
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.format = format;
        imageInfo.extent = {width, height, 1};
        imageInfo.mipLevels = 1;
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
        VkImageView newView{};
        check(device.fn.vkCreateImageView(device, &viewInfo, nullptr, &newView), "vkCreateImageView");
        view.setHandle(newView);
    }
};

// Each texture has a descriptor set, which tells the shader about it. They are made many at a
// time, and used again when their texture is gone. So there is no limit to how many textures
// there are.
class VulkCanvasBackend::TextureSets
{
    static constexpr uint32_t SetsPerPool = 100;

    VulkDevice& device;
    VkDescriptorSetLayout layout;
    std::vector<VulkHandle<VkDescriptorPool>> pools;
    std::vector<VkDescriptorSet> freeSets;

public:
    TextureSets(VulkDevice& device, VkDescriptorSetLayout layout) : device{device}, layout{layout} {}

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
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SetsPerPool};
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

struct VulkCanvasBackend::Texture {
    Image image;
    const TextureFormat format;
    TextureSets& sets;
    const VkDescriptorSet set;
    bool canBeDrawn{false}; // from the first upload on

    Texture(VulkDevice& device, uint32_t width, uint32_t height, TextureFormat format, VkSampler sampler, TextureSets& sets)
        : image{device, width, height, format == TextureFormat::RGBA ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8_UNORM,
                VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
          format{format}, sets{sets}, set{sets.take()}
    {
        const VkDescriptorImageInfo imageInfo{sampler, image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imageInfo;
        device.fn.vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
    ~Texture() { sets.giveBack(set); }

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    int bytesPerPixel() const { return format == TextureFormat::RGBA ? 4 : 1; }
};

struct VulkCanvasBackend::Upload {
    std::shared_ptr<Texture> texture;
    CanvasRect rect;           // empty for a new texture, which only has to get ready
    VkDeviceSize firstByte{0}; // in uploadBytes, where the rows follow each other without gaps
};

// What one frame needs until the GPU has finished it
struct VulkCanvasBackend::Flight {
    VulkCommandBuffer commands;
    VulkHandle<VkFence> isDone;
    FrameBuffer vertices;
    FrameBuffer uploads;
    std::vector<std::shared_ptr<void>> garbage; // freed when the frame is done

    explicit Flight(VulkCommandPool& commandPool) : commands{commandPool}, isDone{commandPool.device()}
    {
        auto& device = commandPool.device();
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VkFence fence{};
        check(device.fn.vkCreateFence(device, &fenceInfo, nullptr, &fence), "vkCreateFence");
        isDone.setHandle(fence);
    }
};

VulkCanvasBackend::VulkCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout)
    : device{device}, targetFormat{targetFormat}, targetLayout{targetLayout}, commandPool{device},
      smoothSampler{device}, sharpSampler{device}, textureLayout{device}, layout2d{device}, renderPass{device},
      colorPipeline{device}, alphaPipeline{device}
{
    createSampler(smoothSampler, VK_FILTER_LINEAR);
    createSampler(sharpSampler, VK_FILTER_NEAREST);
    createLayouts();
    createRenderPass();
    createPipeline2d(colorPipeline, "canvas2dcolor.frag.glsl.spv");
    createPipeline2d(alphaPipeline, "canvas2dalpha.frag.glsl.spv");

    textureSets = std::make_unique<TextureSets>(device, textureLayout);
    for (auto& flight : flights) {
        flight = std::make_unique<Flight>(commandPool);
    }

    white = createTexture(1, 1, TextureFormat::RGBA, TextureFilter::Sharp);
    updateTexture(white, {0, 0, 1, 1}, &WHITE, sizeof(Color));
}

VulkCanvasBackend::~VulkCanvasBackend()
{
    device.waitForIdle();
}

void VulkCanvasBackend::createSampler(VulkHandle<VkSampler>& sampler, VkFilter filter)
{
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = filter;
    info.minFilter = filter;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler handle{};
    check(device.fn.vkCreateSampler(device, &info, nullptr, &handle), "vkCreateSampler");
    sampler.setHandle(handle);
}

void VulkCanvasBackend::createLayouts()
{
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setInfo.bindingCount = 1;
    setInfo.pBindings = &binding;
    VkDescriptorSetLayout setLayout{};
    check(device.fn.vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &setLayout), "vkCreateDescriptorSetLayout");
    textureLayout.setHandle(setLayout);

    const VkPushConstantRange constants{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(PushConstants2d)};
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = 1;
    info.pSetLayouts = &setLayout;
    info.pushConstantRangeCount = 1;
    info.pPushConstantRanges = &constants;
    VkPipelineLayout layout{};
    check(device.fn.vkCreatePipelineLayout(device, &info, nullptr, &layout), "vkCreatePipelineLayout");
    layout2d.setHandle(layout);
}

void VulkCanvasBackend::createRenderPass()
{
    VkAttachmentDescription attachments[2]{};
    auto& manySamples = attachments[0];
    manySamples.format = targetFormat;
    manySamples.samples = NumSamples;
    manySamples.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    manySamples.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; // only the smoothed result is needed
    manySamples.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    manySamples.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    manySamples.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    manySamples.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    auto& result = attachments[1];
    result = manySamples;
    result.samples = VK_SAMPLE_COUNT_1_BIT;
    result.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    result.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    result.finalLayout = targetLayout;

    const VkAttachmentReference drawTo{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference resolveTo{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &drawTo;
    subpass.pResolveAttachments = &resolveTo;

    // Two frames can be on their way, but they share the samples
    VkSubpassDependency afterEarlierFrame{};
    afterEarlierFrame.srcSubpass = VK_SUBPASS_EXTERNAL;
    afterEarlierFrame.dstSubpass = 0;
    afterEarlierFrame.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    afterEarlierFrame.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    afterEarlierFrame.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    afterEarlierFrame.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 2;
    info.pAttachments = attachments;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 1;
    info.pDependencies = &afterEarlierFrame;
    VkRenderPass handle{};
    check(device.fn.vkCreateRenderPass(device, &info, nullptr, &handle), "vkCreateRenderPass");
    renderPass.setHandle(handle);
}

void VulkCanvasBackend::createPipeline2d(VulkHandle<VkPipeline>& pipeline, const char* fragmentShader)
{
    static_assert(sizeof(Color) == 4, "the shader reads a color as 4 bytes");

    VulkShaders shaders{device};
    shaders.addVertStage("canvas2d.vert.glsl.spv");
    shaders.addFragStage(fragmentShader);

    const VkVertexInputBindingDescription binding{0, sizeof(CanvasVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(CanvasVertex, x)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(CanvasVertex, u)},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(CanvasVertex, color)},
    };
    VkPipelineVertexInputStateCreateInfo vertices{};
    vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertices.vertexBindingDescriptionCount = 1;
    vertices.pVertexBindingDescriptions = &binding;
    vertices.vertexAttributeDescriptionCount = 3;
    vertices.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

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
    rasterization.cullMode = VK_CULL_MODE_NONE;
    rasterization.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = NumSamples;

    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending{};
    blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blending.attachmentCount = 1;
    blending.pAttachments = &blend;

    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = shaders.numStages();
    info.pStages = shaders.pStages();
    info.pVertexInputState = &vertices;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &rasterization;
    info.pMultisampleState = &multisample;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = layout2d;
    info.renderPass = renderPass;
    VkPipeline handle{};
    check(device.fn.vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &handle), "vkCreateGraphicsPipelines");
    pipeline.setHandle(handle);
}

void VulkCanvasBackend::setTarget(VkImageView view, uint32_t width, uint32_t height)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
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
    auto texture = std::make_shared<Texture>(device, static_cast<uint32_t>(width), static_cast<uint32_t>(height), format, sampler, *textureSets);
    uploads.push_back({texture, {}, 0});
    textures.emplace(nextTextureId, std::move(texture));
    return nextTextureId++;
}

void VulkCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    auto& texture = textures.at(id);
    if (rect.width <= 0 || rect.height <= 0) {
        return;
    }

    // Vulkan needs each copy to start at a whole pixel, which has up to 4 bytes
    size_t firstByte = (uploadBytes.size() + 3) / 4 * 4;
    size_t rowSize = static_cast<size_t>(rect.width) * texture->bytesPerPixel();
    uploadBytes.resize(firstByte + rowSize * rect.height);

    auto* from = static_cast<const std::byte*>(pixels);
    auto* to = uploadBytes.data() + firstByte;
    for (int y = 0; y < rect.height; y++) {
        std::memcpy(to + y * rowSize, from + static_cast<ptrdiff_t>(y) * bytesPerRow, rowSize);
    }
    uploads.push_back({texture, rect, firstByte});
}

void VulkCanvasBackend::destroyTexture(TextureId id)
{
    if (auto texture = textures.extract(id)) {
        unused.push_back(std::move(texture.mapped()));
    }
}

// ------------------------------------------------------------- each frame

void VulkCanvasBackend::createSamples()
{
    if (samples && samples->width == targetWidth && samples->height == targetHeight) {
        return;
    }
    if (samples) {
        unused.push_back(std::move(samples));
    }
    samples = std::make_shared<Image>(device, targetWidth, targetHeight, targetFormat, NumSamples, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
}

void VulkCanvasBackend::copyUploads(VkCommandBuffer commands, Flight& flight)
{
    flight.uploads.write(device, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, uploadBytes.data(), uploadBytes.size());

    for (auto& upload : uploads) {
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
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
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

        flight.garbage.push_back(std::move(upload.texture)); // it can be destroyed before the GPU is done
    }
    uploads.clear();
    uploadBytes = {}; // also frees the memory, because the first frame can have every image
}

std::shared_ptr<void> VulkCanvasBackend::beginRenderPass(VkCommandBuffer commands, const CanvasFrame& frame)
{
    const VkImageView views[] = {samples->view, target};
    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = renderPass;
    framebufferInfo.attachmentCount = 2;
    framebufferInfo.pAttachments = views;
    framebufferInfo.width = targetWidth;
    framebufferInfo.height = targetHeight;
    framebufferInfo.layers = 1;
    VkFramebuffer framebuffer{};
    check(device.fn.vkCreateFramebuffer(device, &framebufferInfo, nullptr, &framebuffer), "vkCreateFramebuffer");
    auto owner = std::make_shared<VulkHandle<VkFramebuffer>>(device, framebuffer);

    VkClearValue background{};
    background.color = {{static_cast<float>(frame.background.rD()), static_cast<float>(frame.background.gD()),
                         static_cast<float>(frame.background.bD()), 1.0f}};
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = renderPass;
    info.framebuffer = framebuffer;
    info.renderArea.extent = {targetWidth, targetHeight};
    info.clearValueCount = 1;
    info.pClearValues = &background;
    device.fn.vkCmdBeginRenderPass(commands, &info, VK_SUBPASS_CONTENTS_INLINE);
    return owner;
}

void VulkCanvasBackend::drawShapes(VkCommandBuffer commands, const CanvasFrame& frame, VkBuffer vertices)
{
    const VkViewport viewport{0, 0, static_cast<float>(targetWidth), static_cast<float>(targetHeight), 0, 1};
    device.fn.vkCmdSetViewport(commands, 0, 1, &viewport);

    const PushConstants2d constants{static_cast<float>(frame.width), static_cast<float>(frame.height)};
    device.fn.vkCmdPushConstants(commands, layout2d, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(constants), &constants);

    const VkDeviceSize offset = 0;
    device.fn.vkCmdBindVertexBuffers(commands, 0, 1, &vertices, &offset);

    VkPipeline lastPipeline{};
    for (auto& draw : frame.draws) {
        auto& texture = *textures.at(draw.texture == NoTexture ? white : draw.texture);

        VkPipeline pipeline = texture.format == TextureFormat::Alpha ? alphaPipeline : colorPipeline;
        if (pipeline != lastPipeline) {
            device.fn.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            lastPipeline = pipeline;
        }
        device.fn.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout2d, 0, 1, &texture.set, 0, nullptr);

        auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
        const VkRect2D scissor{{clip.x, clip.y}, {static_cast<uint32_t>(clip.width), static_cast<uint32_t>(clip.height)}};
        device.fn.vkCmdSetScissor(commands, 0, 1, &scissor);

        device.fn.vkCmdDraw(commands, draw.vertexCount, 1, draw.firstVertex, 0);
    }
}

void VulkCanvasBackend::draw(const CanvasFrame& frame)
{
    // Without a target (when the window is minimized), images still have to go to the GPU.
    // Otherwise a program that keeps changing one would use more and more memory.
    bool hasTarget = target && targetWidth > 0 && targetHeight > 0;

    auto& flight = *flights[nextFlight];
    VkFence fence = flight.isDone;
    check(device.fn.vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
    flight.garbage.clear();
    if (flight.uploads.buffer && flight.uploads.buffer->sizeBytes() > MaxKeptUploadSize) {
        flight.uploads.buffer.reset();
    }

    if (hasTarget) {
        createSamples();
    }
    // Earlier frames can use these. They are done before this one is.
    flight.garbage.swap(unused);

    flight.commands.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    copyUploads(flight.commands, flight);
    if (hasTarget) {
        flight.vertices.write(device, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, frame.vertices.data(), frame.vertices.size() * sizeof(CanvasVertex));
        flight.garbage.push_back(beginRenderPass(flight.commands, frame));
        if (!frame.draws.empty()) {
            drawShapes(flight.commands, frame, *flight.vertices.buffer);
        }
        device.fn.vkCmdEndRenderPass(flight.commands);
    }
    flight.commands.end();

    check(device.fn.vkResetFences(device, 1, &fence), "vkResetFences");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = flight.commands.ptr();
    check(device.fn.vkQueueSubmit(device.getGraphicsQueue(), 1, &submit, fence), "vkQueueSubmit");

    nextFlight = (nextFlight + 1) % NumFlights;
}
