#include "firstpersoncamera.h"

#include "cameracontrols.h"
#include "rotation.h"

namespace mssm {

FirstPersonCamera::FirstPersonCamera()
{
    fov = 1.2; // wider than the other cameras, to see more of what's around the player
    lookFrom({0, 0, 0});
}

void FirstPersonCamera::update(const EventSource& g)
{
    Vec2d turn = rightStickTurn(g);
    if (g.isMouseCaptured()) {
        turn += g.mouseMovement() * turnSpeed;
    }
    yaw -= turn.x;
    pitch = keepOffVertical(pitch - turn.y);
    aim();
}

void FirstPersonCamera::lookFrom(Vec3d eyes)
{
    camera = eyes;
    aim();
}

void FirstPersonCamera::aim()
{
    target = camera + Rotation::yawPitchRoll(yaw, pitch) * Vec3d{0, 0, -1};
}

Vec3d walkDirection(const EventSource& g, const CameraParams& camera)
{
    Vec3d right = cross(camera.target - camera.camera, camera.up);
    right.y = 0;
    if (right.magnitude() == 0) {
        return {0, 0, 0}; // the camera lies on its side, so no direction is right
    }
    right = right.unit();
    Vec3d forward = cross(Vec3d{0, 1, 0}, right);

    Vec2d move = moveDirection(g);
    return right * move.x - forward * move.y; // up is negative on the screen
}

} // namespace mssm
