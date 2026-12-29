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

## Effects with your own shader

A shader is a small program that the graphics card runs for every pixel. It can do what would be too slow in C++, such as moving water, or ink that spreads over paper:

![Ink and paint spreading over a map, and the same map at night with a lamp](images/effects.png)

This needs `mssm_graphics_webgpu` instead of `mssm_graphics_nanovg` in `LIBRARIES`. Shaders have their own language, called WGSL. Put this one in your project's `assets` folder, as `water.wgsl`:

```wgsl
// The same as Water in main.cpp
struct Water {
    seconds: f32,
    waves: f32, // how many there are
}

@group(1) @binding(0) var<uniform> water: Water;

// uv goes from 0, 0 at the rectangle's top left to 1, 1 at its bottom right
fn effect(uv: vec2f) -> vec4f {
    let bend = sin(uv.x * 12.0 + water.seconds) * 0.03;
    let wave = sin((uv.y + bend) * water.waves * 6.28 - water.seconds * 2.0);
    return vec4f(mix(vec3f(0.1, 0.35, 0.6), vec3f(0.4, 0.7, 0.85), wave * 0.5 + 0.5), 1.0);
}
```

And this is `main.cpp`:

```cpp
#include "graphics.h"

using namespace std;
using namespace mssm;

struct Water {
    float seconds;
    float waves;
};

int main()
{
    Graphics g("Water", 800, 600);

    Effect water(g, "water.wgsl");
    float  seconds = 0;

    while (g.draw()) {
        seconds += static_cast<float>(g.elapsedSeconds());
        g.effect({100, 100}, 600, 400, water, {}, Water{seconds, 8});
        g.ellipse({400, 300}, 60, 60, WHITE, ORANGE); // floats on top
    }
}
```

`effect` returns the color of a pixel: red, green, blue and how opaque it is, each from 0 to 1. If there's a mistake in the shader, the program stops, and its message says which line to look at.

**Use pictures.** List up to 8 of them between the `{}`. The shader gets them in the same order, starting at 1:

```cpp
g.effect({0, 0}, 576, 384, ink, {paper, lines});
```

```wgsl
@group(0) @binding(0) var smoothSampler: sampler;
@group(0) @binding(1) var paper: texture_2d<f32>;
@group(0) @binding(2) var lines: texture_2d<f32>;

fn effect(uv: vec2f) -> vec4f {
    return textureSampleLevel(paper, smoothSampler, uv, 0.0) * textureSampleLevel(lines, smoothSampler, uv, 0.0);
}
```

**Change a picture while the program runs.** This one has a pixel for each of 10 x 10 tiles, and the shader blends between them:

```cpp
Image state(g, 10, 10, vector<Color>(100, BLACK), true);

state.setPixel(3, 4, RED);
state.updatePixels(); // once, after all of the changes
```

**Make it darker or brighter.** With `EffectBlend::light`, the effect returns light instead of a color. 0 makes what's already drawn black, 1 leaves it alone, and 2 makes it twice as bright. Draw the score after it, so that it stays bright:

```cpp
Effect night(g, "night.wgsl", EffectBlend::light);
```

**Give it many numbers.** Use a struct of `float`s, with up to 256 in all. If the shader has a `vec2f`, use two `float`s that start at the first, third, fifth and so on. A `vec4f` is four `float`s that start at the first, fifth, ninth and so on. A `vec3f` starts at the same places. If something else comes before that, add a `float` that you don't use.

**Run without effects too.** Only `mssm_graphics_webgpu` has them. `g.hasEffects()` says so, if your code should also work with another one:

```cpp
optional<Effect> water;
if (g.hasEffects()) {
    water.emplace(g, "water.wgsl");
}
```

See `spreading_ink` in the examples for the program in the pictures.

Next: [Physics](physics.md)
