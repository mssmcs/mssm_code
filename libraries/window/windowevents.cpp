#include "windowevents.h"

#include <iostream>

namespace mssm {

std::ostream& operator<<(std::ostream& os, const MouseButton& k)
{
    switch (k) {
    case MouseButton::None:   os << "MouseButton::None"; break;
    case MouseButton::Left:   os << "MouseButton::Left"; break;
    case MouseButton::Right:  os << "MouseButton::Right"; break;
    case MouseButton::Middle: os << "MouseButton::Middle"; break;
    default:                  os << "MouseButton::" << (static_cast<int>(k) + 1); break;
    }
    return os;
}

Vec2d moveDirection(const EventSource& g)
{
    const Gamepad& pad = g.gamepad();

    bool left = g.isKeyPressed(Key::Left) || g.isKeyPressed('A') || pad.isPressed(PadButton::Left);
    bool right = g.isKeyPressed(Key::Right) || g.isKeyPressed('D') || pad.isPressed(PadButton::Right);
    bool up = g.isKeyPressed(Key::Up) || g.isKeyPressed('W') || pad.isPressed(PadButton::Up);
    bool down = g.isKeyPressed(Key::Down) || g.isKeyPressed('S') || pad.isPressed(PadButton::Down);

    Vec2d direction = pad.leftStick() + Vec2d{right - left, down - up};
    double length = direction.magnitude();
    return length > 1 ? direction / length : direction;
}

} // namespace mssm
