#ifndef OBJECT3D_H
#define OBJECT3D_H

#include "animator.h"
#include "model.h"
#include "rotation.h"
#include "shapes3d.h"
#include "walls.h"

#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

namespace mssm {

// A model at a place. Objects can be copied, so a vector<Object3d> works.
class Object3d
{
    Model    model;
    Animator animator;
    friend class ModelCopies;
    friend class LandTile;
    friend class Walls;
    friend class World3d;

    std::vector<Vec3d> triangleCorners() const; // where they are in the world, 3 for each triangle

    Sides3d finishUpdate(double seconds, const Cuboid& moved, Sides3d stopped);

public:
    Vec3d    pos;          // the center
    Vec3d    velocity;     // units per second
    Rotation rotation;     // which way it's turned
    double   scale{1};
    Color    tint{WHITE};  // the model's colors are multiplied by this
    double   hitScale{1};  // less than 1 makes box and sphere smaller, but then it sinks into the ground a bit
    bool     glows{false}; // true shows its full color without any light, for a lamp or the sun
    double   glowAmount{1}; // how strong the halo around it is if it glows. 0 is none.

    // What it's made of. Without either of them, it's as its file says, or a bit glossy.
    std::optional<double> roughness; // from 0 for a mirror to 1 for something dull. Polished wood is about 0.3.
    std::optional<double> metal;     // 1 for metal, and 0 for everything else. Metal reflects the sky.

    // How easily the wind bends it: 1 is like a tree, and 5 like grass. 0 stays still. See setWind in canvas3d.h.
    // Its bottom stays in place, and so do box, sphere and walls. A model with animations doesn't bend.
    double   sway{0};

    double   animationSpeed{1}; // 2 plays animations twice as fast, 0 stops them, and -1 plays them backward

    explicit Object3d(const Model& model, Vec3d pos = {0, 0, 0});

    // Moves it, and its animation. seconds is the time since the last frame, from
    // g.elapsedSeconds().
    void update(double seconds);

    // The same, but walls stop it, and it slides along them. The ground is a wall too. Says
    // which sides were stopped, so bottom means it's standing on something. The velocity in
    // that direction becomes 0. With thousands of walls, Walls is much faster than a vector.
    Sides3d update(double seconds, const std::vector<Cuboid>& walls);
    Sides3d update(double seconds, const Walls& walls);
    Sides3d update(double seconds, std::initializer_list<Cuboid> walls); // for {}, or a few in braces

    void draw(Canvas3d& g) const;

    // For a model from a file with animations. play repeats one, and changes to it smoothly.
    // It's fine to call it in every frame, because it goes on if it's already playing:
    //
    //     player.play(isWalking ? "Walk" : "Idle");
    //
    // playOnce starts one from the beginning, for a hit or a wave, so only call it when that
    // happens. After it, the one from play goes on. If there isn't one, it stays at its end.
    //
    // The names come from the file. A wrong name is an error that lists the right ones.
    void play(const std::string& animation);
    void playOnce(const std::string& animation);
    bool isPlayingOnce() const; // false when it's done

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
