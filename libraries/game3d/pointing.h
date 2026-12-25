#ifndef POINTING_H
#define POINTING_H

#include "canvas3d.h"
#include "shapes3d.h"
#include "vec2d.h"

#include <optional>

namespace mssm {

// These go from the screen to the scene and back. Pass the same camera as to setCameraParams.

// A ray from the camera through a position on the screen. To pick things with the mouse:
//
//     Ray ray = rayThrough(g, camera, g.mousePos());
//     for (Object3d& crate : crates) {
//         crate.tint = hitDistance(ray, crate.box()) ? YELLOW : WHITE;
//     }
//
// In a first-person game, use the middle of the window: {g.width() / 2.0, g.height() / 2.0}.
Ray rayThrough(Canvas2d& g, const CameraParams& camera, Vec2d screenPos);

// Where a position in the scene is on the screen, to put a name above a player. Empty if it's
// behind the camera. It can be outside the window.
std::optional<Vec2d> toScreen(Canvas2d& g, const CameraParams& camera, Vec3d pos);

} // namespace mssm

#endif // POINTING_H
