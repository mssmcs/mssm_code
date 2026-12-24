#ifndef MODELFILE_H
#define MODELFILE_H

#include "color.h"
#include "modelshapes.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mssm {

// A picture that is stored inside of a model file
struct PictureData {
    int                      width{0};
    int                      height{0};
    std::unique_ptr<Color[]> pixels;
};

// The triangles of a model that have the same picture, or none
struct ModelPart {
    Triangles                  triangles;
    std::string                pictureFile; // empty if there is none, or if it's in picture
    std::optional<PictureData> picture;
};

// Reads an OBJ or glTF file. The result has at least one triangle, and faces toward negative
// z if the file's model faces toward positive z, as most do. Model::load uses this.
std::vector<ModelPart> readModelFile(const std::string& path);

} // namespace mssm

#endif // MODELFILE_H
