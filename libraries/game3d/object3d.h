#ifndef OBJECT3D_H
#define OBJECT3D_H

#include "model.h"
#include "rotation.h"
#include "shapes3d.h"

#include <vector>

namespace mssm {

// A model at a place. Objects can be copied, so a vector<Object3d> works.
class Object3d
{
    Model model;
public:
    Vec3d    pos;          // the center
    Vec3d    velocity;     // units per second
    Rotation rotation;     // which way it's turned
    double   scale{1};
    Color    tint{WHITE};  // the model's colors are multiplied by this
    double   hitScale{1};  // less than 1 makes box and sphere smaller, but then it sinks into the ground a bit
    bool     glows{false}; // true shows its full color without any light, for a lamp or the sun

    explicit Object3d(const Model& model, Vec3d pos = {0, 0, 0});

    // Moves it. seconds is the time since the last frame, from g.elapsedSeconds().
    void update(double seconds);

    // The same, but walls stop it, and it slides along them. The ground is a wall too. Says
    // which sides were stopped, so bottom means it's standing on something. The velocity in
    // that direction becomes 0.
    Sides3d update(double seconds, const std::vector<Cuboid>& walls);

    void draw(Canvas3d& g) const;

    // These turn it relative to the way it faces now. The angles are in radians, and a negative
    // one turns the other way.
    void turnLeft(double angle);
    void tipUp(double angle);     // raises its front
    void rollRight(double angle); // leans it

    void turnToward(Vec3d target); // faces it, and stands upright

    // Directions of length 1
    Vec3d forward() const { return rotation * Vec3d{0, 0, -1}; } // the way it faces
    Vec3d right() const { return rotation * Vec3d{1, 0, 0}; }
    Vec3d up() const { return rotation * Vec3d{0, 1, 0}; }

    Vec3d size() const { return model.size() * scale; } // before it's turned

    // For collisions. The box doesn't turn with the object, so a sphere is better for something
    // long that turns, such as a car.
    Cuboid box() const { return {pos, size() * hitScale}; }
    Sphere sphere() const; // as wide as the average of the width, height and depth

    bool touches(const Object3d& other) const; // compares the boxes
};

} // namespace mssm

#endif // OBJECT3D_H
