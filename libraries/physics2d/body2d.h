#ifndef BODY2D_H
#define BODY2D_H

#include "canvas2d.h"
#include "sprite.h"
#include "tilemap.h"

#include "box2d/id.h"

#include <memory>

namespace mssm {

struct PhysicsBody;

// Something solid that World2d moves. Get one from its add functions.
//
// Copies are the same body, not another one. It leaves the world when its last copy is gone,
// so erasing a crate from a vector is all it takes to remove it.
class Body2d
{
    std::shared_ptr<PhysicsBody> body;

    friend class World2d;
    explicit Body2d(std::shared_ptr<PhysicsBody> body);
public:
    Body2d() = default; // empty, until a body from the world is assigned to it

    Vec2d  pos() const;      // the center
    double angle() const;    // radians, clockwise, from -pi to pi
    Vec2d  velocity() const; // pixels per second
    double spin() const;     // radians per second, clockwise
    double mass() const;     // kilograms

    void setPos(Vec2d pos); // jumps there, even into a wall. To move something, set its velocity.
    void setAngle(double angle);
    void setVelocity(Vec2d velocity);
    void setSpin(double spin);

    void setBounce(double bounce);     // 0 doesn't bounce, which is the default, and 1 bounces forever
    void setFriction(double friction); // 0 is slippery, 0.6 is the default, and 1 is rough
    void setCanTurn(bool canTurn);     // false keeps it upright, for a player
    void setGravityScale(double scale); // 0 floats, and 1 is the default

    // Pushes it during the next update only, so call this in every frame for a rocket. The force
    // is in kilogram pixels per second squared: mass() * 1000 gives it an acceleration of 1000.
    // A force that isn't at the center also turns it.
    void applyForce(Vec2d force);
    void applyForce(Vec2d force, Vec2d at);

    // Changes its velocity at once, by the impulse divided by the mass. For a kick or an explosion.
    void applyImpulse(Vec2d impulse);
    void applyImpulse(Vec2d impulse, Vec2d at);

    // Which of its sides are against something. bottom means it's standing, and can jump.
    Sides  blocked() const;
    bool   touches(const Body2d& other) const;
    double hitSpeed() const;  // of the hardest hit during the last update, in pixels per second. 0 is none.
    bool   isResting() const; // it stopped moving a moment ago, and so did everything it touches
    bool   contains(Vec2d point) const; // for clicking on it

    void place(Sprite& sprite) const; // moves and turns the sprite to where this is

    // Draws its shape, for a game without pictures or to check that they fit
    void draw(Canvas2d& g, Color border = WHITE, Color fill = TRANSPARENT) const;

    explicit operator bool() const { return body != nullptr; } // is it not empty?
    bool operator==(const Body2d& other) const = default;      // are they the same one?

    // For Box2D's own functions, which can do much more. Include box2d/box2d.h for them. They
    // use meters, and World2d::PixelsPerMeter converts.
    b2BodyId id() const;

private:
    PhysicsBody& get() const; // throws an error if it's empty
};

} // namespace mssm

#endif // BODY2D_H
