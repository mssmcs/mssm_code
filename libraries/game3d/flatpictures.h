#ifndef FLATPICTURES_H
#define FLATPICTURES_H

#include "modelfile.h"
#include "picturedata.h"

#include <optional>
#include <vector>

namespace mssm {

// Pictures of a model from all sides, which are drawn instead of it when it's far away. Then a tree only
// has a few triangles.
struct FlatPictures {
    // The pictures are next to each other in a square. The first one is from positive z, and each of the
    // others is from a bit farther to the right around the model. Gaps between leaves are see-through.
    PictureData colors;

    // As for a Material. The alpha says how far what's in the picture is in front of the model's middle, from
    // 0 at -radius to 255 at radius.
    PictureData bumps;

    Triangles card;      // what the pictures are on. The shader turns it to the camera.
    double    radius{0}; // half of the card's width
    double    roughness{1};
};

// Nothing if the model has no leaves, or so few triangles that it wouldn't help. Every picture needs its data, and
// the model's middle has to be at 0, 0, 0.
std::optional<FlatPictures> takeFlatPictures(const std::vector<ModelPart>& parts, const std::vector<ModelPicture>& pictures);

} // namespace mssm

#endif // FLATPICTURES_H
