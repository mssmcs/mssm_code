#include "canvasmeshloader.h"

#include <stdexcept>
#include <utility>

namespace mssm {

template <typename TVertex>
CanvasMesh::CanvasMesh(CanvasBackend& backend, const TriangularMesh<TVertex>& triMesh, std::optional<Image> texture)
    : weakBackend{backend.weak()}, indexCount{static_cast<uint32_t>(triMesh.indices.size())}, boneCount{countBones(triMesh.vertices)}, texture{std::move(texture)}
{
    if (triMesh.indices.empty() || triMesh.indices.size() % 3 != 0) {
        throw std::runtime_error("A mesh needs 3 indices for each triangle, and at least one triangle");
    }
    for (auto index : triMesh.indices) {
        if (index >= triMesh.vertices.size()) {
            throw std::runtime_error("A mesh has an index with no vertex");
        }
    }
    mesh = backend.createMesh(triMesh.vertices, triMesh.indices);
}

CanvasMesh::~CanvasMesh()
{
    if (auto backend = weakBackend.lock()) {
        backend->destroyMesh(mesh);
    }
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<Vertex3dUV>& triMesh)
{
    return std::make_shared<CanvasMesh>(backend, triMesh, std::nullopt);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<Vertex3dUV>& triMesh, const Image& texture)
{
    if (!texture.img) {
        return createMesh(triMesh);
    }
    return std::make_shared<CanvasMesh>(backend, triMesh, texture);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<SkinnedVertex>& triMesh, const Image& texture)
{
    return std::make_shared<CanvasMesh>(backend, triMesh, texture);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::loadMesh(const std::string& /*filepath*/)
{
    throw std::runtime_error("Loading a mesh by its file name isn't implemented yet. Use loadTriangularMesh() and pass in the result.");
}

} // namespace mssm
