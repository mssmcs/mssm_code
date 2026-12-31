#include "modelcopies.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>

#include "matrix3d.h"

namespace mssm {

namespace {

// With fewer in each area, more of them are left out when they are out of view. With more, there
// are fewer areas to check.
constexpr size_t MaxCopiesInArea = 64;

float placeOf(const MeshCopy& copy, int axis)
{
    return copy.modelMatrix[3][axis];
}

// Cuts them in half again and again, across the direction in which they're spread the most. That
// works for any shape, and no matter how far apart they are. addArea gets a few at a time.
template <typename TAddArea>
void splitByPlace(std::span<MeshCopy> copies, const TAddArea& addArea)
{
    if (copies.size() <= MaxCopiesInArea) {
        addArea(copies);
        return;
    }
    int   widest = 0;
    float largestWidth = -1;
    for (int axis = 0; axis < 3; axis++) {
        auto [least, most] = std::ranges::minmax(copies, {}, [axis](auto& copy) { return placeOf(copy, axis); });
        float width = placeOf(most, axis) - placeOf(least, axis);
        if (width > largestWidth) {
            widest = axis;
            largestWidth = width;
        }
    }
    size_t half = copies.size() / 2;
    std::ranges::nth_element(copies, copies.begin() + static_cast<std::ptrdiff_t>(half), {}, [widest](auto& copy) { return placeOf(copy, widest); });
    splitByPlace(copies.first(half), addArea);
    splitByPlace(copies.subspan(half), addArea);
}

} // namespace

ModelCopies::ModelCopies(const Model& model) : model{model}
{
    constexpr double Most = std::numeric_limits<double>::max();
    Vec3d low{Most, Most, Most};
    Vec3d high{-Most, -Most, -Most};
    for (const auto& corner : model.parts->corners) {
        low = {std::min<double>(low.x, corner.x), std::min<double>(low.y, corner.y), std::min<double>(low.z, corner.z)};
        high = {std::max<double>(high.x, corner.x), std::max<double>(high.y, corner.y), std::max<double>(high.z, corner.z)};
    }
    if (low.x <= high.x) {
        center = (low + high) * 0.5;
        halfSize = (high - low) * 0.5;
    }
}

void ModelCopies::add(Vec3d pos, const Rotation& rotation, double scale, Color tint)
{
    add(pos, rotation, scale, tint, {.isOpaque = tint.a == 255, .glows = false, .glowAmount = 1, .roughness = {}, .metal = {}});
}

void ModelCopies::add(const Object3d& object)
{
    if (object.model.parts != model.parts) {
        throw std::logic_error("ModelCopies: this object has another model");
    }
    // It can be turned differently
    Rotation rotation = object.rotation * Rotation::yawPitchRoll(object.model.yaw - model.yaw, 0);
    add(object.pos, rotation, object.scale, object.tint,
        {.isOpaque = object.tint.a == 255, .glows = object.glows, .glowAmount = object.glowAmount, .roughness = object.roughness, .metal = object.metal});
}

void ModelCopies::add(Vec3d pos, const Rotation& rotation, double scale, Color tint, const Look& look)
{
    MeshCopy copy;
    placeMatrix(copy.modelMatrix, pos, rotation * Rotation::yawPitchRoll(model.yaw, 0), scale);
    copy.tint = tint;
    looks[look].copies.push_back(copy);
    numCopies++;
    isSorted = false;
}

void ModelCopies::clear()
{
    looks.clear();
    numCopies = 0;
    isSorted = true;
}

void ModelCopies::sort()
{
    for (auto& [look, same] : looks) {
        same.areas.clear();
        splitByPlace(std::span{same.copies}, [&, isOpaque = look.isOpaque](std::span<const MeshCopy> copies) {
            CopiesArea area{.numCopies = copies.size(), .isOpaque = isOpaque};
            constexpr float Most = std::numeric_limits<float>::max();
            float low[] = {Most, Most, Most};
            float high[] = {-Most, -Most, -Most};
            for (const auto& copy : copies) {
                auto& m = copy.modelMatrix;
                float scale = 0;
                for (int axis = 0; axis < 3; axis++) {
                    auto middle = static_cast<float>(m[0][axis] * center.x + m[1][axis] * center.y + m[2][axis] * center.z + m[3][axis]);
                    auto half = static_cast<float>(std::abs(m[0][axis]) * halfSize.x + std::abs(m[1][axis]) * halfSize.y + std::abs(m[2][axis]) * halfSize.z);
                    low[axis] = std::min(low[axis], middle - half);
                    high[axis] = std::max(high[axis], middle + half);
                    scale += m[0][axis] * m[0][axis]; // the same in every direction
                }
                area.largestScale = std::max(area.largestScale, std::sqrt(scale));
            }
            area.center = Vec3f{(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, (low[2] + high[2]) / 2};
            area.halfSize = Vec3f{(high[0] - low[0]) / 2, (high[1] - low[1]) / 2, (high[2] - low[2]) / 2};
            same.areas.push_back(area);
        });
    }
    isSorted = true;
}

void ModelCopies::draw(Canvas3d& g)
{
    if (!isSorted) {
        sort();
    }
    for (const auto& [look, same] : looks) {
        for (const auto& part : model.parts->parts) {
            MeshLook meshLook{.glows = look.glows, .glowAmount = look.glowAmount, .roughness = look.roughness ? look.roughness : part.roughness,
                              .metal = look.metal ? look.metal : part.metal, .bones = model.parts->bones};
            g.drawCopies(*part.mesh, same.copies, same.areas, meshLook);
        }
    }
}

} // namespace mssm
