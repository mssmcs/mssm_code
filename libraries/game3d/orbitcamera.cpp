#include "orbitcamera.h"

#include <algorithm>
#include <cmath>

namespace mssm {

OrbitCamera::OrbitCamera(Vec3d target, double distance) : distance{distance}
{
    this->target = target;
    fov = 0.9; // the usual 90 degrees stretches things near the edges
    place();
}

void OrbitCamera::update(const EventSource& g)
{
    Vec2d mouse = g.mousePos<Vec2d>();
    if (g.isMousePressed(MouseButton::Left) && !g.onMousePress(MouseButton::Left)) {
        // The scene turns along with the mouse
        yaw -= (mouse.x - lastMouse.x) * 0.01;
        pitch += (mouse.y - lastMouse.y) * 0.01;
    }
    lastMouse = mouse;

    Vec2d stick = g.gamepad().rightStick();
    yaw += stick.x * 2.5 * g.elapsedSeconds();
    pitch -= stick.y * 2.5 * g.elapsedSeconds();

    distance *= std::pow(1.1, -g.getWheelDelta());
    place();
}

void OrbitCamera::place()
{
    // Not quite straight above or below, where there's no telling which way is up on the screen
    pitch = std::clamp(pitch, -1.55, 1.55);
    distance = std::clamp(distance, near * 2, far / 2);
    camera = target + distance * Vec3d{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}

} // namespace mssm
