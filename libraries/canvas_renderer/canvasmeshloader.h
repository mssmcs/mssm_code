#ifndef CANVASMESHLOADER_H
#define CANVASMESHLOADER_H

#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "canvasbackend.h"
#include "image.h"
#include "meshsimplifier.h"
#include "staticmesh.h"
#include "surfacemaps.h"

namespace mssm {

// The smallest box around a mesh's vertices, with its sides along x, y and z
struct MeshBox {
    Vec3f center;
    Vec3f halfSize;
};

class CanvasMesh : public StaticMeshInternal {
private:
    std::weak_ptr<CanvasBackend> weakBackend;
    MeshId                       mesh;
    uint32_t                     indexCount;
    uint32_t                     boneCount;
    std::optional<Image>         texture;
    SurfaceMaps                  maps;
    MeshBox                      box;
    struct BoneBox { // around the vertices that move with a bone
        uint32_t bone;
        MeshBox  box;
    };
    std::vector<BoneBox>         boneBoxes; // empty if it isn't known where bones move the vertices
    bool                         hasOpaqueColors;
    bool                         canBeCutOut; // by the back end
    bool                         canHaveLayers; // also

    // From the one with the most triangles to the one with the fewest. They come from the
    // simplifier a little later than the mesh.
    struct Version {
        MeshId mesh;
        float  error; // see SimplerMesh
        bool   isSmooth; // whether the version before it can change to this one smoothly
    };
    std::vector<Version>                 simplerVersions;
    std::shared_ptr<MeshSimplifier::Job> simplifying; // null when they're here, or if there aren't any
    void takeSimplerVersions();

public:
    template <typename TVertex>
    CanvasMesh(CanvasBackend& backend, MeshSimplifier& simplifier, const TriangularMesh<TVertex>& triMesh, std::optional<Image> texture, const SurfaceMaps& maps);
    ~CanvasMesh() override;

    CanvasMesh(const CanvasMesh&) = delete;
    CanvasMesh& operator=(const CanvasMesh&) = delete;

    MeshId       id() const { return mesh; }
    // Whether idWithin can return something other than id
    bool         hasSimplerVersions()
    {
        if (simplifying && simplifying->isReady()) {
            takeSimplerVersions();
        }
        return !simplerVersions.empty();
    }
    void         finishSimplifying() // otherwise, the simpler versions come a little later
    {
        if (simplifying) {
            simplifying->doNow();
        }
    }
    // The version with the fewest triangles whose surface is at most this far from the full mesh
    MeshId       idWithin(float maxError) const;
    // How far that version is on its way to the next one, from 0 to 1, if the surface can move this far
    float        toNextShape(MeshId version, float maxError) const;
    bool         changesSmoothly() const { return !simplerVersions.empty() && simplerVersions.front().isSmooth; }
    int          versionNumber(MeshId version) const; // 0 for the full mesh, and 1 for the next simpler one
    const MeshBox& getBox() const { return box; } // bones can move vertices out of it
    // A box around the mesh with its bones like this. It can be larger than the smallest one.
    // Empty if it isn't known.
    std::optional<MeshBox> boxWith(std::span<const BoneMatrix> bones) const;
    // Whether nothing shows through it, except where a cut-out has nothing. That can change with its texture.
    bool isOpaque() const { return hasOpaqueColors && (isCutOut() || !texture || texture->img->isOpaque()); }
    bool isCutOut() const { return canBeCutOut && hasOpaqueColors && maps.cutOut > 0 && texture; }
    uint32_t     getIndexCount() const override { return indexCount; }
    uint32_t     getBoneCount() const override { return boneCount; }
    MeshType     getMeshType() const override
    {
        return boneCount > 0 ? MeshType::Skinned : texture ? MeshType::Textured : MeshType::Standard;
    }
    const Image* getTexture() const override { return texture ? &*texture : nullptr; }
    bool hasLayers() const { return canHaveLayers && texture && maps.hasLayers(); }
    const SurfaceMaps& getMaps() const { return maps; }
};

// Meshes for any graphics back end that implements CanvasBackend. CanvasRenderer draws them.
class CanvasMeshLoader final : public MeshLoader {
private:
    CanvasBackend& backend;
    MeshSimplifier simplifier;

public:
    // The back end must outlive the loader. Meshes can outlive both, but then they are empty.
    explicit CanvasMeshLoader(CanvasBackend& backend) : backend{backend} {}

    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV>& triMesh) override;
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV>& triMesh, const Image& texture, const SurfaceMaps& maps) override;
    std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<SkinnedVertex>& triMesh, const Image& texture, const SurfaceMaps& maps) override;

    // Meshes get simpler versions in the background. This waits until all of them are there.
    void finishSimplifying() { simplifier.finish(); }

    // Not implemented for any back end yet. Use loadTriangularMesh() from triangularmesh.h.
    std::shared_ptr<StaticMeshInternal> loadMesh(const std::string& filepath) override;
};

} // namespace mssm

#endif // CANVASMESHLOADER_H
