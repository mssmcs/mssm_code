#ifndef PLAYER3D_H
#define PLAYER3D_H

#include "body3d.h"
#include "object3d.h"
#include "vec3d.h"

#include <memory>

namespace mssm {

struct PhysicsPlayer3d;

// Someone who walks among the bodies of a World3d. A player stays upright, stands still on hills,
// climbs steps and slopes of up to 50 degrees, and pushes things that aren't too heavy. Heavy things
// push the player. Get one from World3d::addPlayer.
//
//     Player3d player = world.addPlayer(hero);
//
//     while (g.draw()) {
//         camera.update(g);
//         player.walk(5 * walkDirection(g, camera));
//         if (g.onKeyPress(Key::Space)) {
//             player.jump(5);
//         }
//         world.update(g.elapsedSeconds());
//         player.place(hero);
//         ... draw ...
//     }
//
// Copies are the same player, not another one. It leaves the world when its last copy is gone.
class Player3d
{
    std::shared_ptr<PhysicsPlayer3d> player;

    friend class World3d;
    explicit Player3d(std::shared_ptr<PhysicsPlayer3d> player);
public:
    Player3d() = default; // empty, until a player from the world is assigned to it

    // How fast it wants to go, in meters per second. It goes on until the next walk, so use
    // {0, 0, 0} to stop. y doesn't matter, because gravity and jumps take care of it.
    void walk(Vec3d velocity);

    // Jumps if it's standing on something, and does nothing if it isn't. The speed is in meters per
    // second. 5 is a bit more than a meter high, and twice the speed is four times as high.
    void jump(double speed);

    // Throws it into the air, for a trampoline or an explosion. It works in the middle of a jump
    // too. Walking is added to this. When it lands, only the walking goes on.
    void launch(Vec3d velocity);

    bool  isStanding() const; // on something that isn't too steep
    Vec3d pos() const;        // the center
    Vec3d velocity() const;   // how fast it really moved during the last update, so it's 0 at a wall

    void setPos(Vec3d pos); // jumps there, even into a wall, and stops falling

    void setStrength(double newtons); // how hard it pushes. The default is 300, which moves a crate of 40 kg.
    void setStepHeight(double height); // the highest step that it can climb. The default is 0.3 for an adult.

    bool touches(const Body3d& body) const;

    // Moves the object to where this is. It doesn't turn it, because a player can look anywhere.
    void place(Object3d& object) const;

    explicit operator bool() const { return player != nullptr; } // is it not empty?
    bool operator==(const Player3d& other) const = default;      // are they the same one?

private:
    PhysicsPlayer3d& get() const; // throws an error if it's empty
};

} // namespace mssm

#endif // PLAYER3D_H
