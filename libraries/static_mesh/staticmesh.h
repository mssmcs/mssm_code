#ifndef STATICMESH_H
#define STATICMESH_H

#include "color.h"
#include "vec3d.h"
#include "vec2d.h"
#include <memory>
#include <string>
#include "triangularmesh.h"
#include "skinnedvertex.h"
#include "vertex3duv.h"

struct EdgeData {
    bool marked{};
    Vec3f normal;
};

struct VertexData {
    Vec3f pos;
    Vec3f normal;

    bool marked{};
};

// New struct for vertex data with UV coordinates
struct VertexDataUV {
    Vec3f pos;
    Vec3f normal;
    Vec2f uv; // Texture coordinates

    bool marked{};
};

struct FaceData {
    mssm::Color c;
    bool marked{};
    FaceData();
};

enum class MeshType {
    Standard,
    Textured,
    Skinned // bends with bones, and has a texture too
};

// Forward declarations
namespace mssm {
    class Graphics3d;
    class Image;
    struct SurfaceMaps;
}

class StaticMeshInternal {
public:
    virtual ~StaticMeshInternal() = default;
    virtual uint32_t getIndexCount() const = 0;
    virtual MeshType getMeshType() const = 0;
    virtual const mssm::Image* getTexture() const { return nullptr; }
    virtual uint32_t getBoneCount() const { return 0; } // how many bone matrices drawMesh needs
};

class MeshLoader {
public:
    virtual std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV> &triMesh) = 0;
    virtual std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<Vertex3dUV> &triMesh, const mssm::Image& texture, const mssm::SurfaceMaps& maps) = 0;
    virtual std::shared_ptr<StaticMeshInternal> createMesh(const TriangularMesh<SkinnedVertex> &triMesh, const mssm::Image& texture, const mssm::SurfaceMaps& maps) = 0;
    virtual std::shared_ptr<StaticMeshInternal> loadMesh(const std::string& filepath) = 0;
};

class StaticMesh {
protected:
    MeshLoader& meshLoader;
public:
    std::shared_ptr<StaticMeshInternal> internal;
public:
    StaticMesh(MeshLoader& meshLoader, const TriangularMesh<Vertex3dUV> &triMesh);
    StaticMesh(MeshLoader& meshLoader, const TriangularMesh<Vertex3dUV> &triMesh, const mssm::Image& texture);
    StaticMesh(MeshLoader& meshLoader, const TriangularMesh<SkinnedVertex> &triMesh, const mssm::Image& texture);
    StaticMesh(MeshLoader& meshLoader, const TriangularMesh<Vertex3dUV> &triMesh, const mssm::Image& texture, const mssm::SurfaceMaps& maps);
    StaticMesh(MeshLoader& meshLoader, const TriangularMesh<SkinnedVertex> &triMesh, const mssm::Image& texture, const mssm::SurfaceMaps& maps);
    StaticMesh(MeshLoader& meshLoader, const std::string& filepath);
};

#endif // STATICMESH_H
