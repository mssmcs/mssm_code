#ifndef GAME2D_H
#define GAME2D_H

// Pieces for 2D games. They work inside your own while (g.draw()) loop:
//
//     SpriteSheet sheet(g, "hero.png", 16, 16, ImageStyle::pixelArt);
//     Animation   walk{1, 4, 10}; // frames 1 to 4, 10 per second
//
//     Sprite hero(sheet, {100, 200});
//     hero.velocity = {50, 0};
//     hero.play(walk);
//
//     while (g.draw()) {
//         hero.update(g.elapsedSeconds());
//         hero.draw(g);
//     }
//
// To use this, add game2d to the LIBRARIES in the app's CMakeLists.txt.
//
// Positions are in pixels with y pointing down, and angles are in radians.

#include "shapes2d.h"
#include "sprite.h"
#include "spritesheet.h"

#endif // GAME2D_H
