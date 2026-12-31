#ifndef VULKCANVASBACKEND_H
#define VULKCANVASBACKEND_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

#include "canvasbackend.h"
#include "vulkbuffer.h"
#include "vulkcommandbuffers.h"
#include "vulkdevice.h"

// Draws a CanvasRenderer's frames with Vulkan. This is what mssm_graphics_vulk uses.
class VulkCanvasBackend : public mssm::CanvasBackend
{
    struct Image;
    struct Texture;
    struct BlurredSky;
    struct ShadowMap;
    struct PictureSet;
    struct PictureSet2d;
    struct HaloPasses;
    struct BrightPass;
    struct Halos;
    struct OcclusionPasses;
    struct OcclusionPictures;
    struct Mesh;
    struct TextureUpload;
    struct MeshUpload;
    struct Flight;
    struct Drawing;
    struct PipelineSettings;
    class TextureSets;

    // Frames without 3D don't need a depth buffer, and are faster without one
    struct Pass {
        VulkHandle<VkRenderPass> renderPass;
        VulkHandle<VkPipeline> pipeline2d;
        explicit Pass(VulkDevice& device) : renderPass{device}, pipeline2d{device} {}
    };

    struct Pipelines3d {
        VulkHandle<VkPipeline> triangles;
        VulkHandle<VkPipeline> skinned; // for meshes with bones
        VulkHandle<VkPipeline> lines;
        explicit Pipelines3d(VulkDevice& device) : triangles{device}, skinned{device}, lines{device} {}
    };

    // A frame with halos is drawn in two parts, because they go on top of its 3D shapes
    enum class FramePart { Whole, BeforeHalos, AfterHalos };

    // The program works on one frame while the GPU still draws the one before
    static constexpr size_t NumFlights = 2;

    VulkDevice& device;
    const VkFormat targetFormat;
    const VkImageLayout targetLayout;

    VkImageView target{};
    uint32_t targetWidth{0};
    uint32_t targetHeight{0};
    VkSemaphore targetIsDrawn{};

    VulkCommandPool commandPool;

    VulkHandle<VkSampler> smoothSampler;
    VulkHandle<VkSampler> sharpSampler;
    VulkHandle<VkSampler> repeatingSampler; // for 3D

    VulkHandle<VkDescriptorSetLayout> textureLayout;    // one texture
    VulkHandle<VkDescriptorSetLayout> texturesLayout2d; // CanvasTextures
    VulkHandle<VkDescriptorSetLayout> ellipsesLayout;
    VulkHandle<VkDescriptorPool> ellipsesPool;
    VulkHandle<VkPipelineLayout> layout2d;
    Pass passWithoutDepth;

    // These are made when the first 3D frame needs them
    Pass passWithDepth;
    VulkHandle<VkDescriptorSetLayout> settingsLayout;
    VulkHandle<VkDescriptorPool> settingsPool;
    VulkHandle<VkDescriptorSetLayout> mapsLayout;
    VulkHandle<VkDescriptorSetLayout> skyLayout;
    VulkHandle<VkPipelineLayout> layout3d;
    Pipelines3d pipelines3d;
    VulkHandle<VkRenderPass> shadowPass;
    VulkHandle<VkPipeline> casterPipeline; // for what casts shadows
    VulkHandle<VkPipeline> skinnedCasterPipeline;
    VulkHandle<VkSampler> shadowSampler;
    std::shared_ptr<ShadowMap> shadowMap;
    VulkHandle<VkRenderPass> blurPass; // makes the blurred copies of a sky
    VulkHandle<VkPipelineLayout> blurLayout;
    VulkHandle<VkPipeline> blurPipeline;

    std::unique_ptr<HaloPasses> haloPasses; // made when the first halo needs them
    std::unique_ptr<BrightPass> brightPass; // made when the first halo of a bright spot needs it
    std::unique_ptr<OcclusionPasses> occlusionPasses; // the same for ambient occlusion

    std::unique_ptr<TextureSets> textureSets;
    std::unique_ptr<TextureSets> setsFor2d;
    std::unique_ptr<TextureSets> setsForMaps;
    std::unique_ptr<TextureSets> setsForSkies;
    std::unique_ptr<PictureSet> noSky;

    // 4 for smooth edges, or 1. The passes and pipelines for the target are made for it.
    VkSampleCountFlagBits numSamples{VK_SAMPLE_COUNT_4_BIT};

    // With 4 samples per pixel, which the GPU then turns into the target's pixels. Null without
    // smooth edges, because then it draws to the target.
    std::shared_ptr<Image> samples;
    std::shared_ptr<Image> depth;
    std::shared_ptr<Halos> halos; // null until the first one
    std::shared_ptr<OcclusionPictures> occlusionPictures; // null until there is some

    std::unordered_map<mssm::TextureId, std::shared_ptr<Texture>> textures;
    mssm::TextureId nextTextureId{1};
    mssm::TextureId white{mssm::NoTexture};
    std::map<mssm::CanvasMaps, std::shared_ptr<PictureSet>> mapsSets; // made when they are first drawn
    std::map<mssm::CanvasTextures, PictureSet2d> sets2d; // the same, but only of the last frame

    std::unordered_map<mssm::MeshId, std::shared_ptr<Mesh>> meshes;
    mssm::MeshId nextMeshId{1};

    // What the program changed since the last frame. The next one starts by copying it to the GPU.
    std::vector<TextureUpload> textureUploads;
    std::vector<MeshUpload> meshUploads;
    std::vector<std::byte> uploadBytes;

    // What isn't needed any more, but that frames which the GPU hasn't finished can use
    std::vector<std::shared_ptr<void>> unused;

    std::array<std::unique_ptr<Flight>, NumFlights> flights;
    size_t nextFlight{0};

    double nsPerTick{0}; // of the graphics card's clock, or 0 if drawing isn't measured
    double drawingMs{0};

public:
    // targetLayout: what the target is used for after drawing, such as
    // VK_IMAGE_LAYOUT_PRESENT_SRC_KHR for a window
    VulkCanvasBackend(VulkDevice& device, VkFormat targetFormat, VkImageLayout targetLayout);
    ~VulkCanvasBackend() override;

    // Where to draw the next frames. Without a target (nullptr), nothing is drawn.
    //
    // A window's picture is only used for one frame. It can still be on the screen when the frame
    // starts, so drawing waits for the semaphore from waitForNextFrame. isDrawn is signaled when
    // the picture can be shown.
    void setTarget(VkImageView view, uint32_t width, uint32_t height, VkSemaphore isDrawn = VK_NULL_HANDLE);

    // Waits until the GPU is done with the frame before the last one. Returns the semaphore to
    // signal when the window's next picture is free.
    VkSemaphore waitForNextFrame();

    // Measures how long the graphics card draws each frame, without its waiting. That is only for
    // finding out what is slow, because the card then does all of its work after waiting for the
    // window's picture. Does nothing if the card can't measure it.
    void measureDrawing();

    // Of the last frame that is known to be done, or 0
    double getDrawingMs() const { return drawingMs; }

    // Implement CanvasBackend
    mssm::TextureId createTexture(int width, int height, mssm::TextureFormat format, mssm::TextureFilter filter) override;
    void updateTexture(mssm::TextureId texture, const mssm::CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void updateSmallerCopy(mssm::TextureId texture, int copy, const mssm::CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void destroyTexture(mssm::TextureId texture) override;
    mssm::MeshId createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices) override;
    mssm::MeshId createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices) override;
    mssm::MeshId createSimplerMesh(mssm::MeshId mesh, const std::vector<uint32_t>& indices) override;
    void destroyMesh(mssm::MeshId mesh) override;
    void draw(const mssm::CanvasFrame& frame) override;

private:
    void createSampler(VulkHandle<VkSampler>& sampler, VkFilter filter, VkSamplerAddressMode outside, bool usesSmallerCopies = false);
    void createSetLayout(VulkHandle<VkDescriptorSetLayout>& layout, const std::vector<VkDescriptorSetLayoutBinding>& bindings);
    void createPipelineLayout(VulkHandle<VkPipelineLayout>& layout, const std::vector<VkDescriptorSetLayout>& sets, uint32_t pushConstantsSize, VkShaderStageFlags pushConstantsStage = VK_SHADER_STAGE_VERTEX_BIT);
    std::array<VkDescriptorSet, NumFlights> createFlightSets(VulkHandle<VkDescriptorPool>& pool, VkDescriptorSetLayout layout, const std::vector<VkDescriptorPoolSize>& sizes);
    void createRenderPass(VulkHandle<VkRenderPass>& renderPass, bool hasDepth, FramePart part = FramePart::Whole, bool hasBright = false);
    void createShadowPass(); // for pictures that only have depths
    void createShadowSampler();
    void createCopyPass(VulkHandle<VkRenderPass>& renderPass, VkFormat format, bool keepsOld);
    void createHaloShapesPass(VulkHandle<VkRenderPass>& renderPass);
    void createPipeline(VulkHandle<VkPipeline>& pipeline, const PipelineSettings& settings);
    void createPass(Pass& pass, bool hasDepth, bool hasBright = false);
    void prepare3d();
    PipelineSettings triangleSettings();
    PipelineSettings depthSettings();
    static PipelineSettings withBones(PipelineSettings settings, const char* vertexShader);
    void createPipelines3d(Pass& pass, Pipelines3d& pipelines, bool hasBright); // those that draw to the target
    void prepareHalos(bool hasBright);
    void prepareOcclusion();
    void setSmoothEdges(bool smooth);

    template <typename TVertex>
    mssm::MeshId addMesh(const std::vector<TVertex>& vertices, const std::vector<uint32_t>& indices);
    PictureSet& setOf(const mssm::CanvasTextures& ids);
    PictureSet& setOf(const mssm::CanvasMaps& maps);
    std::byte* addUploadBytes(size_t numBytes, VkDeviceSize& firstByte);

    void resize(std::shared_ptr<Image>& image, VkFormat format, VkImageUsageFlags usage);
    void copyUploads(VkCommandBuffer commands, Flight& flight);
    void makeSmallerCopies(VkCommandBuffer commands, const mssm::CanvasFrame& frame); // of textures that changed
    void makeSmallerCopies(VkCommandBuffer commands, Texture& texture);
    void makeBlurredSkies(VkCommandBuffer commands, const mssm::CanvasFrame& frame); // of skies that changed
    void makeBlurredSkies(VkCommandBuffer commands, Texture& texture);
    void upload2d(Flight& flight, const mssm::CanvasFrame& frame);
    void upload3d(Flight& flight, const mssm::CanvasFrame& frame);
    std::shared_ptr<void> beginRenderPass(VkCommandBuffer commands, const mssm::CanvasFrame& frame, FramePart part);
    void drawFrame(Flight& flight, const mssm::CanvasFrame& frame);
    void drawFrameWithHalos(Flight& flight, const mssm::CanvasFrame& frame);
    void makeHalos(Flight& flight, const mssm::CanvasFrame& frame);
    void addHalos(VkCommandBuffer commands, const mssm::CanvasFrame& frame);
    void fillTexture(VkCommandBuffer commands, VkRenderPass renderPass, VkFramebuffer framebuffer, const Image& image,
                     VkPipeline pipeline, VkPipelineLayout layout, VkDescriptorSet from);
    void setViewport(VkCommandBuffer commands);
    void drawShadowMap(Flight& flight, const mssm::CanvasFrame& frame);
    void makeOcclusion(Flight& flight, const mssm::CanvasFrame& frame);
    template <typename TDraw>
    void drawCopies(Flight& flight, const TDraw& draw, VkPipeline pipeline, VkPipeline skinnedPipeline);
    void drawShapes(Drawing& drawing, size_t numDraws2d);
    void draw2d(Drawing& drawing, const mssm::CanvasDraw& draw);
    void prepare2d(Drawing& drawing);
    void draw3d(Drawing& drawing, size_t index);
    void readDrawingTime(Flight& flight);
    void setPipelineAndClip(Drawing& drawing, VkPipeline pipeline, const mssm::CanvasRect& clip);
};

#endif // VULKCANVASBACKEND_H
