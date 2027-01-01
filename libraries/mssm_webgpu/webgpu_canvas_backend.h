#ifndef WEBGPU_CANVAS_BACKEND_H
#define WEBGPU_CANVAS_BACKEND_H

#include <array>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "canvasbackend.h"
#include "webgpu_context.h"
#include "webgpu_drawing_timer.h"

namespace mssm {

// Draws a CanvasRenderer's frames with WebGPU.
// Edges are smoothed by taking 4 samples per pixel (MSAA), unless the frame turns that off.
class WebGpuCanvasBackend : public CanvasBackend {
private:
    struct Texture {
        WebGpuTexture   texture;
        WebGpuBindGroup repeatingBindGroup; // for meshes. Only RGBA textures have it.
        TextureFormat   format;
        bool            isSharp{false};
        uint32_t        numSizes{1};        // its own, and those of its smaller copies
        bool            hasOldCopies{true}; // whether it changed since its smaller copies were made

        // Only for the picture of a sky, from when it's first drawn
        WebGpuTexture     blurred; // see NumBlurredSkies
        WebGpuTextureView blurredView;
        WebGpuBindGroup   skyBindGroup;
        bool              hasOldBlur{true};
    };

    struct Mesh {
        std::shared_ptr<WebGpuBuffer> vertices; // simpler versions of the mesh have the same ones
        WebGpuBuffer indices;
        uint32_t     indexCount;
        bool         hasBones;
    };

    struct BindGroup2d {
        WebGpuBindGroup bindGroup;
        bool            isInUse{false}; // whether this frame has drawn it
    };

    // What the pipelines draw to. They must know this. Only frames with 3D in them have depths, and
    // only those with CanvasFrame::hasBrightHalos have the second picture, because these use a lot of memory.
    enum class TargetKind { OnlyColor, WithDepth, WithBright };

    struct EffectPipelines {
        WebGpuShader   shader;
        EffectBlend    blend;
        WebGpuPipeline pipelines[3]; // for each TargetKind. Made when a frame needs them, and again when the number of samples changes.
    };

    // A buffer that gets new contents every frame, and grows when they don't fit
    struct FrameBuffer {
        WebGpuBuffer buffer;
        uint64_t     size{0};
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

    // For frames with 3D
    struct Pipelines3d {
        WebGpuPipeline shapes2d;
        WebGpuPipeline triangles;
        WebGpuPipeline lines;
        WebGpuPipeline skinned; // for meshes with bones
    };

    // See CanvasDraw3d::isCutOut
    struct CutOutPipelines {
        struct Pair {
            WebGpuPipeline plain;
            WebGpuPipeline skinned; // for meshes with bones
        };
        Pair triangles;
        Pair bright; // for TargetKind::WithBright
        Pair halos;
        Pair casters;
        Pair occluders;
    };

    // What the ambient occlusion of a frame is made in. See CanvasOcclusion.
    struct OcclusionPictures {
        uint32_t          width{0};
        uint32_t          height{0};
        WebGpuTexture     depth;
        WebGpuTextureView depthView;
        WebGpuTexture     rough; // how open each pixel is, still with the pattern
        WebGpuTextureView roughView;
        WebGpuTexture     openness;
        WebGpuTextureView opennessView; // of a white texture until there is some ambient occlusion
        WebGpuBindGroup   forRough;     // what each of them is made from
        WebGpuBindGroup   forOpenness;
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

    WebGpuSampler    smoothSampler;
    WebGpuSampler    sharpSampler;
    WebGpuSampler    repeatingSampler;
    WebGpuBindLayout frameLayout;      // 2D group 0: canvas size and ellipses, the same for the whole frame
    WebGpuBindLayout texturesLayout2d; // 2D group 1: CanvasTextures and their samplers
    WebGpuBindLayout textureLayout;    // one texture and its sampler
    WebGpuPipelineLayout layout2d;
    WebGpuShader     shader2d;
    WebGpuPipeline   pipeline2d;
    WebGpuBuffer     canvasSize;
    WebGpuBindGroup  frameBindGroup;

    FrameBuffer      vertexBuffer;
    FrameBuffer      ellipseBuffer;

    // These are made with the first effect
    WebGpuBindLayout effectImagesLayout;  // effect group 0: the smooth sampler and the images
    WebGpuBindLayout effectNumbersLayout; // effect group 1. Group 2 is frameLayout.
    WebGpuPipelineLayout effectLayout;
    WebGpuBindGroup  effectNumbersBindGroup;
    FrameBuffer      effectNumbersBuffer;

    // These are made when the first 3D frame needs them
    WebGpuShader     shader3d;
    WebGpuPipelineLayout layout3d;
    WebGpuBindLayout settingsLayout; // 3D group 0: Settings3d, different for each draw
    WebGpuBindLayout mapsLayout;     // 3D group 2: CanvasMaps
    WebGpuBindLayout skyLayout;      // 3D group 3: the sky and its blurred copies
    WebGpuBindGroup  noSky;
    Pipelines3d      pipelines3d;
    Pipelines3d      brightPipelines3d; // for TargetKind::WithBright
    WebGpuPipeline   copyPipeline;    // makes the smaller copies of textures
    WebGpuPipeline   blurPipeline;    // makes the blurred copies of a sky
    WebGpuBindLayout casterLayout;    // only the first two of settingsLayout, for the depth pipelines
    WebGpuPipeline   casterPipeline;  // for what casts shadows
    WebGpuPipeline   skinnedCasterPipeline;
    WebGpuPipeline   occluderPipeline; // for what makes places darker with ambient occlusion
    WebGpuPipeline   skinnedOccluderPipeline;
    WebGpuBindGroup  casterBindGroup;
    WebGpuSampler    shadowSampler;
    WebGpuTexture    shadowMap;
    WebGpuTextureView shadowMapView;
    uint32_t         shadowMapWidth{0};
    uint32_t         shadowMapHeight{0};
    WebGpuBindGroup  settingsBindGroup;
    FrameBuffer      settingsBuffer;
    FrameBuffer      boneBuffer;
    FrameBuffer      lightBuffer;
    FrameBuffer      vertexBuffer3d;
    FrameBuffer      instanceBuffer;
    WebGpuPipeline   haloPipeline;        // for the shapes that halos are made from
    WebGpuPipeline   skinnedHaloPipeline;
    CutOutPipelines  cutOuts; // made when the first cut-out needs them

    // These are made when the first halo needs them
    WebGpuShader     haloShader;
    WebGpuBindLayout haloShapesLayout;
    WebGpuBuffer     haloStrengthBuffer;
    WebGpuPipeline   shrinkPipeline;
    WebGpuPipeline   addShrunkPipeline; // the same as shrinkPipeline, but adds to what is there
    WebGpuPipeline   growPipeline;
    WebGpuPipeline   addHalosPipeline;
    Halos            halos;

    // The same for ambient occlusion
    WebGpuBindLayout occlusionLayout;
    WebGpuBuffer     occlusionSettings;
    WebGpuPipeline   openPipeline;
    WebGpuPipeline   smoothPipeline;
    OcclusionPictures occlusionPictures;

    std::map<TextureId, Texture> textures;
    TextureId nextTextureId{1};
    std::map<CanvasMaps, WebGpuBindGroup> mapsBindGroups; // made when they are first drawn
    std::map<CanvasTextures, BindGroup2d> bindGroups2d;   // the same, but only of the last frame
    std::map<CanvasTextures, BindGroup2d> effectBindGroups; // also only of the last frame
    std::map<EffectId, EffectPipelines> effects;
    EffectId nextEffectId{1};
    std::map<MeshId, Mesh> meshes;
    MeshId nextMeshId{1};
    TextureId white{NoTexture}; // one white pixel, for drawing plain colors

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
    WebGpuBindGroup createTextureBindGroup(WGPUTextureView view, WGPUSampler sampler);
    WGPUBindGroup bindGroupOf(const CanvasTextures& ids);
    WGPUBindGroup bindGroupOf(const CanvasMaps& maps);
    WebGpuBuffer createBuffer(WGPUBufferUsage usage, const void* data, uint64_t numBytes);
    template <typename TVertex>
    MeshId addMesh(const std::vector<TVertex>& vertices, const std::vector<uint32_t>& indices);
    WebGpuTexture createTarget(WGPUTextureFormat format);
    WebGpuPipeline createPipeline(std::span<const WGPUVertexBufferLayout> buffers, WGPUShaderModule shader, WGPUPipelineLayout layout,
                                  const char* vertexFunction, const char* fragmentFunction, WGPUPrimitiveTopology topology, TargetKind kind, bool is3d,
                                  EffectBlend blend = EffectBlend::over, bool isHalo = false, bool isCutOut = false);
    WebGpuPipeline createPipeline2d(TargetKind kind);
    void prepareEffects();
    WebGpuPipeline createEffectPipeline(const EffectPipelines& effect, TargetKind kind);
    WGPUBindGroup effectBindGroupOf(const CanvasTextures& ids);
    void uploadEffectNumbers(const CanvasFrame& frame);
    void drawEffect(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind);
    void prepare3d();
    void createPipelines3d(TargetKind kind); // those that draw to the target, and with WithDepth also those for halos and casters
    HaloPicture createHaloPicture(uint32_t width, uint32_t height, WGPUTextureFormat format);
    void prepareCutOuts(const CanvasFrame& frame);
    void setSmoothEdges(bool smooth);
    WebGpuPipeline createCopyPipeline(WGPUShaderModule shader, const char* fragmentFunction, const CopySettings& settings);
    WebGpuBindGroup createSkyBindGroup(WGPUTextureView sky, WGPUTextureView blurred);
    void createShadowMap(uint32_t width, uint32_t height);
    // Only draws the depth. nearer: when to draw over what is there. A fragment function can leave out parts,
    // and gets a texture.
    WebGpuPipeline createDepthPipeline(std::span<const WGPUVertexBufferLayout> buffers, WGPUShaderModule shader, const char* vertexFunction,
                                       WGPUCullMode hides, WGPUCompareFunction nearer, const char* fragmentFunction = nullptr);

    void createSamples();
    void createDepth();
    void prepareHalos(const CanvasFrame& frame);
    bool prepareOcclusion(const CanvasOcclusion& occlusion);
    // Returns true if there is a new, larger buffer
    bool upload(FrameBuffer& buffer, WGPUBufferUsage usage, const void* data, uint64_t numBytes);
    void uploadEllipses(const CanvasFrame& frame);
    void upload3d(const CanvasFrame& frame);
    void makeSmallerCopies(WGPUCommandEncoder encoder, const CanvasFrame& frame); // of textures that changed
    void makeSmallerCopies(WGPUCommandEncoder encoder, Texture& texture);
    void makeBlurredSkies(WGPUCommandEncoder encoder, const CanvasFrame& frame); // of skies that changed
    void makeBlurredSkies(WGPUCommandEncoder encoder, Texture& texture);
    static void fillTexture(WGPUCommandEncoder encoder, WGPUTextureView to, WGPURenderPipeline pipeline, WGPUBindGroup from, bool adds = false);

    void setDepthPipeline(WGPURenderPassEncoder pass, const std::array<WGPURenderPipeline, 2>& ordinary, const CutOutPipelines::Pair& cutOut,
                          bool hasBones, TextureId cutOutTexture);
    void drawShadowMap(WGPUCommandEncoder encoder, const CanvasFrame& frame);
    void makeOcclusion(WGPUCommandEncoder encoder, const CanvasFrame& frame);
    template <typename TDraw>
    void drawCopies(WGPURenderPassEncoder pass, const CanvasFrame& frame, const Mesh* mesh, const TDraw& draw);
    void drawShapes(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t numDraws2d);
    void makeHalos(WGPUCommandEncoder encoder, const CanvasFrame& frame);
    void draw2d(WGPURenderPassEncoder pass, const CanvasFrame& frame, const CanvasDraw& draw, TargetKind kind);
    void draw3d(WGPURenderPassEncoder pass, const CanvasFrame& frame, size_t index, bool isHalo = false);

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
    NextIds nextIds() const { return {nextTextureId, nextMeshId, nextEffectId}; }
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
