#include "followcamera.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mssm {

FollowCamera::FollowCamera()
{
    fov = 0.9; // the usual 90 degrees stretches things near the edges
}

void FollowCamera::follow(const Object3d& object, double seconds)
{
    // The part of the way to go in this frame. It's the same speed at any frame rate.
    double moving = isFollowing ? 1 - std::exp(-12 * std::max(0.0, seconds)) : 1;
    double turning = isFollowing ? 1 - std::exp(-5 * std::max(0.0, seconds)) : 1;
    isFollowing = true;

    target += (object.pos - target) * moving;
    yaw += std::remainder(object.rotation.yaw() - yaw, 2 * std::numbers::pi) * turning; // the shorter way around
    camera = target + Vec3d{std::sin(yaw) * distance, height, std::cos(yaw) * distance};
}

void FollowCamera::jumpTo(const Object3d& object)
{
    isFollowing = false;
    follow(object, 0);
}

} // namespace mssm
