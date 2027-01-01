#include "gpumeshes.h"

#include <utility>

namespace mssm {

std::unique_ptr<GpuBuffer> GpuMeshes::createBuffer(GpuBufferKind kind, const void* data, size_t numBytes)
{
    auto buffer = gpu.createBuffer(kind, numBytes);
    gpu.writeBuffer(*buffer, data, numBytes);
    return buffer;
}

MeshId GpuMeshes::add(std::shared_ptr<GpuBuffer> vertices, const std::vector<uint32_t>& indices, bool hasBones)
{
    auto indexBuffer = createBuffer(GpuBufferKind::Indices, indices.data(), indices.size() * sizeof(uint32_t));
    meshes.emplace(nextId, Mesh{std::move(vertices), std::move(indexBuffer), static_cast<uint32_t>(indices.size()), hasBones, nullptr});
    return nextId++;
}

MeshId GpuMeshes::create(const std::vector<Vertex3dUV>& vertices, const std::vector<uint32_t>& indices)
{
    return add(createBuffer(GpuBufferKind::Vertices, vertices.data(), vertices.size() * sizeof(Vertex3dUV)), indices, false);
}

MeshId GpuMeshes::create(const std::vector<SkinnedVertex>& vertices, const std::vector<uint32_t>& indices)
{
    return add(createBuffer(GpuBufferKind::Vertices, vertices.data(), vertices.size() * sizeof(SkinnedVertex)), indices, true);
}

MeshId GpuMeshes::createSimpler(MeshId mesh, const std::vector<uint32_t>& indices)
{
    auto& original = meshes.at(mesh);
    return add(original.vertices, indices, original.hasBones);
}

void GpuMeshes::setNextShape(MeshId mesh, const std::vector<Vertex3dUV>& vertices)
{
    meshes.at(mesh).nextShape = createBuffer(GpuBufferKind::Vertices, vertices.data(), vertices.size() * sizeof(Vertex3dUV));
}

} // namespace mssm
