#ifndef GPULASTINGBACKEND_H
#define GPULASTINGBACKEND_H

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "canvasbackend.h"
#include "gpucanvasbackend.h"

namespace mssm {

// A GpuCanvasBackend that can move to a new connection to the GPU, for when the old one is lost.
// The program's images, meshes and effects stay the same ones. A lost GPU can't give anything back,
// so this also keeps all of them in the computer's own memory.
class GpuLastingBackend : public CanvasBackend {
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
        std::vector<Vertex3dUV>                           nextShape; // empty if it has none
    };
    struct Effect {
        std::string code;
        std::string name;
        EffectBlend blend;
    };

    std::unique_ptr<GpuCanvasBackend> backend; // null while there is no connection
    GpuCanvasBackend::NextIds         nextIds{};
    std::map<TextureId, Texture>         textures;
    std::map<MeshId, Mesh>               meshes;
    std::map<EffectId, Effect>           effects;
    const bool                           canHaveEffects;
    bool                                 isMeasuring{false};

protected:
    // Throws if there is no connection
    GpuCanvasBackend& connected() const;

public:
    explicit GpuLastingBackend(std::unique_ptr<GpuCanvasBackend> backend);

    // Before the connection to the GPU is closed, and after there is a new one, with a back end that uses
    // it. In between, this can't draw or make anything.
    void disconnect();
    void reconnect(std::unique_ptr<GpuCanvasBackend> restored);

    TextureId createTexture(int width, int height, TextureFormat format, TextureFilter filter) override;
    void updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void updateSmallerCopy(TextureId texture, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow) override;
    void destroyTexture(TextureId texture) override;
    MeshId createMesh(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices) override;
    MeshId createMesh(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices) override;
    MeshId createSimplerMesh(MeshId mesh, const std::vector<uint32_t>& indices) override;
    void setNextShape(MeshId mesh, const std::vector<Vertex3dUV>& vertices) override;
    void destroyMesh(MeshId mesh) override;
    bool hasEffects() const override { return canHaveEffects; }
    bool hasCutOuts() const override { return true; }
    bool hasLayers() const override { return true; }
    CanvasEffect createEffect(const std::string& code, const std::string& name, EffectBlend blend) override;
    void destroyEffect(EffectId effect) override;
    void draw(const CanvasFrame& frame) override { connected().draw(frame); }
    void measureDrawing() override;
    double getDrawingMs() const override { return backend ? backend->getDrawingMs() : 0; }
};

// Connects to the GPU again after it was lost. That can take some time, and at first there may be only a
// slower one. So this calls connect until it returns true. It should return false or throw a
// std::runtime_error if it didn't work, and disconnect is called then. With isLate, it's time to take any
// GPU. After half a minute, this gives up and throws what connect throws.
void connectAgain(const std::function<bool(bool isLate)>& connect, const std::function<void()>& disconnect);

} // namespace mssm

#endif // GPULASTINGBACKEND_H
