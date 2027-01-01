#include "vulklayer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <map>
#include <stdexcept>
#include <utility>

#include "vulkbuffer.h"
#include "vulkmemory.h"

using namespace mssm;

namespace {

// Keeps floors sharp that are seen from a low angle. More than this hardly looks better.
constexpr float MaxAnisotropy = 8;

constexpr VkDeviceSize StagingSize = 1 << 20; // at least
constexpr int FramesToKeepStaging = 60; // then it's freed, if nothing needed it

// What shaders can read textures and buffers in
constexpr VkPipelineStageFlags ShaderStages = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
constexpr VkPipelineStageFlags DepthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;

void check(VkResult result, const char* what)
{
    if (result != VK_SUCCESS) {
        debugVkCall(what, result); // throws
    }
}

VkFormat formatOf(GpuFormat format, VkFormat windowFormat)
{
    switch (format) {
    case GpuFormat::R8: return VK_FORMAT_R8_UNORM;
    case GpuFormat::RGBA8: return VK_FORMAT_R8G8B8A8_UNORM;
    case GpuFormat::RGB9E5: return VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
    case GpuFormat::RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case GpuFormat::Window: return windowFormat;
    case GpuFormat::Depth32F: return VK_FORMAT_D32_SFLOAT;
    }
    throw std::logic_error("Vulkan: unknown texture format");
}

size_t bytesPerPixelOf(GpuFormat format)
{
    return format == GpuFormat::R8 ? 1 : format == GpuFormat::RGBA16F ? 8 : 4;
}

VkFormat formatOf(GpuVertexValue::Type type)
{
    switch (type) {
    case GpuVertexValue::Type::Float2: return VK_FORMAT_R32G32_SFLOAT;
    case GpuVertexValue::Type::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
    case GpuVertexValue::Type::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case GpuVertexValue::Type::Color: return VK_FORMAT_R8G8B8A8_UNORM;
    case GpuVertexValue::Type::Uint: return VK_FORMAT_R32_UINT;
    case GpuVertexValue::Type::UShort4: return VK_FORMAT_R16G16B16A16_UINT;
    }
    throw std::logic_error("Vulkan: unknown type of a vertex's value");
}

VkBufferUsageFlags usageOf(GpuBufferKind kind)
{
    switch (kind) {
    case GpuBufferKind::Vertices: return VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    case GpuBufferKind::Indices: return VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    case GpuBufferKind::Uniforms: return VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    case GpuBufferKind::Storage: return VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    }
    throw std::logic_error("Vulkan: unknown kind of buffer");
}

VkShaderStageFlags stageOf(GpuStage stage)
{
    switch (stage) {
    case GpuStage::Vertices: return VK_SHADER_STAGE_VERTEX_BIT;
    case GpuStage::Pixels: return VK_SHADER_STAGE_FRAGMENT_BIT;
    case GpuStage::Both: return VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    throw std::logic_error("Vulkan: unknown part of a shader");
}

VkDescriptorType typeOf(GpuBindKind::Kind kind)
{
    switch (kind) {
    case GpuBindKind::Kind::Texture:
    case GpuBindKind::Kind::DepthTexture: return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case GpuBindKind::Kind::Sampler:
    case GpuBindKind::Kind::ShadowSampler: return VK_DESCRIPTOR_TYPE_SAMPLER;
    case GpuBindKind::Kind::Uniforms: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case GpuBindKind::Kind::UniformsWithOffset: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    case GpuBindKind::Kind::Storage: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    throw std::logic_error("Vulkan: unknown kind of binding");
}

VkPipelineColorBlendAttachmentState blendOf(const GpuColorTarget& target)
{
    VkPipelineColorBlendAttachmentState state{};
    state.blendEnable = target.blend != GpuBlend::None;
    state.colorBlendOp = VK_BLEND_OP_ADD;
    state.alphaBlendOp = VK_BLEND_OP_ADD;
    state.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; // most of them keep the old alpha
    state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    switch (target.blend) {
    case GpuBlend::None: break;
    case GpuBlend::Over:
        state.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        state.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    case GpuBlend::Light: // the sum of two equal products
        state.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
        break;
    case GpuBlend::Add:
        state.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        break;
    case GpuBlend::AddWhereDark:
        state.srcColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        break;
    }

    constexpr VkColorComponentFlags color = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    switch (target.written) {
    case GpuColorTarget::Written::Nothing: break;
    case GpuColorTarget::Written::Color: state.colorWriteMask = color; break;
    case GpuColorTarget::Written::All: state.colorWriteMask = color | VK_COLOR_COMPONENT_A_BIT; break;
    }
    return state;
}

VkCompareOp compareOf(GpuDepthUse::Compare compare)
{
    switch (compare) {
    case GpuDepthUse::Compare::Always: return VK_COMPARE_OP_ALWAYS;
    case GpuDepthUse::Compare::Less: return VK_COMPARE_OP_LESS;
    case GpuDepthUse::Compare::LessOrEqual: return VK_COMPARE_OP_LESS_OR_EQUAL;
    case GpuDepthUse::Compare::Greater: return VK_COMPARE_OP_GREATER;
    }
    throw std::logic_error("Vulkan: unknown way to compare depths");
}

// ------------------------------------------------------------- what the GPU uses

// What a texture is made of. Frames that use it can keep it after it was destroyed.
struct TextureData {
    VulkDevice&           device;
    const VkFormat        format;
    const uint32_t        width;
    const uint32_t        height;
    const uint32_t        numSizes;
    const int             numSamples;
    const size_t          bytesPerPixel;
    const VkImageLayout   layout; // between passes
    const VkImageView     outsideView{}; // of a window, and then the rest is empty
    VulkMemory            memory;
    VulkHandle<VkImage>   image;
    std::map<int, VulkHandle<VkImageView>> views; // made when something needs them

    // A window's
    TextureData(VulkDevice& device, VkFormat format, VkImageLayout layout, VkImageView view, uint32_t width, uint32_t height)
        : device{device}, format{format}, width{width}, height{height}, numSizes{1}, numSamples{1}, bytesPerPixel{0}, layout{layout}, outsideView{view}, image{device}
    {
    }
    TextureData(VulkDevice& device, const GpuTextureInfo& info, VkFormat format);

    bool isDepth() const { return format == VK_FORMAT_D32_SFLOAT; }
    VkImageAspectFlags aspect() const { return isDepth() ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT; }
    VkImageView view(int size); // as in GpuBindValue
};

VkImageLayout layoutOf(const GpuTextureInfo& info)
{
    const bool isDepth = info.format == GpuFormat::Depth32F;
    if (info.use == GpuTextureInfo::Use::Draw) {
        return isDepth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    return isDepth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}

TextureData::TextureData(VulkDevice& device, const GpuTextureInfo& info, VkFormat format)
    : device{device}, format{format}, width{static_cast<uint32_t>(info.width)}, height{static_cast<uint32_t>(info.height)},
      numSizes{static_cast<uint32_t>(info.numSizes)}, numSamples{info.numSamples}, bytesPerPixel{bytesPerPixelOf(info.format)}, layout{layoutOf(info)}, image{device}
{
    VkImageUsageFlags usage = 0;
    if (info.use != GpuTextureInfo::Use::Draw) {
        usage |= VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }
    if (info.use != GpuTextureInfo::Use::Read) {
        usage |= isDepth() ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent = {width, height, 1};
    imageInfo.mipLevels = numSizes;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = static_cast<VkSampleCountFlagBits>(numSamples);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    VkImage newImage{};
    check(device.fn.vkCreateImage(device, &imageInfo, nullptr, &newImage), "vkCreateImage");
    image.setHandle(newImage);

    VkMemoryRequirements needs{};
    device.fn.vkGetImageMemoryRequirements(device, image, &needs);
    memory.initMemory(device, needs.size, needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(device.fn.vkBindImageMemory(device, image, memory, 0), "vkBindImageMemory");
}

VkImageView TextureData::view(int size)
{
    if (outsideView) {
        return outsideView;
    }
    auto& view = views.try_emplace(size, device).first->second;
    if (!view) {
        const bool isAll = size == GpuBindValue::AllSizes;
        VkImageViewCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        info.image = image;
        info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        info.format = format;
        info.subresourceRange = {aspect(), isAll ? 0 : static_cast<uint32_t>(size), isAll ? numSizes : 1, 0, 1};
        VkImageView newView{};
        check(device.fn.vkCreateImageView(device, &info, nullptr, &newView), "vkCreateImageView");
        view.setHandle(newView);
    }
    return view;
}

// Bindings are descriptor sets. They are made many at a time for a layout, and used again when nothing
// uses them any more. So there is no limit to how many there are.
class SetPool
{
    static constexpr uint32_t SetsPerPool = 64;

    VulkDevice& device;
    std::vector<VulkHandle<VkDescriptorPool>> pools;
    std::vector<VkDescriptorSet> freeSets;

public:
    const std::vector<GpuBindKind> kinds;
    VulkHandle<VkDescriptorSetLayout> layout;

    SetPool(VulkDevice& device, std::span<const GpuBindKind> kinds) : device{device}, kinds(kinds.begin(), kinds.end()), layout{device}
    {
        std::vector<VkDescriptorSetLayoutBinding> bindings(kinds.size());
        for (size_t i = 0; i < kinds.size(); i++) {
            bindings[i].binding = static_cast<uint32_t>(i);
            bindings[i].descriptorType = typeOf(kinds[i].kind);
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = stageOf(kinds[i].stage);
        }
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        VkDescriptorSetLayout handle{};
        check(device.fn.vkCreateDescriptorSetLayout(device, &info, nullptr, &handle), "vkCreateDescriptorSetLayout");
        layout.setHandle(handle);
    }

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
        std::vector<VkDescriptorPoolSize> sizes;
        for (auto& kind : kinds) {
            sizes.push_back({typeOf(kind.kind), SetsPerPool});
        }
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = SetsPerPool;
        poolInfo.poolSizeCount = static_cast<uint32_t>(sizes.size());
        poolInfo.pPoolSizes = sizes.data();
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

struct BindingsData {
    const std::shared_ptr<SetPool>     pool;
    const VkDescriptorSet              set;
    std::vector<std::shared_ptr<void>> used; // so they stay as long as this

    explicit BindingsData(std::shared_ptr<SetPool> from) : pool{std::move(from)}, set{pool->take()} {}
    ~BindingsData() { pool->giveBack(set); }
    BindingsData(const BindingsData&) = delete;
    BindingsData& operator=(const BindingsData&) = delete;
};

struct PipelineData {
    VulkHandle<VkPipelineLayout> layout;
    VulkHandle<VkPipeline>       pipeline;
    explicit PipelineData(VulkDevice& device) : layout{device}, pipeline{device} {}
};

using BufferData = VulkRawBuffer;
using SamplerData = VulkHandle<VkSampler>;
using ShaderData = VulkHandle<VkShaderModule>;

// ------------------------------------------------------------- what gpu_canvas gets

// A GpuObject. When it's destroyed, frames that the GPU hasn't finished can still use what it had.
template <typename TBase, typename TData>
class Object : public TBase
{
    std::vector<std::shared_ptr<void>>& unused;

public:
    const std::shared_ptr<TData> data;
    Object(std::vector<std::shared_ptr<void>>& unused, std::shared_ptr<TData> data) : unused{unused}, data{std::move(data)} {}
    ~Object() override { unused.push_back(data); }
};
using Texture = Object<GpuTexture, TextureData>;
using Sampler = Object<GpuSampler, SamplerData>;
using Buffer = Object<GpuBuffer, BufferData>;
using Shader = Object<GpuShader, ShaderData>;
using BindLayout = Object<GpuBindLayout, SetPool>;
using Bindings = Object<GpuBindings, BindingsData>;
using Pipeline = Object<GpuPipeline, PipelineData>;

TextureData& dataOf(const GpuTexture& texture)
{
    return *static_cast<const Texture&>(texture).data;
}

// Most draws have the same settings as the one before, and those don't have to go to the GPU again
class Pass : public GpuPass
{
    static constexpr uint32_t MaxGroups = 4; // WebGPU doesn't allow more either

    VulkDevice&                            device;
    const VkCommandBuffer                  commands;
    VkPipeline                             current{};
    VkPipelineLayout                       layout{};
    std::array<VkDescriptorSet, MaxGroups> sets{};
    std::array<size_t, MaxGroups>          offsets{};
    CanvasRect                             clip{-1, -1, -1, -1};

public:
    Pass(VulkDevice& device, VkCommandBuffer commands) : device{device}, commands{commands} {}
    ~Pass() override { device.fn.vkCmdEndRenderPass(commands); }

    void setPipeline(const GpuPipeline& pipeline) override
    {
        auto& data = *static_cast<const Pipeline&>(pipeline).data;
        if (current == data.pipeline) {
            return;
        }
        current = data.pipeline;
        layout = data.layout;
        sets = {};
        device.fn.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, current);
    }

    void setBindings(uint32_t group, const GpuBindings& bindings, std::optional<size_t> offset = std::nullopt) override
    {
        const VkDescriptorSet set = static_cast<const Bindings&>(bindings).data->set;
        if (sets.at(group) == set && offsets[group] == offset.value_or(0)) {
            return;
        }
        sets[group] = set;
        offsets[group] = offset.value_or(0);
        const auto dynamicOffset = static_cast<uint32_t>(offsets[group]);
        device.fn.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, group, 1, &set, offset ? 1 : 0, &dynamicOffset);
    }

    void setVertices(uint32_t slot, const GpuBuffer& buffer) override
    {
        const VkBuffer handle = *static_cast<const Buffer&>(buffer).data;
        const VkDeviceSize start = 0;
        device.fn.vkCmdBindVertexBuffers(commands, slot, 1, &handle, &start);
    }

    void setIndices(const GpuBuffer& buffer) override
    {
        device.fn.vkCmdBindIndexBuffer(commands, *static_cast<const Buffer&>(buffer).data, 0, VK_INDEX_TYPE_UINT32);
    }

    void setClip(const CanvasRect& pixels) override
    {
        if (clip == pixels) {
            return;
        }
        clip = pixels;
        const VkRect2D rect{{pixels.x, pixels.y}, {static_cast<uint32_t>(pixels.width), static_cast<uint32_t>(pixels.height)}};
        device.fn.vkCmdSetScissor(commands, 0, 1, &rect);
    }

    void setViewport(const CanvasRect& pixels) override
    {
        const VkViewport viewport{static_cast<float>(pixels.x), static_cast<float>(pixels.y), static_cast<float>(pixels.width), static_cast<float>(pixels.height), 0, 1};
        device.fn.vkCmdSetViewport(commands, 0, 1, &viewport);
    }

    void draw(const GpuRange& vertices, const GpuRange& instances = {0, 1}) override
    {
        device.fn.vkCmdDraw(commands, vertices.count, instances.count, vertices.first, instances.first);
    }

    void drawIndexed(uint32_t indexCount, const GpuRange& instances) override
    {
        device.fn.vkCmdDrawIndexed(commands, indexCount, instances.count, 0, 0, instances.first);
    }
};

template <typename THandle, typename TInfo, typename TCreate>
THandle create(VulkDevice& device, TCreate create, const TInfo& info, const char* what)
{
    THandle handle{};
    check(create(device, &info, nullptr, &handle), what);
    return handle;
}

} // namespace

// ------------------------------------------------------------- each frame's own

struct VulkLayer::StagingBuffer {
    VulkRawBuffer buffer; // the CPU can write it
    std::byte*    bytes;
    size_t        numUsed{0};
    int           framesUnused{0};

    StagingBuffer(VulkDevice& device, size_t numBytes) : buffer{device, numBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT}, bytes{buffer.mapRaw<std::byte>()} {}
};

// Bytes in a staging buffer that have to go to a texture or a buffer
struct VulkLayer::Write {
    std::shared_ptr<TextureData> texture{};
    uint32_t                     size{0}; // which of the texture's
    CanvasRect                   rect{0, 0, 1, 1};
    std::shared_ptr<BufferData>  buffer{}; // instead of a texture
    size_t                       numBytes{0};
    VkBuffer                     from{};
    size_t                       firstByte{0};
};

// The program and the GPU work on different ones
struct VulkLayer::Flight {
    VulkCommandBuffer       copying; // before drawing
    VulkCommandBuffer       drawing;
    VulkHandle<VkFence>     isDone;
    VulkHandle<VkSemaphore> targetIsFree;
    VulkHandle<VkQueryPool> times;
    bool                    hasTimes{false};
    std::vector<std::shared_ptr<void>>          unused;
    std::vector<std::unique_ptr<StagingBuffer>> staging;

    Flight(VulkDevice& device, VulkCommandPool& pool) : copying{pool}, drawing{pool}, isDone{device}, targetIsFree{device}, times{device}
    {
        VkFenceCreateInfo fence{};
        fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        isDone.setHandle(create<VkFence>(device, device.fn.vkCreateFence, fence, "vkCreateFence"));
        VkSemaphoreCreateInfo semaphore{};
        semaphore.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        targetIsFree.setHandle(create<VkSemaphore>(device, device.fn.vkCreateSemaphore, semaphore, "vkCreateSemaphore"));
    }
};

// What a render pass has to know in advance. Pipelines only need the formats and the number of samples.
struct VulkLayer::PassKind {
    struct Picture {
        VkFormat      format;
        VkImageLayout layout{VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}; // before and after
        bool          keepsOld{false};
        bool          isNeededLater{false};
        bool          isMixed{false}; // to a window or another texture like one
        VkImageLayout mixedLayout{VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        bool operator==(const Picture&) const = default;
    };
    std::vector<Picture>   colors;
    std::optional<Picture> depth;
    int                    numSamples{1};
    bool operator==(const PassKind&) const = default;
};

struct VulkLayer::RenderPass {
    PassKind                 kind;
    VulkHandle<VkRenderPass> handle;
    RenderPass(VulkDevice& device, PassKind kind, VkRenderPass handle) : kind{std::move(kind)}, handle{device, handle} {}
};

// ------------------------------------------------------------- VulkLayer

VulkLayer::VulkLayer(VulkDevice& device, VkFormat windowFormat, VkImageLayout targetLayout)
    : device{device}, windowFormat{windowFormat}, targetLayout{targetLayout}, commandPool{device}
{
    VkPhysicalDeviceMaintenance3Properties sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_3_PROPERTIES;
    VkPhysicalDeviceProperties2 properties{};
    properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    properties.pNext = &sizes;
    vkGetPhysicalDeviceProperties2(device, &properties);
    maxBufferSize = static_cast<size_t>(sizes.maxMemoryAllocationSize);
    maxTextureSize = static_cast<int>(properties.properties.limits.maxImageDimension2D);

    for (auto& flight : flights) {
        flight = std::make_unique<Flight>(device, commandPool);
    }
}

VulkLayer::~VulkLayer()
{
    device.waitForIdle();
}

std::unique_ptr<GpuTexture> VulkLayer::createTexture(const GpuTextureInfo& info)
{
    if (info.width > maxTextureSize || info.height > maxTextureSize) {
        throw std::runtime_error("Vulkan: an image can be at most " + std::to_string(maxTextureSize) + " pixels wide and high");
    }
    auto data = std::make_shared<TextureData>(device, info, formatOf(info.format, windowFormat));
    if (info.use != GpuTextureInfo::Use::Draw) { // the first pass fills those
        newTextures.push_back(data);
    }
    return std::make_unique<Texture>(unused, std::move(data));
}

std::unique_ptr<GpuTexture> VulkLayer::createTarget(VkImageView view, uint32_t width, uint32_t height)
{
    return std::make_unique<Texture>(unused, std::make_shared<TextureData>(device, windowFormat, targetLayout, view, width, height));
}

// Returns where to put the bytes
std::byte* VulkLayer::addWrite(Write write, size_t numBytes)
{
    // Vulkan needs each copy to start at a whole pixel, which has up to 8 bytes
    auto start = [](const StagingBuffer& staging) { return (staging.numUsed + 15) / 16 * 16; };

    if (filled.empty() || start(*filled.back()) + numBytes > filled.back()->buffer.sizeBytes()) {
        auto found = std::ranges::find_if(free, [&](auto& staging) { return staging->buffer.sizeBytes() >= numBytes; });
        if (found != free.end()) {
            filled.push_back(std::move(*found));
            free.erase(found);
        }
        else {
            filled.push_back(std::make_unique<StagingBuffer>(device, std::max<size_t>(numBytes, StagingSize)));
        }
    }
    auto& staging = *filled.back();
    write.numBytes = numBytes;
    write.from = staging.buffer;
    write.firstByte = start(staging);
    staging.numUsed = write.firstByte + numBytes;
    writes.push_back(std::move(write));
    return staging.bytes + writes.back().firstByte;
}

void VulkLayer::writeTexture(GpuTexture& texture, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    if (rect.width <= 0 || rect.height <= 0) {
        return;
    }
    auto& data = static_cast<Texture&>(texture).data;
    const size_t rowSize = static_cast<size_t>(rect.width) * data->bytesPerPixel;
    auto* from = static_cast<const std::byte*>(pixels);
    auto* to = addWrite({.texture = data, .size = static_cast<uint32_t>(size), .rect = rect}, rowSize * rect.height);
    for (int y = 0; y < rect.height; y++) {
        std::memcpy(to + y * rowSize, from + static_cast<ptrdiff_t>(y) * bytesPerRow, rowSize);
    }
}

std::unique_ptr<GpuSampler> VulkLayer::createSampler(GpuSamplerKind kind)
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device, &properties);

    const VkSamplerAddressMode outside = kind == GpuSamplerKind::Repeating ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = kind == GpuSamplerKind::Sharp ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = outside;
    info.addressModeV = outside;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (kind == GpuSamplerKind::Repeating) {
        info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        info.maxLod = VK_LOD_CLAMP_NONE; // the others only use the texture's own size
        info.anisotropyEnable = VK_TRUE;
        info.maxAnisotropy = std::min(MaxAnisotropy, properties.limits.maxSamplerAnisotropy);
    }
    else if (kind == GpuSamplerKind::Shadows) {
        // Almost every GPU can mix 4 lookups. Without that, the edges are a little rougher.
        VkFormatProperties depths{};
        vkGetPhysicalDeviceFormatProperties(device, VK_FORMAT_D32_SFLOAT, &depths);
        if (!(depths.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) {
            info.magFilter = VK_FILTER_NEAREST;
        }
        info.compareEnable = VK_TRUE;
        info.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    }
    info.minFilter = info.magFilter;
    return std::make_unique<Sampler>(unused, std::make_shared<SamplerData>(device, create<VkSampler>(device, device.fn.vkCreateSampler, info, "vkCreateSampler")));
}

std::unique_ptr<GpuBuffer> VulkLayer::createBuffer(GpuBufferKind kind, size_t numBytes)
{
    if (numBytes > maxBufferSize) {
        throw std::runtime_error("Vulkan: a mesh is too large for this GPU"); // only a mesh can have so much
    }
    return std::make_unique<Buffer>(unused, std::make_shared<BufferData>(device, numBytes, usageOf(kind) | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT));
}

void VulkLayer::writeBuffer(GpuBuffer& buffer, const void* data, size_t numBytes)
{
    if (numBytes > 0) {
        std::memcpy(addWrite({.buffer = static_cast<Buffer&>(buffer).data}, numBytes), data, numBytes);
    }
}

std::unique_ptr<GpuShader> VulkLayer::createShader(const GpuShaderCode& code)
{
    if (code.spirv.empty()) {
        throw std::logic_error("Vulkan: this shader has no translation");
    }
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = code.spirv.size_bytes();
    info.pCode = code.spirv.data();
    return std::make_unique<Shader>(unused, std::make_shared<ShaderData>(device, create<VkShaderModule>(device, device.fn.vkCreateShaderModule, info, "vkCreateShaderModule")));
}

std::unique_ptr<GpuBindLayout> VulkLayer::createBindLayout(std::span<const GpuBindKind> kinds)
{
    return std::make_unique<BindLayout>(unused, std::make_shared<SetPool>(device, kinds));
}

std::unique_ptr<GpuBindings> VulkLayer::createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values)
{
    auto data = std::make_shared<BindingsData>(static_cast<const BindLayout&>(layout).data);
    auto& kinds = data->pool->kinds;

    std::vector<VkDescriptorImageInfo> images(values.size());
    std::vector<VkDescriptorBufferInfo> buffers(values.size());
    std::vector<VkWriteDescriptorSet> sets(values.size());
    for (size_t i = 0; i < values.size(); i++) {
        auto& value = values[i];
        if (value.texture) {
            auto& texture = static_cast<const Texture&>(*value.texture).data;
            images[i].imageView = texture->view(value.size);
            images[i].imageLayout = texture->layout;
            data->used.push_back(texture);
        }
        else if (value.sampler) {
            auto& sampler = static_cast<const Sampler&>(*value.sampler).data;
            images[i].sampler = *sampler;
            data->used.push_back(sampler);
        }
        else {
            auto& buffer = static_cast<const Buffer&>(*value.buffer).data;
            buffers[i].buffer = *buffer;
            buffers[i].range = kinds[i].kind == GpuBindKind::Kind::UniformsWithOffset ? kinds[i].minBytes : VK_WHOLE_SIZE;
            data->used.push_back(buffer);
        }
        sets[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        sets[i].dstSet = data->set;
        sets[i].dstBinding = static_cast<uint32_t>(i);
        sets[i].descriptorCount = 1;
        sets[i].descriptorType = typeOf(kinds[i].kind);
        sets[i].pImageInfo = &images[i];
        sets[i].pBufferInfo = &buffers[i];
    }
    device.fn.vkUpdateDescriptorSets(device, static_cast<uint32_t>(sets.size()), sets.data(), 0, nullptr);
    return std::make_unique<Bindings>(unused, std::move(data));
}

std::unique_ptr<GpuPipeline> VulkLayer::createPipeline(const GpuPipelineInfo& info)
{
    auto data = std::make_shared<PipelineData>(device);

    std::vector<VkDescriptorSetLayout> layouts;
    for (const GpuBindLayout* layout : info.layouts) {
        layouts.push_back(static_cast<const BindLayout&>(*layout).data->layout);
    }
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = static_cast<uint32_t>(layouts.size());
    layoutInfo.pSetLayouts = layouts.data();
    data->layout.setHandle(create<VkPipelineLayout>(device, device.fn.vkCreatePipelineLayout, layoutInfo, "vkCreatePipelineLayout"));

    const VkShaderModule shader = *static_cast<const Shader&>(*info.shader).data;
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (auto& stage : stages) {
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.module = shader;
    }
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].pName = info.vertexFunction;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].pName = info.fragmentFunction;

    std::vector<VkVertexInputBindingDescription> buffers;
    std::vector<VkVertexInputAttributeDescription> attributes;
    for (auto& vertices : info.vertexBuffers) {
        const auto slot = static_cast<uint32_t>(buffers.size());
        buffers.push_back({slot, static_cast<uint32_t>(vertices.vertexSize), vertices.isPerInstance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX});
        uint32_t location = vertices.firstLocation;
        for (auto& value : vertices.values) {
            attributes.push_back({location++, slot, formatOf(value.type), static_cast<uint32_t>(value.offset)});
        }
    }
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = static_cast<uint32_t>(buffers.size());
    vertexInput.pVertexBindingDescriptions = buffers.data();
    vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
    vertexInput.pVertexAttributeDescriptions = attributes.data();

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = info.isLines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = static_cast<uint32_t>(std::size(dynamicStates));
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    // Vulkan's pictures start at the top and WebGPU's at the bottom. The translation of the shaders takes
    // care of that, so the front is the same for both.
    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = info.hidesBack ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth = 1;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = static_cast<VkSampleCountFlagBits>(info.numSamples);
    multisample.alphaToCoverageEnable = info.alphaIsCoverage;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    if (info.depth) {
        depth.depthTestEnable = VK_TRUE; // without it, no depths are written either
        depth.depthWriteEnable = info.depth->isWritten;
        depth.depthCompareOp = compareOf(info.depth->draws);
    }

    PassKind kind{.numSamples = info.numSamples};
    std::vector<VkPipelineColorBlendAttachmentState> blends;
    for (auto& color : info.colors) {
        blends.push_back(blendOf(color));
        kind.colors.push_back({.format = formatOf(color.format, windowFormat)});
    }
    if (info.depth) {
        kind.depth = PassKind::Picture{.format = VK_FORMAT_D32_SFLOAT, .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    }
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = static_cast<uint32_t>(blends.size());
    blend.pAttachments = blends.data();

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = info.fragmentFunction ? 2 : 1;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &assembly;
    pipelineInfo.pViewportState = &viewport;
    pipelineInfo.pRasterizationState = &rasterization;
    pipelineInfo.pMultisampleState = &multisample;
    pipelineInfo.pDepthStencilState = &depth;
    pipelineInfo.pColorBlendState = &blend;
    pipelineInfo.pDynamicState = &dynamic;
    pipelineInfo.layout = data->layout;
    pipelineInfo.renderPass = renderPassFor(kind);
    VkPipeline pipeline{};
    check(device.fn.vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline), "vkCreateGraphicsPipelines");
    data->pipeline.setHandle(pipeline);
    return std::make_unique<Pipeline>(unused, std::move(data));
}

std::optional<std::string> VulkLayer::findMistake(const std::function<void()>& /*make*/)
{
    throw std::logic_error("Vulkan: a program can't have its own shaders");
}

// ------------------------------------------------------------- passes

VkRenderPass VulkLayer::renderPassFor(const PassKind& kind)
{
    for (auto& existing : renderPasses) {
        if (existing->kind == kind) {
            return existing->handle;
        }
    }

    std::vector<VkAttachmentDescription> attachments;
    auto add = [&](const PassKind::Picture& picture) {
        VkAttachmentDescription attachment{};
        attachment.format = picture.format;
        attachment.samples = static_cast<VkSampleCountFlagBits>(kind.numSamples);
        attachment.loadOp = picture.keepsOld ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = picture.isNeededLater ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = picture.keepsOld ? picture.layout : VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout = picture.layout;
        attachments.push_back(attachment);
        return static_cast<uint32_t>(attachments.size() - 1);
    };

    // These go in the same order as in beginPass: the colors, the mixed ones, and the depths
    std::vector<VkAttachmentReference> colors;
    std::vector<VkAttachmentReference> mixed;
    for (auto& color : kind.colors) {
        colors.push_back({add(color), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
    }
    for (auto& color : kind.colors) {
        mixed.push_back({VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED});
        if (color.isMixed) {
            mixed.back() = {add({.format = color.format, .layout = color.mixedLayout, .isNeededLater = true}), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            attachments.back().samples = VK_SAMPLE_COUNT_1_BIT;
            attachments.back().loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        }
    }
    VkAttachmentReference depth{};
    if (kind.depth) {
        depth = {add(*kind.depth), VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    }

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = static_cast<uint32_t>(colors.size());
    subpass.pColorAttachments = colors.data();
    subpass.pResolveAttachments = mixed.data();
    subpass.pDepthStencilAttachment = kind.depth ? &depth : nullptr;

    // Wait until earlier passes have drawn and read the same pictures, and let later ones wait for this.
    // All passes have the same rules, because a pipeline only works with passes that have those of its own.
    constexpr VkAccessFlags written = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    constexpr VkAccessFlags drawn = written | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    constexpr VkPipelineStageFlags drawing = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | DepthStages;
    const VkSubpassDependency dependencies[] = {
        {VK_SUBPASS_EXTERNAL, 0, drawing | ShaderStages, drawing, written, drawn, 0},
        {0, VK_SUBPASS_EXTERNAL, drawing, drawing | ShaderStages, written, drawn | VK_ACCESS_SHADER_READ_BIT, 0},
    };

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = static_cast<uint32_t>(attachments.size());
    info.pAttachments = attachments.data();
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = static_cast<uint32_t>(std::size(dependencies));
    info.pDependencies = dependencies;
    const auto handle = create<VkRenderPass>(device, device.fn.vkCreateRenderPass, info, "vkCreateRenderPass");
    renderPasses.push_back(std::make_unique<RenderPass>(device, kind, handle));
    return handle;
}

std::unique_ptr<GpuPass> VulkLayer::beginPass(const GpuPassInfo& info)
{
    // In the same order as in renderPassFor. Only what starts with a color or depth reads its value.
    PassKind kind;
    std::vector<VkImageView> views;
    std::vector<VkClearValue> values;
    uint32_t width = 0;
    uint32_t height = 0;
    for (auto& color : info.colors) {
        auto& texture = dataOf(*color.texture);
        PassKind::Picture picture{.format = texture.format, .layout = texture.layout, .keepsOld = color.keepsOld, .isNeededLater = color.isNeededLater};
        if (color.mixed) {
            picture.isMixed = true;
            picture.mixedLayout = dataOf(*color.mixed).layout;
        }
        kind.colors.push_back(picture);
        kind.numSamples = texture.numSamples;
        width = std::max(texture.width >> color.size, 1u);
        height = std::max(texture.height >> color.size, 1u);

        auto& start = color.startsWith;
        VkClearValue value{};
        value.color = {{static_cast<float>(start.rD()), static_cast<float>(start.gD()), static_cast<float>(start.bD()), static_cast<float>(start.aD())}};
        views.push_back(texture.view(color.size));
        values.push_back(value);
    }
    for (auto& color : info.colors) {
        if (color.mixed) {
            views.push_back(dataOf(*color.mixed).view(0));
            values.push_back({});
        }
    }
    if (info.depth) {
        auto& texture = dataOf(*info.depth->texture);
        kind.depth = PassKind::Picture{.format = texture.format, .layout = texture.layout, .keepsOld = info.depth->keepsOld, .isNeededLater = info.depth->isNeededLater};
        kind.numSamples = texture.numSamples;
        width = texture.width;
        height = texture.height;
        VkClearValue value{};
        value.depthStencil = {info.depth->startsWith, 0};
        views.push_back(texture.view(0));
        values.push_back(value);
    }

    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = renderPassFor(kind);
    framebufferInfo.attachmentCount = static_cast<uint32_t>(views.size());
    framebufferInfo.pAttachments = views.data();
    framebufferInfo.width = width;
    framebufferInfo.height = height;
    framebufferInfo.layers = 1;
    const auto framebuffer = create<VkFramebuffer>(device, device.fn.vkCreateFramebuffer, framebufferInfo, "vkCreateFramebuffer");
    unused.push_back(std::make_shared<VulkHandle<VkFramebuffer>>(device, framebuffer)); // after this frame

    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = framebufferInfo.renderPass;
    begin.framebuffer = framebuffer;
    begin.renderArea.extent = {width, height};
    begin.clearValueCount = static_cast<uint32_t>(values.size());
    begin.pClearValues = values.data();
    const VkCommandBuffer commands = flights[nextFlight]->drawing;
    device.fn.vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);

    auto pass = std::make_unique<Pass>(device, commands);
    const CanvasRect everything{0, 0, static_cast<int>(width), static_cast<int>(height)};
    pass->setViewport(everything);
    pass->setClip(everything);
    return pass;
}

// ------------------------------------------------------------- frames

namespace {

VkImageMemoryBarrier barrierFor(TextureData& texture, uint32_t firstSize, uint32_t numSizes, VkImageLayout from, VkImageLayout to, VkAccessFlags written, VkAccessFlags used)
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = written;
    barrier.dstAccessMask = used;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = texture.image;
    barrier.subresourceRange = {texture.aspect(), firstSize, numSizes, 0, 1};
    return barrier;
}

bool overlap(const CanvasRect& a, const CanvasRect& b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

} // namespace

// Copies what was written since the last frame to where it belongs
void VulkLayer::copyWrites(VkCommandBuffer commands)
{
    constexpr VkPipelineStageFlags reading = VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | ShaderStages;
    constexpr VkAccessFlags read = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    constexpr VkPipelineStageFlags copying = VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr VkAccessFlags copied = VK_ACCESS_TRANSFER_WRITE_BIT;
    constexpr VkImageLayout copyLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

    std::vector<VkImageMemoryBarrier> before;
    std::vector<VkImageMemoryBarrier> after;
    auto startCopying = [&] {
        // Earlier frames must be done with everything that changes, and so must earlier copies
        VkMemoryBarrier buffers{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, copied, copied};
        device.fn.vkCmdPipelineBarrier(commands, reading | copying, copying, 0, 1, &buffers, 0, nullptr, static_cast<uint32_t>(before.size()), before.data());
    };
    auto finishCopying = [&] {
        VkMemoryBarrier buffers{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, copied, read};
        device.fn.vkCmdPipelineBarrier(commands, copying, reading, 0, 1, &buffers, 0, nullptr, static_cast<uint32_t>(after.size()), after.data());
        before.clear();
        after.clear();
    };

    // New textures are 0 everywhere, as in WebGPU
    if (!newTextures.empty()) {
        for (auto& each : newTextures) {
            auto& texture = *std::static_pointer_cast<TextureData>(each);
            before.push_back(barrierFor(texture, 0, texture.numSizes, VK_IMAGE_LAYOUT_UNDEFINED, copyLayout, 0, copied));
            after.push_back(barrierFor(texture, 0, texture.numSizes, copyLayout, texture.layout, copied, VK_ACCESS_SHADER_READ_BIT));
        }
        startCopying();
        for (auto& each : newTextures) {
            auto& texture = *std::static_pointer_cast<TextureData>(each);
            const VkImageSubresourceRange all{texture.aspect(), 0, texture.numSizes, 0, 1};
            if (texture.isDepth()) {
                const VkClearDepthStencilValue zero{};
                device.fn.vkCmdClearDepthStencilImage(commands, texture.image, copyLayout, &zero, 1, &all);
            }
            else {
                const VkClearColorValue zero{};
                device.fn.vkCmdClearColorImage(commands, texture.image, copyLayout, &zero, 1, &all);
            }
        }
        finishCopying();
    }

    // Copies can happen in any order, except if two of them go to the same pixels. So this copies as many
    // as it can at a time.
    using Place = std::pair<const void*, uint32_t>; // a texture's size, or a buffer
    for (size_t first = 0; first < writes.size();) {
        std::map<Place, std::vector<CanvasRect>> places;
        size_t end = first;
        for (; end < writes.size(); end++) {
            auto& write = writes[end];
            auto& rects = places[write.texture ? Place{write.texture.get(), write.size} : Place{write.buffer.get(), 0}];
            if (std::ranges::any_of(rects, [&](auto& rect) { return overlap(rect, write.rect); })) {
                break;
            }
            if (write.texture && rects.empty()) {
                auto& texture = *write.texture;
                before.push_back(barrierFor(texture, write.size, 1, texture.layout, copyLayout, 0, copied));
                after.push_back(barrierFor(texture, write.size, 1, copyLayout, texture.layout, copied, VK_ACCESS_SHADER_READ_BIT));
            }
            rects.push_back(write.rect);
        }
        startCopying();
        for (; first < end; first++) {
            auto& write = writes[first];
            if (write.texture) {
                VkBufferImageCopy copy{};
                copy.bufferOffset = write.firstByte;
                copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, write.size, 0, 1};
                copy.imageOffset = {write.rect.x, write.rect.y, 0};
                copy.imageExtent = {static_cast<uint32_t>(write.rect.width), static_cast<uint32_t>(write.rect.height), 1};
                device.fn.vkCmdCopyBufferToImage(commands, write.from, write.texture->image, copyLayout, 1, &copy);
            }
            else {
                const VkBufferCopy copy{write.firstByte, 0, write.numBytes};
                device.fn.vkCmdCopyBuffer(commands, write.from, *write.buffer, 1, &copy);
            }
        }
        finishCopying();
    }

    // They can be destroyed before the GPU is done
    for (auto& write : writes) {
        unused.push_back(write.texture ? std::shared_ptr<void>{std::move(write.texture)} : std::move(write.buffer));
    }
    std::ranges::move(newTextures, std::back_inserter(unused));
    writes.clear();
    newTextures.clear();
}

VkSemaphore VulkLayer::waitForNextFrame()
{
    auto& flight = *flights[nextFlight];
    const VkFence isDone = flight.isDone;
    if (!device.isLost()) { // otherwise this could wait for a frame that the GPU never got
        device.checkLost("vkWaitForFences", device.fn.vkWaitForFences(device, 1, &isDone, VK_TRUE, UINT64_MAX));
    }
    return flight.targetIsFree;
}

void VulkLayer::startFrame()
{
    waitForNextFrame();
    auto& flight = *flights[nextFlight];
    readDrawingTime(flight);
    flight.unused.clear();

    std::erase_if(free, [](auto& staging) { return ++staging->framesUnused > FramesToKeepStaging; });
    for (auto& staging : flight.staging) {
        staging->numUsed = 0;
        staging->framesUnused = 0;
        free.push_back(std::move(staging));
    }
    flight.staging.clear();

    flight.drawing.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
}

void VulkLayer::finishFrame(VkSemaphore isDrawn)
{
    auto& flight = *flights[nextFlight];
    const bool isMeasured = nsPerTick > 0;
    flight.copying.begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    if (isMeasured) {
        device.fn.vkCmdResetQueryPool(flight.copying, flight.times, 0, 2);
        device.fn.vkCmdWriteTimestamp(flight.copying, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, flight.times, 0);
        device.fn.vkCmdWriteTimestamp(flight.drawing, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, flight.times, 1);
        flight.hasTimes = true;
    }
    copyWrites(flight.copying);
    flight.copying.end();
    flight.drawing.end();

    // Earlier frames can use these too, but they are done before this one is
    flight.unused.swap(unused);
    flight.staging.swap(filled);

    const VkFence isDone = flight.isDone;
    check(device.fn.vkResetFences(device, 1, &isDone), "vkResetFences");
    const VkCommandBuffer commands[] = {flight.copying, flight.drawing};
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = static_cast<uint32_t>(std::size(commands));
    submit.pCommandBuffers = commands;
    const VkSemaphore isFree = flight.targetIsFree;
    // Only drawing has to wait, but then the measured time would have some of the waiting in it
    const VkPipelineStageFlags waitingStage = isMeasured ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    if (isDrawn) {
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &isFree;
        submit.pWaitDstStageMask = &waitingStage;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &isDrawn;
    }
    device.checkLost("vkQueueSubmit", device.fn.vkQueueSubmit(device.getGraphicsQueue(), 1, &submit, isDone));

    nextFlight = (nextFlight + 1) % NumFlights;
}

void VulkLayer::measureDrawing()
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
        flight->times.setHandle(create<VkQueryPool>(device, device.fn.vkCreateQueryPool, info, "vkCreateQueryPool"));
    }
    nsPerTick = properties.limits.timestampPeriod;
}

// Only after the flight is done
void VulkLayer::readDrawingTime(Flight& flight)
{
    if (!flight.hasTimes) {
        return;
    }
    flight.hasTimes = false;
    uint64_t ticks[2]{};
    const VkResult result = device.fn.vkGetQueryPoolResults(device, flight.times, 0, 2, sizeof(ticks), ticks, sizeof(ticks[0]), VK_QUERY_RESULT_64_BIT);
    if (device.checkLost("vkGetQueryPoolResults", result) && ticks[1] > ticks[0]) { // the clock can start over
        drawingMs = static_cast<double>(ticks[1] - ticks[0]) * nsPerTick / 1e6;
    }
}
