#include "cameracontrols.h"

#include <algorithm>

namespace mssm {

Vec2d rightStickTurn(const EventSource& g)
{
    return g.gamepad().rightStick() * (2.5 * g.elapsedSeconds());
}

double keepOffVertical(double pitch)
{
    return std::clamp(pitch, -1.55, 1.55);
}

} // namespace mssm
