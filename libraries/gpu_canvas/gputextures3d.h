#ifndef GPUTEXTURES3D_H
#define GPUTEXTURES3D_H

#include <map>
#include <memory>

#include "canvasbackend.h"
#include "gpudevice.h"
#include "gputextures.h"

namespace mssm {

// What 3D needs for textures, besides the textures themselves: their smaller copies, the blurred copies of
// skies, and the bindings for the shader
class GpuTextures3d {
private:
    struct Texture {
        std::unique_ptr<GpuBindings> bindings;            // for a mesh
        bool                         hasOldCopies{true};  // whether it changed since its smaller copies were made
        bool                         hasOldBlur{true};    // the same for the blurred ones
        std::unique_ptr<GpuTexture>  blurred;             // only for the picture of a sky. See NumBlurredSkies.
        std::unique_ptr<GpuBindings> skyBindings;         // also
    };

    GpuDevice&                     gpu;
    const GpuTextures&             textures;
    std::unique_ptr<GpuSampler>    smoothSampler;
    std::unique_ptr<GpuSampler>    repeatingSampler;
    std::unique_ptr<GpuBindLayout> textureLayout; // a texture and its sampler
    std::unique_ptr<GpuBindLayout> mapsLayout;    // CanvasMaps
    std::unique_ptr<GpuBindLayout> skyLayout;     // a sky and its blurred copies
    std::unique_ptr<GpuPipeline>   copyPipeline;  // makes the smaller copies
    std::unique_ptr<GpuPipeline>   blurPipeline;  // makes the blurred copies
    std::unique_ptr<GpuBindings>   noSky;

    std::map<TextureId, Texture>                       used; // what 3D has drawn so far
    std::map<CanvasMaps, std::unique_ptr<GpuBindings>> mapsBindings; // also

    void makeSmallerCopies(TextureId id);
    void makeBlurredSkies(TextureId id);

public:
    // Both must outlive this
    GpuTextures3d(GpuDevice& gpu, const GpuTextures& textures);

    // Makes the copies that the frame needs, of textures that changed. This has passes of its own.
    void makeCopies(const CanvasFrame& frame);

    const GpuBindLayout& getTextureLayout() const { return *textureLayout; }
    const GpuBindLayout& getMapsLayout() const { return *mapsLayout; }
    const GpuBindLayout& getSkyLayout() const { return *skyLayout; }

    const GpuBindings& bindingsOf(TextureId texture);      // or of a white one for NoTexture
    const GpuBindings& bindingsOf(const CanvasMaps& maps);
    const GpuBindings& skyBindingsOf(TextureId sky) const; // after makeCopies. Also for NoTexture.

    void hasChanged(TextureId texture);
    void isGone(TextureId texture);
};

// Fills a texture, or one of its sizes, with what a shader makes from the bindings
void fillTexture(GpuDevice& gpu, const GpuPassInfo::Color& to, const GpuPipeline& pipeline, const GpuBindings& from);

} // namespace mssm

#endif // GPUTEXTURES3D_H
