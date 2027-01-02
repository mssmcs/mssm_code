#ifndef GAME3D_H
#define GAME3D_H

// Pieces for 3D games. They work inside your own while (g.draw()) loop:
//
//     Graphics3d g("My Game", 1024, 768);
//     g.setLightParams({50, 100, 50}, WHITE);
//
//     Object3d    crate(Model::box(g, {1, 1, 1}, ORANGE), {0, 0.5, 0});
//     OrbitCamera camera({0, 0, 0}, 5); // drag to turn it, and use the wheel to zoom
//
//     while (g.draw()) {
//         crate.turnLeft(2 * g.elapsedSeconds());
//
//         camera.update(g);
//         g.setCameraParams(camera);
//         crate.draw(g);
//     }
//
// To use this, add game3d to the LIBRARIES in the app's CMakeLists.txt. It needs
// mssm_graphics_vulk or mssm_graphics_webgpu, because NanoVG can't draw in 3D. The 2D game
// kit comes with it.
//
// Unlike in 2D, y points up. A unit can be anything, and a meter is a good choice. Angles
// are in radians. An object that hasn't been turned faces toward negative z.

#include "firstpersoncamera.h"
#include "followcamera.h"
#include "game2d.h"
#include "ground.h"
#include "land.h"
#include "model.h"
#include "modelcopies.h"
#include "object3d.h"
#include "orbitcamera.h"
#include "pointing.h"
#include "rotation.h"
#include "shapes3d.h"
#include "walls.h"

#endif // GAME3D_H
