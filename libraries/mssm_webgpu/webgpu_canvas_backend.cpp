#include "webgpu_canvas_backend.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <utility>

#include "gpushaders.h"

namespace mssm {

namespace {

constexpr WGPUTextureFormat DepthFormat = WGPUTextureFormat_Depth32Float;
constexpr WGPUTextureFormat HaloShapesFormat = WGPUTextureFormat_RGBA8Unorm;
constexpr WGPUTextureFormat HaloFormat = WGPUTextureFormat_RGBA16Float; // halos fade out over many pixels

WGPUStringView view(const char* text)
{
    return {text, WGPU_STRLEN};
}

// Each comment becomes a space
std::string withoutComments(const std::string& code)
{
    std::string result;
    for (size_t i = 0; i < code.size();) {
        if (code.compare(i, 2, "//") == 0) {
            i = std::min(code.find('\n', i), code.size());
            result += ' ';
        }
        else if (code.compare(i, 2, "/*") == 0) {
            int depth = 0; // these can be inside of each other
            do {
                bool starts = code.compare(i, 2, "/*") == 0;
                bool ends = code.compare(i, 2, "*/") == 0;
                depth += (starts ? 1 : 0) - (ends ? 1 : 0);
                i += starts || ends ? 2 : 1;
            } while (depth > 0 && i < code.size());
            result += ' ';
        }
        else {
            result += code[i++];
        }
    }
    return result;
}

// The highest binding of an image in an effect's code, which has no comments
int numImagesIn(const std::string& code)
{
    static const std::regex binding(R"(@group\s*\(\s*0[iu]?\s*\)\s*@binding\s*\(\s*(\d)[iu]?\s*\)|@binding\s*\(\s*(\d)[iu]?\s*\)\s*@group\s*\(\s*0[iu]?\s*\))");
    int highest = 0;
    for (std::sregex_iterator found(code.begin(), code.end(), binding), end; found != end; ++found) {
        highest = std::max(highest, std::stoi((*found)[1].matched ? (*found)[1].str() : (*found)[2].str()));
    }
    return highest;
}

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
}

// Makes WebGPU's message about a shader shorter, and plain enough for a command window
std::string shaderMistake(const std::string& name, std::string message)
{
    // It starts with the function that failed, and then "Shader '' parsing error: "
    if (size_t start = message.find("Shader "); start != std::string::npos) {
        message.erase(0, start);
        for (const std::string kind : {" parsing error: ", " validation error: "}) {
            if (size_t end = message.find(kind); end != std::string::npos && end < message.find('\n')) {
                message.erase(0, end + kind.size());
            }
        }
    }
    replaceAll(message, "\u250c\u2500 wgsl:", "--> line ");
    replaceAll(message, "\u250c\u2500 :", "--> line ");
    replaceAll(message, "\u250c\u2500", "-->");
    replaceAll(message, "\u2502", "|");
    message.erase(message.find_last_not_of(" \n") + 1);
    return "There is a mistake in the shader " + name + ": " + message;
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

WebGpuCanvasBackend::WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat)
    : context{context}, targetFormat{targetFormat}, gpu{context, targetFormat}, textures{gpu}, meshes{gpu}, canvas2d{gpu, textures}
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

    WGPUBindGroupLayoutEntry textureEntries[2]{};
    textureEntries[0].binding = 0;
    textureEntries[0].visibility = WGPUShaderStage_Fragment;
    textureEntries[0].texture.sampleType = WGPUTextureSampleType_Float;
    textureEntries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    textureEntries[1].binding = 1;
    textureEntries[1].visibility = WGPUShaderStage_Fragment;
    textureEntries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 2;
    layoutDesc.entries = textureEntries;
    textureLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));
}

WebGpuShader WebGpuCanvasBackend::createShader(const char* code)
{
    WGPUShaderSourceWGSL source{};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code = view(code);
    WGPUShaderModuleDescriptor descriptor{};
    descriptor.nextInChain = &source.chain;
    return WebGpuShader{wgpuDeviceCreateShaderModule(context.getDevice(), &descriptor)};
}

void WebGpuCanvasBackend::setSmoothEdges(bool smooth)
{
    const uint32_t wanted = smooth ? 4 : 1; // WebGPU always allows both, and no others
    if (numSamples == wanted) {
        return;
    }
    numSamples = wanted;
    samples.reset();
    samplesView.reset();
    depth.reset();
    halos = {};
    addHalosPipeline.reset();
    canvas2d.setNumSamples(static_cast<int>(numSamples));
    for (auto& [id, effect] : effects) {
        for (auto& pipeline : effect.pipelines) {
            pipeline.reset();
        }
    }
    if (canvas3d) {
        canvas3d->setNumSamples(static_cast<int>(numSamples));
    }
}

WebGpuPipeline WebGpuCanvasBackend::createCopyPipeline(WGPUShaderModule shader, const char* fragmentFunction, const CopySettings& settings)
{
    WGPUPipelineLayoutDescriptor layoutDesc{};
    layoutDesc.bindGroupLayoutCount = settings.layouts.size();
    layoutDesc.bindGroupLayouts = settings.layouts.data();
    WebGpuPipelineLayout layout{wgpuDeviceCreatePipelineLayout(context.getDevice(), &layoutDesc)};

    WGPUBlendState blend{};
    blend.color = {WGPUBlendOperation_Add, settings.colorFactor, WGPUBlendFactor_One};
    blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};

    WGPUColorTargetState colorTarget{};
    colorTarget.format = settings.format;
    colorTarget.blend = settings.adds ? &blend : nullptr;
    colorTarget.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = view(fragmentFunction);
    fragment.targetCount = 1;
    fragment.targets = &colorTarget;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout.get();
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view("vertexMain");
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.multisample.count = settings.numSamples;
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.fragment = &fragment;
    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up halos");
    }
    return pipeline;
}

void WebGpuCanvasBackend::setNextIds(const NextIds& ids)
{
    textures.setNextId(ids.texture);
    meshes.setNextId(ids.mesh);
    nextEffectId = ids.effect;
}

void WebGpuCanvasBackend::setTarget(WGPUTextureView view, uint32_t width, uint32_t height)
{
    target = view;
    targetWidth = width;
    targetHeight = height;
}

WebGpuBindGroup WebGpuCanvasBackend::createTextureBindGroup(WGPUTextureView view, WGPUSampler sampler)
{
    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].textureView = view;
    entries[1].binding = 1;
    entries[1].sampler = sampler;
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = textureLayout.get();
    descriptor.entryCount = 2;
    descriptor.entries = entries;
    return WebGpuBindGroup{wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor)};
}

WebGpuTextureView WebGpuCanvasBackend::viewOf(TextureId texture) const
{
    return WebGpuTextureView{wgpuTextureCreateView(WebGpuLayer::get(*textures.at(texture == NoTexture ? textures.getWhite() : texture).texture), nullptr)};
}

TextureId WebGpuCanvasBackend::createTexture(int width, int height, TextureFormat format, TextureFilter filter)
{
    return textures.create(width, height, format, filter);
}

void WebGpuCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    updateSmallerCopy(id, 0, rect, pixels, bytesPerRow);
}

void WebGpuCanvasBackend::updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    textures.update(id, copy, rect, pixels, bytesPerRow);
    if (canvas3d) {
        canvas3d->textureHasChanged(id);
    }
}

void WebGpuCanvasBackend::destroyTexture(TextureId texture)
{
    std::erase_if(effectBindGroups, [texture](auto& group) { return std::ranges::find(group.first, texture) != group.first.end(); });
    canvas2d.textureIsGone(texture);
    if (canvas3d) {
        canvas3d->textureIsGone(texture);
    }
    textures.destroy(texture);
}

// ------------------------------------------------------------------ effects

void WebGpuCanvasBackend::prepareEffects()
{
    if (effectLayout) {
        return;
    }
    WGPUDevice device = context.getDevice();

    WGPUBindGroupLayoutEntry imageEntries[1 + MaxEffectImages]{};
    imageEntries[0].visibility = WGPUShaderStage_Fragment;
    imageEntries[0].sampler.type = WGPUSamplerBindingType_Filtering;
    for (uint32_t i = 1; i <= MaxEffectImages; i++) {
        imageEntries[i].binding = i;
        imageEntries[i].visibility = WGPUShaderStage_Fragment;
        imageEntries[i].texture.sampleType = WGPUTextureSampleType_Float;
        imageEntries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 1 + MaxEffectImages;
    layoutDesc.entries = imageEntries;
    effectImagesLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    // Each draw's numbers have to start at a multiple of 256 bytes
    static_assert(sizeof(CanvasEffectNumbers) % 256 == 0);
    WGPUBindGroupLayoutEntry numbersEntry{};
    numbersEntry.visibility = WGPUShaderStage_Fragment;
    numbersEntry.buffer.type = WGPUBufferBindingType_Uniform;
    numbersEntry.buffer.hasDynamicOffset = true;
    numbersEntry.buffer.minBindingSize = sizeof(CanvasEffectNumbers);
    layoutDesc.entryCount = 1;
    layoutDesc.entries = &numbersEntry;
    effectNumbersLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    const WGPUBindGroupLayout layouts[] = {effectImagesLayout.get(), effectNumbersLayout.get(), WebGpuLayer::get(canvas2d.getFrameLayout())};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 3;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    effectLayout.reset(wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc));
}

WebGpuPipeline WebGpuCanvasBackend::createEffectPipeline(const EffectPipelines& effect, TargetKind kind)
{
    WGPUVertexAttribute attributes[2]{};
    attributes[0].format = WGPUVertexFormat_Float32x2;
    attributes[0].offset = offsetof(CanvasVertex, x);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(CanvasVertex, u);
    attributes[1].shaderLocation = 1;

    WGPUVertexBufferLayout vertices{};
    vertices.stepMode = WGPUVertexStepMode_Vertex;
    vertices.arrayStride = sizeof(CanvasVertex);
    vertices.attributeCount = 2;
    vertices.attributes = attributes;

    WGPUBlendState blend{};
    if (effect.blend == EffectBlend::light) { // 2 * light * what's there
        blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_Dst, WGPUBlendFactor_Src};
        blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};
    }
    else {
        blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha};
        blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};
    }
    WGPUColorTargetState colors[2]{};
    colors[0].format = targetFormat;
    colors[0].blend = &blend;
    colors[0].writeMask = WGPUColorWriteMask_All;
    colors[1].format = HaloFormat; // stays as it is
    colors[1].blend = &blend;
    colors[1].writeMask = WGPUColorWriteMask_None;

    WGPUFragmentState fragment{};
    fragment.module = effect.shader.get();
    fragment.entryPoint = view(effect.blend == EffectBlend::light ? "mssm_lightMain" : "mssm_overMain");
    fragment.targetCount = kind == TargetKind::WithBright ? 2 : 1;
    fragment.targets = colors;

    // It goes on top of everything before it, and doesn't hide anything after it
    WGPUDepthStencilState depthState{};
    depthState.format = DepthFormat;
    depthState.depthWriteEnabled = WGPUOptionalBool_False;
    depthState.depthCompare = WGPUCompareFunction_Always;
    depthState.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depthState.stencilBack = depthState.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = effectLayout.get();
    descriptor.vertex.module = effect.shader.get();
    descriptor.vertex.entryPoint = view("mssm_vertexMain");
    descriptor.vertex.bufferCount = 1;
    descriptor.vertex.buffers = &vertices;
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.depthStencil = kind != TargetKind::OnlyColor ? &depthState : nullptr;
    descriptor.multisample.count = numSamples;
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.fragment = &fragment;

    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up drawing");
    }
    return pipeline;
}

CanvasEffect WebGpuCanvasBackend::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    prepareEffects();

    // First the program's code alone, so what's wrong after that is how it fits together with ours
    const std::string plainCode = withoutComments(code);
    WebGpuErrors ownErrors(context);
    createShader(code.c_str());
    if (auto error = ownErrors.finish()) {
        throw std::runtime_error(shaderMistake(name, *error));
    }
    if (!std::regex_search(plainCode, std::regex(R"(\bfn\s+effect\s*\()"))) {
        throw std::runtime_error("The shader " + name + " needs a function that starts with\n    fn effect(uv: vec2f) -> vec4f");
    }

    EffectPipelines effect;
    effect.blend = blend;
    WebGpuErrors functionErrors(context);
    effect.shader = createShader((code + shaders::effect).c_str());
    if (functionErrors.finish()) {
        throw std::runtime_error("In the shader " + name + ", effect has to take a vec2f and return a vec4f:\n    fn effect(uv: vec2f) -> vec4f");
    }

    WebGpuErrors pipelineErrors(context);
    effect.pipelines[0] = createEffectPipeline(effect, TargetKind::OnlyColor);
    if (auto error = pipelineErrors.finish()) {
        if (error->find("pipeline layout") == std::string::npos) {
            throw std::runtime_error("The graphics card's driver can't use the shader " + name + ". WebGPU says:\n" + *error);
        }
        throw std::runtime_error("The shader " + name + " uses something that an effect doesn't have. It can have\n"
                                 "    @group(0) @binding(0)  a sampler\n"
                                 "    @group(0) @binding(1)  to (" + std::to_string(MaxEffectImages) + "): the images, each a texture_2d<f32>\n"
                                 "    @group(1) @binding(0)  a var<uniform> with up to " + std::to_string(MaxEffectNumbers) + " numbers\n"
                                 "WebGPU says:\n" + *error);
    }

    effects.emplace(nextEffectId, std::move(effect));
    return {nextEffectId++, numImagesIn(plainCode)};
}

void WebGpuCanvasBackend::destroyEffect(EffectId effect)
{
    effects.erase(effect);
}

WGPUBindGroup WebGpuCanvasBackend::effectBindGroupOf(const CanvasTextures& ids)
{
    auto& group = effectBindGroups[ids];
    group.isInUse = true;
    if (!group.bindGroup) {
        WebGpuTextureView views[MaxEffectImages];
        WGPUBindGroupEntry entries[1 + MaxEffectImages]{};
        entries[0].sampler = smoothSampler.get();
        for (uint32_t i = 0; i < MaxEffectImages; i++) {
            views[i] = viewOf(ids[i]); // the shader doesn't have the white ones
            entries[i + 1].binding = i + 1;
            entries[i + 1].textureView = views[i].get();
        }
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = effectImagesLayout.get();
        descriptor.entryCount = 1 + MaxEffectImages;
        descriptor.entries = entries;
        group.bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
    return group.bindGroup.get();
}

void WebGpuCanvasBackend::uploadEffectNumbers(const CanvasFrame& frame)
{
    if (!effectNumbers.write(gpu, GpuBufferKind::Uniforms, frame.effectNumbers.data(), frame.effectNumbers.size() * sizeof(CanvasEffectNumbers))) {
        return;
    }
    WGPUBindGroupEntry entry{};
    entry.buffer = WebGpuLayer::get(effectNumbers.get());
    entry.size = sizeof(CanvasEffectNumbers);
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = effectNumbersLayout.get();
    descriptor.entryCount = 1;
    descriptor.entries = &entry;
    effectNumbersBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
}

void WebGpuCanvasBackend::drawEffect(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind)
{
    auto& effect = effects.at(draw.effect);
    auto& pipeline = effect.pipelines[static_cast<size_t>(kind)];
    if (!pipeline) {
        pipeline = createEffectPipeline(effect, kind);
    }
    auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
    auto numbersOffset = static_cast<uint32_t>(draw.effectNumbers * sizeof(CanvasEffectNumbers));
    wgpuRenderPassEncoderSetPipeline(pass, pipeline.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 0, effectBindGroupOf(draw.textures), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, effectNumbersBindGroup.get(), 1, &numbersOffset);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, WebGpuLayer::get(canvas2d.getFrameBindings()), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, WebGpuLayer::get(canvas2d.getVertices()), 0, frame.vertices.size() * sizeof(CanvasVertex));
    wgpuRenderPassEncoderDraw(pass, draw.vertexCount, 1, draw.firstVertex, 0);
}

MeshId WebGpuCanvasBackend::createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    return meshes.create(vertices, indices);
}

MeshId WebGpuCanvasBackend::createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    return meshes.create(vertices, indices);
}

MeshId WebGpuCanvasBackend::createSimplerMesh(MeshId original, const std::vector<uint32_t>& indices)
{
    return meshes.createSimpler(original, indices);
}

void WebGpuCanvasBackend::destroyMesh(MeshId mesh)
{
    meshes.destroy(mesh);
}

// ------------------------------------------------------------- each frame

WebGpuTexture WebGpuCanvasBackend::createTarget(WGPUTextureFormat format)
{
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {targetWidth, targetHeight, 1};
    descriptor.format = format;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = numSamples;
    return WebGpuTexture{wgpuDeviceCreateTexture(context.getDevice(), &descriptor)};
}

void WebGpuCanvasBackend::createSamples()
{
    if (samples && samplesWidth == targetWidth && samplesHeight == targetHeight) {
        return;
    }
    samples = createTarget(targetFormat);
    samplesView.reset(wgpuTextureCreateView(samples.get(), nullptr));
    samplesWidth = targetWidth;
    samplesHeight = targetHeight;
}

void WebGpuCanvasBackend::createDepth()
{
    if (depth && depthWidth == targetWidth && depthHeight == targetHeight) {
        return;
    }
    depth = createTarget(DepthFormat);
    depthView.reset(wgpuTextureCreateView(depth.get(), nullptr));
    depthWidth = targetWidth;
    depthHeight = targetHeight;
}

WebGpuCanvasBackend::HaloPicture WebGpuCanvasBackend::createHaloPicture(uint32_t width, uint32_t height, WGPUTextureFormat format)
{
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {width, height, 1};
    descriptor.format = format;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    HaloPicture picture;
    picture.texture.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    picture.view.reset(wgpuTextureCreateView(picture.texture.get(), nullptr));
    picture.bindGroup = createTextureBindGroup(picture.view.get(), smoothSampler.get());
    return picture;
}

void WebGpuCanvasBackend::prepareHalos(const CanvasFrame& frame)
{
    WGPUDevice device = context.getDevice();
    if (!shrinkPipeline) {
        WGPUBindGroupLayoutEntry entries[2]{};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Float;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].buffer.type = WGPUBufferBindingType_Uniform;
        entries[1].buffer.minBindingSize = sizeof(float);
        WGPUBindGroupLayoutDescriptor layoutDesc{};
        layoutDesc.entryCount = 2;
        layoutDesc.entries = entries;
        haloShapesLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

        WGPUBufferDescriptor strengthDesc{};
        strengthDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        strengthDesc.size = 16;
        haloStrengthBuffer.reset(wgpuDeviceCreateBuffer(device, &strengthDesc));

        haloShader = createShader(shaders::halo);
        shrinkPipeline = createCopyPipeline(haloShader.get(), "shrinkMain", {.layouts = {textureLayout.get()}, .format = HaloFormat});
        addShrunkPipeline = createCopyPipeline(haloShader.get(), "shrinkMain", {.layouts = {textureLayout.get()}, .format = HaloFormat, .adds = true});
        growPipeline = createCopyPipeline(haloShader.get(), "growMain", {.layouts = {textureLayout.get()}, .format = HaloFormat, .adds = true});
    }
    if (!addHalosPipeline) {
        // Where the frame is already bright, a halo adds less, so the sum isn't more than white
        addHalosPipeline = createCopyPipeline(haloShader.get(), "addMain",
                                              {.layouts = {textureLayout.get(), haloShapesLayout.get()}, .format = targetFormat, .adds = true,
                                               .colorFactor = WGPUBlendFactor_OneMinusDst, .numSamples = numSamples});
    }
    if (halos.pictures.empty() || halos.width != targetWidth || halos.height != targetHeight) {
        halos = {};
        halos.width = targetWidth;
        halos.height = targetHeight;
        if (numSamples > 1) {
            halos.samples = createTarget(HaloShapesFormat);
            halos.samplesView.reset(wgpuTextureCreateView(halos.samples.get(), nullptr));
        }
        uint32_t numSizes = numHaloSizes(targetHeight);
        for (uint32_t size = 0; size <= numSizes; size++) {
            halos.pictures.push_back(createHaloPicture(std::max(targetWidth >> size, 1u), std::max(targetHeight >> size, 1u),
                                                       size == 0 ? HaloShapesFormat : HaloFormat));
        }
        WGPUBindGroupEntry entries[2]{};
        entries[0].binding = 0;
        entries[0].textureView = halos.pictures[0].view.get();
        entries[1].binding = 1;
        entries[1].buffer = haloStrengthBuffer.get();
        entries[1].size = sizeof(float);
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = haloShapesLayout.get();
        descriptor.entryCount = 2;
        descriptor.entries = entries;
        halos.shapesBindGroup.reset(wgpuDeviceCreateBindGroup(device, &descriptor));
    }
    if (frame.hasBrightHalos && !halos.bright.texture) {
        if (numSamples > 1) {
            halos.brightSamples = createTarget(HaloFormat);
            halos.brightSamplesView.reset(wgpuTextureCreateView(halos.brightSamples.get(), nullptr));
        }
        halos.bright = createHaloPicture(targetWidth, targetHeight, HaloFormat);
    }
    const float strength = haloStrength(frame.glow, static_cast<uint32_t>(halos.pictures.size() - 1));
    wgpuQueueWriteBuffer(context.getQueue(), haloStrengthBuffer.get(), 0, &strength, sizeof(strength));
}

void WebGpuCanvasBackend::draw2d(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind)
{
    if (draw.effect != NoEffect) {
        drawEffect(pass, frame, draw, kind);
        return;
    }
    WebGpuPass gpuPass(pass);
    canvas2d.draw(gpuPass, frame, draw, kind, targetWidth, targetHeight);
}

void WebGpuCanvasBackend::fillTexture(WGPUCommandEncoder encoder, WGPUTextureView to, WGPURenderPipeline pipeline, WGPUBindGroup from, bool adds)
{
    WGPURenderPassColorAttachment color{};
    color.view = to;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = adds ? WGPULoadOp_Load : WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    wgpuRenderPassEncoderSetPipeline(pass.get(), pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, from, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass.get(), 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pass.get());
}

namespace {

TargetKind targetKindOf(const CanvasFrame& frame)
{
    return frame.draws3d.empty() ? TargetKind::OnlyColor
           : frame.hasBrightHalos ? TargetKind::WithBright : TargetKind::WithDepth;
}

} // namespace

// All of the 3D shapes, and this many of the 2D draws
void WebGpuCanvasBackend::drawShapes(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t numDraws2d)
{
    WebGpuPass gpuPass(pass);
    if (!frame.draws3d.empty()) {
        canvas3d->setInstances(gpuPass);
    }
    const TargetKind kind = targetKindOf(frame);
    size_t next3d = 0;
    for (size_t i = 0; i <= numDraws2d; i++) {
        while (next3d < frame.draws3d.size() && frame.draws3d[next3d].draws2dBefore <= i) {
            canvas3d->draw(gpuPass, frame, next3d, kind, targetWidth, targetHeight);
            next3d++;
        }
        if (i < numDraws2d) {
            draw2d(pass, frame, frame.draws[i], kind);
        }
    }
}

// After the 3D shapes are drawn, and before the 2D shapes on top of them
void WebGpuCanvasBackend::makeHalos(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    WGPURenderPassColorAttachment color{};
    color.view = halos.samples ? halos.samplesView.get() : halos.pictures[0].view.get();
    color.resolveTarget = halos.samples ? halos.pictures[0].view.get() : nullptr;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = halos.samples ? WGPUStoreOp_Discard : WGPUStoreOp_Store;

    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = depthView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Load;
    depthAttachment.depthStoreOp = WGPUStoreOp_Discard;

    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    descriptor.depthStencilAttachment = &depthAttachment;

    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    WebGpuPass gpuPass(pass.get());
    canvas3d->setInstances(gpuPass);
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        if (frame.draws3d[i].hasHalo) {
            canvas3d->draw(gpuPass, frame, i, TargetKind::WithDepth, targetWidth, targetHeight, true);
        }
    }
    wgpuRenderPassEncoderEnd(pass.get());

    auto& pictures = halos.pictures;
    for (size_t i = 1; i < pictures.size(); i++) {
        fillTexture(encoder, pictures[i].view.get(), shrinkPipeline.get(), pictures[i - 1].bindGroup.get());
        if (i == 1 && frame.hasBrightHalos) {
            fillTexture(encoder, pictures[1].view.get(), addShrunkPipeline.get(), halos.bright.bindGroup.get(), true);
        }
    }
    for (size_t i = pictures.size() - 1; i > 1; i--) {
        fillTexture(encoder, pictures[i - 1].view.get(), growPipeline.get(), pictures[i].bindGroup.get(), true);
    }
}

void WebGpuCanvasBackend::measureDrawing()
{
    if (!timer && context.canMeasureDrawing()) {
        timer.emplace(context);
    }
}

void WebGpuCanvasBackend::draw(const CanvasFrame& frame)
{
    if (!target) {
        return;
    }
    setSmoothEdges(frame.smoothEdges);
    if (frame.smoothEdges) {
        createSamples();
    }
    canvas2d.upload(frame);
    uploadEffectNumbers(frame);

    bool has3d = !frame.draws3d.empty();
    if (has3d) {
        if (!canvas3d) {
            canvas3d.emplace(gpu, textures, meshes);
            canvas3d->setNumSamples(static_cast<int>(numSamples));
        }
        createDepth();
        canvas3d->prepare(frame, targetKindOf(frame), targetWidth, targetHeight);
    }
    const bool hasHalos = frame.glow > 0; // only ever with 3D
    if (hasHalos) {
        prepareHalos(frame);
    }

    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};
    if (timer) {
        timer->start(encoder.get());
    }
    if (has3d) {
        gpu.setEncoder(encoder.get());
        canvas3d->drawBefore(frame);
        gpu.setEncoder(nullptr);
    }

    WGPURenderPassColorAttachment colors[2]{};
    auto& color = colors[0];
    color.view = frame.smoothEdges ? samplesView.get() : target;
    color.resolveTarget = frame.smoothEdges && !hasHalos ? target : nullptr;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = frame.smoothEdges && !hasHalos ? WGPUStoreOp_Discard : WGPUStoreOp_Store; // of the samples, only the result in target is needed
    color.clearValue = {frame.background.rD(), frame.background.gD(), frame.background.bD(), 1.0};

    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = depthView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = hasHalos ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
    depthAttachment.depthClearValue = 1.0f;

    WGPURenderPassDescriptor descriptor{};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = colors;
    descriptor.depthStencilAttachment = has3d ? &depthAttachment : nullptr;
    if (frame.hasBrightHalos) {
        auto& bright = colors[1];
        bright.view = frame.smoothEdges ? halos.brightSamplesView.get() : halos.bright.view.get();
        bright.resolveTarget = frame.smoothEdges ? halos.bright.view.get() : nullptr;
        bright.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        bright.loadOp = WGPULoadOp_Clear;
        bright.storeOp = frame.smoothEdges ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        descriptor.colorAttachmentCount = 2;
    }

    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder.get(), &descriptor)};
    drawShapes(pass.get(), frame, hasHalos ? frame.numDrawsUnder3d() : frame.draws.size());
    wgpuRenderPassEncoderEnd(pass.get());
    pass.reset();

    if (hasHalos) {
        makeHalos(encoder.get(), frame);

        // Go on where the first pass stopped
        color.loadOp = WGPULoadOp_Load;
        color.storeOp = frame.smoothEdges ? WGPUStoreOp_Discard : WGPUStoreOp_Store;
        color.resolveTarget = frame.smoothEdges ? target : nullptr;
        descriptor.colorAttachmentCount = 1;
        descriptor.depthStencilAttachment = nullptr;
        pass.reset(wgpuCommandEncoderBeginRenderPass(encoder.get(), &descriptor));
        wgpuRenderPassEncoderSetPipeline(pass.get(), addHalosPipeline.get());
        wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, halos.pictures[1].bindGroup.get(), 0, nullptr);
        wgpuRenderPassEncoderSetBindGroup(pass.get(), 1, halos.shapesBindGroup.get(), 0, nullptr);
        wgpuRenderPassEncoderDraw(pass.get(), 3, 1, 0, 0);
        for (size_t i = frame.numDrawsUnder3d(); i < frame.draws.size(); i++) {
            draw2d(pass.get(), frame, frame.draws[i], TargetKind::OnlyColor);
        }
        wgpuRenderPassEncoderEnd(pass.get());
        pass.reset();
    }

    if (timer) {
        timer->finish(encoder.get());
    }
    WebGpuCommandBuffer commands{wgpuCommandEncoderFinish(encoder.get(), nullptr)};
    WGPUCommandBuffer commandList = commands.get();
    if (context.isLost()) {
        return;
    }
    wgpuQueueSubmit(context.getQueue(), 1, &commandList);
    if (timer) {
        timer->wasSubmitted();
    }

    canvas2d.finishFrame();
    std::erase_if(effectBindGroups, [](auto& group) { return !std::exchange(group.second.isInUse, false); });
}

} // namespace mssm
