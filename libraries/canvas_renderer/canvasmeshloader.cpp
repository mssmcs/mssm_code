#include "canvasmeshloader.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace mssm {

namespace {

const Vertex3dUV& corner(const Vertex3dUV& vertex) { return vertex; }
const Vertex3dUV& corner(const SkinnedVertex& vertex) { return vertex.corner; }

template <typename TVertex>
MeshBox findBox(const std::vector<TVertex>& vertices)
{
    Vec3f low = corner(vertices.at(0)).pos;
    Vec3f high = low;
    for (auto& vertex : vertices) {
        auto& p = corner(vertex).pos;
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    return {{(low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2},
            {(high.x - low.x) / 2, (high.y - low.y) / 2, (high.z - low.z) / 2}};
}

} // namespace

template <typename TVertex>
CanvasMesh::CanvasMesh(CanvasBackend& backend, const TriangularMesh<TVertex>& triMesh, std::optional<Image> texture, const SurfaceMaps& maps)
    : weakBackend{backend.weak()}, indexCount{static_cast<uint32_t>(triMesh.indices.size())}, boneCount{countBones(triMesh.vertices)}, texture{std::move(texture)}, maps{maps}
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
    hasOpaqueColors = std::ranges::all_of(triMesh.vertices, [](auto& vertex) { return corner(vertex).color.w >= 1; });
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
    return std::make_shared<CanvasMesh>(backend, triMesh, std::nullopt, SurfaceMaps{});
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<Vertex3dUV>& triMesh, const Image& texture, const SurfaceMaps& maps)
{
    if (!texture.img) {
        return createMesh(triMesh);
    }
    return std::make_shared<CanvasMesh>(backend, triMesh, texture, maps);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::createMesh(const TriangularMesh<SkinnedVertex>& triMesh, const Image& texture, const SurfaceMaps& maps)
{
    return std::make_shared<CanvasMesh>(backend, triMesh, texture, maps);
}

std::shared_ptr<StaticMeshInternal> CanvasMeshLoader::loadMesh(const std::string& /*filepath*/)
{
    throw std::runtime_error("Loading a mesh by its file name isn't implemented yet. Use loadTriangularMesh() and pass in the result.");
}

} // namespace mssm
