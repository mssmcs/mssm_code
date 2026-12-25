#include "orbitcamera.h"

#include "cameracontrols.h"

#include <algorithm>
#include <cmath>

namespace mssm {

OrbitCamera::OrbitCamera(Vec3d target, double distance) : distance{distance}
{
    this->target = target;
    fov = NarrowView;
    place();
}

void OrbitCamera::update(const EventSource& g)
{
    if (g.isMousePressed(MouseButton::Left) && !g.onMousePress(MouseButton::Left)) {
        // The scene turns along with the mouse
        yaw -= g.mouseMovement().x * 0.01;
        pitch += g.mouseMovement().y * 0.01;
    }

    Vec2d stick = rightStickTurn(g);
    yaw += stick.x;
    pitch -= stick.y;

    distance *= std::pow(1.1, -g.getWheelDelta());
    place();
}

void OrbitCamera::place()
{
    pitch = keepOffVertical(pitch);
    distance = std::clamp(distance, near * 2, far / 2);
    camera = target + distance * Vec3d{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}

} // namespace mssm
