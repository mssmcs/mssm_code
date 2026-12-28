#include "staticmesh.h"

#include "surfacemaps.h"


FaceData::FaceData()
{
    c = mssm::WHITE;
}

StaticMesh::StaticMesh(MeshLoader& meshLoader, const TriangularMesh<Vertex3dUV>& triMesh)
    : meshLoader(meshLoader)
{
    internal = meshLoader.createMesh(triMesh);
}

StaticMesh::StaticMesh(MeshLoader& meshLoader, const TriangularMesh<Vertex3dUV>& triMesh, const mssm::Image& texture)
    : StaticMesh(meshLoader, triMesh, texture, {})
{
}

StaticMesh::StaticMesh(MeshLoader& meshLoader, const TriangularMesh<SkinnedVertex>& triMesh, const mssm::Image& texture)
    : StaticMesh(meshLoader, triMesh, texture, {})
{
}

StaticMesh::StaticMesh(MeshLoader& meshLoader, const TriangularMesh<Vertex3dUV>& triMesh, const mssm::Image& texture, const mssm::SurfaceMaps& maps)
    : meshLoader(meshLoader)
{
    internal = meshLoader.createMesh(triMesh, texture, maps);
}

StaticMesh::StaticMesh(MeshLoader& meshLoader, const TriangularMesh<SkinnedVertex>& triMesh, const mssm::Image& texture, const mssm::SurfaceMaps& maps)
    : meshLoader(meshLoader)
{
    internal = meshLoader.createMesh(triMesh, texture, maps);
}

StaticMesh::StaticMesh(MeshLoader& meshLoader, const std::string& filepath)
    : meshLoader(meshLoader)
{
    internal = meshLoader.loadMesh(filepath);
}
