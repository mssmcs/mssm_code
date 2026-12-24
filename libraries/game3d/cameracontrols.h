#ifndef CAMERACONTROLS_H
#define CAMERACONTROLS_H

// What the kit's cameras have in common. Apps don't need this.

#include "vec2d.h"
#include "windowevents.h"

namespace mssm {

// A field of view for cameras that look at something from the outside. The usual 90 degrees
// stretches things near the edges.
constexpr double NarrowView = 0.9;

// How far the right stick of the first game controller turns a camera in this frame, in
// radians. Positive is right and down.
Vec2d rightStickTurn(const EventSource& g);

// Limits a pitch to not quite straight up or down, where there's no telling which way is up on
// the screen
double keepOffVertical(double pitch);

} // namespace mssm

#endif // CAMERACONTROLS_H
