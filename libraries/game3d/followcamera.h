#ifndef FOLLOWCAMERA_H
#define FOLLOWCAMERA_H

#include "canvas3d.h"
#include "object3d.h"

namespace mssm {

// Stays behind and above an object, and turns along with it.
//
//     FollowCamera camera;
//
//     while (g.draw()) {
//         player.update(g.elapsedSeconds());
//         camera.follow(player, g.elapsedSeconds());
//         g.setCameraParams(camera);
//         ... draw ...
//     }
class FollowCamera : public CameraParams
{
    bool   isFollowing{false};
    double yaw{0}; // the way it looks
public:
    double distance{8}; // behind the object
    double height{3};   // above it

    FollowCamera();

    void follow(const Object3d& object, double seconds); // catches up smoothly
    void jumpTo(const Object3d& object);                 // catches up at once, when a player starts over somewhere else
};

} // namespace mssm

#endif // FOLLOWCAMERA_H
