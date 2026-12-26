# 2D games

The `game2d` library has sprites, animations, collisions, levels, a camera and timers.

In your project's `CMakeLists.txt`, change the `set(LIBRARIES ...)` line to this:

```cmake
set(LIBRARIES mssm_graphics_nanovg game2d)
```

The programs on this page use the pictures from the `coin_run` example. To copy them into your project, type this in the `mssm_code` folder:

```bat
copy examples\coin_run\assets\*.png apps\my_game\assets
```

## A hero who collects coins

```cpp
#include "game2d.h"
#include "graphics.h"

#include <format>
#include <vector>

using namespace std;
using namespace mssm;

int main()
{
    Graphics g("Coins", 800, 600);
    g.setBackground(Color{120, 180, 220});

    // Each picture is cut into frames, numbered from 0
    SpriteSheet heroSheet(g, "hero.png", 12, 16, ImageStyle::pixelArt);
    SpriteSheet tileSheet(g, "tiles.png", 16, 16, ImageStyle::pixelArt);

    Animation stand{0, 0};
    Animation walk{1, 4, 10}; // frames 1 to 4, 10 per second
    Animation spin{3, 6, 8};

    Sprite hero(heroSheet, {400, 300});
    hero.scale = 4;

    vector<Sprite> coins;
    for (int i = 0; i < 10; i++) {
        Sprite coin(tileSheet, Vec2d{g.randomInt(50, 750), g.randomInt(50, 550)});
        coin.scale = 3;
        coin.play(spin);
        coins.push_back(coin);
    }

    while (g.draw()) {
        double seconds = g.elapsedSeconds();

        hero.velocity = 250 * moveDirection(g); // pixels per second
        if (hero.velocity.x != 0) {
            hero.flipX = hero.velocity.x < 0; // face the way it goes
        }
        hero.play(hero.velocity.magnitude() > 0 ? walk : stand);
        hero.update(seconds); // moves and animates

        for (Sprite& coin : coins) {
            coin.update(seconds);
        }
        erase_if(coins, [&](const Sprite& coin) { return hero.touches(coin); });

        for (const Sprite& coin : coins) {
            coin.draw(g);
        }
        hero.draw(g);
        g.text({20, 40}, 30, format("Coins left: {}", coins.size()));
    }

    return 0;
}
```

![The hero with coins all around](images/coins.png)

What to know about it:

- **A sprite's `pos` is its center.** It also has `velocity`, `angle`, `scale`, `alpha`, `flipX` and `flipY`, which you can change at any time.
- **Call `update` once for each sprite in every frame.** Without it, the sprite doesn't move or animate.
- **`erase_if` removes everything that the test is true for.** Don't erase from a vector inside a `for` loop over it.
- **`ImageStyle::pixelArt` keeps enlarged pixels sharp.** Leave it out for photos and smooth drawings.

To use a whole picture as one sprite, leave out the frame size: `SpriteSheet ship(g, "ship.png");`

## A level to run and jump in

A `TileMap` is a level that you type as rows of letters. A `Camera2d` follows the hero through it.

```cpp
#include "game2d.h"
#include "graphics.h"

#include <algorithm>
#include <vector>

using namespace std;
using namespace mssm;

int main()
{
    Graphics g("Platforms", 800, 480);
    g.setBackground(Color{120, 180, 220});

    SpriteSheet heroSheet(g, "hero.png", 12, 16, ImageStyle::pixelArt);
    SpriteSheet tileSheet(g, "tiles.png", 16, 16, ImageStyle::pixelArt);

    // Tiles are 48 pixels wide and high. A # shows frame 0 of the picture, and a = shows frame 2.
    TileMap level(tileSheet, 48, {{'#', 0}, {'=', 2}}, {
        "..............................",
        "..............................",
        "..............................",
        "...............==.............",
        "..........==.........===......",
        "..............................",
        "......==................==....",
        "..H...........................",
        "############..#########..#####",
        "############..#########..#####",
    });
    level.setSolid("#="); // these stop the hero

    Vec2d  start = level.take('H').at(0); // the middle of the H, which becomes empty
    Sprite hero(heroSheet, start);
    hero.scale = 3;
    bool standing = false;

    Camera2d camera(g);

    while (g.draw()) {
        double seconds = min(g.elapsedSeconds(), 0.1); // no big jump after the window was dragged

        hero.velocity.x = 250 * moveDirection(g).x;
        hero.velocity.y += 1500 * seconds; // gravity
        if (standing && g.isKeyPressed(Key::Space)) {
            hero.velocity.y = -700; // up is negative
        }
        standing = hero.update(seconds, level).bottom; // moves, but not into solid tiles

        if (hero.pos.y > level.bounds().h + 200) { // fell out of the level
            hero.pos = start;
            hero.velocity = {0, 0};
        }

        camera.follow(hero.pos);
        camera.keepInside(level.bounds());

        level.draw(camera);
        hero.draw(camera);
        g.text({20, 40}, 24, "Arrow keys to run, space to jump");
    }

    return 0;
}
```

![The hero on a grassy level with brick platforms](images/platforms.png)

What to know about it:

- **Draw the world with `camera`, and the score with `g`.** What you draw with `g` stays in place while the world scrolls.
- **`hero.update(seconds, level)` says which sides were stopped.** `bottom` means that the hero is standing on something, and can jump.
- **`level.take('o')` gives the middle of every `o`,** so you can put a coin or an enemy at each one.
- `level.set(pos, '.')` changes a tile, to break a block or open a door.

## More pieces

**Do something every few seconds.** Make the timer before the loop:

```cpp
Timer spawn = Timer::every(1.5); // Timer::after(60) goes off once

while (g.draw()) {
    if (spawn.update(g.elapsedSeconds())) {
        // another 1.5 seconds have passed
    }
}
```

**Click on a sprite.** With a camera, `camera.toWorld` works out where the mouse is in the level:

```cpp
if (g.onMousePress(MouseButton::Left) && hero.contains(camera.toWorld(g.mousePos()))) {
    // clicked on the hero
}
```

**Make collisions more forgiving.** Pictures often have empty edges. This makes the part that counts smaller:

```cpp
hero.hitScale = 0.8;
```

**Compare circles instead of boxes.** This is better for round things:

```cpp
if (touches(hero.circle(), coin.circle())) {
    // they overlap
}
```

**Keep something out of a wall.** `pushOut` says how far to move it:

```cpp
Box wall{{300, 200}, 100, 50}; // the top left corner, the width and the height
hero.pos = hero.pos + pushOut(hero.box(), wall);
```

See `catch_the_fruit` and `coin_run` in the examples for complete games.

Next: [Physics](physics.md)
