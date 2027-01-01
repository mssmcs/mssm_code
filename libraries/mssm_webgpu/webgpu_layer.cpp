#include "webgpu_layer.h"

#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace mssm {

namespace {

// A GpuObject that is one WebGPU object
template <typename TBase, typename THandle>
class Object : public TBase {
public:
    const THandle handle;
    explicit Object(THandle handle) : handle{std::move(handle)} {}
};

// Something to draw to or to read
class Viewable : public GpuTexture {
public:
    virtual WGPUTextureView view(int size) const = 0; // size: as in GpuBindValue
};

class Texture : public Object<Viewable, WebGpuTexture> {
private:
    mutable std::map<int, WebGpuTextureView> views; // made when something needs them

public:
    const int bytesPerPixel;
    Texture(WebGpuTexture handle, int bytesPerPixel) : Object{std::move(handle)}, bytesPerPixel{bytesPerPixel} {}

    WGPUTextureView view(int size) const override
    {
        auto& view = views[size];
        if (!view) {
            WGPUTextureViewDescriptor descriptor{};
            descriptor.dimension = WGPUTextureViewDimension_2D;
            descriptor.baseMipLevel = size == GpuBindValue::AllSizes ? 0 : static_cast<uint32_t>(size);
            descriptor.mipLevelCount = size == GpuBindValue::AllSizes ? WGPU_MIP_LEVEL_COUNT_UNDEFINED : 1;
            descriptor.arrayLayerCount = 1;
            descriptor.aspect = WGPUTextureAspect_All;
            view.reset(wgpuTextureCreateView(handle.get(), &descriptor));
        }
        return view.get();
    }
};

// A view from outside, which this doesn't release
class Target : public Viewable {
private:
    const WGPUTextureView outsideView;

public:
    explicit Target(WGPUTextureView view) : outsideView{view} {}
    WGPUTextureView view(int) const override { return outsideView; }
};

class BindLayout : public Object<GpuBindLayout, WebGpuBindLayout> {
public:
    const std::vector<GpuBindKind> kinds;
    BindLayout(WebGpuBindLayout handle, std::span<const GpuBindKind> kinds) : Object{std::move(handle)}, kinds(kinds.begin(), kinds.end()) {}
};
using Sampler = Object<GpuSampler, WebGpuSampler>;
using Buffer = Object<GpuBuffer, WebGpuBuffer>;
using Shader = Object<GpuShader, WebGpuShader>;
using Bindings = Object<GpuBindings, WebGpuBindGroup>;
using Pipeline = Object<GpuPipeline, WebGpuPipeline>;

// Keeps floors sharp that are seen from a low angle. More than this hardly looks better.
constexpr uint16_t MaxAnisotropy = 8;

WGPUStringView view(const char* text)
{
    return {text, WGPU_STRLEN};
}

WGPUTextureFormat formatOf(GpuFormat format, WGPUTextureFormat windowFormat)
{
    switch (format) {
    case GpuFormat::R8: return WGPUTextureFormat_R8Unorm;
    case GpuFormat::RGBA8: return WGPUTextureFormat_RGBA8Unorm;
    case GpuFormat::RGB9E5: return WGPUTextureFormat_RGB9E5Ufloat;
    case GpuFormat::RGBA16F: return WGPUTextureFormat_RGBA16Float;
    case GpuFormat::Window: return windowFormat;
    case GpuFormat::Depth32F: return WGPUTextureFormat_Depth32Float;
    }
    throw std::logic_error("WebGPU: unknown texture format");
}

int bytesPerPixelOf(GpuFormat format)
{
    return format == GpuFormat::R8 ? 1 : format == GpuFormat::RGBA16F ? 8 : 4;
}

WGPUVertexFormat formatOf(GpuVertexValue::Type type)
{
    switch (type) {
    case GpuVertexValue::Type::Float2: return WGPUVertexFormat_Float32x2;
    case GpuVertexValue::Type::Float3: return WGPUVertexFormat_Float32x3;
    case GpuVertexValue::Type::Float4: return WGPUVertexFormat_Float32x4;
    case GpuVertexValue::Type::Color: return WGPUVertexFormat_Unorm8x4;
    case GpuVertexValue::Type::Uint: return WGPUVertexFormat_Uint32;
    case GpuVertexValue::Type::UShort4: return WGPUVertexFormat_Uint16x4;
    }
    throw std::logic_error("WebGPU: unknown type of a vertex's value");
}

WGPUBufferUsage usageOf(GpuBufferKind kind)
{
    switch (kind) {
    case GpuBufferKind::Vertices: return WGPUBufferUsage_Vertex;
    case GpuBufferKind::Indices: return WGPUBufferUsage_Index;
    case GpuBufferKind::Uniforms: return WGPUBufferUsage_Uniform;
    case GpuBufferKind::Storage: return WGPUBufferUsage_Storage;
    }
    throw std::logic_error("WebGPU: unknown kind of buffer");
}

WGPUTextureUsage usageOf(const GpuTextureInfo& info)
{
    if (info.use == GpuTextureInfo::Use::Draw) {
        return WGPUTextureUsage_RenderAttachment;
    }
    WGPUTextureUsage usage = WGPUTextureUsage_TextureBinding;
    if (info.format != GpuFormat::Depth32F) { // the program can't write depths
        usage |= WGPUTextureUsage_CopyDst;
    }
    if (info.use == GpuTextureInfo::Use::ReadAndDraw) {
        usage |= WGPUTextureUsage_RenderAttachment;
    }
    return usage;
}

WGPUShaderStage stageOf(GpuStage stage)
{
    switch (stage) {
    case GpuStage::Vertices: return WGPUShaderStage_Vertex;
    case GpuStage::Pixels: return WGPUShaderStage_Fragment;
    case GpuStage::Both: return WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    }
    throw std::logic_error("WebGPU: unknown part of a shader");
}

// None for GpuBlend::None
std::optional<WGPUBlendState> blendOf(GpuBlend blend)
{
    const auto add = WGPUBlendOperation_Add;
    const WGPUBlendComponent keepsOld{add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};
    switch (blend) {
    case GpuBlend::None: return std::nullopt;
    case GpuBlend::Over:
        return WGPUBlendState{{add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha}, {add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha}};
    case GpuBlend::Light: return WGPUBlendState{{add, WGPUBlendFactor_Dst, WGPUBlendFactor_Src}, keepsOld}; // the sum of two equal products
    case GpuBlend::Add: return WGPUBlendState{{add, WGPUBlendFactor_One, WGPUBlendFactor_One}, keepsOld};
    case GpuBlend::AddWhereDark: return WGPUBlendState{{add, WGPUBlendFactor_OneMinusDst, WGPUBlendFactor_One}, keepsOld};
    }
    throw std::logic_error("WebGPU: unknown way to blend");
}

WGPUCompareFunction compareOf(GpuDepthUse::Compare compare)
{
    switch (compare) {
    case GpuDepthUse::Compare::Always: return WGPUCompareFunction_Always;
    case GpuDepthUse::Compare::Less: return WGPUCompareFunction_Less;
    case GpuDepthUse::Compare::LessOrEqual: return WGPUCompareFunction_LessEqual;
    case GpuDepthUse::Compare::Greater: return WGPUCompareFunction_Greater;
    }
    throw std::logic_error("WebGPU: unknown way to compare depths");
}

WGPUColorWriteMask maskOf(GpuColorTarget::Written written)
{
    switch (written) {
    case GpuColorTarget::Written::Nothing: return WGPUColorWriteMask_None;
    case GpuColorTarget::Written::Color: return WGPUColorWriteMask_Red | WGPUColorWriteMask_Green | WGPUColorWriteMask_Blue;
    case GpuColorTarget::Written::All: return WGPUColorWriteMask_All;
    }
    throw std::logic_error("WebGPU: unknown parts of a color");
}

WGPUTextureView viewOf(const GpuTexture& texture, int size)
{
    return static_cast<const Viewable&>(texture).view(size);
}

class Pass : public GpuPass {
private:
    WebGpuRenderPass pass;

public:
    explicit Pass(WebGpuRenderPass pass) : pass{std::move(pass)} {}
    ~Pass() override { wgpuRenderPassEncoderEnd(pass.get()); }

    void setPipeline(const GpuPipeline& pipeline) override;
    void setBindings(uint32_t group, const GpuBindings& bindings, std::optional<size_t> offset = std::nullopt) override;
    void setVertices(uint32_t slot, const GpuBuffer& buffer) override;
    void setIndices(const GpuBuffer& buffer) override;
    void setClip(const CanvasRect& pixels) override;
    void setViewport(const CanvasRect& pixels) override;
    void draw(const GpuRange& vertices, const GpuRange& instances = {0, 1}) override;
    void drawIndexed(uint32_t indexCount, const GpuRange& instances) override;
};

void Pass::setPipeline(const GpuPipeline& pipeline)
{
    wgpuRenderPassEncoderSetPipeline(pass.get(), static_cast<const Pipeline&>(pipeline).handle.get());
}

void Pass::setBindings(uint32_t group, const GpuBindings& bindings, std::optional<size_t> offset)
{
    const auto dynamicOffset = static_cast<uint32_t>(offset.value_or(0));
    wgpuRenderPassEncoderSetBindGroup(pass.get(), group, static_cast<const Bindings&>(bindings).handle.get(), offset ? 1 : 0, &dynamicOffset);
}

void Pass::setVertices(uint32_t slot, const GpuBuffer& buffer)
{
    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), slot, static_cast<const Buffer&>(buffer).handle.get(), 0, WGPU_WHOLE_SIZE);
}

void Pass::setIndices(const GpuBuffer& buffer)
{
    wgpuRenderPassEncoderSetIndexBuffer(pass.get(), static_cast<const Buffer&>(buffer).handle.get(), WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
}

void Pass::setClip(const CanvasRect& pixels)
{
    wgpuRenderPassEncoderSetScissorRect(pass.get(), pixels.x, pixels.y, pixels.width, pixels.height);
}

void Pass::setViewport(const CanvasRect& pixels)
{
    wgpuRenderPassEncoderSetViewport(pass.get(), static_cast<float>(pixels.x), static_cast<float>(pixels.y),
                                     static_cast<float>(pixels.width), static_cast<float>(pixels.height), 0, 1);
}

void Pass::draw(const GpuRange& vertices, const GpuRange& instances)
{
    wgpuRenderPassEncoderDraw(pass.get(), vertices.count, instances.count, vertices.first, instances.first);
}

void Pass::drawIndexed(uint32_t indexCount, const GpuRange& instances)
{
    wgpuRenderPassEncoderDrawIndexed(pass.get(), indexCount, instances.count, 0, 0, instances.first);
}

// Catches the errors of the WebGPU calls from here until finish, which would only be printed otherwise
class WebGpuErrors
{
    WebGpuContext& context;
    bool           isDone{false};

    std::string pop()
    {
        struct Result {
            bool        isReady{false};
            std::string message;
        } result;
        WGPUPopErrorScopeCallbackInfo onResult{};
        onResult.mode = WGPUCallbackMode_AllowProcessEvents;
        onResult.userdata1 = &result;
        onResult.callback = [](WGPUPopErrorScopeStatus, WGPUErrorType type, WGPUStringView message, void* userdata, void*) {
            auto& popped = *static_cast<Result*>(userdata);
            popped.isReady = true;
            if (type != WGPUErrorType_NoError) {
                popped.message = toString(message);
            }
        };
        wgpuDevicePopErrorScope(context.getDevice(), onResult);
        while (!result.isReady) {
            wgpuInstanceProcessEvents(context.getInstance());
        }
        return result.message;
    }

public:
    explicit WebGpuErrors(WebGpuContext& context) : context{context}
    {
        wgpuDevicePushErrorScope(context.getDevice(), WGPUErrorFilter_Validation);
    }
    ~WebGpuErrors() { finish(); }
    WebGpuErrors(const WebGpuErrors&) = delete;
    WebGpuErrors& operator=(const WebGpuErrors&) = delete;

    // The message, if there was an error
    std::optional<std::string> finish()
    {
        if (isDone) {
            return std::nullopt;
        }
        isDone = true;
        std::string message = pop();
        return message.empty() ? std::nullopt : std::optional{message};
    }
};

} // namespace

WebGpuLayer::WebGpuLayer(WebGpuContext& context, WGPUTextureFormat windowFormat) : context{context}, windowFormat{windowFormat}
{
}

std::unique_ptr<GpuTexture> WebGpuLayer::createTexture(const GpuTextureInfo& info)
{
    WGPULimits limits{};
    wgpuDeviceGetLimits(context.getDevice(), &limits);
    const int maxSize = static_cast<int>(limits.maxTextureDimension2D);
    if (info.width > maxSize || info.height > maxSize) {
        throw std::runtime_error("WebGPU: an image can be at most " + std::to_string(maxSize) + " pixels wide and high");
    }

    WGPUTextureDescriptor descriptor{};
    descriptor.usage = usageOf(info);
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {static_cast<uint32_t>(info.width), static_cast<uint32_t>(info.height), 1};
    descriptor.format = formatOf(info.format, windowFormat);
    descriptor.mipLevelCount = static_cast<uint32_t>(info.numSizes);
    descriptor.sampleCount = static_cast<uint32_t>(info.numSamples);
    return std::make_unique<Texture>(WebGpuTexture{wgpuDeviceCreateTexture(context.getDevice(), &descriptor)}, bytesPerPixelOf(info.format));
}

void WebGpuLayer::writeTexture(GpuTexture& texture, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    WGPUTexelCopyTextureInfo destination{};
    destination.texture = static_cast<const Texture&>(texture).handle.get();
    destination.mipLevel = static_cast<uint32_t>(size);
    destination.origin = {static_cast<uint32_t>(rect.x), static_cast<uint32_t>(rect.y), 0};
    destination.aspect = WGPUTextureAspect_All;

    WGPUTexelCopyBufferLayout layout{};
    layout.bytesPerRow = static_cast<uint32_t>(bytesPerRow);
    layout.rowsPerImage = static_cast<uint32_t>(rect.height);

    // The last row ends where its pixels do, not at bytesPerRow
    const int bytesPerPixel = static_cast<const Texture&>(texture).bytesPerPixel;
    const size_t numBytes = static_cast<size_t>(bytesPerRow) * (rect.height - 1) + rect.width * bytesPerPixel;
    const WGPUExtent3D extent{static_cast<uint32_t>(rect.width), static_cast<uint32_t>(rect.height), 1};
    wgpuQueueWriteTexture(context.getQueue(), &destination, pixels, numBytes, &layout, &extent);
}

std::unique_ptr<GpuSampler> WebGpuLayer::createSampler(GpuSamplerKind kind)
{
    const WGPUFilterMode filter = kind == GpuSamplerKind::Sharp ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
    WGPUSamplerDescriptor descriptor{};
    descriptor.addressModeU = WGPUAddressMode_ClampToEdge;
    descriptor.addressModeV = WGPUAddressMode_ClampToEdge;
    descriptor.addressModeW = WGPUAddressMode_ClampToEdge;
    descriptor.magFilter = filter;
    descriptor.minFilter = filter;
    descriptor.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    descriptor.maxAnisotropy = 1;
    if (kind == GpuSamplerKind::Repeating) {
        descriptor.addressModeU = WGPUAddressMode_Repeat;
        descriptor.addressModeV = WGPUAddressMode_Repeat;
        descriptor.mipmapFilter = WGPUMipmapFilterMode_Linear;
        descriptor.lodMaxClamp = 32; // the others only use the texture's own size
        descriptor.maxAnisotropy = MaxAnisotropy;
    }
    else if (kind == GpuSamplerKind::Shadows) {
        descriptor.compare = WGPUCompareFunction_GreaterEqual;
    }
    return std::make_unique<Sampler>(WebGpuSampler{wgpuDeviceCreateSampler(context.getDevice(), &descriptor)});
}

std::unique_ptr<GpuBuffer> WebGpuLayer::createBuffer(GpuBufferKind kind, size_t numBytes)
{
    WGPULimits limits{};
    wgpuDeviceGetLimits(context.getDevice(), &limits);
    if (numBytes > limits.maxBufferSize) {
        throw std::runtime_error("WebGPU: a mesh is too large for this GPU"); // only a mesh can have so much
    }
    WGPUBufferDescriptor descriptor{};
    descriptor.usage = usageOf(kind) | WGPUBufferUsage_CopyDst;
    descriptor.size = numBytes;
    return std::make_unique<Buffer>(WebGpuBuffer{wgpuDeviceCreateBuffer(context.getDevice(), &descriptor)});
}

void WebGpuLayer::writeBuffer(GpuBuffer& buffer, const void* data, size_t numBytes)
{
    wgpuQueueWriteBuffer(context.getQueue(), static_cast<const Buffer&>(buffer).handle.get(), 0, data, numBytes);
}

std::unique_ptr<GpuShader> WebGpuLayer::createShader(const GpuShaderCode& code)
{
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = view(code.wgsl);
    WGPUShaderModuleDescriptor descriptor{};
    descriptor.nextInChain = &source.chain;
    return std::make_unique<Shader>(WebGpuShader{wgpuDeviceCreateShaderModule(context.getDevice(), &descriptor)});
}

std::unique_ptr<GpuBindLayout> WebGpuLayer::createBindLayout(std::span<const GpuBindKind> kinds)
{
    std::vector<WGPUBindGroupLayoutEntry> entries(kinds.size());
    for (size_t i = 0; i < kinds.size(); i++) {
        auto& entry = entries[i];
        entry.binding = static_cast<uint32_t>(i);
        entry.visibility = stageOf(kinds[i].stage);
        switch (kinds[i].kind) {
        case GpuBindKind::Kind::Texture:
            entry.texture.sampleType = WGPUTextureSampleType_Float;
            entry.texture.viewDimension = WGPUTextureViewDimension_2D;
            break;
        case GpuBindKind::Kind::DepthTexture:
            entry.texture.sampleType = WGPUTextureSampleType_Depth;
            entry.texture.viewDimension = WGPUTextureViewDimension_2D;
            break;
        case GpuBindKind::Kind::Sampler: entry.sampler.type = WGPUSamplerBindingType_Filtering; break;
        case GpuBindKind::Kind::ShadowSampler: entry.sampler.type = WGPUSamplerBindingType_Comparison; break;
        case GpuBindKind::Kind::Uniforms: entry.buffer.type = WGPUBufferBindingType_Uniform; break;
        case GpuBindKind::Kind::UniformsWithOffset:
            entry.buffer.type = WGPUBufferBindingType_Uniform;
            entry.buffer.hasDynamicOffset = true;
            break;
        case GpuBindKind::Kind::Storage: entry.buffer.type = WGPUBufferBindingType_ReadOnlyStorage; break;
        }
        entry.buffer.minBindingSize = kinds[i].minBytes;
    }
    WGPUBindGroupLayoutDescriptor descriptor{};
    descriptor.entryCount = entries.size();
    descriptor.entries = entries.data();
    return std::make_unique<BindLayout>(WebGpuBindLayout{wgpuDeviceCreateBindGroupLayout(context.getDevice(), &descriptor)}, kinds);
}

std::unique_ptr<GpuBindings> WebGpuLayer::createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values)
{
    const auto& kinds = static_cast<const BindLayout&>(layout).kinds;
    std::vector<WGPUBindGroupEntry> entries(values.size());
    for (size_t i = 0; i < values.size(); i++) {
        auto& entry = entries[i];
        entry.binding = static_cast<uint32_t>(i);
        if (values[i].texture) {
            entry.textureView = viewOf(*values[i].texture, values[i].size);
        }
        else if (values[i].sampler) {
            entry.sampler = static_cast<const Sampler&>(*values[i].sampler).handle.get();
        }
        else {
            entry.buffer = static_cast<const Buffer&>(*values[i].buffer).handle.get();
            entry.size = kinds[i].kind == GpuBindKind::Kind::UniformsWithOffset ? kinds[i].minBytes : WGPU_WHOLE_SIZE;
        }
    }
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = static_cast<const BindLayout&>(layout).handle.get();
    descriptor.entryCount = entries.size();
    descriptor.entries = entries.data();
    return std::make_unique<Bindings>(WebGpuBindGroup{wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor)});
}

std::unique_ptr<GpuPipeline> WebGpuLayer::createPipeline(const GpuPipelineInfo& info)
{
    std::vector<WGPUBindGroupLayout> layouts;
    for (const GpuBindLayout* layout : info.layouts) {
        layouts.push_back(static_cast<const BindLayout&>(*layout).handle.get());
    }
    WGPUPipelineLayoutDescriptor layoutDesc{};
    layoutDesc.bindGroupLayoutCount = layouts.size();
    layoutDesc.bindGroupLayouts = layouts.data();
    const WebGpuPipelineLayout layout{wgpuDeviceCreatePipelineLayout(context.getDevice(), &layoutDesc)};

    std::vector<std::vector<WGPUVertexAttribute>> attributes(info.vertexBuffers.size());
    std::vector<WGPUVertexBufferLayout> buffers(info.vertexBuffers.size());
    for (size_t i = 0; i < buffers.size(); i++) {
        auto& vertices = info.vertexBuffers[i];
        for (auto& value : vertices.values) {
            WGPUVertexAttribute attribute{};
            attribute.format = formatOf(value.type);
            attribute.offset = value.offset;
            attribute.shaderLocation = vertices.firstLocation + static_cast<uint32_t>(attributes[i].size());
            attributes[i].push_back(attribute);
        }
        buffers[i].stepMode = vertices.isPerInstance ? WGPUVertexStepMode_Instance : WGPUVertexStepMode_Vertex;
        buffers[i].arrayStride = vertices.vertexSize;
        buffers[i].attributeCount = attributes[i].size();
        buffers[i].attributes = attributes[i].data();
    }

    std::vector<std::optional<WGPUBlendState>> blends;
    for (auto& color : info.colors) {
        blends.push_back(blendOf(color.blend));
    }
    std::vector<WGPUColorTargetState> colors(info.colors.size());
    for (size_t i = 0; i < colors.size(); i++) {
        colors[i].format = formatOf(info.colors[i].format, windowFormat);
        colors[i].blend = blends[i] ? &*blends[i] : nullptr;
        colors[i].writeMask = maskOf(info.colors[i].written);
    }

    const WGPUShaderModule shader = static_cast<const Shader&>(*info.shader).handle.get();
    WGPUFragmentState fragment{};
    fragment.module = shader;
    if (info.fragmentFunction) {
        fragment.entryPoint = view(info.fragmentFunction);
    }
    fragment.targetCount = colors.size();
    fragment.targets = colors.data();

    WGPUDepthStencilState depth{};
    depth.format = WGPUTextureFormat_Depth32Float;
    if (info.depth) {
        depth.depthWriteEnabled = info.depth->isWritten ? WGPUOptionalBool_True : WGPUOptionalBool_False;
        depth.depthCompare = compareOf(info.depth->draws);
    }
    depth.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depth.stencilBack = depth.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout.get();
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view(info.vertexFunction);
    descriptor.vertex.bufferCount = buffers.size();
    descriptor.vertex.buffers = buffers.data();
    descriptor.primitive.topology = info.isLines ? WGPUPrimitiveTopology_LineList : WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = info.hidesBack ? WGPUCullMode_Back : WGPUCullMode_None;
    descriptor.depthStencil = info.depth ? &depth : nullptr;
    descriptor.multisample.count = static_cast<uint32_t>(info.numSamples);
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.multisample.alphaToCoverageEnabled = info.alphaIsCoverage;
    descriptor.fragment = info.fragmentFunction ? &fragment : nullptr;

    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up drawing");
    }
    return std::make_unique<Pipeline>(std::move(pipeline));
}

std::optional<std::string> WebGpuLayer::findMistake(const std::function<void()>& make)
{
    WebGpuErrors errors(context);
    make();
    return errors.finish();
}

std::unique_ptr<GpuTexture> WebGpuLayer::createTarget(WGPUTextureView view)
{
    return std::make_unique<Target>(view);
}

std::unique_ptr<GpuPass> WebGpuLayer::beginPass(const GpuPassInfo& info)
{
    std::vector<WGPURenderPassColorAttachment> colors(info.colors.size());
    for (size_t i = 0; i < colors.size(); i++) {
        auto& from = info.colors[i];
        auto& color = colors[i];
        color.view = viewOf(*from.texture, from.size);
        color.resolveTarget = from.mixed ? viewOf(*from.mixed, 0) : nullptr;
        color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        color.loadOp = from.keepsOld ? WGPULoadOp_Load : WGPULoadOp_Clear;
        color.storeOp = from.isNeededLater ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
        color.clearValue = {from.startsWith.rD(), from.startsWith.gD(), from.startsWith.bD(), from.startsWith.aD()};
    }
    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = colors.size();
    descriptor.colorAttachments = colors.data();

    WGPURenderPassDepthStencilAttachment depth{};
    if (info.depth) {
        depth.view = viewOf(*info.depth->texture, 0);
        depth.depthLoadOp = info.depth->keepsOld ? WGPULoadOp_Load : WGPULoadOp_Clear;
        depth.depthStoreOp = info.depth->isNeededLater ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
        depth.depthClearValue = info.depth->startsWith;
        descriptor.depthStencilAttachment = &depth;
    }
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    return std::make_unique<Pass>(std::move(pass));
}

} // namespace mssm
