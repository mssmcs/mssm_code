#ifndef PHYSICS3D_H
#define PHYSICS3D_H

// Things that fall, roll, stack and tip over. They work inside your own while (g.draw()) loop:
//
//     struct Crate {
//         Object3d object;
//         Body3d   body;
//     };
//
//     Object3d ground(Model::landscape(g, 200, 200, hills, GREEN));
//     Model    crateModel = Model::box(g, {1, 1, 1}, ORANGE);
//
//     World3d world; // everything in it falls down
//     world.addGround(ground);
//
//     vector<Crate> crates;
//     for (int i = 0; i < 10; i++) {
//         Object3d object(crateModel, {0, 10 + 1.5 * i, 0});
//         crates.push_back({object, world.addBox(object, 20)}); // 20 kg
//     }
//
//     while (g.draw()) {
//         world.update(g.elapsedSeconds());
//         for (Crate& crate : crates) {
//             crate.body.place(crate.object); // the object goes where the physics put it
//             crate.object.draw(g);
//         }
//     }
//
// To use this, add physics3d to the LIBRARIES in the app's CMakeLists.txt. The 3D game kit comes
// with it.
//
// As in the 3D game kit, y points up and angles are in radians. But here one unit is a meter,
// because it matters for how fast something falls. Masses are in kilograms. The Jolt library does
// the work, and it's best at things that are between 0.1 and 10 meters large.
//
// addPlayer adds someone who walks among all this. See player3d.h.
//
// Walls are easier for a game where things only have to stop and don't push each other.

#include "body3d.h"
#include "game3d.h"
#include "player3d.h"
#include "world3d.h"

#endif // PHYSICS3D_H
