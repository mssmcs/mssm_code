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
// There's also a TileMap for levels typed as letters, a Camera2d that scrolls and zooms,
// and a Timer.
//
// To use this, add game2d to the LIBRARIES in the app's CMakeLists.txt.
//
// Positions are in pixels with y pointing down, and angles are in radians.

#include "camera2d.h"
#include "shapes2d.h"
#include "sprite.h"
#include "spritesheet.h"
#include "tilemap.h"
#include "timer.h"

#endif // GAME2D_H
