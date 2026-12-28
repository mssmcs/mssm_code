#ifndef MODELFILE_H
#define MODELFILE_H

#include "modelshapes.h"
#include "picturedata.h"
#include "skeleton.h"

#include <optional>
#include <string>
#include <vector>

namespace mssm {

// The triangles of a model that have the same picture, or none, and the same material
struct ModelPart {
    Triangles                     triangles; // empty if they're in skinned
    TriangularMesh<SkinnedVertex> skinned;   // for the skeleton to move
    std::string                   pictureFile; // empty if there is none, or if it's in picture
    std::optional<PictureData>    picture;     // one that's stored in the model file

    // The material, if the file has one. See MeshLook.
    std::optional<double> roughness;
    std::optional<double> metal;
};

struct ModelFile {
    std::vector<ModelPart>  parts;
    std::optional<Skeleton> skeleton; // only if the file has animations, and then every part is skinned
};

// Reads an OBJ or glTF file. The result has at least one triangle, and faces toward negative
// z if the file's model faces toward positive z, as most do. Model::load uses this.
ModelFile readModelFile(const std::string& path);

} // namespace mssm

#endif // MODELFILE_H
