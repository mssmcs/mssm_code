#ifndef SURFACEMAPS_H
#define SURFACEMAPS_H

#include "image.h"

#include <array>
#include <cstddef>
#include <optional>

namespace mssm {

constexpr size_t MaxLayers = 3; // besides the mesh's own picture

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

    // For ground: pictures that blend with the mesh's own one. The red, green and blue of a corner's
    // color, from 0 to 1, aren't a color then. They say how much there is of each layer. What is left up
    // to a sum of 1 is the mesh's own picture. Back ends without hasLayers only show that one.
    std::array<std::optional<Image>, MaxLayers> layers{};

    bool hasLayers() const { return layers[0].has_value(); } // the others can be missing
};

} // namespace mssm

#endif // SURFACEMAPS_H
