#ifndef GAMEPAD_H
#define GAMEPAD_H

#include "vec2d.h"

#include <array>
#include <vector>

namespace mssm {

// The buttons of an Xbox controller. On a PlayStation controller, A, B, X and Y are cross,
// circle, square and triangle, and Back and Start are the small buttons in the middle.
enum class PadButton {
    A, B, X, Y,
    LeftBumper, RightBumper,
    Back, Start, Guide,
    LeftStick, RightStick, // pushing down on a stick
    Up, Right, Down, Left, // the arrows
};

// What a controller reports, before Gamepad works out what changed
struct GamepadState {
    static constexpr int NumButtons = 15;

    bool                         isConnected{false};
    std::array<bool, NumButtons> buttons{}; // in the order of PadButton
    Vec2d                        leftStick; // -1 to 1 each way, and y points down
    Vec2d                        rightStick;
    double                       leftTrigger{0}; // 0 to 1
    double                       rightTrigger{0};
};

// A game controller:
//
//     if (g.gamepad().onPress(PadButton::A)) {
//         ... jump ...
//     }
//
// With no controller plugged in, the sticks are at 0 and no button is pressed. So a game
// doesn't have to check isConnected.
class Gamepad
{
    GamepadState now;
    GamepadState before; // in the last frame
public:
    bool isConnected() const { return now.isConnected; }

    Vec2d leftStick() const { return now.leftStick; } // length 0 to 1, y points down, and exactly 0 near the middle
    Vec2d rightStick() const { return now.rightStick; }

    double leftTrigger() const { return now.leftTrigger; } // 0 to 1
    double rightTrigger() const { return now.rightTrigger; }

    // These work like the ones for keys
    bool isPressed(PadButton button) const { return now.buttons[static_cast<int>(button)]; }
    bool onPress(PadButton button) const { return isPressed(button) && !wasPressed(button); }
    bool onRelease(PadButton button) const { return !isPressed(button) && wasPressed(button); }

    void update(const GamepadState& state); // the window calls this once in each frame

private:
    bool wasPressed(PadButton button) const { return before.buttons[static_cast<int>(button)]; }
};

// Numbers the controllers from 0. Each keeps its number while it's plugged in, even if
// another one is unplugged, so that players don't switch places.
class Gamepads
{
public:
    static constexpr int MaxPlayers = 4;
private:
    struct Player {
        Gamepad pad;
        int     device{-1}; // -1 is none
    };
    std::array<Player, MaxPlayers> players;
public:
    // One state for each place where the system can have a controller
    void update(const std::vector<GamepadState>& devices);

    // One that isn't connected if there are fewer
    const Gamepad& get(int number) const;
};

} // namespace mssm

#endif // GAMEPAD_H
