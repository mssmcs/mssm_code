#include "gputextures3d.h"

#include <algorithm>
#include <array>
#include <tuple>

#include "gpushaders.h"

namespace mssm {

GpuTextures3d::GpuTextures3d(GpuDevice& gpu, const GpuTextures& textures)
    : gpu{gpu}, textures{textures},
      smoothSampler{gpu.createSampler(GpuSamplerKind::Smooth)},
      repeatingSampler{gpu.createSampler(GpuSamplerKind::Repeating)}
{
    using Kind = GpuBindKind::Kind;
    const GpuBindKind textureKinds[] = {{.kind = Kind::Texture}, {.kind = Kind::Sampler}};
    textureLayout = gpu.createBindLayout(textureKinds);

    std::array<GpuBindKind, std::tuple_size_v<decltype(CanvasMaps{}.all())>> mapKinds;
    mapKinds.fill({.kind = Kind::Texture});
    mapsLayout = gpu.createBindLayout(mapKinds);

    const GpuBindKind skyKinds[] = {{.kind = Kind::Texture}, {.kind = Kind::Texture}};
    skyLayout = gpu.createBindLayout(skyKinds);
    const GpuTexture* white = textures.orWhite(NoTexture).texture.get();
    const GpuBindValue noValues[] = {{.texture = white}, {.texture = white}}; // the shader doesn't read them
    noSky = gpu.createBindings(*skyLayout, noValues);

    auto shader = gpu.createShader(shaders::copy);
    auto createPipeline = [&](const char* fragmentFunction, GpuFormat format) {
        return gpu.createPipeline({.shader = shader.get(), .vertexFunction = "vertexMain", .fragmentFunction = fragmentFunction,
                                   .layouts = {textureLayout.get()}, .colors = {{.format = format, .blend = GpuBlend::None}}});
    };
    copyPipeline = createPipeline("copyMain", GpuFormat::RGBA8);
    blurPipeline = createPipeline("blurMain", GpuFormat::RGBA16F);
}

const GpuBindings& GpuTextures3d::bindingsOf(TextureId id)
{
    auto& texture = used[id];
    if (!texture.bindings) {
        const GpuBindValue values[] = {{.texture = textures.orWhite(id).texture.get()}, {.sampler = repeatingSampler.get()}};
        texture.bindings = gpu.createBindings(*textureLayout, values);
    }
    return *texture.bindings;
}

const GpuBindings& GpuTextures3d::bindingsOf(const CanvasMaps& maps)
{
    auto& bindings = mapsBindings[maps];
    if (!bindings) {
        const auto ids = maps.all();
        std::array<GpuBindValue, ids.size()> values{};
        for (size_t i = 0; i < ids.size(); i++) {
            values[i].texture = textures.orWhite(ids[i]).texture.get(); // the shader doesn't read the white ones
        }
        bindings = gpu.createBindings(*mapsLayout, values);
    }
    return *bindings;
}

const GpuBindings& GpuTextures3d::skyBindingsOf(TextureId sky) const
{
    return sky == NoTexture ? *noSky : *used.at(sky).skyBindings;
}

// Only 3D uses the smaller copies, so a program that keeps changing an image in 2D doesn't wait for them
void GpuTextures3d::makeCopies(const CanvasFrame& frame)
{
    for (auto& draw : frame.draws3d) {
        makeSmallerCopies(draw.texture);
        makeSmallerCopies(draw.sky);
        for (TextureId map : draw.maps.all()) {
            makeSmallerCopies(map);
        }
    }
    for (auto& caster : frame.shadows.casters) { // some of them don't show
        makeSmallerCopies(caster.cutOutTexture);
    }
    for (auto& draw : frame.draws3d) { // these are made from the smaller copies
        makeBlurredSkies(draw.sky);
    }
}

void GpuTextures3d::makeSmallerCopies(TextureId id)
{
    // The program makes those of bright textures
    if (id == NoTexture || textures.at(id).format != TextureFormat::RGBA || !used[id].hasOldCopies) {
        return;
    }
    used[id].hasOldCopies = false;

    const auto& texture = textures.at(id);
    for (int size = 1; size < texture.numSizes; size++) {
        // Each copy is made from the one before
        const GpuBindValue values[] = {{.texture = texture.texture.get(), .size = size - 1}, {.sampler = smoothSampler.get()}};
        auto from = gpu.createBindings(*textureLayout, values);
        fillTexture(gpu, {.texture = texture.texture.get(), .size = size}, *copyPipeline, *from);
    }
}

void GpuTextures3d::makeBlurredSkies(TextureId id)
{
    if (id == NoTexture || !used[id].hasOldBlur) {
        return;
    }
    auto& sky = used[id];
    sky.hasOldBlur = false;
    if (!sky.blurred) {
        sky.blurred = gpu.createTexture({.width = BlurredSkyWidth, .height = NumBlurredSkies * BlurredSkyHeight,
                                         .format = GpuFormat::RGBA16F, .canDrawTo = true}); // a sky can be brighter than white
        const GpuBindValue values[] = {{.texture = textures.at(id).texture.get()}, {.texture = sky.blurred.get()}};
        sky.skyBindings = gpu.createBindings(*skyLayout, values);
    }
    fillTexture(gpu, {.texture = sky.blurred.get()}, *blurPipeline, bindingsOf(id));
}

void GpuTextures3d::hasChanged(TextureId texture)
{
    if (auto found = used.find(texture); found != used.end()) {
        found->second.hasOldCopies = true;
        found->second.hasOldBlur = true;
    }
}

void GpuTextures3d::isGone(TextureId texture)
{
    std::erase_if(mapsBindings, [texture](auto& maps) { return maps.first.has(texture); });
    used.erase(texture);
}

void fillTexture(GpuDevice& gpu, const GpuPassInfo::Color& to, const GpuPipeline& pipeline, const GpuBindings& from)
{
    auto pass = gpu.beginPass({.color = to});
    pass->setPipeline(pipeline);
    pass->setBindings(0, from);
    pass->draw({0, 3}); // one triangle that is larger than the texture
}

} // namespace mssm
