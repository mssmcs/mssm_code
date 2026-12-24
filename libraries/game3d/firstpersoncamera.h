#ifndef FIRSTPERSONCAMERA_H
#define FIRSTPERSONCAMERA_H

#include "canvas3d.h"
#include "windowevents.h"

namespace mssm {

// Looks through the player's eyes. The mouse turns it while g has captured the mouse, and so
// does the right stick of a game controller.
//
//     FirstPersonCamera camera;
//     g.captureMouse(true); // captureMouse(false) gives the pointer back
//
//     while (g.draw()) {
//         camera.update(g);
//         player.velocity = 5 * walkDirection(g, camera);
//         player.update(g.elapsedSeconds(), walls);
//         camera.lookFrom(player.pos + Vec3d{0, 0.7, 0});
//         g.setCameraParams(camera);
//         ... draw ...
//     }
class FirstPersonCamera : public CameraParams
{
public:
    double yaw{0};           // positive is left. At 0 it looks toward negative z.
    double pitch{0};         // positive is up. Just under pi/2 is straight up.
    double turnSpeed{0.003}; // radians for each pixel that the mouse moves

    FirstPersonCamera();

    void update(const EventSource& g); // turns it
    void lookFrom(Vec3d eyes);         // moves it

private:
    void aim(); // puts the target where the angles above point
};

// Where the player wants to walk, from the same keys and stick as moveDirection. Up is the way
// the camera looks, but along the ground. The length is 0 to 1. This works with any camera.
Vec3d walkDirection(const EventSource& g, const CameraParams& camera);

} // namespace mssm

#endif // FIRSTPERSONCAMERA_H
