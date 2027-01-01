#ifndef GPUMESHES_H
#define GPUMESHES_H

#include <map>
#include <memory>
#include <vector>

#include "canvasbackend.h"
#include "gpudevice.h"

namespace mssm {

// The meshes that a CanvasRenderer made, with their ids
class GpuMeshes {
public:
    struct Mesh {
        std::shared_ptr<GpuBuffer> vertices; // simpler versions of the mesh have the same ones
        std::unique_ptr<GpuBuffer> indices;
        uint32_t                   indexCount;
        bool                       hasBones;
        std::unique_ptr<GpuBuffer> nextShape{}; // null if it has none
    };

private:
    GpuDevice&             gpu;
    std::map<MeshId, Mesh> meshes;
    MeshId                 nextId{1};

    std::unique_ptr<GpuBuffer> createBuffer(GpuBufferKind kind, const void* data, size_t numBytes);
    MeshId add(std::shared_ptr<GpuBuffer> vertices, const std::vector<uint32_t>& indices, bool hasBones);

public:
    explicit GpuMeshes(GpuDevice& gpu) : gpu{gpu} {}

    MeshId getNextId() const { return nextId; }
    void setNextId(MeshId id) { nextId = id; }

    // As in CanvasBackend
    MeshId create(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices);
    MeshId create(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices);
    MeshId createSimpler(MeshId mesh, const std::vector<uint32_t>& indices);
    void setNextShape(MeshId mesh, const std::vector<Vertex3dUV>& vertices);
    void destroy(MeshId mesh) { meshes.erase(mesh); }

    const Mesh* find(MeshId mesh) const { return mesh == NoMesh ? nullptr : &meshes.at(mesh); } // null for NoMesh
};

} // namespace mssm

#endif // GPUMESHES_H
