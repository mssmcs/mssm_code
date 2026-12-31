#ifndef BODY3D_H
#define BODY3D_H

#include "object3d.h"
#include "rotation.h"
#include "shapes3d.h"
#include "vec3d.h"

#include <memory>

namespace mssm {

struct PhysicsBody3d;

// Something solid that World3d moves. Get one from its add functions.
//
// Copies are the same body, not another one. It leaves the world when its last copy is gone,
// so erasing a crate from a vector is all it takes to remove it.
class Body3d
{
    std::shared_ptr<PhysicsBody3d> body;

    friend class World3d;
    friend class Player3d;
    explicit Body3d(std::shared_ptr<PhysicsBody3d> body);
public:
    Body3d() = default; // empty, until a body from the world is assigned to it

    Vec3d    pos() const; // the center
    Rotation rotation() const;
    Vec3d    velocity() const; // meters per second
    Vec3d    spin() const;     // radians per second around each axis. It's counterclockwise when the axis points at you.
    double   mass() const;     // kilograms. A platform has none, so it's 0.

    void setPos(Vec3d pos); // jumps there, even into a wall. To move something, set its velocity.
    void setRotation(const Rotation& rotation);
    void setVelocity(Vec3d velocity);
    void setSpin(Vec3d spin);

    void setBounce(double bounce);      // 0 doesn't bounce, which is the default, and 1 bounces for a long time
    void setFriction(double friction);  // 0 is slippery, 0.6 is the default, and 1 is rough
    void setCanTurn(bool canTurn);      // false keeps it as it's turned now, so it can't tip over
    void setGravityScale(double scale); // 0 floats, and 1 is the default

    // Pushes it during the next update only, so call this in every frame for a rocket. The force
    // is in newtons: mass() * 10 gives it an acceleration of 10. A force that isn't at the center
    // also turns it.
    void applyForce(Vec3d force);
    void applyForce(Vec3d force, Vec3d at);

    // Changes its velocity at once, by the impulse divided by the mass. For a kick or an explosion.
    void applyImpulse(Vec3d impulse);
    void applyImpulse(Vec3d impulse, Vec3d at);

    // Which of its sides are against something. bottom means it's standing, and can jump. These
    // are directions in the world, no matter how it's turned.
    Sides3d blocked() const;
    bool    touches(const Body3d& other) const;
    double  hitSpeed() const;  // of the hardest hit during the last update, in meters per second. 0 is none.
    bool    isResting() const; // it stopped moving a moment ago, and so did everything it touches

    void place(Object3d& object) const; // moves and turns the object to where this is

    explicit operator bool() const { return body != nullptr; } // is it not empty?
    bool operator==(const Body3d& other) const = default;      // are they the same one?

private:
    PhysicsBody3d& get() const; // throws an error if it's empty
};

} // namespace mssm

#endif // BODY3D_H
