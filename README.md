# mssm_code

**Students:** start with the [student guide](docs/guide/README.md). It has short pages with code to copy, from the first project to 3D games.

## Build

mssm_code uses **project bundles** — top-level folders you open as one CMake project:

| Bundle | Purpose |
|--------|---------|
| [`apps/`](apps/) | Student and course applications |
| `examples/` | Teaching and library demos (separate repo, cloned here; see [`docs/BUNDLES.md`](docs/BUNDLES.md)) |
| [`tests/`](tests/) | Library unit tests (`ctest`; no apps) |
| [`benchmarks/`](benchmarks/) | Programs that measure how fast the libraries are |

All bundles share [`libraries/cmake/MssmAggregateRoot.cmake`](libraries/cmake/MssmAggregateRoot.cmake). See [`docs/BUNDLES.md`](docs/BUNDLES.md).

The `apps/` folder is the usual aggregate for shipping student apps; `examples/` and `tests/` work the same way with different child projects.

### Linux

Prerequisites

```bash
sudo apt update
sudo apt install ninja-build build-essential cmake
```

For graphics apps
```bash
sudo apt install \
  libwayland-dev \
  libwayland-bin \
  wayland-protocols \
  libxkbcommon-dev \
  xorg-dev \
  extra-cmake-modules

sudo apt install libglu1-mesa-dev

sudo apt install mesa-utils


```

```bash
cd apps
cmake -S . -B build -G Ninja
cmake --build build
```

### Windows (Qt Creator / CLI)

Qt Creator can configure and build `apps/CMakeLists.txt` directly.

Equivalent CLI pattern:

```powershell
& "C:/Qt/Tools/CMake_64/bin/cmake.exe" -S apps -B apps/build/<build-dir> -G Ninja
& "C:/Qt/Tools/CMake_64/bin/cmake.exe" --build apps/build/<build-dir>
```

### Windows: build and run from a command prompt

`run.bat` builds one program and runs it. In any command window, go to the `mssm_code` folder:

```bat
cd /d C:\github\mssm_code
run maze
```

It finds the program by the name of its folder, in every bundle. The first time, it also makes the build folder, which takes a while.

| Command | What it does |
|---------|--------------|
| `run` | Lists the options and the programs |
| `run maze` | Builds `maze` and runs it |
| `run -main maze` | Switches `mssm_code` and `examples` to the newest `main` first |
| `run -code 12 maze` | Tries pull request 12 of `mssm_code`, with the `main` of `examples` |
| `run -examples 34 maze` | Tries pull request 34 of `mssm_examples`, with the `main` of `mssm_code` |
| `run -code 12 -examples 34 maze` | Tries both together |
| `run -pull maze` | Runs `git pull` first, in `mssm_code` and in the repository that `maze` is in |
| `run -release maze` | Makes a Release build |
| `run -novsync graphics_benchmark` | Doesn't wait for the screen (`MSSM_VSYNC=0`) |
| `run -build maze` | Builds it, but doesn't run it |

Options go before the name. Everything after the name goes to the program.

The benchmarks are Release builds unless you add `-debug`, and the other programs are Debug builds. The build folders are `build\cmd` and `build\cmd-release` in each bundle, so Qt Creator's own build folders stay as they are.

A new build folder gets the compiler of the command window, or else the newest MinGW in `C:\Qt\Tools`. It keeps that one, so delete the folder to change to another. Programs that use Qt itself need the command window that comes with Qt.

`fate` is a shortcut for `apps\fate_proto`, which has its own repository. It makes a Release build:

| Command | What it does |
|---------|--------------|
| `fate` | The newest `main` of `fate_proto` and of `mssm_code` |
| `fate 3` | Pull request 3 of `fate_proto`, with the newest `main` of `mssm_code` |
| `fate here` | What is checked out now |

The other options work too, before the number, such as `fate -code 12 3` for a change that has a pull request in each. For a shortcut to another program, copy `fate.bat` and change the name in it. To use it from any folder, put a small batch file that calls it in a folder that is in `PATH`.

The libraries that these build folders download are in `.library_downloads`, so each one is only downloaded once.

What the compiler makes is kept in `.ccache`, by [ccache](https://ccache.dev), which `run` downloads the first time. Going back to code that you built before, such as from `fate 4` to `fate 3`, then doesn't compile it again. It stays below 5 GB, and you can delete it at any time. A build folder from before this changes to it by itself, and compiles everything one more time. MSVC doesn't use it.

If files of the program are dated in the future, which happens with some zip files, `run` gives them the current time. Otherwise CMake would run over and over.

After `-code` or `-examples`, that repository isn't on a branch. Before you commit something there, run `git switch -c some-name`. Edits that you haven't committed stay when you switch, and if a version would overwrite them, `run` stops.

### Windows Helper Scripts

From repo root:

```powershell
# Configure + build via Qt MinGW/Ninja toolchain
powershell -ExecutionPolicy Bypass -File tools/build_apps.ps1

# Configure only
powershell -ExecutionPolicy Bypass -File tools/build_apps.ps1 -ConfigureOnly
```

`tools/dev_env.ps1` sets a process-local toolchain environment (CMake, Ninja, MinGW)
used by `tools/build_apps.ps1`.

Build output location with scripts:

- default: `apps/build/agent`
- customizable with: `-BuildDir`
- extra CMake options with: `-CMakeArgs @("...")`

Qt Creator normally uses kit-specific folders such as:

- `apps/build/Desktop_Qt_6_10_1_MinGW_64_bit-Debug`

So by default they do **not** step on each other.  
To keep them isolated, use different build directories per workflow and avoid sharing
the same `-BuildDir` with a Qt Creator build directory.

### Debug builds

In a Debug build, the libraries are optimized but the apps aren't. Programs run much faster that way, and you can still step through an app's code.

Stepping into a library's code is harder, because the compiler rearranges it. **To debug a library**, turn that off: in Qt Creator, uncheck `MSSM_OPTIMIZE_LIBRARIES` under **Projects > Build > CMake** and run CMake again, or configure with `-DMSSM_OPTIMIZE_LIBRARIES=OFF`. Builds with sanitizers never optimize the libraries.

### Crash Diagnostics and Sanitizers

`mssm` now installs crash diagnostics in its runtime wrapper (`std::set_terminate` plus
basic fatal-signal reporting) so students get clearer messages for uncaught failures.

For deeper memory/UB diagnostics, enable sanitizers during configure:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_apps.ps1 `
  -ConfigureOnly `
  -BuildDir "apps/build/agent_san" `
  -CMakeArgs @("-DMSSM_ENABLE_SANITIZERS=ON")
```

Notes:

- Sanitizers are intended for `Debug` / `RelWithDebInfo` builds.
- Current setup targets GCC/Clang style sanitizer flags.
- On Windows with Qt MinGW, `libasan` is often unavailable; this config warns and
  skips sanitizer flags to avoid link failures.

## Packaging

Packaging is per app (not one monolithic installer by default).

From `apps/` build directory:

```bash
cmake --build build --target package_cmd_app
cmake --build build --target package_graphics_app
cmake --build build --target package_apps
```

On Windows, each package target can produce `ZIP` and `NSIS` outputs.

## Notes

- **`apps/`** is part of `mssm_code`, but only its aggregator files and `new_app` scripts are tracked. The app folders you create inside it are ignored (`apps/.gitignore`).
- **`examples/`** and **`grading/`** are separate git repos cloned into the `mssm_code` folder; they are not tracked by the `mssm_code` repo. See [`docs/BUNDLES.md`](docs/BUNDLES.md).
- **`tests/`** is part of `mssm_code` — a thin CMake/`ctest` entry point; library test sources live under `libraries/<lib>/tests/`.
- Shared packaging assets live under `shared/packaging/`.

## Assets that come with a library

An app gets the files in its own `assets` folder, and the files in the `assets` folder of every library it uses. That's where the fonts (`libraries/fonts/assets/fonts`) come from.

- **To use your own version of a file**, put it in the app's `assets` folder with the same path and name, such as `assets/fonts/Roboto-Regular.ttf`. The app still gets the other files from the library. CMake's output says which files are used instead of a library's.
- **To give a library assets**, put them in `libraries/<lib>/assets`, and run CMake again if that folder is new. If two libraries have a file with the same path and name, an app gets the one from the library that comes first, so use a subfolder.
- Files ending in `.glsl` in `assets/vulkan` are compiled for apps that use Vulkan, if you write shaders of your own with the `vulkan` library. That needs the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home).

Copies of library files in an app don't get the library's later changes, so only keep the ones that you changed.

## Unit tests

Library unit tests use **GoogleTest**, live under `libraries/<lib>/tests/`, and build when **`MSSM_BUILD_TESTS=ON`**.

- **Strategy and tiers:** [`libraries/TESTING.md`](libraries/TESTING.md)
- **Bundles and Qt workflow:** [`docs/BUNDLES.md`](docs/BUNDLES.md)
- **Run all tests quickly:** open the [`tests/`](tests/) bundle, build, then `ctest --output-on-failure`
- **While hacking an app:** configure `examples/` or `apps/` with `-DMSSM_BUILD_TESTS=ON`
- **Check that every app starts:** add `-DMSSM_TEST_RUN_APPS=ON`, build, then `ctest -R run_ --output-on-failure`

Reference implementation: `libraries/layout/tests/` (`layout_sizebound_tests`, `window_event_mask_tests` via `mssm_add_gtest` in [`libraries/cmake/MssmTest.cmake`](libraries/cmake/MssmTest.cmake)).

### App-specific tests (optional)

Apps can still add their own gtest executables under `<app>/tests/`. Add `googletest` to the app `LIBRARIES` list and use `gtest_discover_tests` as in the `googletest` library template. Prefer `libraries/<lib>/tests/` for code shared across apps.

## Widgets in a game

Add `layout` to your app's `set(LIBRARIES ...)`, and include `widgets.h`:

```cpp
Widgets ui(g, Corner::topLeft, VStack{
    Label{"Score", &score},
    Slider{"Speed", &speed, 0, 10},
    CheckBox{"Sound", &sound},
    TextBox{"Name", &name},
    Button{"Restart", [&] { score = 0; }},
});

while (g.draw()) {
    // draw the game here
    ui.draw(); // last, so it's on top
}
```

Each widget is tied to a variable, which has to exist for as long as `ui` does. Use `ui.usesMouse()` and `ui.usesKeyboard()` to tell whether a click or key is meant for a widget instead of the game. It works with every graphics back end. See `widgets_example` in the examples repo.

`SettingsPanel` in `settingspanel.h` lets the player change the graphics settings with F10, such as vsync, full screen and shadows. The [student guide](docs/guide/settings.md) shows how to use it.

## 2D games

Add `game2d` to your app's `set(LIBRARIES ...)`, and include `game2d.h`:

```cpp
SpriteSheet sheet(g, "hero.png", 16, 16, ImageStyle::pixelArt); // cut into 16 x 16 frames
Animation walk{1, 4, 10};                                       // frames 1 to 4, 10 per second

Sprite hero(sheet, {100, 200});
hero.velocity = {50, 0};
hero.play(walk);

while (g.draw()) {
    hero.update(g.elapsedSeconds()); // moves and animates
    hero.draw(g);
}
```

`hero.touches(other)` checks for a collision, and `pushOut(ball.circle(), wall)` says how far to move something so that it no longer overlaps. `ImageStyle::pixelArt` keeps enlarged pixels sharp, for an `Image` too. It works with every graphics back end. See `catch_the_fruit` in the examples repo.

### Levels, cameras and timers

A `TileMap` is a level that you type as rows of letters. A `Camera2d` scrolls and zooms: draw with it instead of `g`, and use `g` for what stays in place, such as the score. A `Timer` goes off once or again and again.

```cpp
SpriteSheet tiles(g, "tiles.png", 16, 16, ImageStyle::pixelArt);
TileMap level(tiles, 48, {{'#', 0}, {'=', 2}}, { // 48 pixel tiles. # is frame 0, and = is frame 2.
    "....===......",
    "H............",
    "#####..######",
});
level.setSolid("#=");             // these stop sprites
hero.pos = level.take('H').at(0); // the center of the H, which becomes empty

Camera2d camera(g);
Timer    spawn = Timer::every(1.5);

while (g.draw()) {
    double seconds = g.elapsedSeconds();

    hero.velocity.y += 1500 * seconds;                 // gravity
    bool standing = hero.update(seconds, level).bottom; // moves, but not into solid tiles

    camera.follow(hero.pos);
    camera.keepInside(level.bounds());
    level.draw(camera);
    hero.draw(camera);

    if (spawn.update(seconds)) {
        // another 1.5 seconds have passed
    }
}
```

`camera.toWorld(g.mousePos())` is where the mouse is in the level. See `coin_run` in the examples repo.

### Effects

With `mssm_graphics_webgpu`, a program can draw rectangles with its own small shader, in WGSL. This doesn't need `game2d`:

```cpp
Effect ink(g, "spreading_ink.wgsl"); // from the assets folder

while (g.draw()) {
    g.effect({0, 0}, 576, 384, ink, {paper, lines, paint, flow, state}); // with these images
}
```

They stay in order with other shapes. The [2D guide](docs/guide/2d-games.md#effects-with-your-own-shader) explains the shaders, and `libraries/canvas2d/effect.h` has the details. Vulkan and NanoVG don't have effects, and `g.hasEffects()` says so.

### Game controllers

Every program can read game controllers. This doesn't need `game2d`. `moveDirection` combines the arrow keys, WASD and the left stick:

```cpp
hero.velocity = 250 * moveDirection(g); // its length is at most 1, so diagonals aren't faster

if (g.onKeyPress(Key::Space) || g.gamepad().onPress(PadButton::A)) {
    // jump
}

Vec2d aim = g.gamepad(1).rightStick(); // the second controller
```

With no controller plugged in, the sticks are at 0 and no button is pressed, so there's nothing to check first. Controllers can be plugged in while the program runs.

### Physics

For things that fall, bounce, stack and tip over, add `physics2d` to `set(LIBRARIES ...)` and include `physics2d.h`. It brings `game2d` along, and works with every back end. The [Box2D](https://box2d.org) library does the work inside.

```cpp
struct Crate {
    Sprite sprite;
    Body2d body;
};

World2d world;                      // gravity pulls everything in it down
world.addWall({{0, 500}, 800, 50}); // the ground
vector<Crate> crates;
for (int i = 0; i < 10; i++) {
    Sprite sprite(crateSheet, {400, 450 - 60 * i});
    crates.push_back({sprite, world.addBox(sprite, 20)}); // 20 kg
}

while (g.draw()) {
    world.update(g.elapsedSeconds());

    erase_if(crates, [](const Crate& crate) { return crate.body.hitSpeed() > 500; }); // hit too hard
    for (Crate& crate : crates) {
        crate.body.place(crate.sprite); // the sprite goes where the physics put it
        crate.sprite.draw(g);
    }
}
```

There's also `addCircle`, `addPolygon`, `addPlatform` for a lift, and `addWalls(level)` for the solid tiles of a `TileMap`. A body can be pushed with `applyForce` and `applyImpulse`, and `body.draw(g)` draws its shape without a picture. Copies of a `Body2d` are the same body, and it leaves the world when the last copy is gone.

For a player, use a body that can't turn, and set its velocity:

```cpp
Body2d player = world.addBox(sprite);
player.setCanTurn(false);
player.setFriction(0); // doesn't stick to walls

// in the loop
player.setVelocity({250 * moveDirection(g).x, player.velocity().y});
if (player.blocked().bottom && g.onKeyPress(Key::Space)) {
    player.setVelocity({player.velocity().x, -600});
}
```

Box2D's own functions work too, for hinges, springs, motors and much more: `world.id()` and `body.id()` are what they need. They use meters, and `World2d::PixelsPerMeter` is 50. See `slingshot` in the examples repo.

## 3D games

Add `game3d` to `set(LIBRARIES ...)`, along with `mssm_graphics_webgpu` or `mssm_graphics_vulk`, because NanoVG can't draw in 3D. Then include `game3d.h` and `graphics3d.h`:

```cpp
Graphics3d g("My Game", 1024, 768);
g.setLightParams({50, 100, 50}, WHITE);

Object3d    earth(Model::sphere(g, 1, Image(g, "earth.png")), {0, 1, 0});
Object3d    floor(Model::floor(g, 20, 20, GREEN));
OrbitCamera camera({0, 1, 0}, 8); // drag to turn it, and use the wheel to zoom

while (g.draw()) {
    earth.turnLeft(0.5 * g.elapsedSeconds());

    camera.update(g);
    g.setCameraParams(camera); // before drawing
    floor.draw(g);
    earth.draw(g);
}
```

A `Model` is a `box`, `sphere`, `cylinder`, `cone`, `torus`, `floor` or `landscape`, or `fromTriangles` for a shape of your own. Each takes a color or an `Image`. Many objects can share one model, and each has its own `pos`, `velocity`, `rotation`, `scale` and `tint`. Set `glows` for something that shines by itself. A model with many triangles gets simpler versions of itself in the background, which are drawn wherever it's so small on the screen that they look the same.

`Land` is a landscape that never ends. It's made in tiles around the player, in other threads, and its `walls()` are the ground to walk on. `onNewTile` puts trees and other things on it. In a `World3d`, `addLand` makes it solid, so that things roll on it. See `endless_hills`, `forest` and `barrel_throw` in the examples repo.

`ModelCopies` draws thousands of copies of a model that don't move, such as a forest, much faster than an `Object3d` for each. See `forest` in the examples repo.

y points up, angles are in radians, and an object that hasn't been turned faces toward negative z. See `solar_system` in the examples repo.

### Model files, walls and a camera that follows

`Model::load` reads glTF (`.glb` or `.gltf`) and OBJ files. Put them in the app's `assets` folder, together with any `.mtl`, `.bin` and picture files that came with them. Characters can move with the animations that came in a glTF file.

```cpp
Object3d player(Model::load(g, "knight.glb", 2), {0, 1, 0}); // 2 units along its longest side
Object3d crate(Model::load(g, "crate.obj"), {3, 0.5, 0});

vector<Cuboid> walls{{{0, -1, 0}, {40, 2, 40}}, crate.box()}; // the first is the ground, 2 units thick
FollowCamera   camera;

while (g.draw()) {
    double seconds = g.elapsedSeconds();

    player.velocity.y -= 25 * seconds;                    // gravity
    bool standing = player.update(seconds, walls).bottom; // moves, but not into walls

    camera.follow(player, seconds);
    g.setCameraParams(camera);
    crate.draw(g);
    player.draw(g);
}
```

`player.touches(crate)` checks for a collision, and `pushOut(ball.sphere(), wall)` says how far to move something so that it no longer overlaps. Boxes don't turn with their objects. For a wall that goes the other way, use `wallModel.turned(numbers::pi / 2)`, which turns its size too. See `gem_hunt` in the examples repo.

### 3D physics

`physics3d` is like `physics2d`, for things that fall, roll, stack and tip over in 3D. Add it to `set(LIBRARIES ...)` in place of `game3d`, which it brings along, and include `physics3d.h`. The [Jolt](https://github.com/jrouwe/JoltPhysics) library does the work inside. It makes the first build of a project about a minute longer.

```cpp
struct Crate {
    Object3d object;
    Body3d   body;
};

World3d world;           // gravity pulls everything in it down
world.addGround(ground); // a Model::landscape, or another object to stand on
vector<Crate> crates;
for (int i = 0; i < 10; i++) {
    Object3d object(crateModel, {0, 10 + 1.5 * i, 0});
    crates.push_back({object, world.addBox(object, 20)}); // 20 kg
}

while (g.draw()) {
    world.update(g.elapsedSeconds());
    for (Crate& crate : crates) {
        crate.body.place(crate.object); // the object goes where the physics put it
        crate.object.draw(g);
    }
}
```

One unit is a meter here. There's also `addSphere`, `addCylinder`, `addPlatform` for a lift, `addWall` for a wall or a ramp, and `addWalls` for `ModelCopies`. `world.bodyAt(rayThrough(g, camera, g.mousePos()))` finds what the mouse points at. A `Body3d` works like a `Body2d`. See `barrel_hill` in the examples repo.

`addPlayer` adds someone who walks around there. A player stays upright, stands still on hills, climbs steps and slopes of up to 50 degrees, and pushes what isn't too heavy:

```cpp
Player3d player = world.addPlayer(hero); // as large as the object

// in the loop, before world.update
player.walk(5 * walkDirection(g, camera));
if (g.onKeyPress(Key::Space)) {
    player.jump(5); // only if it's standing on something
}

// and after it
player.place(hero);
```

`Walls` are simpler for a game where things only have to stop and don't push each other.

### Animated characters

A glTF file can have animations. `play` repeats one, and changes to it smoothly from what came before. Call it in every frame, because it goes on if it's already playing. `playOnce` is for something that happens once, such as a hit, and then the one from `play` goes on:

```cpp
player.update(seconds, walls); // moves the animation too
player.play(isWalking ? "Walking_A" : "Idle");
if (g.onKeyPress(Key::H)) {
    player.playOnce("Hit_A");
}
```

The names come from the file, and `model.animations()` lists them. Set `player.animationSpeed` so that the feet match the ground. A negative one plays it backward.

Many characters hold their arms straight out to the sides until something plays, which also makes `box()` too wide. `Model::load(g, "knight.glb", 2, "Idle")` uses the size and the pose at the start of an animation instead. See `gem_hunt` in the examples repo, and [KayKit](https://kaylousberg.itch.io) and [Quaternius](https://quaternius.com) for free characters.

### First person, and pointing at things

`FirstPersonCamera` looks through the player's eyes. `g.captureMouse(true)` hides the pointer, so that the mouse can turn the camera without stopping at the edge of the window. Give the player a key that ends this:

```cpp
FirstPersonCamera camera;
g.captureMouse(true);

while (g.draw()) {
    if (g.onKeyPress(Key::ESC)) {
        g.captureMouse(false);
    }

    camera.update(g); // the mouse or the right stick turns it
    player.velocity = 5 * walkDirection(g, camera);
    player.update(g.elapsedSeconds(), walls);
    camera.lookFrom(player.pos + Vec3d{0, 0.7, 0});
    g.setCameraParams(camera);

    Ray ray = rayThrough(g, camera, {g.width() / 2.0, g.height() / 2.0}); // the middle of the window
    crate.tint = hitDistance(ray, crate.box()) ? YELLOW : WHITE;
    crate.draw(g);
}
```

`rayThrough` and `hitDistance` work with every camera, so `rayThrough(g, camera, g.mousePos())` tells what the mouse points at. `hitDistance(ray, walls)` is the distance to the nearest wall, which shows whether one is in the way. `toScreen` goes in the other direction, to put a name above a player. See `maze` in the examples repo.

`g.mouseMovement()` tells how far the mouse moved in this frame, in 2D games too.

## New App Scaffolding

Use scaffold scripts to create a new app folder from a template without inheriting
the template's git history.

If you omit `Template`/`--template` and destination (`-Destination` / `--dest`),
the scripts prompt with numbered lists:
- template IDs from `templates/templates.csv`
- eligible top-level destination folders under `mssm_code` excluding:
  `assets`, `libraries`, `packaging`, `shared`, `templates`, `tools`

### Windows

```powershell
.\tools\new_app.ps1 -Template cmd_app -Name my_new_app
.\tools\new_app.ps1 -Template graphics_app -Name my_graphics_app
```

### macOS/Linux

```bash
bash tools/new_app.sh --template cmd_app --name my_new_app
bash tools/new_app.sh --template graphics_app --name my_graphics_app
```

Template can be:
- template id from `templates/templates.csv`
- local path
- git repo URL (optionally with `TemplateSubdir` / `--template-subdir`)

Optional library override while scaffolding:

- Windows: `-Libraries "mssm_graphics_nanovg"`
- macOS/Linux: `--libraries "mssm_graphics_nanovg"`
- Example with OpenCV: `-Libraries "mssm opencv"` / `--libraries "mssm opencv"`

Graphics backend options:

- `mssm_graphics_nanovg`: existing OpenGL/NanoVG path
- `mssm_graphics_vulk`: Vulkan path, on Windows and Linux
- `mssm_graphics_webgpu`: WebGPU path, still being built, via `libraries/mssm_webgpu` + `libraries/wgpu_native`

New back ends share their drawing code through `libraries/canvas_renderer`. It turns shapes, text, images and meshes into triangles, so a back end only implements the few methods in `canvasbackend.h`. Vulkan (`VulkCanvasBackend` in `libraries/vulk_canvas`) and WebGPU use it, so they draw the same. NanoVG doesn't.

Their shaders are the `.wgsl` files in `libraries/gpu_canvas/shaders`. The ones in its `scene` folder make one shader for 3D together. The build puts them into the program, so there are no files to ship.

Vulkan reads SPIR-V instead, so each shader is also there as a translated `.spv` file in `shaders/spirv`. After changing a `.wgsl` file, translate it again with `cmake -P libraries/gpu_canvas/TranslateShaders.cmake`. That needs [Rust](https://rustup.rs), which nobody else needs. WebGPU works without it, but the build warns that Vulkan still has the old shader, and a test fails.

`gpu_canvas` also has the drawing code, so that other back ends can share it. It uses a graphics card through `GpuDevice` in `gpudevice.h`, which `WebGpuLayer` in `libraries/mssm_webgpu` and `VulkLayer` in `libraries/vulk_canvas` implement. Everything else in those two is about connecting to the graphics card and the window.

Vulkan and WebGPU use a separate graphics card if the computer has one, instead of the one built into the processor. The console says which. To choose another one, set `MSSM_GPU` to a part of its name before you run the app from the same command prompt, such as `set MSSM_GPU=AMD`.

A Vulkan or WebGPU program goes on after the computer slept, or after the graphics driver restarted. It connects to the graphics card again and gives it all images, meshes and effects a second time, so the program also keeps a copy of them in normal memory.

With `mssm_graphics_vulk` and `mssm_graphics_webgpu`, `g.drawTimeStats()` at the end of every frame draws a bar that shows where the last frame's time went. 20 pixels are a millisecond, and the yellow box is as wide as a frame at 60 frames per second:

- Red: waiting until the graphics card is done with an earlier frame. WebGPU can't measure this separately, so there it's a part of green.
- Green: waiting for the screen. A long green part is normal in a fast program.
- Blue: your program's own code
- Yellow: the engine, which sends the frame to the graphics card
- Cyan: showing the frame. Some drivers wait for the screen here.
- Orange: everything until the next frame, such as mouse and keyboard events

Frames are shown in step with the screen, so on a 60 Hz screen the bar normally fills most of the box, however fast the program is. What your program costs is blue and yellow. If the bar stays longer than the box, the screen shows fewer than 60 frames per second.

Notes for `mssm_graphics_webgpu`:

- `Graphics` draws shapes, text and images on Windows, Linux and Mac. `Graphics3d` can also draw 3D meshes.
- To switch a 2D app from NanoVG, replace `mssm_graphics_nanovg` with `mssm_graphics_webgpu` in its `set(LIBRARIES ...)`.
- To switch a 3D app from Vulkan, replace `mssm_graphics_vulk` with `mssm_graphics_webgpu` and remove `vulk_canvas`. It looks the same.
- It downloads a ready-built [wgpu-native](https://github.com/gfx-rs/wgpu-native) for the system being built, and checks its SHA256. The version is pinned in `libraries/wgpu_native/CMakeLists.txt`.
- On Windows, the build copies `wgpu_native.dll` next to the app's executable.

OpenCV library behavior:

- add `opencv` to your app `set(LIBRARIES ...)`
- CMake first tries `find_package(OpenCV ...)` (system/vcpkg install)
- if not found, it falls back to CPM and builds a minimal OpenCV module set
- CPM fallback builds OpenCV as static libraries (`BUILD_SHARED_LIBS=OFF`) so
  Qt Creator/CLI runs do not depend on OpenCV DLL path setup
- optional strict Windows behavior (disable source-build fallback):
  - `-DMSSM_OPENCV_ALLOW_CPM_ON_WINDOWS=OFF`

OpenCV bridge library:

- add `opencv_bridge` to your app `set(LIBRARIES ...)` for conversion helpers
- key APIs in `libraries/opencv_bridge/opencv_bridge.h`:
  - `toMatBGR(mssm::Image&)`
  - `toMatRGBA(mssm::Image&)`
  - `fromMat(const cv::Mat&, mssm::Image&)`
  - `applyMatToImage(const cv::Mat&, mssm::Image&)`
  - `rgbBufferToMat(const uint8_t* rgb, int width, int height)` (OpenPnP-style RGB buffer)

Library discovery is automatic from `libraries/*/CMakeLists.txt` (no library CSV).
You can list discovered libraries with:

- Windows: `.\tools\new_app.ps1 -ListLibraries`
- macOS/Linux: `bash tools/new_app.sh --list-libraries`

Optional per-library metadata:
- add a comment line near the top of a library `CMakeLists.txt`:
  - `# MSSM_LIB_DESC: Short description shown in library listings`

Template catalog helpers:

- Windows: `.\tools\new_app.ps1 -ListTemplates`
- macOS/Linux: `bash tools/new_app.sh --list-templates`
