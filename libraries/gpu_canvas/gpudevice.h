#ifndef GPUDEVICE_H
#define GPUDEVICE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "canvasbackend.h"

// What the drawing code in this library needs from a graphics API, such as WebGPU or Vulkan. It knows
// nothing about scenes, only about textures, buffers and triangles. Its model is the one of WebGPU,
// because that fits Vulkan, Direct3D 12 and Metal too. Everything special about an API stays in the class
// that implements GpuDevice for it.
//
// It only has what has moved to this library so far: the 2D drawing.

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
};

struct GpuTextureInfo {
    int       width;
    int       height;
    GpuFormat format;
    int       numSizes{1};      // its own, and those of its smaller copies
    bool      canDrawTo{false}; // besides writing its pixels
};

struct GpuSamplerInfo {
    bool isSmooth{true}; // mixes pixels, instead of showing them as squares
};

enum class GpuBufferKind {
    Vertices,
    Uniforms, // a few values for a shader
    Storage,  // a list for a shader, as long as it needs to be
};

struct GpuBindKind {
    enum class Kind { Texture, Sampler, Uniforms, Storage };

    Kind   kind;
    bool   isForVertices{false}; // otherwise it's for the pixels
    size_t minBytes{0};          // of a buffer: what the shader has at least. 0 if that isn't checked.
};

// One of these, as the layout says
struct GpuBindValue {
    const GpuTexture* texture{nullptr};
    const GpuSampler* sampler{nullptr};
    const GpuBuffer*  buffer{nullptr};
};

struct GpuVertexValue {
    enum class Type { Float2, Color, Uint }; // a Color is 4 bytes, which the shader gets as numbers from 0 to 1

    Type   type;
    size_t offset; // in the vertex. Its location in the shader is its place in GpuPipelineInfo::vertexValues.
};

enum class GpuBlend {
    None, // the new color replaces the old one
    Over, // using its alpha, which is not premultiplied
};

struct GpuColorTarget {
    GpuFormat format;
    GpuBlend  blend{GpuBlend::Over};
    bool      isWritten{true}; // otherwise it stays as it is
};

struct GpuPipelineInfo {
    const GpuShader*                  shader;
    const char*                       vertexFunction;
    const char*                       fragmentFunction;
    std::vector<const GpuBindLayout*> layouts; // of group 0, 1, ...
    size_t                            vertexSize;
    std::vector<GpuVertexValue>       vertexValues;
    std::vector<GpuColorTarget>       colors;
    bool                              hasDepth{false}; // if the pass has one. This draws over everything, and leaves it as it is.
    int                               numSamples{1};
};

// Draws to one or more textures. Each setting stays until it changes.
class GpuPass {
public:
    GpuPass() = default;
    virtual ~GpuPass() = default;
    GpuPass(const GpuPass&) = delete;
    GpuPass& operator=(const GpuPass&) = delete;

    virtual void setPipeline(const GpuPipeline& pipeline) = 0; // before the bindings
    virtual void setBindings(uint32_t group, const GpuBindings& bindings) = 0;
    virtual void setVertices(const GpuBuffer& buffer, size_t numBytes) = 0;
    virtual void setClip(const CanvasRect& pixels) = 0;
    virtual void draw(uint32_t firstVertex, uint32_t vertexCount) = 0;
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

    virtual std::unique_ptr<GpuSampler> createSampler(const GpuSamplerInfo& info) = 0;

    virtual std::unique_ptr<GpuBuffer> createBuffer(GpuBufferKind kind, size_t numBytes) = 0;

    // From its start. This is for the next frame, and doesn't change the ones before it.
    virtual void writeBuffer(GpuBuffer& buffer, const void* data, size_t numBytes) = 0;

    // The code is one of those in gpushaders.h
    virtual std::unique_ptr<GpuShader> createShader(const char* code) = 0;

    // The first one is binding 0 in the shader, and so on
    virtual std::unique_ptr<GpuBindLayout> createBindLayout(std::span<const GpuBindKind> kinds) = 0;
    virtual std::unique_ptr<GpuBindings> createBindings(const GpuBindLayout& layout, std::span<const GpuBindValue> values) = 0;

    virtual std::unique_ptr<GpuPipeline> createPipeline(const GpuPipelineInfo& info) = 0;
};

} // namespace mssm

#endif // GPUDEVICE_H
