#ifndef MUTEDEVENTS_H
#define MUTEDEVENTS_H

#include "windowevents.h"

#include <vector>

namespace mssm {

// The events that a game gets while something else, such as SettingsPanel, uses the keyboard and
// mouse: no presses, typing, clicks or controllers. Time goes on, and the game still hears when a
// key is released. Otherwise it could think that a key from before is held down forever.
class MutedEvents : public EvtSourceWrapper
{
    std::vector<Event> allowed;
    Gamepad            noGamepad;
public:
    // The other source must outlive this one
    explicit MutedEvents(EventSource* source) : EvtSourceWrapper{source} {}

    void update(); // call this once in each frame, when the other source has its events

    bool isKeyPressed(Key) const override { return false; }
    bool onKeyPress(Key) const override { return false; }
    bool isMousePressed(MouseButton) const override { return false; }
    bool onMousePress(MouseButton) const override { return false; }
    bool onMouseRelease(MouseButton) const override { return false; }
    Key  getKeyPressed() const override { return Key{Key::None}; }
    MouseButton getMousePressed() const override { return MouseButton{MouseButton::None}; }
    int   getWheelDelta() const override { return 0; }
    Vec2d mouseMovement() const override { return {0, 0}; }
    const std::vector<Event>& events() const override { return allowed; }
    const Gamepad& gamepad(int /*number*/ = 0) const override { return noGamepad; }
};

} // namespace mssm

#endif // MUTEDEVENTS_H
