#include "gpucanvas3d.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>
#include <vector>

#include "gpushaders.h"

namespace mssm {

namespace {

// The same as Settings in the shader, where each vec3f and matrix is at a multiple of 16 bytes
struct alignas(GpuOffsetStep) Settings3d {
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
    float windTime;
    float wind[4];
    alignas(16) mat4x4 lightViews[6];
};
constexpr size_t SettingsSize = offsetof(Settings3d, lightViews) + sizeof(Settings3d::lightViews);

void copy(float (&to)[3], const Vec3f& from)
{
    to[0] = from.x;
    to[1] = from.y;
    to[2] = from.z;
}

// How the vertices of 3D shapes are laid out, the instances, which come second, and the vertices again in their next
// shape. A mesh without one uses its own vertices there.
std::vector<GpuVertexBuffer> vertexBuffers(bool hasBones)
{
    using Type = GpuVertexValue::Type;
    GpuVertexBuffer vertices{.vertexSize = sizeof(Vertex3dUV),
                             .values = {{Type::Float3, offsetof(Vertex3dUV, pos)}, {Type::Float3, offsetof(Vertex3dUV, normal)},
                                        {Type::Float2, offsetof(Vertex3dUV, uv)}, {Type::Float4, offsetof(Vertex3dUV, color)}}};
    if (hasBones) {
        static_assert(offsetof(SkinnedVertex, corner) == 0); // it starts with an ordinary one
        vertices.vertexSize = sizeof(SkinnedVertex);
        vertices.values.push_back({Type::UShort4, offsetof(SkinnedVertex, bones)});
        vertices.values.push_back({Type::Float4, offsetof(SkinnedVertex, weights)});
    }

    GpuVertexBuffer instances{.vertexSize = sizeof(CanvasInstance), .values = {}, .firstLocation = 6, .isPerInstance = true};
    for (size_t column = 0; column < 4; column++) {
        instances.values.push_back({Type::Float4, offsetof(CanvasInstance, model) + column * sizeof(vec4)});
    }
    instances.values.push_back({Type::Color, offsetof(CanvasInstance, tint)});
    static_assert(offsetof(CanvasInstance, halo) == offsetof(CanvasInstance, glows) + sizeof(float));
    static_assert(offsetof(CanvasInstance, fade) == offsetof(CanvasInstance, glows) + 2 * sizeof(float));
    instances.values.push_back({Type::Float3, offsetof(CanvasInstance, glows)});
    instances.values.push_back({Type::Uint, offsetof(CanvasInstance, firstBone)});
    static_assert(offsetof(CanvasInstance, metal) == offsetof(CanvasInstance, roughness) + sizeof(float));
    static_assert(offsetof(CanvasInstance, cutOut) == offsetof(CanvasInstance, metal) + sizeof(float));
    static_assert(offsetof(CanvasInstance, toNextShape) == offsetof(CanvasInstance, cutOut) + sizeof(float));
    instances.values.push_back({Type::Float4, offsetof(CanvasInstance, roughness)});
    static_assert(offsetof(CanvasInstance, sway) == offsetof(CanvasInstance, swayBottom) + 2 * sizeof(float));
    static_assert(offsetof(CanvasInstance, cardRadius) == offsetof(CanvasInstance, swayBottom) + 3 * sizeof(float));
    instances.values.push_back({Type::Float4, offsetof(CanvasInstance, swayBottom)});
    const GpuVertexBuffer next{.vertexSize = vertices.vertexSize, .values = {{Type::Float3, offsetof(Vertex3dUV, pos)}}, .firstLocation = 15};
    return {vertices, instances, next};
}

} // namespace

GpuCanvas3d::GpuCanvas3d(GpuDevice& gpu, const GpuTextures& allTextures, const GpuMeshes& meshes)
    : gpu{gpu}, meshes{meshes}, textures{gpu, allTextures}, occlusion{gpu, allTextures},
      shader{gpu.createShader(shaders::scene)},
      shadowSampler{gpu.createSampler(GpuSamplerKind::Shadows)}
{
    using Kind = GpuBindKind::Kind;
    const GpuBindKind kinds[] = {{.kind = Kind::UniformsWithOffset, .stage = GpuStage::Both, .minBytes = SettingsSize},
                                 {.kind = Kind::Storage, .stage = GpuStage::Vertices, .minBytes = sizeof(BoneMatrix)},
                                 {.kind = Kind::DepthTexture},
                                 {.kind = Kind::ShadowSampler},
                                 {.kind = Kind::Storage, .minBytes = sizeof(CanvasLight)},
                                 {.kind = Kind::Texture}};
    settingsLayout = gpu.createBindLayout(kinds);
    depthLayout = gpu.createBindLayout(std::span{kinds}.first(2)); // the others can't be read before they are drawn
    createShadowMap(1, 1); // most programs don't need more
}

void GpuCanvas3d::createShadowMap(int width, int height)
{
    // A new one is 0 everywhere, which is as far away as possible
    shadowMap = gpu.createTexture({.width = width, .height = height, .format = GpuFormat::Depth32F, .use = GpuTextureInfo::Use::ReadAndDraw});
    shadowMapWidth = width;
    shadowMapHeight = height;
}

void GpuCanvas3d::setNumSamples(int number)
{
    if (numSamples == number) {
        return;
    }
    numSamples = number;
    for (size_t shape = 0; shape < NumShapes; shape++) {
        if (!isOnlyDepth(static_cast<Shape>(shape))) {
            pipelines[shape] = {};
        }
    }
}

std::unique_ptr<GpuPipeline> GpuCanvas3d::createPipeline(Shape shape, bool hasBones, TargetKind kind) const
{
    const bool isLines = shape == Shape::Lines;
    const bool isHalo = shape == Shape::Halo || shape == Shape::CutOutHalo;
    const bool isFading = shape == Shape::Fading && numSamples > 1; // otherwise the other functions leave out whole pixels
    const bool isCutOut = shape == Shape::CutOut || shape == Shape::Fading;
    const bool isBright = kind == TargetKind::WithBright;

    GpuPipelineInfo info{
        .shader = shader.get(),
        .vertexFunction = isLines ? "lineVertexMain" : hasBones ? "skinnedVertexMain" : "vertexMain",
        .fragmentFunction = isLines ? "lineMain" : isHalo ? "haloMain"
                            : isFading ? (isBright ? "brightFadingMain" : "fadingMain")
                            : isCutOut ? (isBright ? "brightCutOutMain" : "cutOutMain")
                            : (isBright ? "brightTriangleMain" : "triangleMain"),
        .layouts = {settingsLayout.get(), &textures.getTextureLayout(), &textures.getMapsLayout(), &textures.getSkyLayout()},
        .vertexBuffers = vertexBuffers(hasBones),
        .colors = {{.format = isHalo ? GpuFormat::RGBA8 : GpuFormat::Window}},
        .depth = GpuDepthUse{.draws = GpuDepthUse::Compare::LessOrEqual, .isWritten = !isHalo},
        .numSamples = numSamples,
        .isLines = isLines,
        .hidesBack = shape == Shape::Triangles || shape == Shape::Halo,
        .alphaIsCoverage = isCutOut && !isFading && numSamples > 1,
    };
    if (isCutOut) {
        // Its alpha only says how much of the pixel it covers
        info.colors[0].blend = GpuBlend::None;
        info.colors[0].written = GpuColorTarget::Written::Color;
    }
    if (isBright) { // lines leave the second picture as it is
        info.colors.push_back({.format = GpuFormat::RGBA16F, .blend = info.colors[0].blend,
                               .written = isLines ? GpuColorTarget::Written::Nothing : GpuColorTarget::Written::All});
    }
    return gpu.createPipeline(info);
}

std::unique_ptr<GpuPipeline> GpuCanvas3d::createDepthPipeline(Shape shape, bool hasBones) const
{
    const bool isCutOut = shape == Shape::CutOutCaster || shape == Shape::CutOutOccluder;
    const bool isCaster = shape == Shape::Caster || shape == Shape::CutOutCaster;
    GpuPipelineInfo info{
        .shader = shader.get(),
        .vertexFunction = isCutOut ? (hasBones ? "skinnedCutOutShadowVertexMain" : "cutOutShadowVertexMain")
                                   : (hasBones ? "skinnedShadowVertexMain" : "shadowVertexMain"),
        .fragmentFunction = isCutOut ? "cutOutShadowMain" : nullptr,
        .layouts = {depthLayout.get()},
        .vertexBuffers = vertexBuffers(hasBones),
        // In the shadow map, nearer is larger
        .depth = GpuDepthUse{.draws = isCaster ? GpuDepthUse::Compare::Greater : GpuDepthUse::Compare::Less, .isWritten = true},
        .hidesBack = shape == Shape::Occluder, // the back of a shape blocks light too
    };
    if (isCutOut) {
        info.layouts.push_back(&textures.getTextureLayout());
    }
    return gpu.createPipeline(info);
}

const GpuPipeline& GpuCanvas3d::pipelineFor(Shape shape, bool hasBones, TargetKind kind)
{
    auto& pipeline = pipelines[static_cast<size_t>(shape)][hasBones ? 1 : 0][static_cast<size_t>(kind)];
    if (!pipeline) {
        pipeline = isOnlyDepth(shape) ? createDepthPipeline(shape, hasBones) : createPipeline(shape, hasBones, kind);
    }
    return *pipeline;
}

void GpuCanvas3d::prepare(const CanvasFrame& frame, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight)
{
    // The usual ones are all made with the first frame, so that a game doesn't stop for a moment later.
    // Most programs have no cut-outs, so those wait until there are some.
    for (bool hasBones : {false, true}) {
        pipelineFor(Shape::Triangles, hasBones, kind);
        for (Shape shape : {Shape::Triangles, Shape::Halo, Shape::Caster, Shape::Occluder}) {
            pipelineFor(shape, hasBones, TargetKind::WithDepth);
        }
    }
    pipelineFor(Shape::Lines, false, kind);
    pipelineFor(Shape::Lines, false, TargetKind::WithDepth);

    upload(frame, targetWidth, targetHeight);
}

void GpuCanvas3d::upload(const CanvasFrame& frame, uint32_t targetWidth, uint32_t targetHeight)
{
    vertices.write(gpu, GpuBufferKind::Vertices, frame.vertices3d.data(), frame.vertices3d.size() * sizeof(Vertex3dUV));
    instances.write(gpu, GpuBufferKind::Vertices, frame.instances.data(), frame.instances.size() * sizeof(CanvasInstance));

    auto& shadows = frame.shadows;
    const bool hasShadows = shadows.distance > 0;
    const bool hasNewShadowMap = hasShadows && (shadowMapWidth < shadows.mapWidth() || shadowMapHeight < shadows.mapHeight());
    if (hasNewShadowMap) {
        createShadowMap(shadows.mapWidth(), shadows.mapHeight());
    }
    const bool hasNewOpenness = occlusion.prepare(frame.occlusion, targetWidth, targetHeight);

    // The light's views come after the draws
    std::vector<Settings3d> allSettings(frame.draws3d.size() + (hasShadows ? shadows.numViews : 0));
    for (auto& s : allSettings) {
        s.windTime = frame.wind.time;
        std::ranges::copy(frame.wind.moved, s.wind);
        std::ranges::copy(frame.wind.speed, s.wind + 2);
    }
    for (size_t i = frame.draws3d.size(); i < allSettings.size(); i++) {
        mat4x4_dup(allSettings[i].viewProjection, shadows.lightViews[i - frame.draws3d.size()]);
        copy(allSettings[i].cameraPosition, shadows.lightPosition);
    }
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        auto& s = allSettings[i];
        if (draw.hasShadows) {
            std::memcpy(s.lightViews, shadows.lightViews, shadows.numViews * sizeof(mat4x4));
            s.shadowViewSize = static_cast<float>(shadows.viewSize());
            s.shadowDistance = shadows.distance;
        }
        mat4x4_dup(s.viewProjection, draw.viewProjection);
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
    const BoneMatrix noBone{};
    auto allBones = frame.bones.empty() ? std::span{&noBone, 1} : std::span{frame.bones};
    const bool hasNewBones = bones.write(gpu, GpuBufferKind::Storage, allBones.data(), allBones.size_bytes());
    const CanvasLight noLight{};
    auto allLights = frame.lights.empty() ? std::span{&noLight, 1} : std::span{frame.lights};
    const bool hasNewLights = lights.write(gpu, GpuBufferKind::Storage, allLights.data(), allLights.size_bytes());
    const bool hasNewSettings = settings.write(gpu, GpuBufferKind::Uniforms, allSettings.data(), allSettings.size() * sizeof(Settings3d));
    if (hasNewBones || hasNewLights || hasNewSettings || hasNewShadowMap || hasNewOpenness) {
        const GpuBindValue values[] = {{.buffer = &settings.get()}, {.buffer = &bones.get()}, {.texture = shadowMap.get()},
                                       {.sampler = shadowSampler.get()}, {.buffer = &lights.get()}, {.texture = &occlusion.getOpenness()}};
        settingsBindings = gpu.createBindings(*settingsLayout, values);
        depthBindings = gpu.createBindings(*depthLayout, std::span{values}.first(2));
    }
}

void GpuCanvas3d::drawBefore(const CanvasFrame& frame)
{
    textures.makeCopies(frame);
    if (frame.shadows.distance > 0) {
        drawShadowMap(frame);
    }
    if (frame.occlusion.distance > 0) {
        drawOcclusion(frame);
    }
}

// Of a CanvasDraw3d or CanvasCaster, with the pipeline that is set
template <typename TDraw>
void GpuCanvas3d::drawCopies(GpuPass& pass, const GpuMeshes::Mesh* mesh, const TDraw& draw)
{
    const GpuRange copies{draw.firstInstance, draw.instanceCount};
    if (!mesh) {
        pass.setVertices(0, vertices.get());
        pass.setVertices(2, vertices.get());
        pass.draw({draw.firstVertex, draw.vertexCount}, copies);
    }
    else {
        pass.setVertices(0, *mesh->vertices);
        pass.setVertices(2, mesh->nextShape ? *mesh->nextShape : *mesh->vertices);
        pass.setIndices(*mesh->indices);
        pass.drawIndexed(mesh->indexCount, copies);
    }
}

void GpuCanvas3d::setDepthPipeline(GpuPass& pass, Shape shape, Shape cutOutShape, const GpuMeshes::Mesh* mesh, TextureId cutOutTexture)
{
    const bool isCutOut = cutOutTexture != NoTexture;
    pass.setPipeline(pipelineFor(isCutOut ? cutOutShape : shape, mesh && mesh->hasBones, TargetKind::WithDepth));
    if (isCutOut) {
        pass.setBindings(1, textures.bindingsOf(cutOutTexture));
    }
}

void GpuCanvas3d::drawShadowMap(const CanvasFrame& frame)
{
    auto pass = gpu.beginPass({.depth = GpuPassInfo::Depth{.texture = shadowMap.get(), .startsWith = 0}}); // far
    setInstances(*pass);
    auto lastView = static_cast<uint32_t>(-1);
    for (auto& caster : frame.shadows.casters) {
        auto* mesh = meshes.find(caster.mesh);
        setDepthPipeline(*pass, Shape::Caster, Shape::CutOutCaster, mesh, caster.cutOutTexture);
        if (caster.view != lastView) {
            lastView = caster.view;
            pass->setBindings(0, *depthBindings, (frame.draws3d.size() + caster.view) * sizeof(Settings3d));
            pass->setViewport(frame.shadows.viewRect(caster.view));
        }
        drawCopies(*pass, mesh, caster);
    }
}

void GpuCanvas3d::drawOcclusion(const CanvasFrame& frame)
{
    auto pass = gpu.beginPass({.depth = GpuPassInfo::Depth{.texture = &occlusion.getDepths(), }}); // starts far away
    setInstances(*pass);
    for (size_t i = 0; i < frame.draws3d.size(); i++) {
        auto& draw = frame.draws3d[i];
        if (!draw.hasOcclusion) {
            continue;
        }
        auto* mesh = meshes.find(draw.mesh);
        setDepthPipeline(*pass, Shape::Occluder, Shape::CutOutOccluder, mesh, draw.isCutOut ? draw.texture : NoTexture);
        pass->setBindings(0, *depthBindings, i * sizeof(Settings3d));
        pass->setClip(toPixels(draw.clip, frame, static_cast<uint32_t>(occlusion.getWidth()), static_cast<uint32_t>(occlusion.getHeight())));
        drawCopies(*pass, mesh, draw);
    }
    pass.reset();
    occlusion.make();
}

void GpuCanvas3d::setInstances(GpuPass& pass) const
{
    pass.setVertices(1, instances.get());
}

void GpuCanvas3d::draw(GpuPass& pass, const CanvasFrame& frame, size_t index, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight, bool isHalo)
{
    auto& draw = frame.draws3d[index];
    auto* mesh = meshes.find(draw.mesh);
    const Shape shape = draw.isCutOut ? (isHalo ? Shape::CutOutHalo : draw.isFading ? Shape::Fading : Shape::CutOut)
                        : isHalo ? Shape::Halo : draw.isLines ? Shape::Lines : Shape::Triangles;
    pass.setPipeline(pipelineFor(shape, mesh && mesh->hasBones, kind));
    pass.setBindings(0, *settingsBindings, index * sizeof(Settings3d));
    pass.setBindings(1, textures.bindingsOf(draw.texture));
    pass.setBindings(2, textures.bindingsOf(draw.maps));
    pass.setBindings(3, textures.skyBindingsOf(draw.sky));
    pass.setClip(toPixels(draw.clip, frame, targetWidth, targetHeight));
    drawCopies(pass, mesh, draw);
}

} // namespace mssm
