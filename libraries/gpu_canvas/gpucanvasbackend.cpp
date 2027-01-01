#include "gpucanvasbackend.h"

#include <utility>

namespace mssm {

GpuCanvasBackend::GpuCanvasBackend(std::unique_ptr<GpuDevice> device)
    : gpu{std::move(device)}, textures{*gpu}, meshes{*gpu}, canvas2d{*gpu, textures}, effects{*gpu, textures, canvas2d}
{
}

void GpuCanvasBackend::setNextIds(const NextIds& ids)
{
    textures.setNextId(ids.texture);
    meshes.setNextId(ids.mesh);
    effects.setNextId(ids.effect);
}

TextureId GpuCanvasBackend::createTexture(int width, int height, TextureFormat format, TextureFilter filter)
{
    return textures.create(width, height, format, filter);
}

void GpuCanvasBackend::updateTexture(TextureId id, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    updateSmallerCopy(id, 0, rect, pixels, bytesPerRow);
}

void GpuCanvasBackend::updateSmallerCopy(TextureId id, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow)
{
    textures.update(id, copy, rect, pixels, bytesPerRow);
    if (canvas3d) {
        canvas3d->textureHasChanged(id);
    }
}

void GpuCanvasBackend::destroyTexture(TextureId texture)
{
    canvas2d.textureIsGone(texture);
    effects.textureIsGone(texture);
    if (canvas3d) {
        canvas3d->textureIsGone(texture);
    }
    textures.destroy(texture);
}

MeshId GpuCanvasBackend::createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    return meshes.create(vertices, indices);
}

MeshId GpuCanvasBackend::createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    return meshes.create(vertices, indices);
}

MeshId GpuCanvasBackend::createSimplerMesh(MeshId original, const std::vector<uint32_t>& indices)
{
    return meshes.createSimpler(original, indices);
}

void GpuCanvasBackend::setNextShape(MeshId mesh, const std::vector<Vertex3dUV>& vertices)
{
    meshes.setNextShape(mesh, vertices);
}

void GpuCanvasBackend::destroyMesh(MeshId mesh)
{
    meshes.destroy(mesh);
}

CanvasEffect GpuCanvasBackend::createEffect(const std::string& code, const std::string& name, EffectBlend blend)
{
    return effects.create(code, name, blend);
}

void GpuCanvasBackend::destroyEffect(EffectId effect)
{
    effects.destroy(effect);
}

// ------------------------------------------------------------- each frame

std::unique_ptr<GpuTexture> GpuCanvasBackend::createTarget(GpuFormat format) const
{
    return gpu->createTexture({.width = static_cast<int>(targetWidth), .height = static_cast<int>(targetHeight), .format = format,
                               .use = GpuTextureInfo::Use::Draw, .numSamples = numSamples});
}

void GpuCanvasBackend::prepareTarget(const CanvasFrame& frame, uint32_t width, uint32_t height)
{
    const int wantedSamples = frame.smoothEdges ? 4 : 1; // WebGPU always allows both, and no others
    if (targetWidth != width || targetHeight != height || numSamples != wantedSamples) {
        targetWidth = width;
        targetHeight = height;
        numSamples = wantedSamples;
        samples.reset();
        depths.reset();
    }
    if (frame.smoothEdges && !samples) {
        samples = createTarget(GpuFormat::Window);
    }
    if (!frame.draws3d.empty() && !depths) {
        depths = createTarget(GpuFormat::Depth32F);
    }
}

void GpuCanvasBackend::draw2d(GpuPass& pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind)
{
    if (draw.effect != NoEffect) {
        effects.draw(pass, frame, draw, kind, targetWidth, targetHeight);
    }
    else {
        canvas2d.draw(pass, frame, draw, kind, targetWidth, targetHeight);
    }
}

// All of the 3D shapes, and this many of the 2D draws
void GpuCanvasBackend::drawShapes(GpuPass& pass, const CanvasFrame& frame, size_t numDraws2d, TargetKind kind)
{
    if (!frame.draws3d.empty()) {
        canvas3d->setInstances(pass);
    }
    size_t next3d = 0;
    for (size_t i = 0; i <= numDraws2d; i++) {
        while (next3d < frame.draws3d.size() && frame.draws3d[next3d].draws2dBefore <= i) {
            canvas3d->draw(pass, frame, next3d, kind, targetWidth, targetHeight);
            next3d++;
        }
        if (i < numDraws2d) {
            draw2d(pass, frame, frame.draws[i], kind);
        }
    }
}

void GpuCanvasBackend::drawFrame(const CanvasFrame& frame, const GpuTexture& target, uint32_t width, uint32_t height)
{
    const bool has3d = !frame.draws3d.empty();
    const bool hasHalos = frame.glow > 0; // only ever with 3D
    const TargetKind kind = !has3d ? TargetKind::OnlyColor : frame.hasBrightHalos ? TargetKind::WithBright : TargetKind::WithDepth;

    prepareTarget(frame, width, height);
    canvas2d.setNumSamples(numSamples);
    canvas2d.upload(frame);
    effects.setNumSamples(numSamples);
    effects.upload(frame);
    if (has3d) {
        if (!canvas3d) {
            canvas3d.emplace(*gpu, textures, meshes);
        }
        canvas3d->setNumSamples(numSamples);
        canvas3d->prepare(frame, kind, width, height);
    }
    if (hasHalos) {
        if (!halos) {
            halos.emplace(*gpu);
        }
        halos->setNumSamples(numSamples);
        halos->prepare(frame, width, height);
    }

    if (has3d) {
        canvas3d->drawBefore(frame);
    }

    // With halos, there are two passes for the target, and the samples are only mixed after the second one
    auto& background = frame.background;
    GpuPassInfo::Color color{.texture = samples ? samples.get() : &target, .startsWith = {background.r, background.g, background.b}};
    auto isLastPass = [&] {
        if (samples) {
            color.mixed = &target;
            color.isNeededLater = false;
        }
    };
    if (!hasHalos) {
        isLastPass();
    }
    GpuPassInfo info{.colors = {color}};
    if (kind == TargetKind::WithBright) {
        info.colors.push_back(halos->getBrightColor());
    }
    if (has3d) {
        info.depth = GpuPassInfo::Depth{.texture = depths.get(), .isNeededLater = hasHalos}; // starts far away
    }
    auto pass = gpu->beginPass(info);
    drawShapes(*pass, frame, hasHalos ? frame.numDrawsUnder3d() : frame.draws.size(), kind);
    pass.reset();

    if (hasHalos) {
        halos->make(frame, *canvas3d, *depths);

        // Go on where the first pass stopped
        color.keepsOld = true;
        isLastPass();
        pass = gpu->beginPass({.colors = {color}});
        halos->add(*pass);
        for (size_t i = frame.numDrawsUnder3d(); i < frame.draws.size(); i++) {
            draw2d(*pass, frame, frame.draws[i], TargetKind::OnlyColor);
        }
        pass.reset();
    }

    canvas2d.finishFrame();
    effects.finishFrame();
}

} // namespace mssm
