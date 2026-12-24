#include "gamepad.h"

#include <algorithm>

namespace mssm {

namespace {

// A stick that nobody touches is rarely exactly in the middle
constexpr double DeadZone = 0.2;

Vec2d cleanStick(Vec2d stick)
{
    double length = stick.magnitude();
    if (length <= DeadZone) {
        return {0, 0};
    }
    // Start from 0 at the edge of the dead zone, instead of jumping to 0.2
    double cleaned = std::min((length - DeadZone) / (1 - DeadZone), 1.0);
    return stick * (cleaned / length);
}

} // namespace

void Gamepad::update(const GamepadState& state)
{
    before = now;
    now = state.isConnected ? state : GamepadState{};
    now.leftStick = cleanStick(now.leftStick);
    now.rightStick = cleanStick(now.rightStick);
    now.leftTrigger = std::clamp(now.leftTrigger, 0.0, 1.0);
    now.rightTrigger = std::clamp(now.rightTrigger, 0.0, 1.0);
}

void Gamepads::update(const std::vector<GamepadState>& devices)
{
    // Unplugged ones first, to make room for new ones
    for (Player& player : players) {
        if (player.device >= 0 && !(player.device < std::ssize(devices) && devices[player.device].isConnected)) {
            player.device = -1;
        }
    }

    for (int device = 0; device < std::ssize(devices); device++) {
        bool isNew = std::ranges::find(players, device, &Player::device) == players.end();
        if (devices[device].isConnected && isNew) {
            auto unused = std::ranges::find(players, -1, &Player::device);
            if (unused != players.end()) {
                unused->device = device;
            }
        }
    }

    for (Player& player : players) {
        player.pad.update(player.device >= 0 ? devices[player.device] : GamepadState{});
    }
}

const Gamepad& Gamepads::get(int number) const
{
    static const Gamepad notConnected;
    return number >= 0 && number < MaxPlayers ? players[number].pad : notConnected;
}

} // namespace mssm
