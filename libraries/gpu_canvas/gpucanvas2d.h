#ifndef GPUCANVAS2D_H
#define GPUCANVAS2D_H

#include <array>
#include <map>
#include <memory>

#include "canvasbackend.h"
#include "gpudevice.h"
#include "gputextures.h"

namespace mssm {

// What a pass draws to. The pipelines must know this. Only frames with 3D in them have depths, and only
// those with CanvasFrame::hasBrightHalos have a second picture, because these use a lot of memory.
enum class TargetKind { OnlyColor, WithDepth, WithBright };
constexpr size_t NumTargetKinds = 3;

// A buffer that gets new contents every frame, and grows when they don't fit
class GpuFrameBuffer {
private:
    std::unique_ptr<GpuBuffer> buffer; // null until there is something in it
    size_t                     size{0};

public:
    // Returns true if there is a new, larger buffer
    bool write(GpuDevice& gpu, GpuBufferKind kind, const void* data, size_t numBytes);
    const GpuBuffer& get() const { return *buffer; }
};

// Draws the 2D part of a frame: shapes, text, pictures and circles, but not effects
class GpuCanvas2d {
private:
    struct TextureBindings {
        std::unique_ptr<GpuBindings> bindings;
        bool                         isInUse{false}; // whether this frame has drawn it
    };

    GpuDevice&         gpu;
    const GpuTextures& textures;

    std::unique_ptr<GpuSampler>    smoothSampler;
    std::unique_ptr<GpuSampler>    sharpSampler;
    std::unique_ptr<GpuShader>     shader;
    std::unique_ptr<GpuBindLayout> frameLayout;    // group 0: canvas size and ellipses, the same for the whole frame
    std::unique_ptr<GpuBindLayout> texturesLayout; // group 1: CanvasTextures and their samplers
    std::unique_ptr<GpuBuffer>     canvasSize;
    std::unique_ptr<GpuBindings>   frameBindings;
    GpuFrameBuffer                 vertices;
    GpuFrameBuffer                 ellipses;
    int                            numSamples{4}; // for each pixel. The pipelines are made for it.

    std::array<std::unique_ptr<GpuPipeline>, NumTargetKinds> pipelines; // made when a frame needs them
    std::map<CanvasTextures, TextureBindings>                textureBindings; // only of the last frame

    const GpuPipeline& pipelineFor(TargetKind kind);
    const GpuBindings& bindingsOf(const CanvasTextures& ids);

public:
    // Both must outlive this
    GpuCanvas2d(GpuDevice& gpu, const GpuTextures& textures);

    void setNumSamples(int number);

    void upload(const CanvasFrame& frame); // before drawing any of it

    // One of frame.draws. The size is the one of the target, in pixels.
    void draw(GpuPass& pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight);

    void finishFrame();                     // after everything is drawn
    void textureIsGone(TextureId texture);

    // For effects, which have the same vertices and the same group for the frame
    const GpuBindLayout& getFrameLayout() const { return *frameLayout; }
    const GpuBindings& getFrameBindings() const { return *frameBindings; }
    const GpuBuffer& getVertices() const { return vertices.get(); }
};

} // namespace mssm

#endif // GPUCANVAS2D_H
