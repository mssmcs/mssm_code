#include "webgpu_canvas_backend.h"

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <optional>
#include <regex>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

#include "gpushaders.h"

namespace mssm {

namespace {

constexpr WGPUTextureFormat DepthFormat = WGPUTextureFormat_Depth32Float;
constexpr WGPUTextureFormat OcclusionFormat = WGPUTextureFormat_R8Unorm;
constexpr WGPUTextureFormat BlurredSkyFormat = WGPUTextureFormat_RGBA16Float; // a sky can be brighter than white
constexpr WGPUTextureFormat HaloShapesFormat = WGPUTextureFormat_RGBA8Unorm;
constexpr WGPUTextureFormat HaloFormat = WGPUTextureFormat_RGBA16Float; // halos fade out over many pixels

// Keeps floors sharp that are seen from a low angle. More than this hardly looks better.
constexpr uint16_t MaxAnisotropy = 8;

// The same as Settings in the shader. WebGPU puts each vec3f and matrix at a multiple of 16
// bytes, and each draw's settings at a multiple of 256.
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
    float haze;
    float hazeFall;
    alignas(16) float background[3];
    alignas(16) mat4x4 lightViews[6];
};
// The same as Occlusion in the shader
struct OcclusionSettings {
    mat4x4 toPlace;
    float distance;
    float strength;
    float scale;
    float unused;
};

constexpr uint64_t SettingsSize = offsetof(Settings3d, lightViews) + sizeof(Settings3d::lightViews);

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

    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.addressModeU = WGPUAddressMode_Repeat;
    samplerDesc.addressModeV = WGPUAddressMode_Repeat;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Linear;
    samplerDesc.lodMaxClamp = 32; // the others only use the texture's own size
    samplerDesc.maxAnisotropy = MaxAnisotropy;
    repeatingSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));

    WGPUBindGroupLayoutEntry frameEntries[2]{};
    frameEntries[0].binding = 0;
    frameEntries[0].visibility = WGPUShaderStage_Vertex;
    frameEntries[0].buffer.type = WGPUBufferBindingType_Uniform;
    frameEntries[1].binding = 1;
    frameEntries[1].visibility = WGPUShaderStage_Vertex;
    frameEntries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    frameEntries[1].buffer.minBindingSize = sizeof(CanvasEllipse);
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 2;
    layoutDesc.entries = frameEntries;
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

    WGPUBindGroupLayoutEntry entries2d[2 * MaxCanvasTextures]{};
    for (uint32_t i = 0; i < MaxCanvasTextures; i++) {
        entries2d[i] = textureEntries[0];
        entries2d[i].binding = i;
        entries2d[MaxCanvasTextures + i] = textureEntries[1];
        entries2d[MaxCanvasTextures + i].binding = MaxCanvasTextures + i;
    }
    layoutDesc.entryCount = 2 * MaxCanvasTextures;
    layoutDesc.entries = entries2d;
    texturesLayout2d.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    const WGPUBindGroupLayout layouts[] = {frameLayout.get(), texturesLayout2d.get()};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 2;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    layout2d.reset(wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc));

    shader2d = createShader(shaders::canvas2d);
    pipeline2d = createPipeline2d(TargetKind::OnlyColor);

    WGPUBufferDescriptor sizeDesc{};
    sizeDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    sizeDesc.size = 2 * sizeof(float);
    canvasSize.reset(wgpuDeviceCreateBuffer(device, &sizeDesc));

    white = createTexture(1, 1, TextureFormat::RGBA, TextureFilter::Sharp);
    updateTexture(white, {0, 0, 1, 1}, &WHITE, sizeof(Color));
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

WebGpuPipeline WebGpuCanvasBackend::createPipeline(std::span<const WGPUVertexBufferLayout> buffers, WGPUShaderModule shader,
                                                   WGPUPipelineLayout layout, const char* vertexFunction, const char* fragmentFunction,
                                                   WGPUPrimitiveTopology topology, TargetKind kind, bool is3d, EffectBlend blendMode, bool isHalo, bool isCutOut)
{
    WGPUBlendState blend{};
    blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha};
    blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};
    if (blendMode == EffectBlend::light) { // 2 * light * what's there
        blend.color = {WGPUBlendOperation_Add, WGPUBlendFactor_Dst, WGPUBlendFactor_Src};
        blend.alpha = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};
    }

    WGPUColorTargetState colorTarget{};
    colorTarget.format = isHalo ? HaloShapesFormat : targetFormat;
    colorTarget.blend = &blend;
    colorTarget.writeMask = WGPUColorWriteMask_All;

    if (isCutOut && !isHalo) {
        // Its alpha only says how much of the pixel it covers
        colorTarget.blend = nullptr;
        colorTarget.writeMask = WGPUColorWriteMask_Red | WGPUColorWriteMask_Green | WGPUColorWriteMask_Blue;
    }

    // 2D shapes and lines leave the second one as it is
    const bool isLines = topology == WGPUPrimitiveTopology_LineList; // these have no front
    WGPUColorTargetState colorTargets[2] = {colorTarget, colorTarget};
    colorTargets[1].format = HaloFormat;
    colorTargets[1].writeMask = is3d && !isLines ? WGPUColorWriteMask_All : WGPUColorWriteMask_None;

    WGPUFragmentState fragment{};
    fragment.module = shader;
    fragment.entryPoint = view(fragmentFunction);
    fragment.targetCount = kind == TargetKind::WithBright ? 2 : 1;
    fragment.targets = colorTargets;

    // 2D shapes go on top of everything before them, and don't hide anything after them
    WGPUDepthStencilState depthState{};
    depthState.format = DepthFormat;
    depthState.depthWriteEnabled = is3d && !isHalo ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    depthState.depthCompare = is3d ? WGPUCompareFunction_LessEqual : WGPUCompareFunction_Always;
    depthState.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depthState.stencilBack = depthState.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout;
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view(vertexFunction);
    descriptor.vertex.bufferCount = buffers.size();
    descriptor.vertex.buffers = buffers.data();
    descriptor.primitive.topology = topology;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = is3d && !isLines && !isCutOut ? WGPUCullMode_Back : WGPUCullMode_None;
    descriptor.depthStencil = kind != TargetKind::OnlyColor ? &depthState : nullptr;
    descriptor.multisample.count = numSamples;
    descriptor.multisample.mask = 0xFFFFFFFF;
    descriptor.multisample.alphaToCoverageEnabled = isCutOut && !isHalo && numSamples > 1;
    descriptor.fragment = &fragment;

    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up drawing");
    }
    return pipeline;
}

WebGpuPipeline WebGpuCanvasBackend::createPipeline2d(TargetKind kind)
{
    static_assert(sizeof(Color) == 4, "the shader reads a color as 4 bytes");

    WGPUVertexAttribute attributes[4]{};
    attributes[0].format = WGPUVertexFormat_Float32x2;
    attributes[0].offset = offsetof(CanvasVertex, x);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(CanvasVertex, u);
    attributes[1].shaderLocation = 1;
    attributes[2].format = WGPUVertexFormat_Unorm8x4;
    attributes[2].offset = offsetof(CanvasVertex, color);
    attributes[2].shaderLocation = 2;
    attributes[3].format = WGPUVertexFormat_Uint32;
    attributes[3].offset = offsetof(CanvasVertex, kind);
    attributes[3].shaderLocation = 3;

    WGPUVertexBufferLayout vertices{};
    vertices.stepMode = WGPUVertexStepMode_Vertex;
    vertices.arrayStride = sizeof(CanvasVertex);
    vertices.attributeCount = 4;
    vertices.attributes = attributes;

    return createPipeline({&vertices, 1}, shader2d.get(), layout2d.get(), "vertexMain", "fragmentMain",
                          WGPUPrimitiveTopology_TriangleList, kind, false);
}

void WebGpuCanvasBackend::prepare3d()
{
    if (pipelines3d.triangles) {
        return;
    }
    WGPUDevice device = context.getDevice();

    WGPUBindGroupLayoutEntry entries[6]{};
    entries[0].binding = 0;
    entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    entries[0].buffer.type = WGPUBufferBindingType_Uniform;
    entries[0].buffer.hasDynamicOffset = true;
    entries[0].buffer.minBindingSize = SettingsSize;
    entries[1].binding = 1;
    entries[1].visibility = WGPUShaderStage_Vertex;
    entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    entries[1].buffer.minBindingSize = sizeof(BoneMatrix);
    entries[2].binding = 2;
    entries[2].visibility = WGPUShaderStage_Fragment;
    entries[2].texture.sampleType = WGPUTextureSampleType_Depth;
    entries[2].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[3].binding = 3;
    entries[3].visibility = WGPUShaderStage_Fragment;
    entries[3].sampler.type = WGPUSamplerBindingType_Comparison;
    entries[4].binding = 4;
    entries[4].visibility = WGPUShaderStage_Fragment;
    entries[4].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    entries[4].buffer.minBindingSize = sizeof(CanvasLight);
    entries[5].binding = 5;
    entries[5].visibility = WGPUShaderStage_Fragment;
    entries[5].texture.sampleType = WGPUTextureSampleType_Float;
    entries[5].texture.viewDimension = WGPUTextureViewDimension_2D;
    WGPUBindGroupLayoutDescriptor layoutDesc{};
    layoutDesc.entryCount = 6;
    layoutDesc.entries = entries;
    settingsLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));
    layoutDesc.entryCount = 2; // the shadow map and openness can't be read before they are drawn
    casterLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    WGPUSamplerDescriptor samplerDesc{};
    samplerDesc.addressModeU = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeV = WGPUAddressMode_ClampToEdge;
    samplerDesc.addressModeW = WGPUAddressMode_ClampToEdge;
    samplerDesc.magFilter = WGPUFilterMode_Linear;
    samplerDesc.minFilter = WGPUFilterMode_Linear;
    samplerDesc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    samplerDesc.maxAnisotropy = 1;
    samplerDesc.compare = WGPUCompareFunction_GreaterEqual; // nearer is larger
    shadowSampler.reset(wgpuDeviceCreateSampler(device, &samplerDesc));
    createShadowMap(1, 1); // most programs don't need more

    constexpr uint32_t NumMaps = std::tuple_size_v<decltype(CanvasMaps{}.all())>;
    WGPUBindGroupLayoutEntry mapEntries[NumMaps]{};
    for (uint32_t i = 0; i < NumMaps; i++) {
        mapEntries[i].binding = i;
        mapEntries[i].visibility = WGPUShaderStage_Fragment;
        mapEntries[i].texture.sampleType = WGPUTextureSampleType_Float;
        mapEntries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    layoutDesc.entryCount = NumMaps;
    layoutDesc.entries = mapEntries;
    mapsLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

    layoutDesc.entryCount = 2;
    skyLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));
    WebGpuTextureView whiteView{wgpuTextureCreateView(textures.at(white).texture.get(), nullptr)};
    noSky = createSkyBindGroup(whiteView.get(), whiteView.get()); // the shader doesn't read it
    occlusionPictures.opennessView = std::move(whiteView);        // nor this, until there is some

    const WGPUBindGroupLayout layouts[] = {settingsLayout.get(), textureLayout.get(), mapsLayout.get(), skyLayout.get()};
    WGPUPipelineLayoutDescriptor pipelineLayoutDesc{};
    pipelineLayoutDesc.bindGroupLayoutCount = 4;
    pipelineLayoutDesc.bindGroupLayouts = layouts;
    layout3d.reset(wgpuDeviceCreatePipelineLayout(device, &pipelineLayoutDesc));

    shader3d = createShader(shaders::scene);
    WebGpuShader copyShader = createShader(shaders::copy);
    const CopySettings copies{.layouts = {textureLayout.get()}, .format = WGPUTextureFormat_RGBA8Unorm};
    copyPipeline = createCopyPipeline(copyShader.get(), "copyMain", copies);
    blurPipeline = createCopyPipeline(copyShader.get(), "blurMain", {.layouts = {textureLayout.get()}, .format = BlurredSkyFormat});
    createPipelines3d(TargetKind::WithDepth);
}

namespace {

// How the vertices and instances of 3D shapes are laid out
struct VertexBuffers3d {
    WGPUVertexAttribute    attributes[6]{};
    WGPUVertexAttribute    instanceAttributes[8]{};
    WGPUVertexBufferLayout plain[2]{};
    WGPUVertexBufferLayout skinned[2]{}; // for meshes with bones

    VertexBuffers3d()
    {
        attributes[0].format = WGPUVertexFormat_Float32x3;
        attributes[0].offset = offsetof(Vertex3dUV, pos);
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x3;
        attributes[1].offset = offsetof(Vertex3dUV, normal);
        attributes[1].shaderLocation = 1;
        attributes[2].format = WGPUVertexFormat_Float32x2;
        attributes[2].offset = offsetof(Vertex3dUV, uv);
        attributes[2].shaderLocation = 2;
        attributes[3].format = WGPUVertexFormat_Float32x4;
        attributes[3].offset = offsetof(Vertex3dUV, color);
        attributes[3].shaderLocation = 3;

        WGPUVertexBufferLayout vertices{};
        vertices.stepMode = WGPUVertexStepMode_Vertex;
        vertices.arrayStride = sizeof(Vertex3dUV);
        vertices.attributeCount = 4;
        vertices.attributes = attributes;

        // A vertex with bones starts with an ordinary one
        static_assert(offsetof(SkinnedVertex, corner) == 0);
        attributes[4].format = WGPUVertexFormat_Uint16x4;
        attributes[4].offset = offsetof(SkinnedVertex, bones);
        attributes[4].shaderLocation = 4;
        attributes[5].format = WGPUVertexFormat_Float32x4;
        attributes[5].offset = offsetof(SkinnedVertex, weights);
        attributes[5].shaderLocation = 5;

        WGPUVertexBufferLayout skinnedVertices = vertices;
        skinnedVertices.arrayStride = sizeof(SkinnedVertex);
        skinnedVertices.attributeCount = 6;

        for (uint32_t column = 0; column < 4; column++) {
            instanceAttributes[column].format = WGPUVertexFormat_Float32x4;
            instanceAttributes[column].offset = offsetof(CanvasInstance, model) + column * sizeof(vec4);
            instanceAttributes[column].shaderLocation = 6 + column;
        }
        instanceAttributes[4].format = WGPUVertexFormat_Unorm8x4;
        instanceAttributes[4].offset = offsetof(CanvasInstance, tint);
        instanceAttributes[4].shaderLocation = 10;
        static_assert(offsetof(CanvasInstance, halo) == offsetof(CanvasInstance, glows) + sizeof(float));
        instanceAttributes[5].format = WGPUVertexFormat_Float32x2;
        instanceAttributes[5].offset = offsetof(CanvasInstance, glows);
        instanceAttributes[5].shaderLocation = 11;
        instanceAttributes[6].format = WGPUVertexFormat_Uint32;
        instanceAttributes[6].offset = offsetof(CanvasInstance, firstBone);
        instanceAttributes[6].shaderLocation = 12;
        static_assert(offsetof(CanvasInstance, metal) == offsetof(CanvasInstance, roughness) + sizeof(float));
        static_assert(offsetof(CanvasInstance, cutOut) == offsetof(CanvasInstance, metal) + sizeof(float));
        instanceAttributes[7].format = WGPUVertexFormat_Float32x3;
        instanceAttributes[7].offset = offsetof(CanvasInstance, roughness);
        instanceAttributes[7].shaderLocation = 13;

        WGPUVertexBufferLayout instances{};
        instances.stepMode = WGPUVertexStepMode_Instance;
        instances.arrayStride = sizeof(CanvasInstance);
        instances.attributeCount = 8;
        instances.attributes = instanceAttributes;

        plain[0] = vertices;
        plain[1] = instances;
        skinned[0] = skinnedVertices;
        skinned[1] = instances;
    }
    VertexBuffers3d(const VertexBuffers3d&) = delete; // the layouts point to the attributes
    VertexBuffers3d& operator=(const VertexBuffers3d&) = delete;
};

} // namespace

void WebGpuCanvasBackend::createPipelines3d(TargetKind kind)
{
    const VertexBuffers3d layouts;
    const auto& buffers = layouts.plain;
    const auto& skinnedBuffers = layouts.skinned;
    const char* triangleFunction = kind == TargetKind::WithBright ? "brightTriangleMain" : "triangleMain";
    auto& pipelines = kind == TargetKind::WithBright ? brightPipelines3d : pipelines3d;
    pipelines.shapes2d = createPipeline2d(kind);
    pipelines.lines = createPipeline(buffers, shader3d.get(), layout3d.get(), "lineVertexMain", "lineMain", WGPUPrimitiveTopology_LineList, kind, true);
    pipelines.triangles = createPipeline(buffers, shader3d.get(), layout3d.get(), "vertexMain", triangleFunction, WGPUPrimitiveTopology_TriangleList, kind, true);
    pipelines.skinned = createPipeline(skinnedBuffers, shader3d.get(), layout3d.get(), "skinnedVertexMain", triangleFunction, WGPUPrimitiveTopology_TriangleList, kind, true);
    if (kind == TargetKind::WithBright) {
        return;
    }
    haloPipeline = createPipeline(buffers, shader3d.get(), layout3d.get(), "vertexMain", "haloMain", WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, true);
    skinnedHaloPipeline = createPipeline(skinnedBuffers, shader3d.get(), layout3d.get(), "skinnedVertexMain", "haloMain", WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, true);
    if (!casterPipeline) { // these don't depend on the number of samples
        // The back of a shape blocks light too, and in the shadow map, nearer is larger
        casterPipeline = createDepthPipeline(buffers, shader3d.get(), "shadowVertexMain", WGPUCullMode_None, WGPUCompareFunction_Greater);
        skinnedCasterPipeline = createDepthPipeline(skinnedBuffers, shader3d.get(), "skinnedShadowVertexMain", WGPUCullMode_None, WGPUCompareFunction_Greater);
        occluderPipeline = createDepthPipeline(buffers, shader3d.get(), "shadowVertexMain", WGPUCullMode_Back, WGPUCompareFunction_Less);
        skinnedOccluderPipeline = createDepthPipeline(skinnedBuffers, shader3d.get(), "skinnedShadowVertexMain", WGPUCullMode_Back, WGPUCompareFunction_Less);
    }
}

// Most programs have no cut-outs, so these wait until there are some
void WebGpuCanvasBackend::prepareCutOuts(const CanvasFrame& frame)
{
    auto isCutOut = [](const CanvasDraw3d& draw) { return draw.isCutOut; };
    auto isCaster = [](const CanvasCaster& caster) { return caster.cutOutTexture != NoTexture; };
    const bool hasCasters = std::ranges::any_of(frame.shadows.casters, isCaster);
    if (!hasCasters && std::ranges::none_of(frame.draws3d, isCutOut)) {
        return;
    }
    const VertexBuffers3d layouts;
    auto create = [&](CutOutPipelines::Pair& pair, const char* fragmentFunction, TargetKind kind, bool isHalo) {
        if (!pair.plain) {
            pair.plain = createPipeline(layouts.plain, shader3d.get(), layout3d.get(), "vertexMain", fragmentFunction,
                                        WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, isHalo, true);
            pair.skinned = createPipeline(layouts.skinned, shader3d.get(), layout3d.get(), "skinnedVertexMain", fragmentFunction,
                                          WGPUPrimitiveTopology_TriangleList, kind, true, EffectBlend::over, isHalo, true);
        }
    };
    if (frame.hasBrightHalos) {
        create(cutOuts.bright, "brightCutOutMain", TargetKind::WithBright, false);
    }
    else {
        create(cutOuts.triangles, "cutOutMain", TargetKind::WithDepth, false);
    }
    if (frame.glow > 0) {
        create(cutOuts.halos, "haloMain", TargetKind::WithDepth, true);
    }

    auto createDepths = [&](CutOutPipelines::Pair& pair, WGPUCompareFunction nearer) {
        if (!pair.plain) {
            pair.plain = createDepthPipeline(layouts.plain, shader3d.get(), "cutOutShadowVertexMain", WGPUCullMode_None, nearer, "cutOutShadowMain");
            pair.skinned = createDepthPipeline(layouts.skinned, shader3d.get(), "skinnedCutOutShadowVertexMain", WGPUCullMode_None, nearer, "cutOutShadowMain");
        }
    };
    if (hasCasters) {
        createDepths(cutOuts.casters, WGPUCompareFunction_Greater);
    }
    if (frame.occlusion.distance > 0) {
        createDepths(cutOuts.occluders, WGPUCompareFunction_Less);
    }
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
    pipeline2d = createPipeline2d(TargetKind::OnlyColor);
    for (auto& [id, effect] : effects) {
        for (auto& pipeline : effect.pipelines) {
            pipeline.reset();
        }
    }
    brightPipelines3d = {};
    cutOuts.triangles = {};
    cutOuts.bright = {};
    cutOuts.halos = {};
    if (pipelines3d.triangles) {
        createPipelines3d(TargetKind::WithDepth);
    }
}

void WebGpuCanvasBackend::createShadowMap(uint32_t width, uint32_t height)
{
    // A new one is 0 everywhere, which is as far away as possible
    WGPUTextureDescriptor descriptor{};
    descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size = {width, height, 1};
    descriptor.format = DepthFormat;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    shadowMap.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    shadowMapView.reset(wgpuTextureCreateView(shadowMap.get(), nullptr));
    shadowMapWidth = width;
    shadowMapHeight = height;
}

WebGpuPipeline WebGpuCanvasBackend::createDepthPipeline(std::span<const WGPUVertexBufferLayout> buffers, WGPUShaderModule shader, const char* vertexFunction,
                                                        WGPUCullMode hides, WGPUCompareFunction nearer, const char* fragmentFunction)
{
    const WGPUBindGroupLayout layouts[] = {casterLayout.get(), textureLayout.get()};
    WGPUPipelineLayoutDescriptor layoutDesc{};
    layoutDesc.bindGroupLayoutCount = fragmentFunction ? 2 : 1;
    layoutDesc.bindGroupLayouts = layouts;
    WebGpuPipelineLayout layout{wgpuDeviceCreatePipelineLayout(context.getDevice(), &layoutDesc)};

    WGPUDepthStencilState depthState{};
    depthState.format = DepthFormat;
    depthState.depthWriteEnabled = WGPUOptionalBool_True;
    depthState.depthCompare = nearer;
    depthState.stencilFront = {WGPUCompareFunction_Always, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep, WGPUStencilOperation_Keep};
    depthState.stencilBack = depthState.stencilFront;

    WGPURenderPipelineDescriptor descriptor{};
    descriptor.layout = layout.get();
    descriptor.vertex.module = shader;
    descriptor.vertex.entryPoint = view(vertexFunction);
    descriptor.vertex.bufferCount = buffers.size();
    descriptor.vertex.buffers = buffers.data();
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.cullMode = hides;
    descriptor.depthStencil = &depthState;
    descriptor.multisample.count = 1;
    descriptor.multisample.mask = 0xFFFFFFFF;
    WGPUFragmentState fragment{};
    if (fragmentFunction) {
        fragment.module = shader;
        fragment.entryPoint = view(fragmentFunction);
        descriptor.fragment = &fragment;
    }
    WebGpuPipeline pipeline{wgpuDeviceCreateRenderPipeline(context.getDevice(), &descriptor)};
    if (!pipeline) {
        throw std::runtime_error("WebGPU: could not set up depths for 3D");
    }
    return pipeline;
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
        throw std::runtime_error("WebGPU: could not set up textures for 3D");
    }
    return pipeline;
}

void WebGpuCanvasBackend::setNextIds(const NextIds& ids)
{
    nextTextureId = ids.texture;
    nextMeshId = ids.mesh;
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
    switch (format) {
    case TextureFormat::Alpha: descriptor.format = WGPUTextureFormat_R8Unorm; break;
    case TextureFormat::RGBA: descriptor.format = WGPUTextureFormat_RGBA8Unorm; break;
    case TextureFormat::Bright: descriptor.format = WGPUTextureFormat_RGB9E5Ufloat; break;
    }
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    if (format == TextureFormat::RGBA) {
        descriptor.usage |= WGPUTextureUsage_RenderAttachment; // for the smaller copies
    }
    if (format != TextureFormat::Alpha) {
        descriptor.mipLevelCount = numTextureSizes(descriptor.size.width, descriptor.size.height);
    }

    Texture texture;
    texture.format = format;
    texture.numSizes = descriptor.mipLevelCount;
    texture.texture.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
    WebGpuTextureView textureView{wgpuTextureCreateView(texture.texture.get(), nullptr)};

    texture.isSharp = filter == TextureFilter::Sharp;
    if (format != TextureFormat::Alpha) {
        texture.repeatingBindGroup = createTextureBindGroup(textureView.get(), repeatingSampler.get());
    }

    textures.emplace(nextTextureId, std::move(texture));
    return nextTextureId++;
}

void WebGpuCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    textures.at(id).hasOldCopies = textures.at(id).format == TextureFormat::RGBA;
    updateSmallerCopy(id, 0, rect, pixels, bytesPerRow);
}

void WebGpuCanvasBackend::updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    auto& texture = textures.at(id);
    texture.hasOldBlur = true;
    int bytesPerPixel = texture.format == TextureFormat::Alpha ? 1 : 4;

    WGPUTexelCopyTextureInfo destination{};
    destination.texture = texture.texture.get();
    destination.mipLevel = static_cast<uint32_t>(copy);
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
    std::erase_if(mapsBindGroups, [texture](auto& group) { return group.first.has(texture); });
    auto hasTexture = [texture](auto& group) { return std::ranges::find(group.first, texture) != group.first.end(); };
    std::erase_if(bindGroups2d, hasTexture);
    std::erase_if(effectBindGroups, hasTexture);
    textures.erase(texture);
}

WGPUBindGroup WebGpuCanvasBackend::bindGroupOf(const CanvasTextures& ids)
{
    auto& group = bindGroups2d[ids];
    group.isInUse = true;
    if (!group.bindGroup) {
        WebGpuTextureView views[MaxCanvasTextures];
        WGPUBindGroupEntry entries[2 * MaxCanvasTextures]{};
        for (uint32_t i = 0; i < MaxCanvasTextures; i++) {
            auto found = textures.find(ids[i]);
            auto& texture = found == textures.end() ? textures.at(white) : found->second; // the shader doesn't read the white ones
            views[i].reset(wgpuTextureCreateView(texture.texture.get(), nullptr));
            entries[i].binding = i;
            entries[i].textureView = views[i].get();
            entries[MaxCanvasTextures + i].binding = MaxCanvasTextures + i;
            entries[MaxCanvasTextures + i].sampler = texture.isSharp ? sharpSampler.get() : smoothSampler.get();
        }
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = texturesLayout2d.get();
        descriptor.entryCount = 2 * MaxCanvasTextures;
        descriptor.entries = entries;
        group.bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
    return group.bindGroup.get();
}

WGPUBindGroup WebGpuCanvasBackend::bindGroupOf(const CanvasMaps& maps)
{
    auto& bindGroup = mapsBindGroups[maps];
    if (!bindGroup) {
        const auto ids = maps.all();
        std::array<WebGpuTextureView, ids.size()> views;
        std::array<WGPUBindGroupEntry, ids.size()> entries{};
        for (uint32_t i = 0; i < ids.size(); i++) {
            auto& texture = textures.at(ids[i] == NoTexture ? white : ids[i]); // the shader doesn't read the white ones
            views[i].reset(wgpuTextureCreateView(texture.texture.get(), nullptr));
            entries[i].binding = i;
            entries[i].textureView = views[i].get();
        }
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = mapsLayout.get();
        descriptor.entryCount = entries.size();
        descriptor.entries = entries.data();
        bindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
    return bindGroup.get();
}

WebGpuBindGroup WebGpuCanvasBackend::createSkyBindGroup(WGPUTextureView sky, WGPUTextureView blurred)
{
    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].textureView = sky;
    entries[1].binding = 1;
    entries[1].textureView = blurred;
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = skyLayout.get();
    descriptor.entryCount = 2;
    descriptor.entries = entries;
    return WebGpuBindGroup{wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor)};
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

    const WGPUBindGroupLayout layouts[] = {effectImagesLayout.get(), effectNumbersLayout.get(), frameLayout.get()};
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

    return createPipeline({&vertices, 1}, effect.shader.get(), effectLayout.get(), "mssm_vertexMain",
                          effect.blend == EffectBlend::light ? "mssm_lightMain" : "mssm_overMain",
                          WGPUPrimitiveTopology_TriangleList, kind, false, effect.blend);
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
            auto& texture = textures.at(ids[i] == NoTexture ? white : ids[i]); // the shader doesn't have the white ones
            views[i].reset(wgpuTextureCreateView(texture.texture.get(), nullptr));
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
    if (!upload(effectNumbersBuffer, WGPUBufferUsage_Uniform, frame.effectNumbers.data(), frame.effectNumbers.size() * sizeof(CanvasEffectNumbers))) {
        return;
    }
    WGPUBindGroupEntry entry{};
    entry.buffer = effectNumbersBuffer.buffer.get();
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
    wgpuRenderPassEncoderSetBindGroup(pass, 2, frameBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer.buffer.get(), 0, frame.vertices.size() * sizeof(CanvasVertex));
    wgpuRenderPassEncoderDraw(pass, draw.vertexCount, 1, draw.firstVertex, 0);
}

WebGpuBuffer WebGpuCanvasBackend::createBuffer(WGPUBufferUsage usage, const void* data, uint64_t numBytes)
{
    WGPULimits limits{};
    wgpuDeviceGetLimits(context.getDevice(), &limits);
    if (numBytes > limits.maxBufferSize) {
        throw std::runtime_error("WebGPU: a mesh is too large for this GPU");
    }
    WGPUBufferDescriptor descriptor{};
    descriptor.usage = usage | WGPUBufferUsage_CopyDst;
    descriptor.size = numBytes;
    WebGpuBuffer buffer{wgpuDeviceCreateBuffer(context.getDevice(), &descriptor)};
    wgpuQueueWriteBuffer(context.getQueue(), buffer.get(), 0, data, numBytes);
    return buffer;
}

template <typename TVertex>
MeshId WebGpuCanvasBackend::addMesh(const std::vector<TVertex>& vertices, const std::vector<uint32_t>& indices)
{
    Mesh mesh;
    mesh.vertices = std::make_shared<WebGpuBuffer>(createBuffer(WGPUBufferUsage_Vertex, vertices.data(), vertices.size() * sizeof(TVertex)));
    mesh.indices = createBuffer(WGPUBufferUsage_Index, indices.data(), indices.size() * sizeof(uint32_t));
    mesh.indexCount = static_cast<uint32_t>(indices.size());
    mesh.hasBones = std::same_as<TVertex, SkinnedVertex>;
    meshes.emplace(nextMeshId, std::move(mesh));
    return nextMeshId++;
}

MeshId WebGpuCanvasBackend::createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    return addMesh(vertices, indices);
}

MeshId WebGpuCanvasBackend::createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    return addMesh(vertices, indices);
}

MeshId WebGpuCanvasBackend::createSimplerMesh(MeshId original, const std::vector<uint32_t>& indices)
{
    auto& from = meshes.at(original);
    Mesh mesh;
    mesh.vertices = from.vertices;
    mesh.indices = createBuffer(WGPUBufferUsage_Index, indices.data(), indices.size() * sizeof(uint32_t));
    mesh.indexCount = static_cast<uint32_t>(indices.size());
    mesh.hasBones = from.hasBones;
    meshes.emplace(nextMeshId, std::move(mesh));
    return nextMeshId++;
}

void WebGpuCanvasBackend::destroyMesh(MeshId mesh)
{
    meshes.erase(mesh);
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
    if (frame.hasBrightHalos && !brightPipelines3d.triangles) {
        createPipelines3d(TargetKind::WithBright);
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

// Returns true if there is a new picture for the 3D shader
bool WebGpuCanvasBackend::prepareOcclusion(const CanvasOcclusion& occlusion)
{
    if (occlusion.distance <= 0) {
        return false;
    }
    WGPUDevice device = context.getDevice();
    if (!openPipeline) {
        WGPUBindGroupLayoutEntry entries[3]{};
        entries[0].binding = 0;
        entries[0].visibility = WGPUShaderStage_Fragment;
        entries[0].texture.sampleType = WGPUTextureSampleType_Depth;
        entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
        entries[1].binding = 1;
        entries[1].visibility = WGPUShaderStage_Fragment;
        entries[1].texture.sampleType = WGPUTextureSampleType_Float;
        entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;
        entries[2].binding = 2;
        entries[2].visibility = WGPUShaderStage_Fragment;
        entries[2].buffer.type = WGPUBufferBindingType_Uniform;
        entries[2].buffer.minBindingSize = sizeof(OcclusionSettings);
        WGPUBindGroupLayoutDescriptor layoutDesc{};
        layoutDesc.entryCount = 3;
        layoutDesc.entries = entries;
        occlusionLayout.reset(wgpuDeviceCreateBindGroupLayout(device, &layoutDesc));

        WGPUBufferDescriptor bufferDesc{};
        bufferDesc.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
        bufferDesc.size = sizeof(OcclusionSettings);
        occlusionSettings.reset(wgpuDeviceCreateBuffer(device, &bufferDesc));

        WebGpuShader shader = createShader(shaders::occlusion);
        const CopySettings copies{.layouts = {occlusionLayout.get()}, .format = OcclusionFormat};
        openPipeline = createCopyPipeline(shader.get(), "openMain", copies);
        smoothPipeline = createCopyPipeline(shader.get(), "smoothMain", copies);
    }
    OcclusionSettings settings{};
    mat4x4_dup(settings.toPlace, occlusion.toPlace);
    settings.distance = occlusion.distance;
    settings.strength = occlusion.strength;
    settings.scale = occlusion.scale;
    wgpuQueueWriteBuffer(context.getQueue(), occlusionSettings.get(), 0, &settings, sizeof(settings));

    auto& pictures = occlusionPictures;
    const uint32_t width = (targetWidth + 1) / 2;
    const uint32_t height = (targetHeight + 1) / 2;
    if (pictures.width == width && pictures.height == height) {
        return false;
    }
    pictures = {};
    pictures.width = width;
    pictures.height = height;
    auto create = [&](WebGpuTexture& texture, WebGpuTextureView& view, WGPUTextureFormat format) {
        WGPUTextureDescriptor descriptor{};
        descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        descriptor.dimension = WGPUTextureDimension_2D;
        descriptor.size = {width, height, 1};
        descriptor.format = format;
        descriptor.mipLevelCount = 1;
        descriptor.sampleCount = 1;
        texture.reset(wgpuDeviceCreateTexture(device, &descriptor));
        view.reset(wgpuTextureCreateView(texture.get(), nullptr));
    };
    create(pictures.depth, pictures.depthView, DepthFormat);
    create(pictures.rough, pictures.roughView, OcclusionFormat);
    create(pictures.openness, pictures.opennessView, OcclusionFormat);

    WebGpuTextureView whiteView{wgpuTextureCreateView(textures.at(white).texture.get(), nullptr)};
    auto createGroup = [&](WGPUTextureView from) {
        WGPUBindGroupEntry entries[3]{};
        entries[0].binding = 0;
        entries[0].textureView = pictures.depthView.get();
        entries[1].binding = 1;
        entries[1].textureView = from;
        entries[2].binding = 2;
        entries[2].buffer = occlusionSettings.get();
        entries[2].size = sizeof(OcclusionSettings);
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = occlusionLayout.get();
        descriptor.entryCount = 3;
        descriptor.entries = entries;
        return WebGpuBindGroup{wgpuDeviceCreateBindGroup(device, &descriptor)};
    };
    pictures.forRough = createGroup(whiteView.get()); // the shader doesn't read the white one
    pictures.forOpenness = createGroup(pictures.roughView.get());
    return true;
}

bool WebGpuCanvasBackend::upload(FrameBuffer& buffer, WGPUBufferUsage usage, const void* data, uint64_t numBytes)
{
    if (numBytes == 0) {
        return false;
    }
    bool mustGrow = numBytes > buffer.size;
    if (mustGrow) {
        // Leave room to grow, so this doesn't happen every frame
        WGPUBufferDescriptor descriptor{};
        descriptor.usage = usage | WGPUBufferUsage_CopyDst;
        descriptor.size = std::max<uint64_t>(numBytes * 2, 20000);
        buffer.buffer.reset(wgpuDeviceCreateBuffer(context.getDevice(), &descriptor));
        buffer.size = descriptor.size;
    }
    wgpuQueueWriteBuffer(context.getQueue(), buffer.buffer.get(), 0, data, numBytes);
    return mustGrow;
}

void WebGpuCanvasBackend::uploadEllipses(const CanvasFrame& frame)
{
    const CanvasEllipse unused{};
    auto ellipses = frame.ellipses.empty() ? std::span{&unused, 1} : std::span{frame.ellipses};
    if (!upload(ellipseBuffer, WGPUBufferUsage_Storage, ellipses.data(), ellipses.size_bytes())) {
        return;
    }
    WGPUBindGroupEntry entries[2]{};
    entries[0].binding = 0;
    entries[0].buffer = canvasSize.get();
    entries[0].size = 2 * sizeof(float);
    entries[1].binding = 1;
    entries[1].buffer = ellipseBuffer.buffer.get();
    entries[1].size = WGPU_WHOLE_SIZE;
    WGPUBindGroupDescriptor descriptor{};
    descriptor.layout = frameLayout.get();
    descriptor.entryCount = 2;
    descriptor.entries = entries;
    frameBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
}

void WebGpuCanvasBackend::upload3d(const CanvasFrame& frame)
{
    upload(vertexBuffer3d, WGPUBufferUsage_Vertex, frame.vertices3d.data(), frame.vertices3d.size() * sizeof(Vertex3dUV));
    upload(instanceBuffer, WGPUBufferUsage_Vertex, frame.instances.data(), frame.instances.size() * sizeof(CanvasInstance));

    auto& shadows = frame.shadows;
    bool hasShadows = shadows.distance > 0;
    auto mapWidth = static_cast<uint32_t>(shadows.mapWidth());
    auto mapHeight = static_cast<uint32_t>(shadows.mapHeight());
    bool hasNewShadowMap = hasShadows && (shadowMapWidth < mapWidth || shadowMapHeight < mapHeight);
    if (hasNewShadowMap) {
        createShadowMap(mapWidth, mapHeight);
    }

    bool hasNewOpenness = prepareOcclusion(frame.occlusion);

    // The light's views come after the draws
    std::vector<Settings3d> settings(frame.draws3d.size() + (hasShadows ? shadows.numViews : 0));
    for (size_t i = frame.draws3d.size(); i < settings.size(); i++) {
        mat4x4_dup(settings[i].viewProjection, shadows.lightViews[i - frame.draws3d.size()]);
    }
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        auto& s = settings[i];
        if (draw.hasShadows) {
            std::memcpy(s.lightViews, shadows.lightViews, shadows.numViews * sizeof(mat4x4));
            s.shadowViewSize = static_cast<float>(shadows.viewSize());
            s.shadowDistance = shadows.distance;
        }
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
        s.flags = draw.flags() + (draw.hasShadows && shadows.numViews == 6 ? 32 : 0) + (numSamples == 1 ? 128 : 0);
        s.skyLight = draw.skyLight;
        s.skyTurn = draw.skyTurn;
        s.exposure = draw.exposure;
        s.brightHalo = draw.brightHalo;
        s.haze = draw.haze;
        s.hazeFall = draw.hazeFall;
        copy(s.background, frame.background.toRealVec3<Vec3f>());
    }

    // The shader always has buffers for bones and lights, so without any it needs one that isn't used
    const BoneMatrix unused{};
    auto bones = frame.bones.empty() ? std::span{&unused, 1} : std::span{frame.bones};
    bool hasNewBones = upload(boneBuffer, WGPUBufferUsage_Storage, bones.data(), bones.size_bytes());
    const CanvasLight noLight{};
    auto lights = frame.lights.empty() ? std::span{&noLight, 1} : std::span{frame.lights};
    bool hasNewLights = upload(lightBuffer, WGPUBufferUsage_Storage, lights.data(), lights.size_bytes());
    bool hasNewSettings = upload(settingsBuffer, WGPUBufferUsage_Uniform, settings.data(), settings.size() * sizeof(Settings3d));
    if (hasNewBones || hasNewLights || hasNewSettings || hasNewShadowMap || hasNewOpenness) {
        WGPUBindGroupEntry entries[6]{};
        entries[0].binding = 0;
        entries[0].buffer = settingsBuffer.buffer.get();
        entries[0].size = SettingsSize;
        entries[1].binding = 1;
        entries[1].buffer = boneBuffer.buffer.get();
        entries[1].size = WGPU_WHOLE_SIZE;
        entries[2].binding = 2;
        entries[2].textureView = shadowMapView.get();
        entries[3].binding = 3;
        entries[3].sampler = shadowSampler.get();
        entries[4].binding = 4;
        entries[4].buffer = lightBuffer.buffer.get();
        entries[4].size = WGPU_WHOLE_SIZE;
        entries[5].binding = 5;
        entries[5].textureView = occlusionPictures.opennessView.get();
        WGPUBindGroupDescriptor descriptor{};
        descriptor.layout = settingsLayout.get();
        descriptor.entryCount = 6;
        descriptor.entries = entries;
        settingsBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
        descriptor.layout = casterLayout.get();
        descriptor.entryCount = 2;
        casterBindGroup.reset(wgpuDeviceCreateBindGroup(context.getDevice(), &descriptor));
    }
}

void WebGpuCanvasBackend::draw2d(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind)
{
    if (draw.effect != NoEffect) {
        drawEffect(pass, frame, draw, kind);
        return;
    }
    auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
    wgpuRenderPassEncoderSetPipeline(pass, kind == TargetKind::OnlyColor ? pipeline2d.get()
                                           : kind == TargetKind::WithBright ? brightPipelines3d.shapes2d.get() : pipelines3d.shapes2d.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 0, frameBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, bindGroupOf(draw.textures), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer.buffer.get(), 0, frame.vertices.size() * sizeof(CanvasVertex));
    wgpuRenderPassEncoderDraw(pass, draw.vertexCount, 1, draw.firstVertex, 0);
}

void WebGpuCanvasBackend::draw3d(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t index, bool isHalo)
{
    auto& draw = frame.draws3d[index];
    auto& texture = textures.at(draw.texture == NoTexture ? white : draw.texture);
    auto clip = toPixels(draw.clip, frame, targetWidth, targetHeight);
    auto settingsOffset = static_cast<uint32_t>(index * sizeof(Settings3d));

    const Mesh* mesh = draw.mesh == NoMesh ? nullptr : &meshes.at(draw.mesh);
    bool hasBones = mesh && mesh->hasBones;
    auto& pipelines = frame.hasBrightHalos ? brightPipelines3d : pipelines3d;
    auto& cutOut = isHalo ? cutOuts.halos : frame.hasBrightHalos ? cutOuts.bright : cutOuts.triangles;
    auto& pipeline = draw.isCutOut ? (hasBones ? cutOut.skinned : cutOut.plain)
                     : isHalo ? (hasBones ? skinnedHaloPipeline : haloPipeline)
                     : draw.isLines ? pipelines.lines : hasBones ? pipelines.skinned : pipelines.triangles;

    wgpuRenderPassEncoderSetPipeline(pass, pipeline.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 0, settingsBindGroup.get(), 1, &settingsOffset);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, texture.repeatingBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, bindGroupOf(draw.maps), 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(pass, 3, draw.sky == NoTexture ? noSky.get() : textures.at(draw.sky).skyBindGroup.get(), 0, nullptr);
    wgpuRenderPassEncoderSetScissorRect(pass, clip.x, clip.y, clip.width, clip.height);

    drawCopies(pass, frame, mesh, draw);
}

// Of a CanvasDraw3d or CanvasCaster, with the pipeline that is set
template <typename TDraw>
void WebGpuCanvasBackend::drawCopies(WGPURenderPassEncoder pass, const CanvasFrame& frame, const Mesh* mesh, const TDraw& draw)
{
    if (!mesh) {
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, vertexBuffer3d.buffer.get(), 0, frame.vertices3d.size() * sizeof(Vertex3dUV));
        wgpuRenderPassEncoderDraw(pass, draw.vertexCount, draw.instanceCount, draw.firstVertex, draw.firstInstance);
    }
    else {
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, mesh->vertices->get(), 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderSetIndexBuffer(pass, mesh->indices.get(), WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDrawIndexed(pass, mesh->indexCount, draw.instanceCount, 0, 0, draw.firstInstance);
    }
}

// ordinary: without bones, then with
void WebGpuCanvasBackend::setDepthPipeline(WGPURenderPassEncoder pass, const std::array<WGPURenderPipeline, 2>& ordinary, const CutOutPipelines::Pair& cutOut,
                                           bool hasBones, TextureId cutOutTexture)
{
    if (cutOutTexture == NoTexture) {
        wgpuRenderPassEncoderSetPipeline(pass, ordinary[hasBones ? 1 : 0]);
        return;
    }
    wgpuRenderPassEncoderSetPipeline(pass, hasBones ? cutOut.skinned.get() : cutOut.plain.get());
    wgpuRenderPassEncoderSetBindGroup(pass, 1, textures.at(cutOutTexture).repeatingBindGroup.get(), 0, nullptr);
}

void WebGpuCanvasBackend::drawShadowMap(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = shadowMapView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Store;
    depthAttachment.depthClearValue = 0.0f; // far
    WGPURenderPassDescriptor descriptor{};
    descriptor.depthStencilAttachment = &depthAttachment;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};

    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    auto lastView = static_cast<uint32_t>(-1);
    for (auto& caster : frame.shadows.casters) {
        if (caster.view != lastView) {
            lastView = caster.view;
            auto settingsOffset = static_cast<uint32_t>((frame.draws3d.size() + caster.view) * sizeof(Settings3d));
            auto rect = frame.shadows.viewRect(caster.view);
            wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, casterBindGroup.get(), 1, &settingsOffset);
            wgpuRenderPassEncoderSetViewport(pass.get(), static_cast<float>(rect.x), static_cast<float>(rect.y),
                                             static_cast<float>(rect.width), static_cast<float>(rect.height), 0, 1);
        }
        const Mesh* mesh = caster.mesh == NoMesh ? nullptr : &meshes.at(caster.mesh);
        setDepthPipeline(pass.get(), {casterPipeline.get(), skinnedCasterPipeline.get()}, cutOuts.casters, mesh && mesh->hasBones, caster.cutOutTexture);
        drawCopies(pass.get(), frame, mesh, caster);
    }
    wgpuRenderPassEncoderEnd(pass.get());
}

void WebGpuCanvasBackend::makeOcclusion(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    auto& pictures = occlusionPictures;
    WGPURenderPassDepthStencilAttachment depthAttachment{};
    depthAttachment.view = pictures.depthView.get();
    depthAttachment.depthLoadOp = WGPULoadOp_Clear;
    depthAttachment.depthStoreOp = WGPUStoreOp_Store;
    depthAttachment.depthClearValue = 1.0f; // far
    WGPURenderPassDescriptor descriptor{};
    descriptor.depthStencilAttachment = &depthAttachment;
    WebGpuRenderPass pass{wgpuCommandEncoderBeginRenderPass(encoder, &descriptor)};
    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        if (!draw.hasOcclusion) {
            continue;
        }
        auto settingsOffset = static_cast<uint32_t>(i * sizeof(Settings3d));
        auto clip = toPixels(draw.clip, frame, pictures.width, pictures.height);
        const Mesh* mesh = draw.mesh == NoMesh ? nullptr : &meshes.at(draw.mesh);
        setDepthPipeline(pass.get(), {occluderPipeline.get(), skinnedOccluderPipeline.get()}, cutOuts.occluders, mesh && mesh->hasBones, draw.isCutOut ? draw.texture : NoTexture);
        wgpuRenderPassEncoderSetBindGroup(pass.get(), 0, casterBindGroup.get(), 1, &settingsOffset);
        wgpuRenderPassEncoderSetScissorRect(pass.get(), clip.x, clip.y, clip.width, clip.height);
        drawCopies(pass.get(), frame, mesh, draw);
    }
    wgpuRenderPassEncoderEnd(pass.get());
    pass.reset();

    fillTexture(encoder, pictures.roughView.get(), openPipeline.get(), pictures.forRough.get());
    fillTexture(encoder, pictures.opennessView.get(), smoothPipeline.get(), pictures.forOpenness.get());
}

// Only 3D uses them, so a program that keeps changing an image in 2D doesn't wait for this
void WebGpuCanvasBackend::makeSmallerCopies(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        auto make = [&](TextureId id) {
            if (id != NoTexture) {
                makeSmallerCopies(encoder, textures.at(id));
            }
        };
        make(draw.texture);
        make(draw.sky);
        std::ranges::for_each(draw.maps.all(), make);
    }
    for (auto& caster : frame.shadows.casters) { // some of them don't show
        if (caster.cutOutTexture != NoTexture) {
            makeSmallerCopies(encoder, textures.at(caster.cutOutTexture));
        }
    }
}

void WebGpuCanvasBackend::makeSmallerCopies(WGPUCommandEncoder encoder, Texture& texture)
{
    if (!texture.hasOldCopies) {
        return;
    }
    texture.hasOldCopies = false;

    auto viewSize = [&](uint32_t size) {
        WGPUTextureViewDescriptor descriptor{};
        descriptor.format = WGPUTextureFormat_RGBA8Unorm;
        descriptor.dimension = WGPUTextureViewDimension_2D;
        descriptor.baseMipLevel = size;
        descriptor.mipLevelCount = 1;
        descriptor.arrayLayerCount = 1;
        descriptor.aspect = WGPUTextureAspect_All;
        return WebGpuTextureView{wgpuTextureCreateView(texture.texture.get(), &descriptor)};
    };
    // Each copy is made from the one before
    WebGpuTextureView from = viewSize(0);
    for (uint32_t size = 1; size < texture.numSizes; size++) {
        WebGpuTextureView to = viewSize(size);
        WebGpuBindGroup bindGroup = createTextureBindGroup(from.get(), smoothSampler.get());
        fillTexture(encoder, to.get(), copyPipeline.get(), bindGroup.get());
        from = std::move(to);
    }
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

void WebGpuCanvasBackend::makeBlurredSkies(WGPUCommandEncoder encoder, const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        if (draw.sky != NoTexture) {
            makeBlurredSkies(encoder, textures.at(draw.sky));
        }
    }
}

// After the smaller copies, because these are made from them
void WebGpuCanvasBackend::makeBlurredSkies(WGPUCommandEncoder encoder, Texture& texture)
{
    if (!texture.hasOldBlur) {
        return;
    }
    texture.hasOldBlur = false;
    if (!texture.blurred) {
        WGPUTextureDescriptor descriptor{};
        descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
        descriptor.dimension = WGPUTextureDimension_2D;
        descriptor.size = {BlurredSkyWidth, NumBlurredSkies * BlurredSkyHeight, 1};
        descriptor.format = BlurredSkyFormat;
        descriptor.mipLevelCount = 1;
        descriptor.sampleCount = 1;
        texture.blurred.reset(wgpuDeviceCreateTexture(context.getDevice(), &descriptor));
        texture.blurredView.reset(wgpuTextureCreateView(texture.blurred.get(), nullptr));
        WebGpuTextureView sky{wgpuTextureCreateView(texture.texture.get(), nullptr)};
        texture.skyBindGroup = createSkyBindGroup(sky.get(), texture.blurredView.get());
    }
    fillTexture(encoder, texture.blurredView.get(), blurPipeline.get(), texture.repeatingBindGroup.get());
}

// All of the 3D shapes, and this many of the 2D draws
void WebGpuCanvasBackend::drawShapes(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t numDraws2d)
{
    if (!frame.draws3d.empty()) {
        // 2D shapes leave it in place
        wgpuRenderPassEncoderSetVertexBuffer(pass, 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    }
    const TargetKind kind = frame.draws3d.empty() ? TargetKind::OnlyColor
                              : frame.hasBrightHalos ? TargetKind::WithBright : TargetKind::WithDepth;
    size_t next3d = 0;
    for (size_t i = 0; i <= numDraws2d; i++) {
        while (next3d < frame.draws3d.size() && frame.draws3d[next3d].draws2dBefore <= i) {
            draw3d(pass, frame, next3d);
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
    wgpuRenderPassEncoderSetVertexBuffer(pass.get(), 1, instanceBuffer.buffer.get(), 0, frame.instances.size() * sizeof(CanvasInstance));
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        if (frame.draws3d[i].hasHalo) {
            draw3d(pass.get(), frame, i, true);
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
    upload(vertexBuffer, WGPUBufferUsage_Vertex, frame.vertices.data(), frame.vertices.size() * sizeof(CanvasVertex));
    uploadEllipses(frame);
    uploadEffectNumbers(frame);

    const float size[] = {static_cast<float>(frame.width), static_cast<float>(frame.height)};
    wgpuQueueWriteBuffer(context.getQueue(), canvasSize.get(), 0, size, sizeof(size));

    bool has3d = !frame.draws3d.empty();
    if (has3d) {
        prepare3d();
        createDepth();
        upload3d(frame);
    }
    const bool hasHalos = frame.glow > 0; // only ever with 3D
    if (hasHalos) {
        prepareHalos(frame);
    }

    if (has3d) {
        prepareCutOuts(frame);
    }

    WebGpuCommandEncoder encoder{wgpuDeviceCreateCommandEncoder(context.getDevice(), nullptr)};
    if (timer) {
        timer->start(encoder.get());
    }
    if (has3d) {
        makeSmallerCopies(encoder.get(), frame);
        makeBlurredSkies(encoder.get(), frame);
        if (frame.shadows.distance > 0) {
            drawShadowMap(encoder.get(), frame);
        }
        if (frame.occlusion.distance > 0) {
            makeOcclusion(encoder.get(), frame);
        }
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

    // Most programs draw the same textures in every frame. Others could need new groups all the time.
    auto wasUnused = [](auto& group) { return !std::exchange(group.second.isInUse, false); };
    std::erase_if(bindGroups2d, wasUnused);
    std::erase_if(effectBindGroups, wasUnused);
}

} // namespace mssm
