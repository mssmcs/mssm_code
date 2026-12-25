#ifndef WORLD2D_H
#define WORLD2D_H

#include "body2d.h"
#include "canvas2d.h"
#include "shapes2d.h"
#include "sprite.h"
#include "tilemap.h"

#include "box2d/id.h"

#include <memory>
#include <vector>

namespace mssm {

struct PhysicsWorld;

// Moves bodies, and works out how they fall, slide, bounce and push each other. Keep the
// bodies that the add functions return, because one leaves the world when nobody has it.
class World2d
{
    std::shared_ptr<PhysicsWorld> world; // bodies share it, so that it's fine if they outlive this
public:
    static constexpr double PixelsPerMeter = 50;

    explicit World2d(Vec2d gravity = {0, 1000}); // pixels per second squared. {0, 0} is outer space.

    World2d(const World2d&) = delete;
    World2d& operator=(const World2d&) = delete;
    World2d(World2d&&) = default;
    World2d& operator=(World2d&&) = default;

    void setGravity(Vec2d gravity);

    // Things that move
    [[nodiscard]] Body2d addBox(const Box& box, double mass = 1);
    [[nodiscard]] Body2d addCircle(const Circle& circle, double mass = 1);
    [[nodiscard]] Body2d addPolygon(const std::vector<Vec2d>& corners, double mass = 1); // 3 to 8 corners, without dents

    // The same, with a sprite's place and size. Its hitScale counts too, and the box is turned
    // like the sprite.
    [[nodiscard]] Body2d addBox(const Sprite& sprite, double mass = 1);
    [[nodiscard]] Body2d addCircle(const Sprite& sprite, double mass = 1);

    // This only moves when you set its velocity. It pushes everything, and nothing stops it.
    [[nodiscard]] Body2d addPlatform(const Box& box);

    // Things that never move. The world keeps these.
    void addWall(const Box& box);
    void addWall(Vec2d from, Vec2d to); // a line, for a slope
    void addWalls(const TileMap& level); // its solid tiles. If they change, use clearWalls and add them again.
    void clearWalls();

    // Moves everything. seconds is the time since the last frame, from g.elapsedSeconds().
    void update(double seconds);

    // What's there, for picking something up with the mouse. Empty if there's nothing, or a wall.
    Body2d bodyAt(Vec2d point) const;

    void drawWalls(Canvas2d& g, Color color = WHITE) const;

    // For Box2D's own functions, as with Body2d::id. b2CreateRevoluteJoint makes a hinge, for example.
    b2WorldId id() const;

private:
    Body2d addBody(b2BodyId id);
};

} // namespace mssm

#endif // WORLD2D_H
