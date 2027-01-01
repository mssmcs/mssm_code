#ifndef WEBGPU_CANVAS_BACKEND_H
#define WEBGPU_CANVAS_BACKEND_H

#include <map>
#include <optional>
#include <vector>

#include "canvasbackend.h"
#include "gpucanvas2d.h"
#include "gpucanvas3d.h"
#include "gpumeshes.h"
#include "gputextures.h"
#include "webgpu_context.h"
#include "webgpu_drawing_timer.h"
#include "webgpu_layer.h"

namespace mssm {

// Draws a CanvasRenderer's frames with WebGPU.
// Edges are smoothed by taking 4 samples per pixel (MSAA), unless the frame turns that off.
class WebGpuCanvasBackend : public CanvasBackend {
private:
    struct EffectBindGroup {
        WebGpuBindGroup bindGroup;
        bool            isInUse{false}; // whether this frame has drawn it
    };

    struct EffectPipelines {
        WebGpuShader   shader;
        EffectBlend    blend;
        WebGpuPipeline pipelines[NumTargetKinds]; // for each TargetKind. Made when a frame needs them, and again when the number of samples changes.
    };

    // What the halos of a frame are made in. See numHaloSizes.
    struct HaloPicture {
        WebGpuTexture     texture;
        WebGpuTextureView view;
        WebGpuBindGroup   bindGroup;
    };
    struct Halos {
        uint32_t                 width{0};
        uint32_t                 height{0};
        WebGpuTexture            samples; // null without smooth edges
        WebGpuTextureView        samplesView;
        std::vector<HaloPicture> pictures; // the shapes themselves, then the smaller and smaller copies
        WebGpuBindGroup          shapesBindGroup;

        // How much brighter than white each pixel is. Null until a frame has CanvasFrame::hasBrightHalos.
        WebGpuTexture            brightSamples; // also null without smooth edges
        WebGpuTextureView        brightSamplesView;
        HaloPicture              bright;
    };

    // For a pipeline that fills a whole texture
    struct CopySettings {
        std::vector<WGPUBindGroupLayout> layouts;
        WGPUTextureFormat                format;
        bool                             adds{false}; // to what is there, instead of replacing it
        WGPUBlendFactor                  colorFactor{WGPUBlendFactor_One}; // of what it adds
        uint32_t                         numSamples{1};
    };

    WebGpuContext&    context;
    WGPUTextureFormat targetFormat;

    // What is in gpu_canvas already. The rest of this class still uses WebGPU itself.
    WebGpuLayer       gpu;
    GpuTextures       textures;
    GpuMeshes         meshes;
    GpuCanvas2d       canvas2d;
    std::optional<GpuCanvas3d> canvas3d; // made with the first 3D frame

    WebGpuSampler    smoothSampler;
    WebGpuBindLayout textureLayout;    // one texture and its sampler

    // These are made with the first effect
    WebGpuBindLayout effectImagesLayout;  // effect group 0: the smooth sampler and the images
    WebGpuBindLayout effectNumbersLayout; // effect group 1. Group 2 is the one that canvas2d has for the frame.
    WebGpuPipelineLayout effectLayout;
    WebGpuBindGroup  effectNumbersBindGroup;
    GpuFrameBuffer   effectNumbers;

    // These are made when the first halo needs them
    WebGpuShader     haloShader;
    WebGpuBindLayout haloShapesLayout;
    WebGpuBuffer     haloStrengthBuffer;
    WebGpuPipeline   shrinkPipeline;
    WebGpuPipeline   addShrunkPipeline; // the same as shrinkPipeline, but adds to what is there
    WebGpuPipeline   growPipeline;
    WebGpuPipeline   addHalosPipeline;
    Halos            halos;

    std::map<CanvasTextures, EffectBindGroup> effectBindGroups; // only of the last frame
    std::map<EffectId, EffectPipelines> effects;
    EffectId nextEffectId{1};

    std::optional<WebGpuDrawingTimer> timer; // see measureDrawing

    WGPUTextureView   target{nullptr};
    uint32_t          targetWidth{0};
    uint32_t          targetHeight{0};
    uint32_t          numSamples{4}; // 1 without smooth edges. The pipelines for the target are made for it.
    WebGpuTexture     samples;       // null without smooth edges, because then this draws to the target
    WebGpuTextureView samplesView;
    uint32_t          samplesWidth{0};
    uint32_t          samplesHeight{0};
    WebGpuTexture     depth;
    WebGpuTextureView depthView;
    uint32_t          depthWidth{0};
    uint32_t          depthHeight{0};

    WebGpuShader createShader(const char* code);
    WebGpuTextureView viewOf(TextureId texture) const; // of the white one for NoTexture
    WebGpuBindGroup createTextureBindGroup(WGPUTextureView view, WGPUSampler sampler);
    WebGpuTexture createTarget(WGPUTextureFormat format);
    void prepareEffects();
    WebGpuPipeline createEffectPipeline(const EffectPipelines& effect, TargetKind kind);
    WGPUBindGroup effectBindGroupOf(const CanvasTextures& ids);
    void uploadEffectNumbers(const CanvasFrame& frame);
    void drawEffect(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind);
    HaloPicture createHaloPicture(uint32_t width, uint32_t height, WGPUTextureFormat format);
    void setSmoothEdges(bool smooth);
    WebGpuPipeline createCopyPipeline(WGPUShaderModule shader, const char* fragmentFunction, const CopySettings& settings);

    void createSamples();
    void createDepth();
    void prepareHalos(const CanvasFrame& frame);
    static void fillTexture(WGPUCommandEncoder encoder, WGPUTextureView to, WGPURenderPipeline pipeline, WGPUBindGroup from, bool adds = false);

    void drawShapes(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t numDraws2d);
    void makeHalos(WGPUCommandEncoder encoder, const CanvasFrame& frame);
    void draw2d(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind);

public:
    // The context must already be connected, and must outlive this object
    WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat);

    // What the next texture, mesh and effect are called. With this, another back end can
    // have the same ones. The first texture is its own.
    struct NextIds {
        TextureId texture;
        MeshId    mesh;
        EffectId  effect;
    };
    NextIds nextIds() const { return {textures.getNextId(), meshes.getNextId(), nextEffectId}; }
    void setNextIds(const NextIds& ids);

    // Where to draw the next frame. The size is in pixels.
    void setTarget(WGPUTextureView view, uint32_t width, uint32_t height);

    TextureId createTexture(int width, int height, TextureFormat format, TextureFilter filter) override;
    void updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void updateSmallerCopy(TextureId texture, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void destroyTexture(TextureId texture) override;
    MeshId createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices) override;
    MeshId createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices) override;
    MeshId createSimplerMesh(MeshId mesh, const std::vector<uint32_t>& indices) override;
    void destroyMesh(MeshId mesh) override;
    bool hasEffects() const override { return true; }
    bool hasCutOuts() const override { return true; }
    bool hasLayers() const override { return true; }
    CanvasEffect createEffect(const std::string& code, const std::string& name, EffectBlend blend) override;
    void destroyEffect(EffectId effect) override;
    void draw(const CanvasFrame& frame) override;
    void measureDrawing() override;
    double getDrawingMs() const override { return timer ? timer->getMs() : 0; }
};

} // namespace mssm

#endif // WEBGPU_CANVAS_BACKEND_H
