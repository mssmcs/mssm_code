#ifndef CANVASMESHLOADER_H
#define CANVASMESHLOADER_H

#include <optional>

#include "canvasbackend.h"
#include "image.h"
#include "staticmesh.h"

namespace mssm {

class CanvasMesh : public StaticMeshInternal {
private:
    CanvasBackend&       backend;
    MeshId               mesh;
    uint32_t             indexCount;
    uint32_t             boneCount;
    std::optional<Image> texture;

public:
    template <typename TVertex>
    CanvasMesh(CanvasBackend& backend, const TriangularMesh<TVertex>& triMesh, std::optional<Image> texture);
    ~CanvasMesh() override;

    CanvasMesh(const CanvasMesh&) = delete;
    CanvasMesh& operator=(const CanvasMesh&) = delete;

    MeshId       id() const { return mesh; }
    uint32_t     getIndexCount() const override { return indexCount; }
    uint32_t     getBoneCount() const override { return boneCount; }
    MeshType     getMeshType() const override
    {
        return boneCount > 0 ? MeshType::Skinned : texture ? MeshType::Textured : MeshType::Standard;
    }
    const Image* getTexture() const override { return texture ? &*texture : nullptr; }
};

// Meshes for any graphics back end that implements CanvasBackend. CanvasRenderer draws them.
class CanvasMeshLoader final : public MeshLoader {
private:
    CanvasBackend& backend;

public:
    // The back end must outlive the loader and all of its meshes
    explicit CanvasMeshLoader(CanvasBackend& backend) : backend{backend} {}

    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV>& triMesh) override;
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV>& triMesh, const Image& texture) override;
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<SkinnedVertex>& triMesh, const Image& texture) override;

    // Not implemented for any back end yet. Use loadTriangularMesh() from triangularmesh.h.
    std::shared_ptr<StaticMeshInternal> loadMesh(const std::string& filepath) override;

    // Nothing to do, because CanvasRenderer keeps the meshes it draws until they are on screen
    void queueForDestruction(std::shared_ptr<StaticMeshInternal> /*mesh*/) override {}
};

} // namespace mssm

#endif // CANVASMESHLOADER_H
