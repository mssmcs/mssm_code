#include "webgpu_canvas_backend.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace mssm {

namespace {

constexpr uint32_t NumSamples = 4;

const char* const ShaderCode = R"(
@group(0) @binding(0) var<uniform> canvasSize: vec2f;
@group(1) @binding(0) var image: texture_2d<f32>;
@group(1) @binding(1) var textureSampler: sampler;

struct Vertex {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) color: vec4f,
}

// The canvas has 0, 0 at the top left. WebGPU has -1, 1 there and 1, -1 at the bottom right.
@vertex
fn vertexMain(@location(0) position: vec2f, @location(1) uv: vec2f, @location(2) color: vec4f) -> Vertex {
    let scaled = position / canvasSize * 2.0 - 1.0;
    return Vertex(vec4f(scaled.x, -scaled.y, 0.0, 1.0), uv, color);
}

@fragment
fn colorMain(vertex: Vertex) -> @location(0) vec4f {
    return vertex.color * textureSample(image, textureSampler, vertex.uv);
}

@fragment
fn alphaMain(vertex: Vertex) -> @location(0) vec4f {
    return vec4f(vertex.color.rgb, vertex.color.a * textureSample(image, textureSampler, vertex.uv).r);
}
)";

WGPUStringView view(const char* text)
{
    return {text, WGPU_STRLEN};
}

} // namespace

WebGpuCanvasBackend::WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat)
    : context{context}, targetFormat{targetFormat}
{
    WGPUDevice device = context.getDevice();

    WGPUSamplerDescriptor samplerDesc{};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.maxAnisotropy = 1;
    smoothSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));
    samplerDesc.magFilter = WGPUFilterMode_Nearest;
    samplerDesc.minFilter = WGPUFilterMode_Nearest;
    sharpSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));

    WGPUBindGroupLayoutEntry frameEntry{};
    frameEntry.binding = 0;
    frameEntry.visibility = WGPUShaderStage_Vertex;
    frameEntry.buffer.type = WGPUBufferBindingType_Uniform;
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 1;
    layoutDesc.entries = &frameEntry;
    frameLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    WGPUBindGroupLayoutEntry textureEntries[2]{};
    textureEntries[0].binding = 0;
    textureEntries[0].visibility = WGPUShaderStage_Fragment;
    textureEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
    textureEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    textureEntries[1].binding = 1;
    textureEntries[1].visibility = WGPUShaderStage_Fragment;
    textureEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    layoutDesc.entryCount = 2;
    layoutDesc.entries = textureEntries;
    textureLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    const WGPUBindGroupLayout layouts[] = {frameLayout.get(), textureLayout.get()};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 2;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    WebGpuPipelineLayout pipelineLayout{wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc)};

    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = view(ShaderCode);
    WGPUShaderModuleDescriptor shaderDesc{};
    shaderDesc.nextInChain = &source.chain;
    WebGpuShader shader{wgpuDeviceCreateShaderModule(device, &shaderDesc)};

    colorPipeline = createPipeline(shader.get(), pipelineLayout.get(), "colorMain");
    alphaPipeline = createPipeline(shader.get(), pipelineLayout.get(), "alphaMain");

    WGPUBufferDescriptor sizeDesc{};
    sizeDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    sizeDesc.size = 2 * sizeof(float);
    canvasSize.reset(wgpuDeviceCreateBuffer(device, &sizeDesc));

    WGPUBindGroupEntry entry{};
    entry.binding = 0;
    entry.buffer = canvasSize.get();
    entry.size = sizeDesc.size;
    WGPUBindGroupDescriptor groupDesc{};
    groupDesc.layout = frameLayout.get();
    groupDesc.entryCount = 1;
    groupDesc.entries = &entry;
    frameBindGroup.reset(wgpuDeviceCreateBindGroup(device, &groupDesc));

    white = createTexture(1, 1, TextureFormat::RGBA, TextureFilter::Sharp);
    updateTexture(white, {0, 0, 1, 1}, &WHITE, sizeof(Color));
}

WebGpuPipeline WebGpuCanvasBackend::createPipeline(WGPUShaderModule shader, WGPUPipelineLayout layout, const char* fragmentFunction)
{
    static_assert(sizeof(Color) == 4, "the shader reads a color as 4 bytes");

    WGPUVertexAttribute attributes[3]{};
    attributes[0].format = WGPUVertexFormat_Float32x2;
    attributes[0].offset = offsetof(CanvasVertex, x);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(CanvasVertex, u);
    attributes[1].shaderLocation = 1;
    attributes[2].format = WGPUVertexFormat_Unorm8x4;
    attributes[2].offset = offsetof(CanvasVertex, color);
    attributes[2].shaderLocation = 2;

    WGPUVertexBufferLayout vertices{};
    vertices.stepMode = WGPUVertexStepMode_Vertex;
    vertices.arrayStride = sizeof(CanvasVertex);
    vertices.attributeCount = 3;
    vertices.attributes = attributes;

    WGPUBlendState blend{};
    blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha};
    blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};

    WGPUColorTargetState colorTarget{};
    colorTarget.format = targetFormat;
    colorTarget.blend = &blend;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = view(fragmentFunction);
    fragment.targetCount = 1;
    fragment.targets = &colorTarget;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout;
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view("vertexMain");
    descriptor.vertex.bufferCount = 1;
    descriptor.vertex.buffers = &vertices;
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = WGPUCullMode_None;
    descriptor.multisample.count = NumSamples;
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.fragment = &fragment;

    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up drawing");
    }
    return pipeline;
}

void WebGpuCanvasBackend::setTarget(WGPUTextureView view, uint32_t width, uint32_t height)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
}

TextureId WebGpuCanvasBackend::createTexture(int width, int height, TextureFormat format, TextureFilter filter)
{
    WGPULimits limits{};
    wgpuDeviceGetLimits(context.getDevice(), &limits);
    int maxSize = static_cast<int>(limits.maxTextureDimension2D);
    if (width > maxSize || height > maxSize) {
        throw std::runtime_error("WebGPU: an image can be at most " + std::to_string(maxSize) + " pixels wide and high");
    }

    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    descriptor.format = format == TextureFormat::RGBA ? WGPUTextureFormat_RGBA8Unorm : WGPUTextureFormat_R8Unorm;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;

    Texture texture;
    texture.format = format;
    texture.texture.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    WebGpuTextureView textureView{wgpuTextureCreateView(texture.texture.get(), nullptr)};

    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].textureView = textureView.get();
    entries[1].binding = 1;
    entries[1].sampler = filter == TextureFilter::Smooth ? smoothSampler.get() : sharpSampler.get();
    WGPUBindGroupDescriptor groupDesc{};
    groupDesc.layout = textureLayout.get();
    groupDesc.entryCount = 2;
    groupDesc.entries = entries;
    texture.bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &groupDesc));

    textures.emplace(nextTextureId, std::move(texture));
    return nextTextureId++;
}

void WebGpuCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    auto& texture = textures.at(id);
    int bytesPerPixel = texture.format == TextureFormat::RGBA ? 4 : 1;

    WGPUTexelCopyTextureInfo destination{};
    destination.texture = texture.texture.get();
    destination.origin = {static_cast<uint32_t>(rect.x), static_cast<uint32_t>(rect.y), 0};
    destination.aspect = WGPUTextureAspect_All;

    WGPUTexelCopyBufferLayout layout{};
    layout.bytesPerRow = bytesPerRow;
    layout.rowsPerImage = rect.height;

    // The last row ends where its pixels do, not at bytesPerRow
    size_t numBytes = static_cast<size_t>(bytesPerRow) * (rect.height - 1) + rect.width * bytesPerPixel;
    WGPUExtent3D size{static_cast<uint32_t>(rect.width), static_cast<uint32_t>(rect.height), 1};
    wgpuQueueWriteTexture(context.getQueue(), &destination, pixels, numBytes, &layout, &size);
}

void WebGpuCanvasBackend::destroyTexture(TextureId texture)
{
    textures.erase(texture);
}

void WebGpuCanvasBackend::createSamples()
{
    if (samples && samplesWidth == targetWidth && samplesHeight == targetHeight) {
        return;
    }
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {targetWidth, targetHeight, 1};
    descriptor.format = targetFormat;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = NumSamples;
    samples.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    samplesView.reset(wgpuTextureCreateView(samples.get(), nullptr));
    samplesWidth = targetWidth;
    samplesHeight = targetHeight;
}

void WebGpuCanvasBackend::uploadVertices(const std::vector<CanvasVertex>& vertices)
{
    uint64_t numBytes = vertices.size() * sizeof(CanvasVertex);
    if (numBytes == 0) {
        return;
    }
    if (numBytes > vertexBufferSize) {
        // Leave room to grow, so this doesn't happen every frame
        WGPUBufferDescriptor descriptor{};
        descriptor.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
        descriptor.size = std::max<uint64_t>(numBytes * 2, 1000 * sizeof(CanvasVertex));
        vertexBuffer.reset(wgpuDeviceCreateBuffer(context.getDevice(), &descriptor));
        vertexBufferSize = descriptor.size;
    }
    wgpuQueueWriteBuffer(context.getQueue(), vertexBuffer.get(), 0, vertices.data(), numBytes);
}

void WebGpuCanvasBackend::drawTriangles(WGPURenderPassEncoder pass, const CanvasFrame& frame)
{
    // Pixels per canvas unit
    double scaleX = static_cast<double>(targetWidth) / frame.width;
    double scaleY = static_cast<double>(targetHeight) / frame.height;

    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer.get(), 0, frame.vertices.size() * sizeof(CanvasVertex));
    wgpuRenderPassEncoderSetBindGroup(pass, 0, frameBindGroup.get(), 0, nullptr);

    for (auto& draw : frame.draws) {
        auto& texture = textures.at(draw.texture == NoTexture ? white : draw.texture);
        bool isAlpha = texture.format == TextureFormat::Alpha;
        wgpuRenderPassEncoderSetPipeline(pass, isAlpha ? alphaPipeline.get() : colorPipeline.get());
        wgpuRenderPassEncoderSetBindGroup(pass, 1, texture.bindGroup.get(), 0, nullptr);

        auto left = static_cast<uint32_t>(std::lround(draw.clip.x * scaleX));
        auto top = static_cast<uint32_t>(std::lround(draw.clip.y * scaleY));
        auto right = static_cast<uint32_t>(std::lround((draw.clip.x + draw.clip.width) * scaleX));
        auto bottom = static_cast<uint32_t>(std::lround((draw.clip.y + draw.clip.height) * scaleY));
        wgpuRenderPassEncoderSetScissorRect(pass, left, top, right - left, bottom - top);

        wgpuRenderPassEncoderDraw(pass, draw.vertexCount, 1, draw.firstVertex, 0);
    }
}

void WebGpuCanvasBackend::draw(const CanvasFrame& frame)
{
    if (!target) {
        return;
    }
    createSamples();
    uploadVertices(frame.vertices);

    const float size[] = {static_cast<float>(frame.width), static_cast<float>(frame.height)};
    wgpuQueueWriteBuffer(context.getQueue(), canvasSize.get(), 0, size, sizeof(size));

    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};

    WGPURenderPassColorAttachment color{};
    color.view = samplesView.get();
    color.resolveTarget = target;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Discard; // only the smoothed result in target is needed
    color.clearValue = {frame.background.rD(), frame.background.gD(), frame.background.bD(), 1.0};
    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;

    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder.get(), &descriptor)};
    if (!frame.draws.empty()) {
        drawTriangles(pass.get(), frame);
    }
    wgpuRenderPassEncoderEnd(pass.get());
    pass.reset();

    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
    WGPUCommandBuffer commandList = commands.get();
    wgpuQueueSubmit(context.getQueue(), 1, &commandList);
}

} // namespace mssm
