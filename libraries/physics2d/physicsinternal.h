#ifndef PHYSICSINTERNAL_H
#define PHYSICSINTERNAL_H

// What World2d and Body2d share. Apps don't need this.

#include "canvas2d.h"
#include "world2d.h"

#include "box2d/box2d.h"

#include <memory>
#include <string>
#include <vector>

namespace mssm {

// Throws an error if a number is infinite or not a number, because Box2D would stop the program
void checkNumber(double number, const std::string& what);
void checkNumbers(Vec2d numbers, const std::string& what);

// Between pixels and meters. This works for positions, velocities, forces and so on.
b2Vec2 toMeters(Vec2d pixels);
Vec2d  toPixels(b2Vec2 meters);

struct PhysicsWorld {
    // Box2D forgets a force after one step, and an update can have more than one
    struct Force {
        b2BodyId body;
        b2Vec2   force;
        b2Vec2   at;
    };

    b2WorldId          id{};
    b2BodyId           walls{}; // null if there are none
    std::vector<Force> forces;  // for the next update
    int                updates{0};

    explicit PhysicsWorld(Vec2d gravity);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;
};

struct PhysicsBody : std::enable_shared_from_this<PhysicsBody> {
    std::shared_ptr<PhysicsWorld> world;
    b2BodyId                      id{};
    double                        hitSpeed{0};
    int                           hitUpdate{-1}; // the update when that was

    PhysicsBody(std::shared_ptr<PhysicsWorld> world, b2BodyId id);
    ~PhysicsBody();
    PhysicsBody(const PhysicsBody&) = delete;
    PhysicsBody& operator=(const PhysicsBody&) = delete;

    static PhysicsBody* of(b2ShapeId shape); // null for a wall
};

std::vector<b2ShapeId> shapesOf(b2BodyId body);
void                   drawShape(Canvas2d& g, b2ShapeId shape, Color border, Color fill);

} // namespace mssm

#endif // PHYSICSINTERNAL_H
