#ifndef GPUHALOS_H
#define GPUHALOS_H

#include <memory>
#include <vector>

#include "canvasbackend.h"
#include "gpucanvas3d.h"
#include "gpudevice.h"

namespace mssm {

// Makes the halos around what glows, and around what is brighter than white. See numHaloSizes.
class GpuHalos {
private:
    struct Picture {
        std::unique_ptr<GpuTexture>  texture;
        std::unique_ptr<GpuBindings> bindings;
    };
    // What the halos are made in. All of this depends on the target's size and its samples.
    struct Pictures {
        uint32_t                     width{0}; // of the target
        uint32_t                     height{0};
        std::unique_ptr<GpuTexture>  samples; // null without smooth edges
        std::vector<Picture>         sizes;   // the shapes themselves, then the smaller and smaller copies
        std::unique_ptr<GpuBindings> shapesBindings;

        // How much brighter than white each pixel is. Null until a frame has CanvasFrame::hasBrightHalos.
        std::unique_ptr<GpuTexture>  brightSamples; // also null without smooth edges
        Picture                      bright;
    };

    GpuDevice& gpu;
    int        numSamples{4}; // for each pixel of the target

    std::unique_ptr<GpuSampler>    smoothSampler;
    std::unique_ptr<GpuShader>     shader;
    std::unique_ptr<GpuBindLayout> pictureLayout;  // group 0: a picture and its sampler
    std::unique_ptr<GpuBindLayout> shapesLayout;   // group 1, only for addPipeline: the shapes and the strength
    std::unique_ptr<GpuBuffer>     strength;
    std::unique_ptr<GpuPipeline>   shrinkPipeline;
    std::unique_ptr<GpuPipeline>   addShrunkPipeline; // the same as shrinkPipeline, but adds to what is there
    std::unique_ptr<GpuPipeline>   growPipeline;
    std::unique_ptr<GpuPipeline>   addPipeline;       // for the target
    Pictures                       pictures;

    std::unique_ptr<GpuPipeline> createPipeline(const char* fragmentFunction, GpuFormat format, GpuBlend blend, int samples = 1) const;
    std::unique_ptr<GpuTexture> createSamples(GpuFormat format) const;
    Picture createPicture(uint32_t width, uint32_t height, GpuFormat format) const;

public:
    explicit GpuHalos(GpuDevice& gpu); // gpu must outlive this

    void setNumSamples(int number);

    // Before the passes of a frame with CanvasFrame::glow. The size is the one of the target, in pixels.
    void prepare(const CanvasFrame& frame, uint32_t targetWidth, uint32_t targetHeight);

    // The second color of the main pass, if the frame has CanvasFrame::hasBrightHalos
    GpuPassInfo::Color getBrightColor() const;

    // After the 3D shapes are drawn. This has passes of its own, which need the depths of those shapes.
    void make(const CanvasFrame& frame, GpuCanvas3d& canvas3d, const GpuTexture& depths);

    void add(GpuPass& pass) const; // to the target
};

} // namespace mssm

#endif // GPUHALOS_H
