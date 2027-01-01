#ifndef GPUCANVASBACKEND_H
#define GPUCANVASBACKEND_H

#include <memory>
#include <optional>

#include "canvasbackend.h"
#include "gpucanvas2d.h"
#include "gpucanvas3d.h"
#include "gpudevice.h"
#include "gpueffects.h"
#include "gpuhalos.h"
#include "gpumeshes.h"
#include "gputextures.h"

namespace mssm {

// Draws a CanvasRenderer's frames with any graphics API that has a GpuDevice. A class for one API only has
// to start each frame, call drawFrame, and give the frame to the graphics card.
//
// Edges are smoothed by taking 4 samples per pixel (MSAA), unless the frame turns that off.
class GpuCanvasBackend : public CanvasBackend {
private:
    std::unique_ptr<GpuDevice> gpu; // before everything that uses it
    GpuTextures                textures;
    GpuMeshes                  meshes;
    GpuCanvas2d                canvas2d;
    GpuEffects                 effects;
    std::optional<GpuCanvas3d> canvas3d; // made with the first 3D frame
    std::optional<GpuHalos>    halos;    // made with the first halo

    // These depend on the target's size
    uint32_t                    targetWidth{0};
    uint32_t                    targetHeight{0};
    int                         numSamples{4}; // for each pixel: 1 without smooth edges
    std::unique_ptr<GpuTexture> samples;       // null without smooth edges, because then this draws to the target
    std::unique_ptr<GpuTexture> depths;        // null until there is some 3D

    std::unique_ptr<GpuTexture> createTarget(GpuFormat format) const;
    void prepareTarget(const CanvasFrame& frame, uint32_t width, uint32_t height);
    void draw2d(GpuPass& pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind);
    void drawShapes(GpuPass& pass, const CanvasFrame& frame, size_t numDraws2d, TargetKind kind);

protected:
    explicit GpuCanvasBackend(std::unique_ptr<GpuDevice> gpu);
    GpuDevice& getDevice() { return *gpu; }

    // The size of the target is in pixels, and its format is GpuFormat::Window
    void drawFrame(const CanvasFrame& frame, const GpuTexture& target, uint32_t width, uint32_t height);

public:
    // What the next texture, mesh and effect are called. With this, another back end can
    // have the same ones. The first texture is its own.
    struct NextIds {
        TextureId texture;
        MeshId    mesh;
        EffectId  effect;
    };
    NextIds nextIds() const { return {textures.getNextId(), meshes.getNextId(), effects.getNextId()}; }
    void setNextIds(const NextIds& ids);

    TextureId createTexture(int width, int height, TextureFormat format, TextureFilter filter) override;
    void updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void updateSmallerCopy(TextureId texture, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void destroyTexture(TextureId texture) override;
    MeshId createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices) override;
    MeshId createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices) override;
    MeshId createSimplerMesh(MeshId mesh, const std::vector<uint32_t>& indices) override;
    void setNextShape(MeshId mesh, const std::vector<Vertex3dUV>& vertices) override;
    void destroyMesh(MeshId mesh) override;
    bool hasEffects() const override { return true; }
    bool hasCutOuts() const override { return true; }
    bool hasLayers() const override { return true; }
    CanvasEffect createEffect(const std::string& code, const std::string& name, EffectBlend blend) override;
    void destroyEffect(EffectId effect) override;
};

} // namespace mssm

#endif // GPUCANVASBACKEND_H
