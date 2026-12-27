#include "canvasmeshloader.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace mssm {

namespace {

const Vec3f& position(const Vertex3dUV& vertex) { return vertex.pos; }
const Vec3f& position(const SkinnedVertex& vertex) { return vertex.corner.pos; }

template <typename TVertex>
MeshBox findBox(const std::vector<TVertex>& vertices)
{
    Vec3f low = position(vertices.at(0));
    Vec3f high = low;
    for (auto& vertex : vertices) {
        auto& p = position(vertex);
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    return {{(low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2},
            {(high.x - low.x) / 2, (high.y - low.y) / 2, (high.z - low.z) / 2}};
}

} // namespace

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
    box = findBox(triMesh.vertices);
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
