#ifndef GPUEFFECTS_H
#define GPUEFFECTS_H

#include <array>
#include <map>
#include <memory>
#include <string>

#include "canvasbackend.h"
#include "gpucanvas2d.h"
#include "gpudevice.h"
#include "gpuframebuffer.h"
#include "gputargetkind.h"
#include "gputextures.h"

namespace mssm {

// Keeps the effects that a program made from its own shaders, and draws with them. See Effect in effect.h.
class GpuEffects {
private:
    struct Effect {
        std::unique_ptr<GpuShader> shader;
        EffectBlend                blend;
        std::array<std::unique_ptr<GpuPipeline>, NumTargetKinds> pipelines; // made when a frame needs them
    };
    struct ImageBindings {
        std::unique_ptr<GpuBindings> bindings;
        bool                         isInUse{false}; // whether this frame has drawn it
    };

    GpuDevice&         gpu;
    const GpuTextures& textures;
    const GpuCanvas2d& canvas2d; // has the same vertices, and the group for the frame, which is group 2
    int                numSamples{4}; // for each pixel. The pipelines are made for it.

    // These are made with the first effect
    std::unique_ptr<GpuSampler>    smoothSampler;
    std::unique_ptr<GpuBindLayout> imagesLayout;  // group 0: the sampler and the images
    std::unique_ptr<GpuBindLayout> numbersLayout; // group 1: CanvasEffectNumbers, different for each draw

    std::map<EffectId, Effect>              effects;
    EffectId                                nextId{1};
    std::map<CanvasTextures, ImageBindings> imageBindings; // only of the last frame
    std::unique_ptr<GpuBindings>            numbersBindings;
    GpuFrameBuffer                          numbers;

    void prepare();
    std::unique_ptr<GpuPipeline> createPipeline(const Effect& effect, TargetKind kind) const;
    const GpuBindings& bindingsOf(const CanvasTextures& ids);

public:
    // All of these must outlive this
    GpuEffects(GpuDevice& gpu, const GpuTextures& textures, const GpuCanvas2d& canvas2d);

    EffectId getNextId() const { return nextId; }
    void setNextId(EffectId id) { nextId = id; }
    void setNumSamples(int number);

    // As in CanvasBackend
    CanvasEffect create(const std::string& code, const std::string& name, EffectBlend blend);
    void destroy(EffectId effect) { effects.erase(effect); }

    void upload(const CanvasFrame& frame); // before drawing any of it

    // One of frame.draws that has an effect. The size is the one of the target, in pixels.
    void draw(GpuPass& pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind, uint32_t targetWidth, uint32_t targetHeight);

    void finishFrame(); // after everything is drawn
    void textureIsGone(TextureId texture);
};

} // namespace mssm

#endif // GPUEFFECTS_H
