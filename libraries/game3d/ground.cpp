#include "ground.h"

#include "model.h"
#include "surfacemaps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace mssm {

void Ground::add(const Image& picture, std::function<double(const Vertex3dUV&)> amount)
{
    if (others.size() == MaxLayers) {
        throw std::invalid_argument("Ground: there can only be " + std::to_string(MaxLayers + 1) + " pictures");
    }
    others.push_back({picture, std::move(amount)});
}

void Ground::addWhere(const Image& picture, const std::function<double(double x, double z)>& amount)
{
    if (!amount) {
        throw std::invalid_argument("Ground::addWhere needs a function");
    }
    add(picture, [amount](const Vertex3dUV& corner) { return amount(corner.pos.x, corner.pos.z); });
}

void Ground::addOnSlopes(const Image& picture, double steepness)
{
    constexpr double Blend = 0.2; // from nothing to only this picture, in radians
    add(picture, [steepness](const Vertex3dUV& corner) {
        double angle = std::acos(std::clamp(static_cast<double>(corner.normal.y), -1.0, 1.0));
        return (angle - steepness) / Blend + 0.5;
    });
}

void Ground::setAmounts(Triangles& landscape) const
{
    for (auto& corner : landscape.vertices) {
        std::array<double, MaxLayers> amounts{};
        for (size_t i = 0; i < others.size(); i++) {
            double amount = others[i].amount(corner);
            if (std::isnan(amount)) {
                throw std::invalid_argument("Ground: how much there is of a picture at " + std::to_string(corner.pos.x) + ", " + std::to_string(corner.pos.z) + " isn't a number");
            }
            amount = std::clamp(amount, 0.0, 1.0);
            for (size_t before = 0; before < i; before++) {
                amounts[before] *= 1 - amount;
            }
            amounts[i] = amount;
        }
        corner.color = Vec4f{static_cast<float>(amounts[0]), static_cast<float>(amounts[1]), static_cast<float>(amounts[2]), 1.0f};
    }
}

std::unique_ptr<const StaticMesh> Ground::makeMesh(const Loader3d& g, const Triangles& landscape) const
{
    SurfaceMaps maps;
    maps.layers[0] = first; // there is none of it if there are no others, but it hides the repeats
    for (size_t i = 0; i < others.size(); i++) {
        maps.layers[i] = others[i].picture;
    }
    return std::make_unique<const StaticMesh>(g.meshes, landscape, first, maps);
}

} // namespace mssm
