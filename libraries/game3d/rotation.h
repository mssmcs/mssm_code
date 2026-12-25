#ifndef ROTATION_H
#define ROTATION_H

#include "linmath.h"
#include "vec3d.h"

namespace mssm {

// Which way something is turned. The default isn't turned at all, and faces toward negative z.
//
// Most of the time, turnLeft and the other functions of an Object3d are easier. This is for
// setting an exact direction:
//
//     car.rotation = Rotation::yawPitchRoll(numbers::pi / 2, 0); // faces toward negative x
class Rotation
{
    // A quaternion of length 1
    double w{1};
    double x{0};
    double y{0};
    double z{0};

    Rotation(double w, double x, double y, double z);
public:
    Rotation() = default;

    // yaw turns left, seen from above. Then pitch raises the front, and roll leans to the right.
    static Rotation yawPitchRoll(double yaw, double pitch, double roll = 0);

    // Counterclockwise when the axis points at you. The axis can have any length except 0.
    static Rotation around(Vec3d axis, double angle);

    // Part of the way from one to another, the shorter way around. 0 is a, and 1 is b. This
    // turns something bit by bit:
    //
    //     ship.rotation = Rotation::between(ship.rotation, wanted, 0.1);
    static Rotation between(const Rotation& a, const Rotation& b, double part);

    // For numbers from a file or another library. They're scaled to a length of 1.
    static Rotation fromQuaternion(double w, double x, double y, double z);

    // The angles that yawPitchRoll would need
    double yaw() const;   // -pi to pi
    double pitch() const; // -pi/2 to pi/2
    double roll() const;  // -pi to pi

    // a * b turns by b first, and then by a
    Rotation operator*(const Rotation& other) const;
    Vec3d    operator*(Vec3d v) const; // turns a position or a direction

    void toMatrix(mat4x4& result) const;
};

} // namespace mssm

#endif // ROTATION_H
