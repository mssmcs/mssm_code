#ifndef WORLD3D_H
#define WORLD3D_H

#include "body3d.h"
#include "land.h"
#include "modelcopies.h"
#include "object3d.h"
#include "player3d.h"
#include "shapes3d.h"
#include "vec3d.h"

#include <memory>
#include <optional>

namespace mssm {

struct PhysicsWorld3d;

// Moves bodies, and works out how they fall, slide, roll and push each other. Keep the bodies and
// players that the add functions return, because one leaves the world when nobody has it.
class World3d
{
    std::shared_ptr<PhysicsWorld3d> world; // bodies share it, so that it's fine if they outlive this
public:
    explicit World3d(Vec3d gravity = {0, -9.8, 0}); // meters per second squared. {0, 0, 0} is outer space.

    World3d(const World3d&) = delete;
    World3d& operator=(const World3d&) = delete;
    World3d(World3d&&) = default;
    World3d& operator=(World3d&&) = default;

    void setGravity(Vec3d gravity);

    // Things that move. They're where the object is, as large as it is and turned like it, and its
    // hitScale counts too. A cylinder stands upright as in Model::cylinder, unless the object is
    // turned.
    [[nodiscard]] Body3d addBox(const Object3d& object, double mass = 1);
    [[nodiscard]] Body3d addSphere(const Object3d& object, double mass = 1);
    [[nodiscard]] Body3d addCylinder(const Object3d& object, double mass = 1);

    // The same, without an object
    [[nodiscard]] Body3d addBox(const Cuboid& box, double mass = 1);
    [[nodiscard]] Body3d addSphere(const Sphere& sphere, double mass = 1);

    // A box that only moves when you set its velocity. It pushes everything, and nothing stops it.
    [[nodiscard]] Body3d addPlatform(const Object3d& object);
    [[nodiscard]] Body3d addPlatform(const Cuboid& box);

    // Someone who walks around, as high and as wide as the object. Things that are heavier than the
    // mass push the player away, and lighter ones bounce off.
    [[nodiscard]] Player3d addPlayer(const Object3d& object, double mass = 70);

    // Things that never move. The world keeps these. A turned object is a turned wall, so this
    // makes ramps too.
    void addWall(const Object3d& object);
    void addWall(const Cuboid& box);

    // A box for each of the copies, turned like the copy. The part is where the box is in the
    // model, such as the trunk of a tree without its crown.
    //
    //     world.addWalls(trees, {{0, 1, 0}, {0.5, 3, 0.5}}); // the center and size of the trunk
    //     world.addWalls(stones);                            // whole stones
    void addWalls(const ModelCopies& copies);
    void addWalls(const ModelCopies& copies, const Cuboid& part);

    // A landscape with hills, from Model::landscape or a file. Only the front of its triangles
    // stops things.
    void addGround(const Object3d& ground);

    // Land that never ends, with the trunks of its trees and the boxes of LandTile::add. Only the part near
    // the bodies and players is solid. That's worked out in update, so the land can change all the time:
    //
    //     world.addLand(land);
    //     ...
    //     while (g.draw()) {
    //         land.update(player.pos());
    //         world.update(g.elapsedSeconds());
    //
    // Where the land isn't made yet, or not anymore, bodies and players wait. They go on when the land is
    // there. A world can only have one. What you add to land.walls() yourself doesn't count here, so
    // use addWall for that.
    void addLand(const Land& land);

    void clearWalls(); // removes all of them, and the ground. The land stays.

    // How high the ground is below a place, or empty if there is none. This is only about
    // addGround and addLand, not about walls. With a high y, it's the highest ground.
    std::optional<double> groundBelow(Vec3d pos) const;

    // Moves everything. seconds is the time since the last frame, from g.elapsedSeconds().
    void update(double seconds);

    // The first thing that a ray hits, for picking something up with the mouse. Empty if that's
    // nothing, or a wall. It goes through players.
    //
    //     Body3d clicked = world.bodyAt(rayThrough(g, camera, g.mousePos()));
    Body3d bodyAt(const Ray& ray) const;
};

} // namespace mssm

#endif // WORLD3D_H
