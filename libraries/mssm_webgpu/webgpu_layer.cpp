#include "webgpu_layer.h"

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

class Texture : public Object<GpuTexture, WebGpuTexture> {
public:
    const int bytesPerPixel;
    Texture(WebGpuTexture handle, int bytesPerPixel) : Object{std::move(handle)}, bytesPerPixel{bytesPerPixel} {}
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

// A pass from beginPass
class OwnPass : public WebGpuPass {
private:
    WebGpuTextureView color;
    WebGpuTextureView depth;
    WebGpuRenderPass  pass;

public:
    OwnPass(WebGpuRenderPass started, WebGpuTextureView color, WebGpuTextureView depth)
        : WebGpuPass{started.get()}, color{std::move(color)}, depth{std::move(depth)}, pass{std::move(started)}
    {
    }
    ~OwnPass() override { wgpuRenderPassEncoderEnd(pass.get()); }
};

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

WGPUShaderStage stageOf(GpuStage stage)
{
    switch (stage) {
    case GpuStage::Vertices: return WGPUShaderStage_Vertex;
    case GpuStage::Pixels: return WGPUShaderStage_Fragment;
    case GpuStage::Both: return WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    }
    throw std::logic_error("WebGPU: unknown part of a shader");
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

// size: as in GpuBindValue
WebGpuTextureView viewOf(const GpuTexture& texture, int size)
{
    WGPUTextureViewDescriptor descriptor{};
    descriptor.dimension = WGPUTextureViewDimension_2D;
    descriptor.baseMipLevel = size == GpuBindValue::AllSizes ? 0 : static_cast<uint32_t>(size);
    descriptor.mipLevelCount = size == GpuBindValue::AllSizes ? WGPU_MIP_LEVEL_COUNT_UNDEFINED : 1;
    descriptor.arrayLayerCount = 1;
    descriptor.aspect = WGPUTextureAspect_All;
    return WebGpuTextureView{wgpuTextureCreateView(WebGpuLayer::get(texture), &descriptor)};
}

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
    descriptor.usage = WGPUTextureUsage_TextureBinding;
    if (info.format != GpuFormat::Depth32F) { // depths only come from drawing
        descriptor.usage |= WGPUTextureUsage_CopyDst;
    }
    if (info.canDrawTo) {
        descriptor.usage |= WGPUTextureUsage_RenderAttachment;
    }
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {static_cast<uint32_t>(info.width), static_cast<uint32_t>(info.height), 1};
    descriptor.format = formatOf(info.format, windowFormat);
    descriptor.mipLevelCount = static_cast<uint32_t>(info.numSizes);
    descriptor.sampleCount = 1;
    return std::make_unique<Texture>(WebGpuTexture{wgpuDeviceCreateTexture(context.getDevice(), &descriptor)}, bytesPerPixelOf(info.format));
}

void WebGpuLayer::writeTexture(GpuTexture& texture, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    WGPUTexelCopyTextureInfo destination{};
    destination.texture = get(texture);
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
    wgpuQueueWriteBuffer(context.getQueue(), get(buffer), 0, data, numBytes);
}

std::unique_ptr<GpuShader> WebGpuLayer::createShader(const char* code)
{
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = view(code);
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
    std::vector<WebGpuTextureView> views; // the group keeps them
    for (size_t i = 0; i < values.size(); i++) {
        auto& entry = entries[i];
        entry.binding = static_cast<uint32_t>(i);
        if (values[i].texture) {
            views.push_back(viewOf(*values[i].texture, values[i].size));
            entry.textureView = views.back().get();
        }
        else if (values[i].sampler) {
            entry.sampler = static_cast<const Sampler&>(*values[i].sampler).handle.get();
        }
        else {
            entry.buffer = get(*values[i].buffer);
            entry.size = kinds[i].kind == GpuBindKind::Kind::UniformsWithOffset ? kinds[i].minBytes : WGPU_WHOLE_SIZE;
        }
    }
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = get(layout);
    descriptor.entryCount = entries.size();
    descriptor.entries = entries.data();
    return std::make_unique<Bindings>(WebGpuBindGroup{wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor)});
}

std::unique_ptr<GpuPipeline> WebGpuLayer::createPipeline(const GpuPipelineInfo& info)
{
    std::vector<WGPUBindGroupLayout> layouts;
    for (const GpuBindLayout* layout : info.layouts) {
        layouts.push_back(get(*layout));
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

    WGPUBlendState over{};
    over.color = {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha};
    over.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};
    std::vector<WGPUColorTargetState> colors(info.colors.size());
    for (size_t i = 0; i < colors.size(); i++) {
        colors[i].format = formatOf(info.colors[i].format, windowFormat);
        colors[i].blend = info.colors[i].blend == GpuBlend::Over ? &over : nullptr;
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

std::unique_ptr<GpuPass> WebGpuLayer::beginPass(const GpuPassInfo& info)
{
    WGPURenderPassDescriptor descriptor{};
    WebGpuTextureView colorView;
    WGPURenderPassColorAttachment color{};
    if (info.color) {
        colorView = viewOf(*info.color->texture, info.color->size);
        color.view = colorView.get();
        color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        color.loadOp = WGPULoadOp_Clear;
        color.storeOp = WGPUStoreOp_Store;
        descriptor.colorAttachmentCount = 1;
        descriptor.colorAttachments = &color;
    }
    WebGpuTextureView depthView;
    WGPURenderPassDepthStencilAttachment depth{};
    if (info.depth) {
        depthView = viewOf(*info.depth->texture, 0);
        depth.view = depthView.get();
        depth.depthLoadOp = WGPULoadOp_Clear;
        depth.depthStoreOp = WGPUStoreOp_Store;
        depth.depthClearValue = info.depth->startsWith;
        descriptor.depthStencilAttachment = &depth;
    }
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    return std::make_unique<OwnPass>(std::move(pass), std::move(colorView), std::move(depthView));
}

WGPUTexture WebGpuLayer::get(const GpuTexture& texture)
{
    return static_cast<const Texture&>(texture).handle.get();
}

WGPUBuffer WebGpuLayer::get(const GpuBuffer& buffer)
{
    return static_cast<const Buffer&>(buffer).handle.get();
}

WGPUBindGroupLayout WebGpuLayer::get(const GpuBindLayout& layout)
{
    return static_cast<const BindLayout&>(layout).handle.get();
}

WGPUBindGroup WebGpuLayer::get(const GpuBindings& bindings)
{
    return static_cast<const Bindings&>(bindings).handle.get();
}

void WebGpuPass::setPipeline(const GpuPipeline& pipeline)
{
    wgpuRenderPassEncoderSetPipeline(pass, static_cast<const Pipeline&>(pipeline).handle.get());
}

void WebGpuPass::setBindings(uint32_t group, const GpuBindings& bindings, std::optional<size_t> offset)
{
    const auto dynamicOffset = static_cast<uint32_t>(offset.value_or(0));
    wgpuRenderPassEncoderSetBindGroup(pass, group, WebGpuLayer::get(bindings), offset ? 1 : 0, &dynamicOffset);
}

void WebGpuPass::setVertices(uint32_t slot, const GpuBuffer& buffer)
{
    wgpuRenderPassEncoderSetVertexBuffer(pass, slot, WebGpuLayer::get(buffer), 0, WGPU_WHOLE_SIZE);
}

void WebGpuPass::setIndices(const GpuBuffer& buffer)
{
    wgpuRenderPassEncoderSetIndexBuffer(pass, WebGpuLayer::get(buffer), WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
}

void WebGpuPass::setClip(const CanvasRect& pixels)
{
    wgpuRenderPassEncoderSetScissorRect(pass, pixels.x, pixels.y, pixels.width, pixels.height);
}

void WebGpuPass::setViewport(const CanvasRect& pixels)
{
    wgpuRenderPassEncoderSetViewport(pass, static_cast<float>(pixels.x), static_cast<float>(pixels.y),
                                     static_cast<float>(pixels.width), static_cast<float>(pixels.height), 0, 1);
}

void WebGpuPass::draw(const GpuRange& vertices, const GpuRange& instances)
{
    wgpuRenderPassEncoderDraw(pass, vertices.count, instances.count, vertices.first, instances.first);
}

void WebGpuPass::drawIndexed(uint32_t indexCount, const GpuRange& instances)
{
    wgpuRenderPassEncoderDrawIndexed(pass, indexCount, instances.count, 0, 0, instances.first);
}

} // namespace mssm
