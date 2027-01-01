#include "gpucanvas2d.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

#include "gpushaders.h"

namespace mssm {

bool GpuFrameBuffer::write(GpuDevice& gpu, GpuBufferKind kind, const void* data, size_t numBytes)
{
    if (numBytes == 0) {
        return false;
    }
    const bool mustGrow = numBytes > size;
    if (mustGrow) {
        // Leave room to grow, so this doesn't happen every frame
        size = std::max<size_t>(numBytes * 2, 20000);
        buffer = gpu.createBuffer(kind, size);
    }
    gpu.writeBuffer(*buffer, data, numBytes);
    return mustGrow;
}

GpuCanvas2d::GpuCanvas2d(GpuDevice& gpu, const GpuTextures& textures)
    : gpu{gpu}, textures{textures},
      smoothSampler{gpu.createSampler({.isSmooth = true})},
      sharpSampler{gpu.createSampler({.isSmooth = false})},
      shader{gpu.createShader(shaders::canvas2d)},
      canvasSize{gpu.createBuffer(GpuBufferKind::Uniforms, 2 * sizeof(float))}
{
    using Kind = GpuBindKind::Kind;
    const GpuBindKind frameKinds[] = {{.kind = Kind::Uniforms, .isForVertices = true},
                                      {.kind = Kind::Storage, .isForVertices = true, .minBytes = sizeof(CanvasEllipse)}};
    frameLayout = gpu.createBindLayout(frameKinds);

    std::array<GpuBindKind, 2 * MaxCanvasTextures> textureKinds{};
    for (size_t i = 0; i < textureKinds.size(); i++) {
        textureKinds[i].kind = i < MaxCanvasTextures ? Kind::Texture : Kind::Sampler;
    }
    texturesLayout = gpu.createBindLayout(textureKinds);
}

void GpuCanvas2d::setNumSamples(int number)
{
    if (numSamples != number) {
        numSamples = number;
        pipelines = {};
    }
}

const GpuPipeline& GpuCanvas2d::pipelineFor(TargetKind kind)
{
    static_assert(sizeof(Color) == 4, "the shader reads a color as 4 bytes");

    auto& pipeline = pipelines[static_cast<size_t>(kind)];
    if (!pipeline) {
        using Type = GpuVertexValue::Type;
        GpuPipelineInfo info{
            .shader = shader.get(),
            .vertexFunction = "vertexMain",
            .fragmentFunction = "fragmentMain",
            .layouts = {frameLayout.get(), texturesLayout.get()},
            .vertexSize = sizeof(CanvasVertex),
            .vertexValues = {{Type::Float2, offsetof(CanvasVertex, x)}, {Type::Float2, offsetof(CanvasVertex, u)},
                             {Type::Color, offsetof(CanvasVertex, color)}, {Type::Uint, offsetof(CanvasVertex, kind)}},
            .colors = {{.format = GpuFormat::Window}},
            .hasDepth = kind != TargetKind::OnlyColor,
            .numSamples = numSamples,
        };
        if (kind == TargetKind::WithBright) {
            info.colors.push_back({.format = GpuFormat::RGBA16F, .isWritten = false});
        }
        pipeline = gpu.createPipeline(info);
    }
    return *pipeline;
}

const GpuBindings& GpuCanvas2d::bindingsOf(const CanvasTextures& ids)
{
    auto& group = textureBindings[ids];
    group.isInUse = true;
    if (!group.bindings) {
        std::array<GpuBindValue, 2 * MaxCanvasTextures> values{};
        for (size_t i = 0; i < MaxCanvasTextures; i++) {
            auto& texture = textures.orWhite(ids[i]); // the shader doesn't read the white ones
            values[i].texture = texture.texture.get();
            values[MaxCanvasTextures + i].sampler = texture.isSharp ? sharpSampler.get() : smoothSampler.get();
        }
        group.bindings = gpu.createBindings(*texturesLayout, values);
    }
    return *group.bindings;
}

void GpuCanvas2d::upload(const CanvasFrame& frame)
{
    vertices.write(gpu, GpuBufferKind::Vertices, frame.vertices.data(), frame.vertices.size() * sizeof(CanvasVertex));

    // The shader always has a buffer for ellipses, so without any it needs one that isn't used
    const CanvasEllipse unused{};
    auto all = frame.ellipses.empty() ? std::span{&unused, 1} : std::span{frame.ellipses};
    if (ellipses.write(gpu, GpuBufferKind::Storage, all.data(), all.size_bytes())) {
        const GpuBindValue values[] = {{.buffer = canvasSize.get()}, {.buffer = &ellipses.get()}};
        frameBindings = gpu.createBindings(*frameLayout, values);
    }

    const float size[] = {static_cast<float>(frame.width), static_cast<float>(frame.height)};
    gpu.writeBuffer(*canvasSize, size, sizeof(size));
}

void GpuCanvas2d::draw(GpuPass& pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight)
{
    pass.setPipeline(pipelineFor(kind));
    pass.setBindings(0, *frameBindings);
    pass.setBindings(1, bindingsOf(draw.textures));
    pass.setClip(toPixels(draw.clip, frame, targetWidth, targetHeight));
    pass.setVertices(vertices.get(), frame.vertices.size() * sizeof(CanvasVertex));
    pass.draw(draw.firstVertex, draw.vertexCount);
}

void GpuCanvas2d::finishFrame()
{
    // Most programs draw the same textures in every frame. Others could need new bindings all the time.
    std::erase_if(textureBindings, [](auto& group) { return !std::exchange(group.second.isInUse, false); });
}

void GpuCanvas2d::textureIsGone(TextureId texture)
{
    std::erase_if(textureBindings, [texture](auto& group) { return std::ranges::find(group.first, texture) != group.first.end(); });
}

} // namespace mssm
