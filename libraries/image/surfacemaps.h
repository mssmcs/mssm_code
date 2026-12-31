#ifndef SURFACEMAPS_H
#define SURFACEMAPS_H

#include "image.h"

#include <optional>

namespace mssm {

// What a surface is like at each point, besides its color. Model::box and the
// others take them in a Material. These are the ones that glTF files have too.
struct SurfaceMaps {
    // Which way the surface leans, so that something flat looks bumpy: a normal map. Red goes
    // from left to right and green from bottom to top, with 128 in the middle, and blue is up.
    std::optional<Image> bumps{};

    // From 0 to 255 for a roughness and metal from 0 to 1. Roughness is in the green part, and
    // metal in the blue part, so one picture can have both. A gray one works for either.
    std::optional<Image> roughness{};
    std::optional<Image> metal{};

    // For leaves and fences. If this isn't 0, each point of the surface is either there or not. What is
    // less opaque than this in the mesh's own picture, from 0 to 1, is cut away. Both sides show.
    // Back ends without hasCutOuts blend the picture instead.
    double cutOut{0};
};

} // namespace mssm

#endif // SURFACEMAPS_H
