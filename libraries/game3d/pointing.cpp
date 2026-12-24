#include "pointing.h"

#include <cmath>

namespace mssm {

namespace {

// How many pixels a thing of size 1 covers when it's 1 unit in front of the camera. The field
// of view goes from the bottom of the window to the top.
double pixelsPerUnit(Canvas2d& g, const CameraParams& camera)
{
    return g.height() / (2 * std::tan(camera.fov / 2));
}

} // namespace

Ray rayThrough(Canvas2d& g, const CameraParams& camera, Vec2d screenPos)
{
    double scale = pixelsPerUnit(g, camera);
    double right = (screenPos.x - g.width() / 2.0) / scale;
    double down = (screenPos.y - g.height() / 2.0) / scale;
    Vec3d  direction = camera.ForwardDir() + camera.RightDir() * right - camera.UpDir() * down;
    return {camera.camera, direction.unit()};
}

std::optional<Vec2d> toScreen(Canvas2d& g, const CameraParams& camera, Vec3d pos)
{
    Vec3d  toPos = pos - camera.camera;
    double depth = dot(toPos, camera.ForwardDir());
    if (depth <= 0) {
        return std::nullopt;
    }
    double scale = pixelsPerUnit(g, camera) / depth;
    return Vec2d{g.width() / 2.0 + dot(toPos, camera.RightDir()) * scale,
                 g.height() / 2.0 - dot(toPos, camera.UpDir()) * scale};
}

} // namespace mssm
