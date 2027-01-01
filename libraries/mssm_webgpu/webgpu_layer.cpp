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
using Sampler = Object<GpuSampler, WebGpuSampler>;
using Buffer = Object<GpuBuffer, WebGpuBuffer>;
using Shader = Object<GpuShader, WebGpuShader>;
using BindLayout = Object<GpuBindLayout, WebGpuBindLayout>;
using Bindings = Object<GpuBindings, WebGpuBindGroup>;
using Pipeline = Object<GpuPipeline, WebGpuPipeline>;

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
    case GpuVertexValue::Type::Color: return WGPUVertexFormat_Unorm8x4;
    case GpuVertexValue::Type::Uint: return WGPUVertexFormat_Uint32;
    }
    throw std::logic_error("WebGPU: unknown type of a vertex's value");
}

WGPUBufferUsage usageOf(GpuBufferKind kind)
{
    switch (kind) {
    case GpuBufferKind::Vertices: return WGPUBufferUsage_Vertex;
    case GpuBufferKind::Uniforms: return WGPUBufferUsage_Uniform;
    case GpuBufferKind::Storage: return WGPUBufferUsage_Storage;
    }
    throw std::logic_error("WebGPU: unknown kind of buffer");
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
    descriptor.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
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

std::unique_ptr<GpuSampler> WebGpuLayer::createSampler(const GpuSamplerInfo& info)
{
    const WGPUFilterMode filter = info.isSmooth ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;
    WGPUSamplerDescriptor descriptor{};
    descriptor.addressModeU = WGPUAddressMode_ClampToEdge;
    descriptor.addressModeV = WGPUAddressMode_ClampToEdge;
    descriptor.addressModeW = WGPUAddressMode_ClampToEdge;
    descriptor.magFilter = filter;
    descriptor.minFilter = filter;
    descriptor.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    descriptor.maxAnisotropy = 1;
    return std::make_unique<Sampler>(WebGpuSampler{wgpuDeviceCreateSampler(context.getDevice(), &descriptor)});
}

std::unique_ptr<GpuBuffer> WebGpuLayer::createBuffer(GpuBufferKind kind, size_t numBytes)
{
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
        entry.visibility = kinds[i].isForVertices ? WGPUShaderStage_Vertex : WGPUShaderStage_Fragment;
        switch (kinds[i].kind) {
        case GpuBindKind::Kind::Texture:
            entry.texture.sampleType = WGPUTextureSampleType_Float;
            entry.texture.viewDimension = WGPUTextureViewDimension_2D;
            break;
        case GpuBindKind::Kind::Sampler: entry.sampler.type = WGPUSamplerBindingType_Filtering; break;
        case GpuBindKind::Kind::Uniforms: entry.buffer.type = WGPUBufferBindingType_Uniform; break;
        case GpuBindKind::Kind::Storage: entry.buffer.type = WGPUBufferBindingType_ReadOnlyStorage; break;
        }
        entry.buffer.minBindingSize = kinds[i].minBytes;
    }
    WGPUBindGroupLayoutDescriptor descriptor{};
    descriptor.entryCount = entries.size();
    descriptor.entries = entries.data();
    return std::make_unique<BindLayout>(WebGpuBindLayout{wgpuDeviceCreateBindGroupLayout(context.getDevice(), &descriptor)});
}

std::unique_ptr<GpuBindings> WebGpuLayer::createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values)
{
    std::vector<WGPUBindGroupEntry> entries(values.size());
    std::vector<WebGpuTextureView> views; // the group keeps them
    for (size_t i = 0; i < values.size(); i++) {
        auto& entry = entries[i];
        entry.binding = static_cast<uint32_t>(i);
        if (values[i].texture) {
            views.emplace_back(wgpuTextureCreateView(get(*values[i].texture), nullptr));
            entry.textureView = views.back().get();
        }
        else if (values[i].sampler) {
            entry.sampler = static_cast<const Sampler&>(*values[i].sampler).handle.get();
        }
        else {
            entry.buffer = get(*values[i].buffer);
            entry.size = WGPU_WHOLE_SIZE;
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

    std::vector<WGPUVertexAttribute> attributes(info.vertexValues.size());
    for (size_t i = 0; i < attributes.size(); i++) {
        attributes[i].format = formatOf(info.vertexValues[i].type);
        attributes[i].offset = info.vertexValues[i].offset;
        attributes[i].shaderLocation = static_cast<uint32_t>(i);
    }
    WGPUVertexBufferLayout vertices{};
    vertices.stepMode = WGPUVertexStepMode_Vertex;
    vertices.arrayStride = info.vertexSize;
    vertices.attributeCount = attributes.size();
    vertices.attributes = attributes.data();

    WGPUBlendState over{};
    over.color = {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha};
    over.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};
    std::vector<WGPUColorTargetState> colors(info.colors.size());
    for (size_t i = 0; i < colors.size(); i++) {
        colors[i].format = formatOf(info.colors[i].format, windowFormat);
        colors[i].blend = info.colors[i].blend == GpuBlend::Over ? &over : nullptr;
        colors[i].writeMask = info.colors[i].isWritten ? WGPUColorWriteMask_All : WGPUColorWriteMask_None;
    }

    const WGPUShaderModule shader = static_cast<const Shader&>(*info.shader).handle.get();
    WGPUFragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = view(info.fragmentFunction);
    fragment.targetCount = colors.size();
    fragment.targets = colors.data();

    WGPUDepthStencilState depth{};
    depth.format = WGPUTextureFormat_Depth32Float;
    depth.depthWriteEnabled = WGPUOptionalBool_False;
    depth.depthCompare = WGPUCompareFunction_Always;
    depth.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depth.stencilBack = depth.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout.get();
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view(info.vertexFunction);
    descriptor.vertex.bufferCount = 1;
    descriptor.vertex.buffers = &vertices;
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = WGPUCullMode_None;
    descriptor.depthStencil = info.hasDepth ? &depth : nullptr;
    descriptor.multisample.count = static_cast<uint32_t>(info.numSamples);
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.fragment = &fragment;

    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up drawing");
    }
    return std::make_unique<Pipeline>(std::move(pipeline));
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

void WebGpuPass::setBindings(uint32_t group, const GpuBindings& bindings)
{
    wgpuRenderPassEncoderSetBindGroup(pass, group, WebGpuLayer::get(bindings), 0, nullptr);
}

void WebGpuPass::setVertices(const GpuBuffer& buffer, size_t numBytes)
{
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, WebGpuLayer::get(buffer), 0, numBytes);
}

void WebGpuPass::setClip(const CanvasRect& pixels)
{
    wgpuRenderPassEncoderSetScissorRect(pass, pixels.x, pixels.y, pixels.width, pixels.height);
}

void WebGpuPass::draw(uint32_t firstVertex, uint32_t vertexCount)
{
    wgpuRenderPassEncoderDraw(pass, vertexCount, 1, firstVertex, 0);
}

} // namespace mssm
