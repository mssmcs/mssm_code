#ifndef OBJECT3D_H
#define OBJECT3D_H

#include "model.h"
#include "rotation.h"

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
    bool     glows{false}; // true shows its full color without any light, for a lamp or the sun

    explicit Object3d(const Model& model, Vec3d pos = {0, 0, 0});

    // Moves it. seconds is the time since the last frame, from g.elapsedSeconds().
    void update(double seconds);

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
};

} // namespace mssm

#endif // OBJECT3D_H
