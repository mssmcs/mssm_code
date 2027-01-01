#include "gpuhalos.h"

#include <algorithm>
#include <utility>

#include "gpufill.h"
#include "gpushaders.h"

namespace mssm {

namespace {

constexpr GpuFormat ShapesFormat = GpuFormat::RGBA8;
constexpr GpuFormat HaloFormat = GpuFormat::RGBA16F; // halos fade out over many pixels

} // namespace

GpuHalos::GpuHalos(GpuDevice& gpu)
    : gpu{gpu}, smoothSampler{gpu.createSampler(GpuSamplerKind::Smooth)}, shader{gpu.createShader(shaders::halo)},
      strength{gpu.createBuffer(GpuBufferKind::Uniforms, 16)}
{
    using Kind = GpuBindKind::Kind;
    const GpuBindKind pictureKinds[] = {{.kind = Kind::Texture}, {.kind = Kind::Sampler}};
    pictureLayout = gpu.createBindLayout(pictureKinds);
    const GpuBindKind shapesKinds[] = {{.kind = Kind::Texture}, {.kind = Kind::Uniforms, .minBytes = sizeof(float)}};
    shapesLayout = gpu.createBindLayout(shapesKinds);

    shrinkPipeline = createPipeline("shrinkMain", HaloFormat, GpuBlend::None);
    addShrunkPipeline = createPipeline("shrinkMain", HaloFormat, GpuBlend::Add);
    growPipeline = createPipeline("growMain", HaloFormat, GpuBlend::Add);
}

std::unique_ptr<GpuPipeline> GpuHalos::createPipeline(const char* fragmentFunction, GpuFormat format, GpuBlend blend, int samples) const
{
    GpuPipelineInfo info{.shader = shader.get(), .vertexFunction = "vertexMain", .fragmentFunction = fragmentFunction,
                         .layouts = {pictureLayout.get()}, .colors = {{.format = format, .blend = blend}}, .numSamples = samples};
    if (format == GpuFormat::Window) {
        info.layouts.push_back(shapesLayout.get());
    }
    return gpu.createPipeline(info);
}

void GpuHalos::setNumSamples(int number)
{
    if (numSamples != number) {
        numSamples = number;
        pictures = {};
        addPipeline.reset();
    }
}

std::unique_ptr<GpuTexture> GpuHalos::createSamples(GpuFormat format) const
{
    return gpu.createTexture({.width = static_cast<int>(pictures.width), .height = static_cast<int>(pictures.height), .format = format,
                              .use = GpuTextureInfo::Use::Draw, .numSamples = numSamples});
}

GpuHalos::Picture GpuHalos::createPicture(uint32_t width, uint32_t height, GpuFormat format) const
{
    Picture picture;
    picture.texture = gpu.createTexture({.width = static_cast<int>(width), .height = static_cast<int>(height), .format = format,
                                         .use = GpuTextureInfo::Use::ReadAndDraw});
    const GpuBindValue values[] = {{.texture = picture.texture.get()}, {.sampler = smoothSampler.get()}};
    picture.bindings = gpu.createBindings(*pictureLayout, values);
    return picture;
}

void GpuHalos::prepare(const CanvasFrame& frame, uint32_t targetWidth, uint32_t targetHeight)
{
    if (!addPipeline) {
        addPipeline = createPipeline("addMain", GpuFormat::Window, GpuBlend::AddWhereDark, numSamples);
    }
    if (pictures.sizes.empty() || pictures.width != targetWidth || pictures.height != targetHeight) {
        pictures = {};
        pictures.width = targetWidth;
        pictures.height = targetHeight;
        if (numSamples > 1) {
            pictures.samples = createSamples(ShapesFormat);
        }
        const uint32_t numSizes = numHaloSizes(targetHeight);
        for (uint32_t size = 0; size <= numSizes; size++) {
            pictures.sizes.push_back(createPicture(std::max(targetWidth >> size, 1u), std::max(targetHeight >> size, 1u),
                                                   size == 0 ? ShapesFormat : HaloFormat));
        }
        const GpuBindValue values[] = {{.texture = pictures.sizes[0].texture.get()}, {.buffer = strength.get()}};
        pictures.shapesBindings = gpu.createBindings(*shapesLayout, values);
    }
    if (frame.hasBrightHalos && !pictures.bright.texture) {
        if (numSamples > 1) {
            pictures.brightSamples = createSamples(HaloFormat);
        }
        pictures.bright = createPicture(targetWidth, targetHeight, HaloFormat);
    }
    const float value = haloStrength(frame.glow, static_cast<uint32_t>(pictures.sizes.size() - 1));
    gpu.writeBuffer(*strength, &value, sizeof(value));
}

namespace {

// Draws to the samples if there are any, and only keeps their average
GpuPassInfo::Color averageOf(const GpuTexture* samples, const GpuTexture& result)
{
    if (!samples) {
        return {.texture = &result};
    }
    return {.texture = samples, .mixed = &result, .isNeededLater = false};
}

} // namespace

GpuPassInfo::Color GpuHalos::getBrightColor() const
{
    return averageOf(pictures.brightSamples.get(), *pictures.bright.texture);
}

void GpuHalos::make(const CanvasFrame& frame, GpuCanvas3d& canvas3d, const GpuTexture& depths)
{
    auto& sizes = pictures.sizes;
    {
        auto pass = gpu.beginPass({.colors = {averageOf(pictures.samples.get(), *sizes[0].texture)},
                                   .depth = GpuPassInfo::Depth{.texture = &depths, .keepsOld = true, .isNeededLater = false}});
        canvas3d.setInstances(*pass);
        for (size_t i = 0; i < frame.draws3d.size(); i++) {
            if (frame.draws3d[i].hasHalo) {
                canvas3d.draw(*pass, frame, i, TargetKind::WithDepth, pictures.width, pictures.height, true);
            }
        }
    }
    auto addTo = [&](const Picture& to, const GpuPipeline& pipeline, const Picture& from) {
        fillTexture(gpu, {.texture = to.texture.get(), .keepsOld = true}, pipeline, *from.bindings);
    };
    for (size_t i = 1; i < sizes.size(); i++) {
        fillTexture(gpu, {.texture = sizes[i].texture.get()}, *shrinkPipeline, *sizes[i - 1].bindings);
        if (i == 1 && frame.hasBrightHalos) {
            addTo(sizes[1], *addShrunkPipeline, pictures.bright);
        }
    }
    for (size_t i = sizes.size() - 1; i > 1; i--) {
        addTo(sizes[i - 1], *growPipeline, sizes[i]);
    }
}

void GpuHalos::add(GpuPass& pass) const
{
    pass.setPipeline(*addPipeline);
    pass.setBindings(0, *pictures.sizes[1].bindings);
    pass.setBindings(1, *pictures.shapesBindings);
    pass.draw({0, 3}); // one triangle that is larger than the target
}

} // namespace mssm
