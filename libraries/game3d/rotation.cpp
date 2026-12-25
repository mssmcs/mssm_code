#include "rotation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mssm {

Rotation::Rotation(double w, double x, double y, double z)
{
    // Rounding errors would add up over thousands of small turns without this
    double length = std::sqrt(w * w + x * x + y * y + z * z);
    this->w = w / length;
    this->x = x / length;
    this->y = y / length;
    this->z = z / length;
}

Rotation Rotation::yawPitchRoll(double yaw, double pitch, double roll)
{
    return around({0, 1, 0}, yaw) * around({1, 0, 0}, pitch) * around({0, 0, -1}, roll);
}

Rotation Rotation::around(Vec3d axis, double angle)
{
    double length = axis.magnitude();
    if (length == 0) {
        throw std::invalid_argument("Rotation::around needs an axis that isn't {0, 0, 0}");
    }
    double s = std::sin(angle / 2) / length;
    return {std::cos(angle / 2), axis.x * s, axis.y * s, axis.z * s};
}

Rotation Rotation::between(const Rotation& a, const Rotation& b, double part)
{
    // A quaternion and its negative are the same rotation, but only one is the shorter way
    double cosine = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    double sign = cosine < 0 ? -1 : 1;
    double angle = std::acos(std::min(std::abs(cosine), 1.0));

    double fromA = 1 - part;
    double fromB = part;
    if (angle > 1e-4) { // closer together, a straight line is as good, and doesn't divide by zero
        fromA = std::sin((1 - part) * angle) / std::sin(angle);
        fromB = std::sin(part * angle) / std::sin(angle);
    }
    fromB *= sign;
    return {fromA * a.w + fromB * b.w, fromA * a.x + fromB * b.x, fromA * a.y + fromB * b.y, fromA * a.z + fromB * b.z};
}

Rotation Rotation::fromQuaternion(double w, double x, double y, double z)
{
    if (w == 0 && x == 0 && y == 0 && z == 0) {
        throw std::invalid_argument("Rotation::fromQuaternion needs at least one number that isn't 0");
    }
    return {w, x, y, z};
}

double Rotation::yaw() const
{
    Vec3d forward = *this * Vec3d{0, 0, -1};
    return std::atan2(-forward.x, -forward.z);
}

double Rotation::pitch() const
{
    Vec3d forward = *this * Vec3d{0, 0, -1};
    return std::asin(std::clamp(forward.y, -1.0, 1.0));
}

double Rotation::roll() const
{
    Vec3d right = *this * Vec3d{1, 0, 0};
    Vec3d up = *this * Vec3d{0, 1, 0};
    return std::atan2(-right.y, up.y);
}

Rotation Rotation::operator*(const Rotation& o) const
{
    return {w * o.w - x * o.x - y * o.y - z * o.z,
            w * o.x + x * o.w + y * o.z - z * o.y,
            w * o.y - x * o.z + y * o.w + z * o.x,
            w * o.z + x * o.y - y * o.x + z * o.w};
}

Vec3d Rotation::operator*(Vec3d v) const
{
    Vec3d q{x, y, z};
    Vec3d t = 2 * crossProduct(q, v);
    return v + w * t + crossProduct(q, t);
}

void Rotation::toMatrix(mat4x4& result) const
{
    // The columns are where the x, y and z directions end up
    mat4x4_identity(result);
    const Vec3d columns[] = {*this * Vec3d{1, 0, 0}, *this * Vec3d{0, 1, 0}, *this * Vec3d{0, 0, 1}};
    for (int i = 0; i < 3; i++) {
        result[i][0] = static_cast<float>(columns[i].x);
        result[i][1] = static_cast<float>(columns[i].y);
        result[i][2] = static_cast<float>(columns[i].z);
    }
}

} // namespace mssm
