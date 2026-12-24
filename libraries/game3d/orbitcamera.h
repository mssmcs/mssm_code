#ifndef ORBITCAMERA_H
#define ORBITCAMERA_H

#include "canvas3d.h"
#include "vec2d.h"
#include "windowevents.h"

namespace mssm {

// Looks at something from all sides. Drag with the left mouse button to turn it, and use the
// wheel to zoom. The right stick of a game controller turns it too.
//
//     OrbitCamera camera({0, 0, 0}, 20);
//
//     while (g.draw()) {
//         camera.update(g);
//         g.setCameraParams(camera);
//         ... draw ...
//     }
//
// To follow something that moves, change the target before update.
class OrbitCamera : public CameraParams
{
    Vec2d lastMouse;
public:
    double distance;    // from the target
    double yaw{0.5};    // how far it has gone around the target. At 0 it looks toward negative z.
    double pitch{0.4};  // how far above the target it is. Just under pi/2 is straight above.

    explicit OrbitCamera(Vec3d target = {0, 0, 0}, double distance = 10);

    void update(const EventSource& g);

private:
    void place(); // works out where the camera is from the values above
};

} // namespace mssm

#endif // ORBITCAMERA_H
