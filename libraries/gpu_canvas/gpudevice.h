#ifndef GPUDEVICE_H
#define GPUDEVICE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "canvasbackend.h"

// What the drawing code in this library needs from a graphics API, such as WebGPU or Vulkan. It knows
// nothing about scenes, only about textures, buffers and triangles. Its model is the one of WebGPU,
// because that fits Vulkan, Direct3D 12 and Metal too. Everything special about an API stays in the class
// that implements GpuDevice for it.
//
// It only has what has moved to this library so far: everything but effects, halos, and the pass that
// draws to the window.

namespace mssm {

// What a GpuDevice creates. Each API has classes of its own for them. They can be destroyed at any time,
// even if a frame that uses them is still being drawn, but not after their GpuDevice.
class GpuObject {
public:
    GpuObject() = default;
    virtual ~GpuObject() = default;
    GpuObject(const GpuObject&) = delete;
    GpuObject& operator=(const GpuObject&) = delete;
};
class GpuTexture : public GpuObject {};
class GpuSampler : public GpuObject {};
class GpuBuffer : public GpuObject {};
class GpuShader : public GpuObject {};
class GpuBindLayout : public GpuObject {}; // what kinds of things a shader gets in one of its groups
class GpuBindings : public GpuObject {};   // the things themselves
class GpuPipeline : public GpuObject {};   // how to draw: the shaders, the vertices, and what happens to the pixels

enum class GpuFormat {
    R8,       // one number from 0 to 1, which is the red part
    RGBA8,    // four of them
    RGB9E5,   // colors that can be brighter than white, in 4 bytes
    RGBA16F,  // the same, more exactly, in 8 bytes
    Window,   // what the window has, or the picture that is drawn instead of one
    Depth32F, // how far away things are
};

// A new texture is 0 everywhere
struct GpuTextureInfo {
    int       width;
    int       height;
    GpuFormat format;
    int       numSizes{1};      // its own, and those of its smaller copies
    bool      canDrawTo{false}; // besides writing its pixels. Depths can only be drawn.
};

enum class GpuSamplerKind {
    Sharp,     // shows each pixel as a square
    Smooth,    // mixes pixels
    Repeating, // also mixes the smaller copies, and the texture goes on outside of 0 to 1
    Shadows,   // compares depths: how much of what is there is at most as large as another number
};

enum class GpuBufferKind {
    Vertices,
    Indices,  // 4 bytes each
    Uniforms, // a few values for a shader
    Storage,  // a list for a shader, as long as it needs to be
};

enum class GpuStage { Vertices, Pixels, Both };

struct GpuBindKind {
    enum class Kind { Texture, DepthTexture, Sampler, ShadowSampler, Uniforms, UniformsWithOffset, Storage };

    Kind     kind;
    GpuStage stage{GpuStage::Pixels}; // which part of the shader uses it
    size_t   minBytes{0};             // of a buffer: what the shader has at least. With an offset, it's all that it has.
};

// A texture, a sampler or a buffer, as the layout says
struct GpuBindValue {
    static constexpr int AllSizes = -1;

    const GpuTexture* texture{nullptr};
    int               size{AllSizes}; // or only one of the texture's sizes: 0 for its own, 1 for the first smaller copy
    const GpuSampler* sampler{nullptr};
    const GpuBuffer*  buffer{nullptr};
};

// The offsets for UniformsWithOffset are multiples of this
constexpr size_t GpuOffsetStep = 256;

struct GpuVertexValue {
    enum class Type { Float2, Float3, Float4, Color, Uint, UShort4 }; // a Color is 4 bytes, which the shader gets as numbers from 0 to 1

    Type   type;
    size_t offset; // in the vertex
};

struct GpuVertexBuffer {
    size_t                      vertexSize;
    std::vector<GpuVertexValue> values;
    uint32_t                    firstLocation{0};    // in the shader, of the first value. The others follow.
    bool                        isPerInstance{false}; // otherwise it's for each vertex
};

enum class GpuBlend {
    None, // the new color replaces the old one
    Over, // using its alpha, which is not premultiplied
};

struct GpuColorTarget {
    enum class Written { Nothing, Color, All }; // Color leaves the alpha as it is

    GpuFormat format;
    GpuBlend  blend{GpuBlend::Over};
    Written   written{Written::All};
};

// Which pixels are drawn, by their depths and the ones that are there. The pass must have depths.
struct GpuDepthUse {
    enum class Compare { Always, Less, LessOrEqual, Greater };

    Compare draws{Compare::Always};
    bool    isWritten{false};
};

struct GpuPipelineInfo {
    const GpuShader*                  shader;
    const char*                       vertexFunction;
    const char*                       fragmentFunction{nullptr}; // can be missing if there are only depths
    std::vector<const GpuBindLayout*> layouts;                   // of group 0, 1, ...
    std::vector<GpuVertexBuffer>      vertexBuffers{};
    std::vector<GpuColorTarget>       colors{};
    std::optional<GpuDepthUse>        depth{};                   // if the pass has depths
    int                               numSamples{1};
    bool                              isLines{false};            // otherwise it's triangles
    bool                              hidesBack{false};          // of triangles. Their front shows its corners counterclockwise.
    bool                              alphaIsCoverage{false};    // the alpha says how many of a pixel's samples are drawn
};

// A pass that draws to textures other than the window. Each can have one of these, or both.
struct GpuPassInfo {
    struct Color {
        const GpuTexture* texture;
        int               size{0};         // as in GpuBindValue
    };
    struct Depth {
        const GpuTexture* texture;
        float             startsWith; // the depth that is everywhere at first
    };

    std::optional<Color> color{}; // starts with 0 everywhere
    std::optional<Depth> depth{};
};

struct GpuRange {
    uint32_t first;
    uint32_t count;
};

// Draws to one or more textures, until it's destroyed. Each setting stays until it changes.
class GpuPass {
public:
    GpuPass() = default;
    virtual ~GpuPass() = default;
    GpuPass(const GpuPass&) = delete;
    GpuPass& operator=(const GpuPass&) = delete;

    virtual void setPipeline(const GpuPipeline& pipeline) = 0; // before the bindings

    // offset: for UniformsWithOffset, in bytes
    virtual void setBindings(uint32_t group, const GpuBindings& bindings, std::optional<size_t> offset = std::nullopt) = 0;

    // slot: which of GpuPipelineInfo::vertexBuffers it is
    virtual void setVertices(uint32_t slot, const GpuBuffer& buffer) = 0;
    virtual void setIndices(const GpuBuffer& buffer) = 0;
    virtual void setClip(const CanvasRect& pixels) = 0;     // at first, it's everything
    virtual void setViewport(const CanvasRect& pixels) = 0; // where the corners of the shader's picture are. Also everything at first.
    virtual void draw(const GpuRange& vertices, const GpuRange& instances = {0, 1}) = 0;
    virtual void drawIndexed(uint32_t indexCount, const GpuRange& instances) = 0;
};

class GpuDevice {
public:
    GpuDevice() = default;
    virtual ~GpuDevice() = default;
    GpuDevice(const GpuDevice&) = delete;
    GpuDevice& operator=(const GpuDevice&) = delete;

    // Throws a std::runtime_error if it's too large for the graphics card
    virtual std::unique_ptr<GpuTexture> createTexture(const GpuTextureInfo& info) = 0;

    // size: 0 for the texture itself, 1 for the first smaller copy, and so on. The rest is as in
    // CanvasBackend::updateTexture.
    virtual void writeTexture(GpuTexture& texture, int size, const CanvasRect& rect, const void* pixels, int bytesPerRow) = 0;

    virtual std::unique_ptr<GpuSampler> createSampler(GpuSamplerKind kind) = 0;

    // Throws a std::runtime_error if it's too large
    virtual std::unique_ptr<GpuBuffer> createBuffer(GpuBufferKind kind, size_t numBytes) = 0;

    // From its start. This is for the next frame, and doesn't change the ones before it.
    virtual void writeBuffer(GpuBuffer& buffer, const void* data, size_t numBytes) = 0;

    // The code is one of those in gpushaders.h
    virtual std::unique_ptr<GpuShader> createShader(const char* code) = 0;

    // The first one is binding 0 in the shader, and so on
    virtual std::unique_ptr<GpuBindLayout> createBindLayout(std::span<const GpuBindKind> kinds) = 0;
    virtual std::unique_ptr<GpuBindings> createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values) = 0;

    virtual std::unique_ptr<GpuPipeline> createPipeline(const GpuPipelineInfo& info) = 0;

    // Only one pass can be there at a time
    virtual std::unique_ptr<GpuPass> beginPass(const GpuPassInfo& info) = 0;
};

} // namespace mssm

#endif // GPUDEVICE_H
