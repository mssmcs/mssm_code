#include "detailmarkers.h"

#include <algorithm>
#include <cmath>

namespace mssm {

// Bright, and not green like plants
Color DetailMarkers::colorOf(int level)
{
    static const Color colors[NumLevels] = {WHITE, Color(0, 230, 255), Color(40, 110, 255), Color(160, 70, 255),
                                            Color(255, 90, 220), Color(255, 140, 0), Color(220, 20, 20), Color(255, 240, 0)};
    return colors[std::clamp(level, 0, NumLevels - 1)];
}

const char* DetailMarkers::nameOf(int level)
{
    static const char* const names[NumLevels] = {"Full detail", "Simpler 1", "Simpler 2", "Simpler 3", "Simpler 4", "Simpler 5", "Simpler 6", "Flat picture"};
    return names[std::clamp(level, 0, NumLevels - 1)];
}

void DetailMarkers::add(const MeshBox& box, const mat4x4& model, int level)
{
    const float center[] = {box.center.x, box.center.y, box.center.z};
    const float halfSize[] = {box.halfSize.x, box.halfSize.y, box.halfSize.z};
    double      middle[3];
    double      half[3]; // of a box in the world
    for (int axis = 0; axis < 3; axis++) {
        middle[axis] = model[3][axis];
        half[axis] = 0;
        for (int i = 0; i < 3; i++) {
            middle[axis] += model[i][axis] * center[i];
            half[axis] += std::abs(model[i][axis]) * halfSize[i];
        }
    }
    auto&       marked = models[{model[3][0], model[3][1], model[3][2]}];
    const Vec3d top{middle[0], middle[1] + half[1], middle[2]};
    if (marked.levels.empty() || top.y > marked.top.y) {
        marked.top = top;
    }
    marked.width = std::max(marked.width, 2 * std::max(half[0], half[2]));
    marked.levels.push_back(level);
}

std::vector<Vertex3dUV> DetailMarkers::takeTriangles(Vec3d eye, Vec3d target, Vec3d up, double pixelsPerUnit)
{
    std::vector<Vertex3dUV> triangles;
    const Vec3d             toCamera = (eye - target).unit();
    const Vec3d             right = crossProduct(up, toCamera).unit();
    const Vec3d             above = crossProduct(toCamera, right);
    for (const auto& [place, marked] : models) {
        const double distance = (marked.top - eye).magnitude();
        if (distance <= 0) {
            continue;
        }
        const double pixel = distance / pixelsPerUnit;
        const double size = std::clamp(0.12 * marked.width / pixel, 4.0, 14.0) * pixel;
        const double edge = 1.5 * pixel;
        auto         addRect = [&](double left, double bottom, double width, double height, Color color, double closer) {
            // Moving it straight to the eye doesn't change where it is on the screen
            auto corner = [&](double x, double y) {
                const Vec3d pos = marked.top + right * x + above * y;
                return Vertex3dUV{pos + (eye - pos) * closer, toCamera, color, Vec2f{0, 0}};
            };
            const Vertex3dUV a = corner(left, bottom);
            const Vertex3dUV b = corner(left + width, bottom);
            const Vertex3dUV c = corner(left + width, bottom + height);
            const Vertex3dUV d = corner(left, bottom + height);
            triangles.insert(triangles.end(), {a, b, c, a, c, d});
        };
        const double width = size * static_cast<double>(marked.levels.size());
        addRect(-width / 2 - edge, size / 2 - edge, width + 2 * edge, size + 2 * edge, BLACK, 0);
        for (size_t i = 0; i < marked.levels.size(); i++) {
            addRect(-width / 2 + size * static_cast<double>(i), size / 2, size, size, colorOf(marked.levels[i]), 0.01);
        }
    }
    models.clear();
    return triangles;
}

void drawDetailLegend(Canvas2d& canvas)
{
    constexpr double Top = 50; // below the frame times
    constexpr double RowHeight = 20;
    canvas.rect({5, Top}, 130, RowHeight * DetailMarkers::NumLevels + 8, TRANSPARENT, Color(0, 0, 0, 170));
    for (int level = 0; level < DetailMarkers::NumLevels; level++) {
        const double y = Top + 4 + RowHeight * level;
        canvas.rect({12, y + 4}, 12, 12, TRANSPARENT, DetailMarkers::colorOf(level));
        canvas.text({32, y + RowHeight / 2}, 15, DetailMarkers::nameOf(level), WHITE, HAlign::left, VAlign::center);
    }
}

} // namespace mssm
