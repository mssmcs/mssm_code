#include "gpuocclusion.h"

#include "gpufill.h"
#include "gpushaders.h"

namespace mssm {

namespace {

// The same as Occlusion in the shader
struct Settings {
    mat4x4 toPlace;
    float  distance;
    float  strength;
    float  scale;
    float  unused;
};

} // namespace

bool GpuOcclusion::prepare(const CanvasOcclusion& occlusion, uint32_t targetWidth, uint32_t targetHeight)
{
    if (occlusion.distance <= 0) {
        return false;
    }
    if (!layout) {
        using Kind = GpuBindKind::Kind;
        const GpuBindKind kinds[] = {{.kind = Kind::DepthTexture}, {.kind = Kind::Texture}, {.kind = Kind::Uniforms, .minBytes = sizeof(Settings)}};
        layout = gpu.createBindLayout(kinds);
        settings = gpu.createBuffer(GpuBufferKind::Uniforms, sizeof(Settings));

        auto shader = gpu.createShader(shaders::occlusion);
        auto createPipeline = [&](const char* fragmentFunction) {
            return gpu.createPipeline({.shader = shader.get(), .vertexFunction = "vertexMain", .fragmentFunction = fragmentFunction,
                                       .layouts = {layout.get()}, .colors = {{.format = GpuFormat::R8, .blend = GpuBlend::None}}});
        };
        openPipeline = createPipeline("openMain");
        smoothPipeline = createPipeline("smoothMain");
    }

    Settings values{};
    mat4x4_dup(values.toPlace, occlusion.toPlace);
    values.distance = occlusion.distance;
    values.strength = occlusion.strength;
    values.scale = occlusion.scale;
    gpu.writeBuffer(*settings, &values, sizeof(values));

    const int newWidth = static_cast<int>((targetWidth + 1) / 2);
    const int newHeight = static_cast<int>((targetHeight + 1) / 2);
    if (width == newWidth && height == newHeight) {
        return false;
    }
    width = newWidth;
    height = newHeight;
    auto createPicture = [&](GpuFormat format) {
        return gpu.createTexture({.width = width, .height = height, .format = format, .use = GpuTextureInfo::Use::ReadAndDraw});
    };
    depths = createPicture(GpuFormat::Depth32F);
    rough = createPicture(GpuFormat::R8);
    openness = createPicture(GpuFormat::R8);

    auto createBindings = [&](const GpuTexture& from) {
        const GpuBindValue bound[] = {{.texture = depths.get()}, {.texture = &from}, {.buffer = settings.get()}};
        return gpu.createBindings(*layout, bound);
    };
    forRough = createBindings(*textures.orWhite(NoTexture).texture); // the shader doesn't read the white one
    forOpenness = createBindings(*rough);
    return true;
}

void GpuOcclusion::make()
{
    fillTexture(gpu, {.texture = rough.get()}, *openPipeline, *forRough);
    fillTexture(gpu, {.texture = openness.get()}, *smoothPipeline, *forOpenness);
}

} // namespace mssm
