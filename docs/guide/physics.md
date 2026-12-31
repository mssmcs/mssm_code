# Physics

The `physics2d` library moves things that fall, bounce, stack and tip over. You put bodies in a world, and it works out where they go.

In your project's `CMakeLists.txt`, change the `set(LIBRARIES ...)` line to this. It brings `game2d` along.

```cmake
set(LIBRARIES mssm_graphics_nanovg physics2d)
```

Use this when things should push each other. For a hero who only runs, jumps and stops at walls, a [level](2d-games.md#a-level-to-run-and-jump-in) is easier to control.

## Knock over a tower

```cpp
#include "graphics.h"
#include "physics2d.h"

#include <vector>

using namespace std;
using namespace mssm;

int main()
{
    Graphics g("Tower", 800, 600);

    World2d world;                          // gravity pulls everything in it down
    world.addWall(Box{{0, 550}, 800, 50});  // the ground: top left corner, width and height

    vector<Body2d> crates;
    for (int row = 0; row < 8; row++) {
        for (int column = 0; column < 3; column++) {
            crates.push_back(world.addBox(Box{{500.0 + 42 * column, 510.0 - 40 * row}, 40, 40}));
        }
    }
    vector<Body2d> balls;

    while (g.draw()) {
        // Throw a ball toward the mouse
        if (g.onMousePress(MouseButton::Left)) {
            Vec2d  from{60, 400};
            Body2d ball = world.addCircle(Circle{from, 20}, 5); // 5 kg. A crate is 1 kg.
            ball.setBounce(0.4);
            ball.setVelocity((g.mousePos() - from) * 2.5);
            balls.push_back(ball);
        }

        world.update(g.elapsedSeconds()); // moves everything

        world.drawWalls(g, GREEN);
        for (const Body2d& crate : crates) {
            crate.draw(g, BROWN, ORANGE);
        }
        for (const Body2d& ball : balls) {
            ball.draw(g, WHITE, RED);
        }
        g.text({20, 40}, 24, "Click to throw a ball");
    }

    return 0;
}
```

![A red ball hits a tower of orange crates](images/tower.png)

What to know about it:

- **Keep every body that you add.** When nobody has it any more, it leaves the world. That's also how to remove one: erase it from its vector.
- **Copies are the same body.** `ball` and the copy in `balls` move together.
- **Call `world.update` once in every frame,** not once for each body.
- **Walls never move.** `world.addWall(from, to)` makes a line instead of a box, for a slope.

## Give a body a picture

`addBox(sprite)` makes a body where a sprite is, with the same size. After each update, `place` moves the sprite to where its body went:

```cpp
struct Crate {
    Sprite sprite;
    Body2d body;
};

// before the loop
SpriteSheet   tileSheet(g, "tiles.png", 16, 16, ImageStyle::pixelArt);
vector<Crate> crates;
for (int i = 0; i < 5; i++) {
    Sprite sprite(tileSheet, {400, 500 - 60 * i});
    sprite.showFrame(2);
    sprite.scale = 3;
    crates.push_back({sprite, world.addBox(sprite)});
}

// in the loop, after world.update
for (Crate& crate : crates) {
    crate.body.place(crate.sprite);
    crate.sprite.draw(g);
}
```

`tiles.png` comes from the `coin_run` example. [2D games](2d-games.md) says how to copy it.

## A player who can push things

```cpp
// before the loop
Body2d player = world.addBox(Box{{100, 480}, 30, 50}, 3);
player.setCanTurn(false); // doesn't fall over
player.setFriction(0);    // doesn't stick to walls

// in the loop, before world.update
player.setVelocity({250 * moveDirection(g).x, player.velocity().y});
if (player.blocked().bottom && g.onKeyPress(Key::Space)) {
    player.setVelocity({player.velocity().x, -600}); // jump
}
```

Change a body's velocity to move it. `setPos` jumps to a place at once, even into a wall.

## Break what's hit hard

`hitSpeed` is how fast the hardest hit was in the last update. Put this after `world.update`:

```cpp
erase_if(crates, [](const Body2d& crate) { return crate.hitSpeed() > 500; });
```

## Other things a body can do

| Code | What it does |
|------|--------------|
| `body.setBounce(0.8)` | 0 doesn't bounce, and 1 bounces forever |
| `body.setFriction(0.1)` | 0 is slippery, and 1 is rough |
| `body.setSpin(3)` | Turns it, in radians per second |
| `body.setGravityScale(0)` | It floats |
| `body.applyImpulse({0, -500})` | One kick. A heavy body moves less. |
| `body.applyForce({0, -2000})` | Pushes for one frame. Call it in every frame, for a rocket. |
| `body.touches(other)` | Do they touch? |
| `world.setGravity({0, 0})` | Outer space |

`world.addPlatform(box)` makes a lift that only moves when you set its velocity. `world.addWalls(level)` uses the solid tiles of a `TileMap`.

See `slingshot` in the examples for a complete game. For physics in 3D, see [3D games](3d-games.md#things-that-fall-and-roll).

Next: [Widgets](widgets.md)
