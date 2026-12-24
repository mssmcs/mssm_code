#ifndef PHYSICS2D_H
#define PHYSICS2D_H

// Things that fall, bounce, stack and tip over. They work inside your own while (g.draw()) loop:
//
//     World2d world; // everything in it falls down
//     world.addWall({{0, 500}, 800, 50}); // the ground
//
//     struct Crate {
//         Sprite sprite;
//         Body2d body;
//     };
//     vector<Crate> crates;
//     for (int i = 0; i < 10; i++) {
//         Sprite sprite(crateSheet, {400, 450 - 60 * i});
//         crates.push_back({sprite, world.addBox(sprite)});
//     }
//
//     while (g.draw()) {
//         world.update(g.elapsedSeconds());
//         for (Crate& crate : crates) {
//             crate.body.place(crate.sprite); // the sprite goes where the physics put it
//             crate.sprite.draw(g);
//         }
//     }
//
// To use this, add physics2d to the LIBRARIES in the app's CMakeLists.txt. The 2D game kit
// comes with it.
//
// As in the 2D game kit, positions are in pixels with y pointing down, and angles are in
// radians, clockwise. Masses are in kilograms. The Box2D library does the work, and it's best
// at things that are between 5 and 500 pixels large.

#include "body2d.h"
#include "game2d.h"
#include "world2d.h"

#endif // PHYSICS2D_H
