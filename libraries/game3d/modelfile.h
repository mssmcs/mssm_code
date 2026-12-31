#ifndef MODELFILE_H
#define MODELFILE_H

#include "modelshapes.h"
#include "picturedata.h"
#include "skeleton.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace mssm {

struct ModelPicture {
    std::string                file; // empty if it's already in data
    std::optional<PictureData> data;
};

// The triangles of a model that have the same pictures, or none, and the same material
struct ModelPart {
    Triangles                     triangles; // empty if they're in skinned
    TriangularMesh<SkinnedVertex> skinned;   // for the skeleton to move

    // Which of ModelFile::pictures it has. See SurfaceMaps for the last two.
    std::optional<size_t> picture;
    std::optional<size_t> bumps;
    std::optional<size_t> roughnessAndMetal; // one picture for both

    double cutOut{0}; // also as in SurfaceMaps

    // The material, if the file has one. See MeshLook. Its picture is multiplied by these.
    std::optional<double> roughness;
    std::optional<double> metal;
};

struct ModelFile {
    std::vector<ModelPart>    parts;
    std::vector<ModelPicture> pictures; // parts can share them
    std::optional<Skeleton>   skeleton; // only if the file has animations, and then every part is skinned
};

// Reads an OBJ or glTF file. The result has at least one triangle, and faces toward negative
// z if the file's model faces toward positive z, as most do. Model::load uses this.
ModelFile readModelFile(const std::string& path);

} // namespace mssm

#endif // MODELFILE_H
