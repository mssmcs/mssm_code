#ifndef GPUCANVAS3D_H
#define GPUCANVAS3D_H

#include <array>
#include <memory>

#include "canvasbackend.h"
#include "gpudevice.h"
#include "gpuframebuffer.h"
#include "gpumeshes.h"
#include "gpuocclusion.h"
#include "gputargetkind.h"
#include "gputextures.h"
#include "gputextures3d.h"

namespace mssm {

// Draws the 3D part of a frame, with its shadows, its sky and its ambient occlusion
class GpuCanvas3d {
private:
    // What a pipeline draws. The last ones only draw depths.
    enum class Shape { Triangles, Lines, CutOut, Fading, Halo, CutOutHalo, Caster, CutOutCaster, Occluder, CutOutOccluder };
    static constexpr size_t NumShapes = 10;
    static bool isOnlyDepth(Shape shape) { return shape >= Shape::Caster; }

    GpuDevice&       gpu;
    const GpuMeshes& meshes;
    GpuTextures3d    textures;
    GpuOcclusion     occlusion;

    std::unique_ptr<GpuShader>     shader;
    std::unique_ptr<GpuSampler>    shadowSampler;
    std::unique_ptr<GpuBindLayout> settingsLayout; // group 0: Settings3d, different for each draw. The groups after it are in textures.
    std::unique_ptr<GpuBindLayout> depthLayout;    // only the first two of it, for the pipelines that only draw depths
    std::unique_ptr<GpuBindings>   settingsBindings;
    std::unique_ptr<GpuBindings>   depthBindings;

    std::unique_ptr<GpuTexture> shadowMap;
    int                         shadowMapWidth{0};
    int                         shadowMapHeight{0};

    GpuFrameBuffer settings;
    GpuFrameBuffer bones;
    GpuFrameBuffer lights;
    GpuFrameBuffer vertices;
    GpuFrameBuffer instances;

    int numSamples{4}; // for each pixel of the target. The pipelines that draw to it are made for it.
    std::array<std::array<std::array<std::unique_ptr<GpuPipeline>, NumTargetKinds>, 2>, NumShapes> pipelines; // the 2 are without and with bones

    void createShadowMap(int width, int height);
    std::unique_ptr<GpuPipeline> createPipeline(Shape shape, bool hasBones, TargetKind kind) const;
    std::unique_ptr<GpuPipeline> createDepthPipeline(Shape shape, bool hasBones) const;
    const GpuPipeline& pipelineFor(Shape shape, bool hasBones, TargetKind kind);

    void upload(const CanvasFrame& frame, uint32_t targetWidth, uint32_t targetHeight);
    void drawShadowMap(const CanvasFrame& frame);
    void drawOcclusion(const CanvasFrame& frame);
    void setDepthPipeline(GpuPass& pass, Shape shape, Shape cutOutShape, const GpuMeshes::Mesh* mesh, TextureId cutOutTexture);
    template <typename TDraw>
    void drawCopies(GpuPass& pass, const GpuMeshes::Mesh* mesh, const TDraw& draw);

public:
    // All of these must outlive this
    GpuCanvas3d(GpuDevice& gpu, const GpuTextures& textures, const GpuMeshes& meshes);

    void setNumSamples(int number);

    // Before the passes of a frame. kind is what the main one draws to. The size is the one of the target,
    // in pixels.
    void prepare(const CanvasFrame& frame, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight);
    void drawBefore(const CanvasFrame& frame); // with passes of its own: shadows, and the like

    void setInstances(GpuPass& pass) const; // at the start of each pass with 3D. 2D leaves them in place.

    // One of frame.draws3d. For a halo, it only draws what the halo is made from, and kind is WithDepth.
    void draw(GpuPass& pass, const CanvasFrame& frame, size_t index, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight, bool isHalo = false);

    void textureHasChanged(TextureId texture) { textures.hasChanged(texture); }
    void textureIsGone(TextureId texture) { textures.isGone(texture); }
};

} // namespace mssm

#endif // GPUCANVAS3D_H
