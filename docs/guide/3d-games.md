# 3D games

The `game3d` library has shapes, models from files, walls and cameras.

In your project's `CMakeLists.txt`, change the `set(LIBRARIES ...)` line to this. 3D needs `mssm_graphics_webgpu` instead of `mssm_graphics_nanovg`.

```cmake
set(LIBRARIES mssm_graphics_webgpu game3d)
```

## Shapes to look at

```cpp
#include "game3d.h"
#include "graphics3d.h"

using namespace std;
using namespace mssm;

int main()
{
    Graphics3d g("Shapes", 1024, 768);
    g.setBackground(Color{40, 50, 80});
    g.setLightParams({20, 40, 30}, WHITE); // where the light is, and its color

    // {x, y, z} is the center. y points up, so 0.5 puts a box of height 1 on the ground.
    Object3d ground(Model::floor(g, 20, 20, Color{90, 160, 80}));
    Object3d crate(Model::box(g, {1, 1, 1}, ORANGE), {-2, 0.5, 0});
    Object3d ball(Model::sphere(g, 0.7, RED), {0, 0.7, 0});
    Object3d tree(Model::cone(g, 0.8, 2, GREEN), {2, 1, 0});

    OrbitCamera camera({0, 0.5, 0}, 7); // what to look at, and from how far away

    while (g.draw()) {
        crate.turnLeft(1 * g.elapsedSeconds()); // 1 radian per second

        camera.update(g); // drag to look around, and use the wheel to zoom
        g.setCameraParams(camera);

        ground.draw(g);
        crate.draw(g);
        ball.draw(g);
        tree.draw(g);
        g.text({20, 40}, 24, "Drag to look around");
    }

    return 0;
}
```

![A box, a ball and a cone on green ground](images/shapes3d.png)

What to know about it:

- **y points up,** not down as in 2D. Without turning, an object faces toward negative z.
- **Sizes can be in any unit.** Meters are a good choice.
- **Angles are in radians.** Half a turn is `numbers::pi`, from `#include <numbers>`.
- **Set the camera before you draw,** in every frame. Text and 2D shapes go on top, still in pixels.
- **Make models before the loop.** Making one is slow, but many objects can share it.

| Shape | What the numbers are |
|-------|----------------------|
| `Model::box(g, {1, 2, 3}, RED)` | Width, height and depth |
| `Model::sphere(g, 1, RED)` | Radius |
| `Model::cylinder(g, 1, 2, RED)` | Radius and height |
| `Model::cone(g, 1, 2, RED)` | Radius and height |
| `Model::torus(g, 2, 0.5, RED)` | Radius of the ring, and how thick it is |
| `Model::floor(g, 20, 20, RED)` | Width and depth |
| `Model::landscape(g, 400, 400, hills, RED)` | Width and depth. See [Hills to walk on](#hills-to-walk-on) for `hills`. |

To cover a shape with a picture, use `Image(g, "brick.png")` instead of the color.

## Walk, jump and collect

```cpp
#include "game3d.h"
#include "graphics3d.h"

#include <algorithm>
#include <format>
#include <vector>

using namespace std;
using namespace mssm;

int main()
{
    Graphics3d g("Collect", 1024, 768);
    g.setBackground(Color{40, 50, 80});
    g.setLightParams({20, 40, 30}, WHITE);

    Object3d ground(Model::floor(g, 40, 40, Color{90, 160, 80}));
    Object3d player(Model::box(g, {0.8, 1.6, 0.8}, ORANGE), {0, 0.8, 8});

    Model            crateModel = Model::box(g, {2, 1.5, 2}, Color{200, 140, 80});
    Model            coinModel = Model::sphere(g, 0.3, YELLOW);
    vector<Object3d> crates;
    vector<Object3d> coins;
    for (int i = 0; i < 5; i++) {
        double x = -8 + 4 * i;
        crates.emplace_back(crateModel, Vec3d{x, 0.75, -4});
        coins.emplace_back(coinModel, Vec3d{x, 2.2, -4});
    }

    // Walls stop the player. The ground is one too: its center is 1 below, and it's 2 thick.
    vector<Cuboid> walls{{{0, -1, 0}, {40, 2, 40}}};
    for (const Object3d& crate : crates) {
        walls.push_back(crate.box());
    }

    FollowCamera camera;
    bool         standing = false;

    while (g.draw()) {
        double seconds = min(g.elapsedSeconds(), 0.1);

        // Turn with left and right, and walk with up and down
        Vec2d move = moveDirection(g);
        player.turnLeft(-2.5 * move.x * seconds);
        Vec3d walk = player.forward() * (-6 * move.y); // up is negative on the screen
        player.velocity.x = walk.x;
        player.velocity.z = walk.z;

        player.velocity.y -= 25 * seconds; // gravity
        if (standing && g.onKeyPress(Key::Space)) {
            player.velocity.y = 11;
        }
        standing = player.update(seconds, walls).bottom; // moves, but not into walls

        if (player.pos.y < -10) { // fell off the edge
            player.pos = {0, 0.8, 8};
            player.velocity = {0, 0, 0};
        }

        erase_if(coins, [&](const Object3d& coin) { return player.touches(coin); });

        camera.follow(player, seconds);
        g.setCameraParams(camera);

        ground.draw(g);
        player.draw(g);
        for (const Object3d& crate : crates) {
            crate.draw(g);
        }
        for (const Object3d& coin : coins) {
            coin.draw(g);
        }
        g.text({20, 40}, 30, format("Coins left: {}", coins.size()));
    }

    return 0;
}
```

![A player made of a box in front of crates with coins on top](images/collect3d.png)

**The boxes that stop things don't turn.** `crate.box()` stays straight even if the crate is turned, so don't turn walls by a little.

**With thousands of walls, use `Walls` instead of a `vector<Cuboid>`.** It only looks at the walls near the player, so it stays fast in a huge maze. Add them before the loop, because sorting them takes a while:

```cpp
Walls walls;
walls.add({{0, -1, 0}, {40, 2, 40}});
for (const Object3d& crate : crates) {
    walls.add(crate.box());
}
```

The rest of the program stays the same. `hitDistance(ray, walls)` works with it too.

## Shadows

To turn on shadows in the program above, add this line after `g.setLightParams`:

```cpp
g.setShadowDistance(40);
```

![The same game with shadows under the player, the crates and the coins](images/shadows3d.png)

The number is how far from the camera there are shadows. In a large world, use a large number, such as 300. The shadows near the camera stay sharp, and only those far away get softer.

- **Set the camera and the light before you draw.** If you change one of them in the middle of a frame, what you draw after that has no shadows.
- **Some things don't make shadows:** glowing ones, see-through ones and lines.

The light can also be in the middle of everything, like a lamp. Then the shadows go in every direction. All of them get softer with a larger number, so use one that is just large enough. To try it, replace the line with `g.setLightParams` with these:

```cpp
Object3d lamp(Model::sphere(g, 0.3, YELLOW), {0, 4, 2});
lamp.glows = true; // so it doesn't block its own light
g.setLightParams(lamp.pos, WHITE);
```

Then add `lamp.draw(g);` after `ground.draw(g);`.

![The same game with a glowing lamp in the middle, and shadows that point away from it](images/lamp3d.png)

## Lamps and headlights

`g.setLightParams` sets the main light, like the sun or the moon. You can add more lights, such as lamps. To make it night in the program above, replace the line with `g.setLightParams` with these:

```cpp
g.setLightParams({20, 40, 30}, Color{60, 70, 110}); // the moon: weak and blue
g.setBackground(Color{8, 10, 25});
```

Then add these after `g.setCameraParams(camera);`, inside the loop:

```cpp
for (Object3d& coin : coins) {
    coin.glows = true;
    g.addLight(coin.pos, YELLOW, 5); // shines up to 5 away
}
g.addSpotLight(player.pos, player.forward(), 0.4, WHITE, 25); // a flashlight
```

![The same game at night, with glowing coins that light up the crates, and the light of a flashlight on the ground](images/lights3d.png)

- **`g.addLight(position, color, distance)`** shines in every direction. It gets weaker farther away, and ends at the distance.
- **`g.addSpotLight(position, direction, angle, color, distance)`** shines in a cone. The angle is from the middle of the cone to its edge, in radians.
- **Add them in every frame,** because they are only for one frame. When you collect a coin, its light is gone too.
- **You can't see a light itself,** only what it shines on. `glows` makes the coins look like lamps.
- **Added lights don't make shadows,** so they also shine through walls. A shorter distance helps. Only the main light has shadows.
- **Use tens of lights, not hundreds.** Each one makes drawing a little slower.

The `night_street` example has street lamps and a car with headlights.

## Glow

Everything with `glows = true` also has a soft halo in its own color, like a real lamp at night. You can change how strong it is. In the program above, add this line after `coin.glows = true;`:

```cpp
coin.glowAmount = 4; // 1 is normal, and 0 has no halo
```

![The same game, where the coins have large, bright halos](images/glow3d.png)

- **`g.setGlow(amount)`** changes every halo at once. With `g.setGlow(0)`, there are none. It stays until you set it again.
- **Bright colors work best.** Dark ones have a much weaker halo.
- **A halo doesn't light up other things.** Use `g.addLight` for that, as you did for the coins.
- **Text and 2D shapes stay clear** if you draw them after the 3D objects.
- **The player can turn it off** if your program has a [settings panel](settings.md).

## Metal, polish and bumps

An object can be made of metal, or be polished or dull. In the program above, add these lines after the loop that makes the crates and coins:

```cpp
for (Object3d& coin : coins) {
    coin.roughness = 0.2; // from 0 for a mirror to 1 for something dull
    coin.metal = 1;       // 1 for metal, and 0 for everything else
}
```

If you added the lamps from the section before, remove `coin.glows = true;`, because light doesn't change things that glow.

A `Material` covers a shape with several pictures that belong together, so a flat side can look like real bricks. You can download such pictures for free from [ambientCG](https://ambientcg.com) or [Poly Haven](https://polyhaven.com/textures). Download them as JPG or PNG, look for the ones named color, normal and roughness, and put them in the `assets` folder of your program. Then replace the line that makes `crateModel`:

```cpp
Material bricks{
    .picture = Image(g, "bricks_color.png"),
    .bumps = Image(g, "bricks_normal.png"),
    .roughness = Image(g, "bricks_roughness.png")
};
Model crateModel = Model::box(g, {2, 1.5, 2}, bricks);
```

![The same game with crates made of raised bricks, and coins made of shiny metal](images/materials3d.png)

- **Every picture is optional.** There is also `.metal`, which is white where there is metal, and `.color`, for when you don't have a color picture.
- **Keep them in this order:** `.color`, `.picture`, `.bumps`, `.roughness`, `.metal`. Otherwise the program doesn't compile.
- **If bumps look like dents,** you have a normal map for DirectX. Use the one with "GL" in its name, for OpenGL.
- **Bumps are only light and shadow.** The shape stays flat, so you can see that at its edges.
- **Metal is dark where there is nothing bright to reflect.** Without a sky, it only reflects lights and a simple gray sky and ground.
- **Models from glTF files** bring their own materials, so you don't have to do anything.

The `night_street` example has a wet road with puddles that reflect the lamps, and makes its pictures in the program.

## A sky around everything

Metal looks best with something to reflect. A sky is one picture of everything around the scene, twice as wide as it is high, like a map of the world. [Poly Haven](https://polyhaven.com/hdris) has many free ones. Choose 4K and HDR before you download one, and put the file in the `assets` folder of your program. In the program above, replace the line with `g.setBackground`:

```cpp
Image sky(g, "sky.hdr");
g.setSky(sky);
```

![The same game under a sky with mountains, which the coins reflect](images/sky3d.png)

- **Only things with a roughness or metal reflect it.** They reflect the sky, but not the other objects.
- **HDR files know how bright the sun is.** To see the colors in the bright parts of the sky, add `g.setExposure(1)`. There's more about that [below](#very-bright-light), and about [a halo around the sun](#halos-around-bright-spots).
- **To turn the sky to the left,** add an angle in radians: `g.setSky(sky, 1.5)`. It looks best when the sun in the picture is where your light is.
- **The sky gives light from everywhere,** so the dark sides of things get some of its color. You still need `setLightParams` for the sun, with a dark light for a night sky.
- **The sky's light also comes through walls.** Inside of a building, turn it off with `g.setSkyLight(0)`.
- **`g.clearSky()`** goes back to the background color.
- **It can also be a .jpg or .png file.** A picture with 8K takes four times as much memory as one with 4K.

The `metal_balls` example has metal from polished to dull under a sky that you can turn.

## Darker corners

In real life, less light gets into corners and to the places where things touch. Without that, things can look like they float a little above the ground. In the program above, add this line after `g.setLightParams`:

```cpp
g.setAmbientOcclusion(1);
```

![The same crates without it on the left, and with a soft dark edge where they touch the ground on the right](images/corners3d.png)

- **The number is how far the dark reaches** from where things meet, in the units of your program. Start with about half the size of a crate or a step. 0 turns it off.
- **A second number makes it stronger.** `g.setAmbientOcclusion(1, 2)` is twice as dark.
- **It doesn't replace shadows.** Shadows show where the light comes from, and this shows what touches what. They look best together.
- **You see it most in the shade,** and in the light of a sky.
- **Glowing things, see-through things and lines** don't get darker, and don't make other things darker.
- **It's a lot of work for a slow graphics card.** Players can turn it off in the [settings panel](settings.md).

The `gem_hunt` and `metal_balls` examples use it.

## Very bright light

When several lights shine on the same thing, it can get brighter than the screen can show. Then its color is lost, and orange crates turn yellow and white. To see that in the program above, add this after `g.setCameraParams(camera);`:

```cpp
for (const Object3d& crate : crates) {
    g.addLight(crate.pos + Vec3d{-1, 0.5, 2}, WHITE, 10);
    g.addLight(crate.pos + Vec3d{1, 0.5, 2}, WHITE, 10);
}
```

To keep the colors, add this line after `g.setLightParams`:

```cpp
g.setExposure(1);
```

![Crates in strong light: without it on the left, where they are yellow and white, and with it on the right, where they stay orange](images/exposure3d.png)

- **The number is how much light gets into the camera.** 1 is normal, and `g.setExposure(1.5)` makes everything in 3D 1.5 times as bright. That's good for a dark scene, because the bright places still keep their color.
- **White things in full light get a little gray,** to leave room for what is even brighter.
- **0 turns it off,** as it is at first. To fade to black, stop at a small number like 0.01.
- **It changes the sky too,** but not glowing things, lines, 2D shapes, text or the background color.

The `night_street` example uses it. Drive up to a house to see the headlights on its wall.

## Halos around bright spots

When something is so bright that it blinds you a little, it seems to have a halo. To see that with the lights from the section before, add this line after `g.setExposure(1);`:

```cpp
g.setBrightGlow(4); // 1 is normal, and 0 turns it off
```

![The same crates in strong light: without halos on the left, and with a soft halo around the brightest ones on the right](images/brightglow3d.png)

- **Only what is brighter than white gets one,** so nothing changes in a scene with ordinary light.
- **It looks great with an HDR sky.** The sun gets a halo, and so do its reflections on metal. A `.jpg` or `.png` sky isn't bright enough for that. Start with 1 there, because the sun is very bright.
- **It's off at first.** It takes extra memory on the graphics card, and some time in every frame.
- **Things with `glows = true` have their own halos.** You change those with `glowAmount` and `g.setGlow`, as in the section about [glow](#glow).
- **The player can turn off all halos** if your program has a [settings panel](settings.md).

## Use a model from a file

Models can be glTF files (`.glb` or `.gltf`) or OBJ files. To try the knight from the `gem_hunt` example, type this in the `mssm_code` folder:

```bat
copy examples\gem_hunt\assets\knight.glb apps\my_game\assets
```

In the program above, replace the line that makes `player`:

```cpp
Object3d player(Model::load(g, "knight.glb", 1.6, "Idle"), {0, 0.8, 8}); // 1.6 along its longest side
```

This file has animations. Play one in every frame, after `player.update`:

```cpp
if (!standing) {
    player.play("Jump_Idle");
}
else {
    player.play(move.y != 0 ? "Running_A" : "Idle");
}
```

`"Idle"` in the first line makes the knight as large as in that animation. Without it, the arms are straight out to the sides, which makes the box for collisions too wide.

The names come from the file. If you use a wrong one, the error lists the right ones. There are free characters at [KayKit](https://kaylousberg.itch.io) and [Quaternius](https://quaternius.com).

## Show a loading screen

The window freezes while `Model::load` or `Image(g, "castle.png")` reads a file. You won't notice that with small files, but large ones can take half a second. With `startLoading`, the program keeps drawing.

To try it, replace the line that makes the knight:

```cpp
auto knightFile = Model::startLoading(g, "knight.glb", 1.6, "Idle"); // doesn't wait for the file

while (g.numLoading() > 0 && g.draw()) {
    g.text({400, 380}, 40, "Loading...");
}

Object3d player(knightFile.get(), {0, 0.8, 8});
```

The knight is a small file, so its loading screen is gone almost at once. The `planet_tour` example has larger ones, and a bar that shows how much is loaded.

![A loading screen with a bar that is half full](images/loading3d.png)

- **Start all of the files first,** and then draw the loading screen. Several files load at the same time.
- **Pictures work the same way:** `auto skyFile = Image::startLoading(g, "sky.png");`
- **`g.numLoading()`** is how many files aren't loaded yet.
- **`get()`** gives you the model or picture. If it isn't loaded yet, `get()` waits for it. If the file is missing, the error comes from here.

You can also load something during the game, such as the next level. Then `nextLevel.isReady()` tells you when `nextLevel.get()` won't wait. The files only load while you keep calling `g.draw()`.

## Thousands of trees

An `Object3d` for each tree works well for a few hundred of them. For thousands of things that don't move, `ModelCopies` is much faster, because it draws all copies of a model with one call.

To put a forest around the program with the crates, make the ground larger first: change `40, 40` to `400, 400` where it's made, and `{40, 2, 40}` to `{400, 2, 400}` in `walls`. Then add this before the loop:

```cpp
ModelCopies forest(Model::cone(g, 1, 4, Color{50, 110, 60}));
while (forest.size() < 10000) {
    Vec3d place{g.randomDouble(-200, 200), 2, g.randomDouble(-200, 200)};
    if (max(abs(place.x), abs(place.z)) > 20) { // not where the player is
        forest.add(place);
    }
}
```

Draw it in the loop, after `ground.draw(g);`:

```cpp
forest.draw(g);
```

- **They don't have to look the same.** `add` can also take a rotation, a size and a tint: `forest.add(place, Rotation::yawPitchRoll(1, 0), 1.5, YELLOW);`. It also takes an `Object3d` with the same model, which is easier if you want to change its `roughness` or tip it over.
- **Copies can't move or disappear.** Use an `Object3d` for something that does, such as a tree that the player can chop down. `forest.clear()` removes all of them.
- **Add all of them before the loop.** After you add more, the next frame takes longer.
- **They can stop the player.** Add them to `Walls` before the loop: `walls.add(forest);`. A tree with a crown needs a smaller box, because the player should fit under it. `walls.add(forest, {{0, 1, 0}, {0.5, 3, 0.5}});` only uses the trunk, with the center and size that it has in the model.
- **Make a whole tree one model if you can.** With a trunk and a crown in separate models, there are twice as many copies to draw. To put your own shapes together, copy the corners and triangles of each into one `Triangles`, as `addPart` does for the sheep in the `forest` example.
- **Make round shapes simpler.** The ready-made ones have 64 sides, which is more than a small tree needs. With `#include "modelshapes.h"`, `Model::fromTriangles(g, coneTriangles(1, 4, GREEN, 16))` makes a cone with 16.

Models that are far away are drawn with fewer triangles, so details that you couldn't see anyway don't cost time. The library does that for every model, and you don't have to change anything.

For trees with real leaves, see [A lifelike forest](#a-lifelike-forest) below.

## Hills to walk on

`Model::landscape` makes hills. You write a function that says how high the ground is at each `x` and `z`. For hills in the program with the crates, put this one above `main`:

```cpp
double hills(double x, double z)
{
    return 5 * sin(x / 20) * cos(z / 25);
}
```

The 5 makes the hills go 5 up and 5 down, and larger numbers than 20 and 25 make them wider. `sin` and `cos` are in `#include <cmath>`. Now use the function in place of the flat ground:

```cpp
Object3d ground(Model::landscape(g, 400, 400, hills, Color{90, 160, 80}));
```

The player has to stand on it too. Replace the `walls` with these:

```cpp
Walls walls;
walls.addGround(ground);
for (const Object3d& crate : crates) {
    walls.add(crate.box());
}
```

The crates and coins are still at the old height, so some of them are inside a hill. Add `hills(x, -4)` to their `y`:

```cpp
crates.emplace_back(crateModel, Vec3d{x, 0.75 + hills(x, -4), -4});
coins.emplace_back(coinModel, Vec3d{x, 2.2 + hills(x, -4), -4});
```

![The game with crates and coins on green hills](images/hills3d.png)

- **Steep slopes stop the player.** It can walk up a slope of up to 50 degrees. On a steeper one it slides down.
- **Large landscapes have large triangles.** There are 250 squares along the longer side, so in a landscape of 400 each one is 1.6 wide. For smaller ones, add the size of a picture on the ground and the number of squares at the end: `Model::landscape(g, 400, 400, hills, GREEN, 1, 500)`. Twice as many squares are four times as many triangles.
- **Don't let things start below the ground,** because they fall. `walls.groundBelow({x, 1000, z})` says how high the ground is, also for an island that you loaded from a file. Where there's no ground it's empty: `if (auto height = walls.groundBelow({x, 1000, z})) { forest.add({x, *height + 2, z}); }`.

You can also paint the hills. Make a gray picture in a paint program, put it in the assets folder, and use its name and the height of white instead of a function. Black is at 0:

```cpp
Object3d ground(Model::landscape(g, 400, 400, "valley.png", 30, Color{90, 160, 80}));
```

There is no function then, so ask `walls` how high the ground is. Replace the `walls` with these, which also put everything on the ground:

```cpp
Walls walls;
walls.addGround(ground);
auto groundAt = [&](double x, double z) { return walls.groundBelow({x, 1000, z}).value_or(0); };

for (Object3d& crate : crates) {
    crate.pos.y = groundAt(crate.pos.x, crate.pos.z) + 0.75;
    walls.add(crate.box());
}
for (Object3d& coin : coins) {
    coin.pos.y = groundAt(coin.pos.x, coin.pos.z) + 2.2;
}
player.pos.y = groundAt(0, 8) + 0.8;
```

In the loop, a player that fell off the edge has to start on the ground again: `player.pos = {0, groundAt(0, 8) + 0.8, 8};`. And take `hills(x, -4)` out again if you added it.

Blur the picture for smooth hills. If your paint program can save a PNG file with 16 bits per pixel, use that. A normal picture only has 256 different heights, which makes small steps in wide hills.

## A lifelike forest

Three things make a place outside look much more real: pictures of grass and dirt on the ground, trees with real leaves, and haze that makes far hills fade into the sky. They work with `mssm_graphics_webgpu` and `mssm_graphics_vulk`.

![A path between trees, grass and sheep, with hills that fade into the sky](images/forest3d.png)

The picture is from the `forest` example. To do the same with the hills from the last section, copy the files from the `assets` folder of that example into the one of your program.

### Ground with several pictures

A `Ground` has up to four pictures, and each one covers those before it. Put a function above `main` that says where the dirt is, from 0 for none to 1 for only dirt:

```cpp
double howMuchDirt(double x, double z)
{
    return 2 - abs(x - 10 * sin(z / 20)); // a path that winds
}
```

Then use these for the ground:

```cpp
Ground pictures(Image(g, "grass.jpg"));
pictures.addWhere(Image(g, "dirt.jpg"), howMuchDirt);
pictures.addOnSlopes(Image(g, "rock.jpg"), 0.6); // steeper than about 35 degrees, in radians
Object3d ground(Model::landscape(g, 400, 400, hills, pictures, 3)); // each picture is 3 wide
```

- **There's no rock yet,** because these hills are too flat. Change the 5 in `hills` to 15 to see some.
- **Use pictures that repeat without a seam.** [Poly Haven](https://polyhaven.com/textures) has many free ones. Take the one called "diffuse" or "color".
- **A path can't be narrower than the squares of the landscape.** Here they are 1.6 wide. Add the number of squares at the end for smaller ones: `Model::landscape(g, 400, 400, hills, pictures, 3, 500)`.

### Trees with leaves

A leaf in a game is a flat shape with a picture on it. What is see-through in the picture is cut away. Model files of trees usually say that in the file, so you only have to load them. Add this after the crates:

```cpp
Model       oak = Model::load(g, "oak.glb");
ModelCopies oaks(oak);
while (oaks.size() < 1000) {
    double x = g.randomDouble(-200, 200);
    double z = g.randomDouble(-200, 200);
    if (howMuchDirt(x, z) < -1 && hypot(x, z) > 20) { // not on the path, and not where the player starts
        Vec3d place{x, hills(x, z) + oak.size().y / 2, z};
        oaks.add(place, Rotation::yawPitchRoll(g.randomDouble(0, 6.28), 0), g.randomDouble(0.8, 1.2));
    }
}
```

Put `walls.add(oaks, {{0, -4, 0}, {0.5, 4, 0.5}});` after the `walls`, so that the trunks stop the player, and `oaks.draw(g);` in the loop.

- **Your own shapes can have leaves too.** Use a picture with see-through parts, and say that it's cut out: `Material{.picture = Image(g, "grass_blades.png"), .isCutOut = true}`. The `forest` example makes its grass that way.
- **Far trees have fewer and larger leaves.** The library does that, because thousands of trees with all of their leaves would take too long to draw. The leaves shrink and grow slowly while you walk, so you don't see a jump. In `ModelCopies`, the farthest ones slowly fade into flat pictures, which the library takes when it loads the model file. The player can change how soon it starts with "Far detail" in the [settings panel](settings.md).
- **There's always too much grass.** The example only has it around the player, and adds more while the player walks.

### Wind

Trees look alive when they move a little. Add this before the loop:

```cpp
g.setWind({5, 0, 2});
oaks.sway = 1;
```

`setWind` says where the wind blows to and how fast: 3 is a light wind, and 10 a strong one. `sway` says how easily something bends. It's 0 at first, so only what you choose moves. 1 looks right for a tree, and 5 for grass. An `Object3d` has a `sway` too.

Gusts travel over the land, branches go up and down, and leaves shake. The shadows move along.

- **The wind can change.** Call `setWind` in the loop, and change the speed a little at a time. In the `forest` example, the wind gets stronger while the player holds T.
- **The foot stays in place.** So do the `walls`: a trunk stops the player at the same place, in any wind.
- **Models with animations don't bend.**

### Haze

Add this before the loop:

```cpp
g.setBackground(Color{170, 200, 225});
g.setHaze(100, 30);
```

At a distance of 100, half of what you see is haze. The second number makes it thinner higher up: here it halves every 30, so hilltops stand out of it. Leave it out for the same haze everywhere.

The haze has the color of the [sky](#a-sky-around-everything) behind it, or of the background if there's no sky. Far things then fade away smoothly, and it's harder to see where the world ends. `g.setHaze(0)` turns it off.

### Land without an end

With a height function like `hills`, the ground can go on forever. `Land` makes it in square tiles around the player while the game goes on, and removes those that are far behind. Use this in place of the `ground`, before the `walls`:

```cpp
Land land(g, hills, pictures, {.pictureSize = 3});
```

Like a landscape, it also takes a color or an `Image` instead of `pictures`. Land brings its own `walls`, so take out the old ones and add the crates to these:

```cpp
for (const Object3d& crate : crates) {
    land.walls().add(crate.box());
}
```

In the loop, tell it where the player is, just before the player moves. Then the ground is always there in time:

```cpp
land.update(player.pos);
standing = player.update(seconds, land.walls()).bottom; // moves, but not into walls
```

And draw it with `land.draw(g)` in place of `ground.draw(g)`. The camera has to see far enough, so add this before `g.setCameraParams(camera)`:

```cpp
camera.far = 1200;
```

- **The height function can only use `x`, `z` and constants.** Other threads call it while your program does something else, so variables that change would mix things up. That's why random numbers from `g` don't work either. The `endless_hills` example shows how to get heights that look random.
- **The land is there up to a distance of 1,000.** You can change that: `{.pictureSize = 3, .distance = 500}`. Less is faster. Haze hides where it ends.
- **Far away there's no ground yet.** If you have animals that walk around by themselves, only move them where `land.isReady(animal.pos)` is true. Otherwise they fall.
- **The nearest tiles come first.** At the start you can see the others appear for a second or two. `land.numLoading()` says how many are missing, for a [loading screen](#show-a-loading-screen).

In the `endless_hills` example you can walk or fly as far as you like, over hills and mountains with snow.

![Green hills in front of steep mountains with snow](images/land3d.png)

### Trees on land without an end

Trees have to come and go with the land. `onNewTile` takes a function that puts things on each new tile, which is a square of 64 by 64. What it adds disappears together with the tile. This goes before the loop, in place of the `oaks`:

```cpp
Model oak = Model::load(g, "oak.glb");
land.onNewTile([&](LandTile& tile) {
    for (int i = 0; i < 20; i++) {
        Vec3d place = tile.randomPlace(); // somewhere on its ground
        if (howMuchDirt(place.x, place.z) < -1) {
            tile.add(oak, place, {.turn = tile.randomDouble(0, 6.28),
                                  .scale = tile.randomDouble(0.7, 1.3),
                                  .sway = 1,
                                  .trunk = Cuboid{{0, -4, 0}, {0.5, 4, 0.5}}});
        }
    }
});
```

`land.draw(g)` draws the trees too, and `land.walls()` has their trunks.

- **Everything after the place is optional.** The `turn` is in radians, and `sway` is for the [wind](#wind). There's also `tint` and `roughness`. The `trunk` is the part that stops the player: its center, as seen from the middle of the tree, and its size.
- **Use the random numbers of the tile,** not those of `g`. They're always the same for the same tile. When the player walks away and comes back, every tree is where it was.
- **Small things don't have to be everywhere.** With a distance after the function, they're only on the tiles near the player: `land.onNewTile(addFlowers, 200)`. You can have several functions.
- **A tile forgets what happened on it.** A tree that you leave out because the player cut it down has to be left out again the next time, so remember that in your program.

The `forest` example does all of this, so you can walk in any direction for as long as you like.

## Things that fall and roll

So far the crates only stop the player. With the `physics3d` library they can be pushed, fall over and roll down hills. In your project's `CMakeLists.txt`, change the `set(LIBRARIES ...)` line to this, and add `#include "physics3d.h"` to the program:

```cmake
set(LIBRARIES mssm_graphics_webgpu physics3d)
```

You put bodies in a world, and it works out where they go. In the program with the crates, this takes the place of the `walls`. It works on flat ground and on hills:

```cpp
World3d world; // everything in it falls down
world.addGround(ground);

vector<Body3d> bodies;
for (const Object3d& crate : crates) {
    bodies.push_back(world.addBox(crate, 20)); // 20 kg
}
Player3d walker = world.addPlayer(player);
```

In the loop, replace everything from `Vec3d walk` to the line with `player.update` with this:

```cpp
walker.walk(player.forward() * (-6 * move.y)); // up is negative on the screen
if (g.onKeyPress(Key::Space)) {
    walker.jump(6.5); // only if it's standing on something
}

world.update(seconds); // moves everything
walker.place(player);
for (size_t i = 0; i < crates.size(); i++) {
    bodies[i].place(crates[i]);
}
```

`place` moves an object to where its body went. It turns a crate too, but not the player, who can look anywhere. There's no `standing` anymore, so take that line out. When the player falls off the edge, use `walker.setPos` with the same place instead of the two lines there.

![The player pushed one of the crates away, and its coin stayed where it was](images/physics3d.png)

- **One unit is a meter here,** because it matters for how fast something falls. The library works best for things between 0.1 and 10 meters.
- **How heavy something is matters too.** The player can push a crate of 40 kg, but not one of 200 kg. `walker.setStrength(1000)` changes that. And something heavier than the player pushes the player away.
- **Keep the bodies.** A body leaves the world when it's erased from its vector.
- **There's more to add:** `addSphere`, `addCylinder` for a barrel, `addPlatform` for a lift, `addWall` for a wall or a ramp, and `addWalls(forest, {{0, 1, 0}, {0.5, 3, 0.5}})` for the trunks of a whole forest.
- **Kick or break things.** `bodies[0].applyImpulse({0, 100, 0})` kicks a crate up, and `hitSpeed()` says how hard it was hit. The [physics chapter](physics.md#other-things-a-body-can-do) has a list, and nearly all of it works in 3D too.

When should you use which? `Walls` are easier for a game where things only stop the player, such as a maze. Use `physics3d` when things should push each other.

In the `barrel_hill` example, barrels roll down a hill into a wall of crates, and you can walk around among them.

### Barrels on land without an end

A [`Land`](#land-without-an-end) can be solid in a world too. Add it once, in place of `world.addGround(ground)`:

```cpp
World3d world;
world.addLand(land);
```

In the loop, first make the land around the player, and then move everything on it:

```cpp
land.update(walker.pos());
world.update(seconds);
```

- **The trunks are solid too.** `addLand` knows about every `trunk` from `onNewTile`, and about tiles that come and go later.
- **Only the land near a body or a player is solid.** So a large land doesn't make the physics slower, but a thousand barrels all over the place do.
- **Things wait where the land ends.** A barrel that rolls too far away from the player stops there. When the player comes back, it rolls on.
- **Other walls are separate.** For a house on the land, use `world.addWall`.

In the `barrel_throw` example, you can throw barrels down the hills.

## Other cameras

| Camera | What it's for |
|--------|---------------|
| `OrbitCamera` | Looking at something from all sides |
| `FollowCamera` | Staying behind the player. Change its `distance` and `height`. |
| `FirstPersonCamera` | Looking through the player's eyes. See the `maze` example. |

## Click on something

`rayThrough` makes a line from the camera to what the mouse points at. This turns the crate under the mouse yellow:

```cpp
Ray ray = rayThrough(g, camera, g.mousePos());
for (Object3d& crate : crates) {
    crate.tint = hitDistance(ray, crate.box()) ? YELLOW : WHITE;
}
```

A `tint` multiplies the model's own colors, and `WHITE` leaves them as they are.

See `solar_system`, `gem_hunt`, `maze`, `planet_tour`, `night_street` and `forest` in the examples for complete programs.

Next: [Graphics settings](settings.md)
