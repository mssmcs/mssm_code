# Start a project

You need [Git](https://git-scm.com), and [Qt](https://www.qt.io/download-qt-installer-oss) with Qt Creator and the 64-bit MinGW kit.

## Get the code

If you don't have an `mssm_code` folder yet, open a command prompt in the folder where you keep your work. Then type:

```bat
git clone https://github.com/mssmcs/mssm_code
cd mssm_code
git clone https://github.com/mssmcs/mssm_examples examples
```

The last line gets the examples. Some of the pages here use pictures and models from them.

## Make a project

In the `mssm_code` folder, type:

```bat
apps\new_app.bat
```

It asks some questions:

- **Template:** type the number of `graphics_app`.
- **Project folder name:** use letters, digits and underscores, such as `my_game`.
- **Destination:** type the number of `apps`.
- **Git repository:** press Enter for yes. Git can then keep track of your changes.

Your project is now in `apps\my_game`. Your code goes in `main.cpp`, and pictures and sounds go in the `assets` folder.

## Run it

1. In Qt Creator, choose **File > Open File or Project**, and open `apps\CMakeLists.txt`. All of your projects are in there together. The first time, choose the MinGW kit.
2. If `apps` was open already, choose **Build > Run CMake** so that it finds the new project.
3. Click on the kit selector (the monitor at the bottom left), and choose `my_game` under **Run**.
4. Click on the green arrow, or press Ctrl+R.

The first build takes a few minutes and needs the internet, because it downloads the libraries. After that it's much faster.

## Your first program

Replace everything in `main.cpp` with this:

```cpp
#include "graphics.h"

#include <format>

using namespace std;
using namespace mssm;

int main()
{
    Graphics g("My Game", 800, 600);

    Vec2d pos{400, 300};
    int   score = 0;

    while (g.draw()) {
        // Move with the arrow keys, WASD or a game controller
        pos = pos + 300 * g.elapsedSeconds() * moveDirection(g);

        if (g.onKeyPress(Key::Space)) {
            score++;
        }
        if (g.onMousePress(MouseButton::Left)) {
            pos = g.mousePos();
        }

        g.rect({0, 500}, 800, 100, TRANSPARENT, Color{70, 130, 60});
        g.ellipse(pos, 60, 60, WHITE, ORANGE);
        g.line({400, 0}, pos, GREY);
        g.text({20, 40}, 30, format("Score: {}", score));
    }

    return 0;
}
```

![An orange ball that hangs from a line above green ground](images/first-program.png)

What to know about it:

- **The loop runs once for each picture on the screen,** often 60 times a second. Each time starts with an empty window, so draw everything again. `g.draw()` is false once the window is closed.
- **Positions are in pixels.** `{0, 0}` is the top left corner, and y gets larger as you go down.
- **Shapes have two colors,** first the border and then the inside. `TRANSPARENT` leaves one out. Make your own color with `Color{red, green, blue}`, each from 0 to 255.
- **Multiply speeds by `g.elapsedSeconds()`,** the time since the last picture. 300 is then 300 pixels per second on every computer.

## Keys and the mouse

| Code | When it's true |
|------|----------------|
| `g.onKeyPress(Key::Space)` | Once, when the key goes down. For a jump or a shot. |
| `g.isKeyPressed('E')` | All the time while the key is down. For moving. |
| `g.onKeyRelease(Key::Space)` | Once, when the key comes up |
| `g.onMousePress(MouseButton::Left)` | Once, when the button goes down |
| `g.isMousePressed(MouseButton::Left)` | All the time while the button is down |
| `g.gamepad().onPress(PadButton::A)` | Once, for a button on a game controller |

`g.mousePos()` is where the mouse is. `moveDirection(g)` is where the player wants to go. It's `{0, 0}` when no key is pressed.

## Pictures and sounds

Put the files in your project's `assets` folder, and build again. Load them once, before the loop:

```cpp
Image smiley(g, "Smiley2.png");
Sound laser(g, "sounds/ShortLaser.wav");

while (g.draw()) {
    g.image({100, 100}, 80, 80, smiley); // its top left corner, width and height

    if (g.onKeyPress(Key::Space)) {
        g.play(laser);
    }
}
```

Both files came with your project. Leave out the width and height to draw a picture in its own size.

`g.music("song.mp3")` plays music that repeats, and `g.stopMusic()` stops it. `g.music("song.mp3", 0.5, false)` plays it once, at half the volume. To start the next song then, check `g.isMusicPlaying()` in the loop.

## Random numbers

`g.randomInt(1, 6)` is a whole number from 1 to 6, and `g.randomDouble(0, 1)` can be anything from 0 to 1.

## If something goes wrong

| What you see | What to do |
|--------------|------------|
| Your project isn't in Qt Creator | Choose **Build > Run CMake**. |
| Another project starts instead of yours | Choose yours under **Run** in the kit selector. |
| `game2d.h: No such file or directory` | Add the library to `set(LIBRARIES ...)` in `CMakeLists.txt`, and build again. The [list of libraries](README.md#what-goes-in-libraries) says which one. |
| The program stops right away | Read the **Application Output** at the bottom of Qt Creator. `failed to load texture image!` means that a picture isn't in `assets`, or that its name is spelled differently. |
| `apps` builds, but `examples` says that `glslangValidator` was not found | Two of the examples need the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home). Install it, or delete `mesh_example` and `textured_mesh_example` from your `examples` folder. |

Next: [2D games](2d-games.md)
