# Student guide

Short pages for making games and other programs with a window. Each one has complete programs to copy into your `main.cpp`.

1. [Start a project](starting.md): make one, run it, and draw, move, click and play sounds
2. [2D games](2d-games.md): sprites, animations, collisions, levels, a camera, and effects with your own shader
3. [Physics](physics.md): things that fall, bounce, stack and tip over
4. [Widgets](widgets.md): buttons, sliders and text boxes on top of a game
5. [3D games](3d-games.md): shapes, models, walls and cameras
6. [Graphics settings](settings.md): let the player choose full screen, shadows and more

Start with the first one. After that, go to the one that you need.

## What goes in `LIBRARIES`

Each project's `CMakeLists.txt` has a line that starts with `set(LIBRARIES`. It says what the project uses:

| To make | Use this line | And include |
|---------|---------------|-------------|
| Drawings and simple games | `set(LIBRARIES mssm_graphics_nanovg)` | `graphics.h` |
| 2D games | `set(LIBRARIES mssm_graphics_nanovg game2d)` | `graphics.h`, `game2d.h` |
| 2D games with physics | `set(LIBRARIES mssm_graphics_nanovg physics2d)` | `graphics.h`, `physics2d.h` |
| 3D games | `set(LIBRARIES mssm_graphics_webgpu game3d)` | `graphics3d.h`, `game3d.h` |
| 3D games with physics | `set(LIBRARIES mssm_graphics_webgpu physics3d)` | `graphics3d.h`, `physics3d.h` |

For widgets, add `layout` to any of these, and include `widgets.h`. The [settings panel](settings.md) needs `layout` too, and `settingspanel.h`.

## Finished games to learn from

These are in the [examples](https://github.com/mssmcs/mssm_examples). [Start a project](starting.md#get-the-code) says how to get them.

| Example | What it shows |
|---------|---------------|
| `catch_the_fruit` | Sprites, animations and collisions |
| `coin_run` | A level, a camera that scrolls, and a timer |
| `slingshot` | Physics |
| `spreading_ink` | Effects with your own shader: ink and paint that spread, and night |
| `widgets_example` | Every kind of widget, all of the themes, and the settings panel |
| `solar_system` | 3D shapes, and a camera to look around with |
| `gem_hunt` | 3D models from files, an animated character, walls and jumping |
| `maze` | A first-person camera, and clicking on things in 3D |
| `planet_tour` | A loading screen for large files |
| `night_street` | Several lights at night, a wet road and a polished car |
| `metal_balls` | A sky that metal and polished things reflect |
| `forest` | A lifelike forest: trees with leaves, grass, haze, and paths over the hills |
| `barrel_hill` | 3D physics: barrels that roll down a hill and knock over a wall, and a player who walks there |

## Finding out more

Each library explains itself at the top of its header files, such as `libraries/game2d/sprite.h`. In Qt Creator, put the cursor on a name such as `Sprite` and press F2 to go there. The [main README](../../README.md) has more about each kit.
