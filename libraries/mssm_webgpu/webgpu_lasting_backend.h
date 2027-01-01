#ifndef WEBGPU_LASTING_BACKEND_H
#define WEBGPU_LASTING_BACKEND_H

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "canvasbackend.h"
#include "webgpu_canvas_backend.h"
#include "webgpu_context.h"

namespace mssm {

// A WebGpuCanvasBackend that can move to a new connection to the GPU, for when the old one is lost.
// The program's images, meshes and effects stay the same ones. A lost GPU can't give anything back,
// so this also keeps all of them in the computer's own memory.
class WebGpuLastingBackend : public CanvasBackend {
private:
    struct Texture {
        int           width;
        int           height;
        TextureFormat format;
        TextureFilter filter;
        std::vector<std::vector<uint8_t>> copies; // the pixels, then those of each smaller copy that the program gave
    };
    struct Mesh {
        // One of these. Simpler versions of a mesh have the same ones.
        std::shared_ptr<const std::vector<Vertex3dUV>>    vertices;
        std::shared_ptr<const std::vector<SkinnedVertex>> skinnedVertices;
        std::vector<uint32_t>                             indices;
    };
    struct Effect {
        std::string code;
        std::string name;
        EffectBlend blend;
    };

    std::unique_ptr<WebGpuCanvasBackend> backend; // null while there is no connection
    WebGpuCanvasBackend::NextIds         nextIds{};
    std::map<TextureId, Texture>         textures;
    std::map<MeshId, Mesh>               meshes;
    std::map<EffectId, Effect>           effects;
    bool                                 isMeasuring{false};

    WebGpuCanvasBackend& connected();

public:
    // The context must already be connected, and must outlive this object
    WebGpuLastingBackend(WebGpuContext& context, WGPUTextureFormat targetFormat);

    // Before the context disconnects, and after it's connected again. In between, this
    // can't draw or make anything.
    void disconnect();
    void reconnect(WebGpuContext& context, WGPUTextureFormat targetFormat);

    // See WebGpuCanvasBackend
    void setTarget(WGPUTextureView view, uint32_t width, uint32_t height) { connected().setTarget(view, width, height); }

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
    void draw(const CanvasFrame& frame) override { connected().draw(frame); }
    void measureDrawing() override;
    double getDrawingMs() const override { return backend ? backend->getDrawingMs() : 0; }
};

} // namespace mssm

#endif // WEBGPU_LASTING_BACKEND_H
