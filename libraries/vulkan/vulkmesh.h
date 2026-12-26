#ifndef VULKMESH_H
#define VULKMESH_H

#include "image.h"
#include "staticmesh.h"
#include "vulkbuffer.h"
#include "vulkcommandbuffers.h"

#include <concepts>
#include <optional>
#include <utility>

class VulkMeshBase : public StaticMeshInternal
{
public:
    // Frees the GPU's memory early, for a mesh that the program keeps longer than the window
    virtual void release() = 0;
};

// A mesh in the GPU's own memory
template <typename TVertex>
class VulkMesh : public VulkMeshBase
{
    VulkBuffer<TVertex>  vertexBuffer;
    VulkBuffer<uint32_t> indexBuffer;
    uint32_t             indexCount;
    uint32_t             boneCount;
    std::optional<mssm::Image> texture;

public:
    VulkMesh(VulkDevice& device, VulkCommandPool& commandPool, const TriangularMesh<TVertex>& mesh, std::optional<mssm::Image> texture);

    uint32_t           getIndexCount() const override { return indexCount; }
    uint32_t           getBoneCount() const override { return boneCount; }
    const mssm::Image* getTexture() const override { return texture ? &*texture : nullptr; }
    MeshType           getMeshType() const override
    {
        if (std::same_as<TVertex, SkinnedVertex>) {
            return MeshType::Skinned;
        }
        return texture ? MeshType::Textured : MeshType::Standard;
    }

    void draw(VulkCommandBuffer& commands);

    void release() override
    {
        vertexBuffer = VulkBuffer<TVertex>{};
        indexBuffer = VulkBuffer<uint32_t>{};
    }

private:
    // Copying through a buffer that the program can write to is the only way in
    template <typename T>
    static VulkBuffer<T> stagingBuffer(VulkDevice& device, const std::vector<T>& data)
    {
        VulkBuffer<T> buffer(device, data.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                             VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        buffer.copyFrom(data);
        return buffer;
    }
};

template <typename TVertex>
VulkMesh<TVertex>::VulkMesh(VulkDevice& device, VulkCommandPool& commandPool, const TriangularMesh<TVertex>& mesh,
                            std::optional<mssm::Image> texture)
    : indexCount{static_cast<uint32_t>(mesh.indices.size())}, boneCount{countBones(mesh.vertices)}, texture{std::move(texture)}
{
    auto stagedVertices = stagingBuffer(device, mesh.vertices);
    auto stagedIndices = stagingBuffer(device, mesh.indices);
    vertexBuffer.initialize(device, mesh.vertices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    indexBuffer.initialize(device, mesh.indices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VulkCommandBuffer::oneTimeCommmand(commandPool, [&](VulkDevice&, VulkCommandBuffer& commands) {
        commands.copyBuffer(stagedVertices, vertexBuffer, sizeof(TVertex) * mesh.vertices.size());
        commands.copyBuffer(stagedIndices, indexBuffer, sizeof(uint32_t) * mesh.indices.size());
    });
}

template <typename TVertex>
void VulkMesh<TVertex>::draw(VulkCommandBuffer& commands)
{
    commands.bindVertexBuffer(vertexBuffer, 0, 0);
    commands.bindIndexBuffer(indexBuffer, 0);
    commands.drawIndexed(indexCount, 1, 0, 0, 0);
}

#endif // VULKMESH_H
