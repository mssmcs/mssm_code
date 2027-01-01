# Graphics settings

Your game may run on a slower computer than yours, or on a much larger screen. With a `SettingsPanel`, the player can press F10 and change how it's drawn.

![A 3D game with the settings panel open in the top right corner](images/settings-panel.png)

## Add the panel

In your project's `CMakeLists.txt`, add `layout` to the `set(LIBRARIES ...)` line:

```cmake
set(LIBRARIES mssm_graphics_nanovg layout)
```

Then your program needs an `#include` and two lines:

```cpp
#include "graphics.h"
#include "settingspanel.h"

using namespace mssm;

int main()
{
    Graphics g("Settings", 800, 600);

    SettingsPanel settings(g); // F10 opens it

    double x = 0;

    while (g.draw()) {
        x += 200 * g.elapsedSeconds();
        if (x > g.width()) {
            x = 0;
        }
        g.ellipse({x, 300}, 60, 60, WHITE, YELLOW);

        settings.draw(); // last, so it's on top of everything
    }

    return 0;
}
```

It works the same with `Graphics3d`.

## What the player can change

| Setting | What it does |
|---------|--------------|
| Wait for the monitor (vsync) | Shows each picture when the monitor is ready for it, usually 60 times per second. Without it, the game draws as many as it can, and the picture can look torn. |
| Full screen | Alt+Enter does this too. |
| UI size | Makes the panel and all of your [widgets](widgets.md) larger or smaller. What you draw with `g.text` stays the same. |
| Smooth edges | Without it, slanted edges look like stairs, but a slow graphics card has less to do. |
| Shadows | Low has rougher edges and is faster. Off is the fastest. |
| Glow | Draws a soft light around things that glow. A slow graphics card has less to do without it. |
| Far detail | How much detail models keep far away. Low is faster, but some shapes visibly change when you come closer. |
| Dark corners (ambient occlusion) | Makes corners and the places where things touch a little darker. This is a lot of work for a slow graphics card. |
| Show frame times | Draws a bar that shows what takes how long, and how many milliseconds a frame takes. |
| Show detail levels | Puts small squares above 3D models that say how much detail they have now, and shows what the colors mean. Each part of a model has its own square. |

The panel leaves out what your program can't use. Smooth edges and frame times are there with `mssm_graphics_webgpu` and `mssm_graphics_vulk`, but not with `mssm_graphics_nanovg`. Shadows are only there in 3D programs, and only do something if your program [turns them on](3d-games.md#shadows). Far detail, detail levels, glow and dark corners are also only there in 3D programs, and dark corners only do something if your program [turns them on](3d-games.md#darker-corners).

The choices are saved in `graphics_settings.txt`, next to your program, and used again the next time. To start over, press the Defaults button or delete that file.

## Move by time, not by frame

Without vsync, a game can draw hundreds of frames per second. If something moves 3 pixels in every frame, it gets much too fast. The program above uses `g.elapsedSeconds()`, which is how long the last frame took, so the ball has the same speed on every computer. To check your own game, turn off vsync in the panel and see if anything speeds up.

## Pause the game

While the panel is open, your game doesn't get any key presses or clicks, but it keeps running. To pause it, only move things while the panel is closed:

```cpp
if (!settings.isOpen()) {
    x += 200 * g.elapsedSeconds();
}
```

## Choose what your game starts with

Set these before you make the panel. They are also what the Defaults button goes back to.

```cpp
g.settings().fullScreen = true;
g.settings().shadows = ShadowQuality::Low;

SettingsPanel settings(g);
```

## Change the look or the key

The panel can have the same [theme](widgets.md) as your widgets, and open with another key:

```cpp
SettingsPanel settings(g, Theme::parchment());
settings.setKey(Key::F1);
```

See `widgets_example`, `gem_hunt` and `night_street` in the examples for complete programs.

Back to the [student guide](README.md)
