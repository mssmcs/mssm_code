#ifndef GPUOCCLUSION_H
#define GPUOCCLUSION_H

#include <memory>

#include "canvasbackend.h"
#include "gpudevice.h"
#include "gputextures.h"

namespace mssm {

// Makes the pictures for ambient occlusion, which are half as large as the target. See CanvasOcclusion.
class GpuOcclusion {
private:
    GpuDevice&         gpu;
    const GpuTextures& textures;
    int                width{0}; // of the pictures
    int                height{0};

    // These are made when the first frame needs them
    std::unique_ptr<GpuBindLayout> layout;
    std::unique_ptr<GpuBuffer>     settings;
    std::unique_ptr<GpuPipeline>   openPipeline;
    std::unique_ptr<GpuPipeline>   smoothPipeline;

    std::unique_ptr<GpuTexture>  depths;
    std::unique_ptr<GpuTexture>  rough;       // how open each pixel is, still with the pattern
    std::unique_ptr<GpuTexture>  openness;
    std::unique_ptr<GpuBindings> forRough;    // what each of them is made from
    std::unique_ptr<GpuBindings> forOpenness;

public:
    // Both must outlive this
    GpuOcclusion(GpuDevice& gpu, const GpuTextures& textures) : gpu{gpu}, textures{textures} {}

    // Before the other functions. Returns true if getOpenness is another texture now.
    bool prepare(const CanvasOcclusion& occlusion, uint32_t targetWidth, uint32_t targetHeight);

    int getWidth() const { return width; }
    int getHeight() const { return height; }
    const GpuTexture& getDepths() const { return *depths; } // the scene goes here first, with 1 for what is far away
    void make();                                            // then this makes the rest from it

    // How much light gets to each pixel. It's white until there is some occlusion.
    const GpuTexture& getOpenness() const { return openness ? *openness : *textures.orWhite(NoTexture).texture; }
};

} // namespace mssm

#endif // GPUOCCLUSION_H
