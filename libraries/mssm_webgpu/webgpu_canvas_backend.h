#ifndef WEBGPU_CANVAS_BACKEND_H
#define WEBGPU_CANVAS_BACKEND_H

#include <map>

#include "canvasbackend.h"
#include "webgpu_context.h"

namespace mssm {

// Draws a CanvasRenderer's frames with WebGPU.
// Edges are smoothed by taking 4 samples per pixel (MSAA).
class WebGpuCanvasBackend : public CanvasBackend {
private:
    struct Texture {
        WebGpuTexture   texture;
        WebGpuBindGroup bindGroup;
        TextureFormat   format;
    };

    WebGpuContext&    context;
    WGPUTextureFormat targetFormat;

    WebGpuSampler    smoothSampler;
    WebGpuSampler    sharpSampler;
    WebGpuBindLayout frameLayout;   // group 0: canvas size, the same for the whole frame
    WebGpuBindLayout textureLayout; // group 1: the texture and its sampler
    WebGpuPipeline   colorPipeline; // for plain colors and RGBA textures
    WebGpuPipeline   alphaPipeline; // for Alpha textures
    WebGpuBuffer     canvasSize;
    WebGpuBindGroup  frameBindGroup;

    WebGpuBuffer vertexBuffer;
    uint64_t     vertexBufferSize{0};

    std::map<TextureId, Texture> textures;
    TextureId nextTextureId{1};
    TextureId white{NoTexture}; // one white pixel, for drawing plain colors

    WGPUTextureView   target{nullptr};
    uint32_t          targetWidth{0};
    uint32_t          targetHeight{0};
    WebGpuTexture     samples;
    WebGpuTextureView samplesView;
    uint32_t          samplesWidth{0};
    uint32_t          samplesHeight{0};

    WebGpuPipeline createPipeline(WGPUShaderModule shader, WGPUPipelineLayout layout, const char* fragmentFunction);
    void createSamples();
    void uploadVertices(const std::vector<CanvasVertex>& vertices);
    void drawTriangles(WGPURenderPassEncoder pass, const CanvasFrame& frame);

public:
    // The context must already be connected, and must outlive this object
    WebGpuCanvasBackend(WebGpuContext& context, WGPUTextureFormat targetFormat);

    // Where to draw the next frame. The size is in pixels.
    void setTarget(WGPUTextureView view, uint32_t width, uint32_t height);

    TextureId createTexture(int width, int height, TextureFormat format, TextureFilter filter) override;
    void updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void destroyTexture(TextureId texture) override;
    void draw(const CanvasFrame& frame) override;
};

} // namespace mssm

#endif // WEBGPU_CANVAS_BACKEND_H
