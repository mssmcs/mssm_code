# Widgets

Widgets are buttons, sliders, check boxes and text boxes. They're handy for trying out numbers while your game runs, such as how fast something should be.

In your project's `CMakeLists.txt`, add `layout` to the `set(LIBRARIES ...)` line:

```cmake
set(LIBRARIES mssm_graphics_nanovg layout)
```

## A ball that you can change

```cpp
#include "graphics.h"
#include "widgets.h"

#include <string>

using namespace std;
using namespace mssm;

int main()
{
    Graphics g("Widgets", 800, 600);

    double speed = 200;
    int    size = 60;
    bool   filled = true;
    string name = "Bouncy";
    int    bounces = 0;

    Widgets ui(g, Corner::topLeft, VStack{
        Label{"Bounces", &bounces},
        Slider{"Speed", &speed, 0, 1000},
        Slider{"Size", &size, 10, 200},
        CheckBox{"Filled", &filled},
        TextBox{"Name", &name},
        Button{"Start over", [&] { bounces = 0; }},
    });

    double x = 500;
    double direction = 1; // 1 is right, and -1 is left

    while (g.draw()) {
        x += direction * speed * g.elapsedSeconds();
        if (x > g.width() - size / 2.0 && direction > 0) {
            direction = -1;
            bounces++;
        }
        if (x < 250 + size / 2.0 && direction < 0) {
            direction = 1;
            bounces++;
        }

        g.line({250, 0}, {250, g.height()}, GREY);
        g.ellipse({x, 300}, size, size, YELLOW, filled ? ORANGE : TRANSPARENT);
        g.text({x, 290.0 - size / 2.0}, 24, name, WHITE, HAlign::center);

        ui.draw(); // last, so that it's on top
    }

    return 0;
}
```

![Widgets on the left, and a ball that bounces on the right](images/widgets.png)

What to know about it:

- **Each widget is tied to a variable.** The `&` gives it the variable itself instead of a copy. When you move the slider, `speed` changes. When your program changes `speed`, the slider moves.
- **Make the variables before `ui`,** in the same function, so that they last as long as it does.
- **Make `ui` once, before the loop.** Call `ui.draw()` once in every frame, after you draw the game.

## The widgets

| Widget | Variable | What it does |
|--------|----------|--------------|
| `Label{"Score", &score}` | A number, `bool` or `string` | Shows it |
| `Label{"Press space to jump"}` | None | Shows the text |
| `Slider{"Speed", &speed, 0, 10}` | `int` or `double` | Changes it, here from 0 to 10 |
| `CheckBox{"Sound", &sound}` | `bool` | Turns it on or off |
| `TextBox{"Name", &name}` | `string` | The player can type in it |
| `Button{"Restart", [&] { score = 0; }}` | None | Runs the code between the `{ }` when it's clicked |
| `MainButton{"Start", [&] { ... }}` | None | A button that stands out, for what the player most likely wants |
| `Heading{"Settings"}` | None | Shows a title for the widgets below it |
| `Separator{}` | None | Draws a line between widgets |

`VStack` puts them above each other, and `HStack` puts them side by side. One can go inside the other:

```cpp
Widgets ui(g, Corner::bottomRight, VStack{
    Label{"Lives", &lives},
    HStack{
        Button{"Fewer", [&] { lives--; }},
        Button{"More", [&] { lives++; }},
    },
});
```

The corners are `topLeft`, `topRight`, `bottomLeft` and `bottomRight`.

## Themes

A theme changes how all the widgets look. Put it after the corner:

```cpp
Widgets ui(g, Corner::topLeft, Theme::parchment(), VStack{
    Label{"Bounces", &bounces},
});
```

The themes are `dark`, which you get when you don't choose one, `light`, `parchment` and `arcade`.

![The same widgets with the dark, light, parchment and arcade themes](images/widget-themes.png)

You can also start with one of them and change what you like:

```cpp
Theme theme = Theme::dark();
theme.accent = ORANGE;
theme.corners = 0;
theme.textSize = 26;

Widgets ui(g, Corner::topLeft, theme, VStack{
    Label{"Bounces", &bounces},
});
```

| Setting | What it is |
|---------|------------|
| `accent` | The color of the filled part of a slider, of a check box that is on, and of a `MainButton` |
| `background`, `border` | The colors of the panel, and of a `Separator` |
| `text`, `mutedText` | The colors of the text, and of the names of values |
| `control`, `controlBorder` | The colors of buttons, text boxes and empty check boxes |
| `corners` | How round the corners are, in pixels. 0 makes them square. |
| `spacing`, `padding` | The space between the widgets, and around them |
| `textSize`, `font` | The size and font of the text. A `Heading` is a bit larger. |

To change it while the game runs, use `ui.setTheme(Theme::light());`.

## Picture skins

These themes draw their frames with pictures. They need `g`, because it loads the pictures:

```cpp
Widgets ui(g, Corner::topLeft, Theme::wood(g), VStack{
    Label{"Bounces", &bounces},
});
```

![The same widgets with the wood, stone and pixel themes](images/widget-skins.png)

You can also use your own picture. Put `frame.png` in your project's `assets` folder:

```cpp
Theme theme = Theme::dark();
theme.panelSkin = Skin{g, "frame.png", 8, 2};
```

- The 8 is the size of the picture's corners, in its own pixels. The corners keep their shape. The edges and the middle are repeated to fill the rest.
- The 2 is how large each of its pixels is drawn. Leave it out to draw the picture at its own size.

| Skin | What it is for |
|------|----------------|
| `panelSkin` | The panel |
| `buttonSkin` | A `Button` |
| `mainButtonSkin` | A `MainButton`, the handle of a slider, and a check box that is on |
| `textBoxSkin` | A text box, the line of a slider, and an empty check box |

What has no skin keeps the plain colors of the theme. You only need one picture for each skin, because the engine makes it lighter while the mouse is on it, and darker while it's pressed.

[Kenney](https://kenney.nl/assets/ui-pack-adventure) has frames that everyone may use for free. For letters that look like pixel art, use `theme.font = FontFace::Pixel;`.

## Larger or smaller

`setScale` changes the size of everything in the panel: the text, the widgets, the space around them and the skins. 1.5 is one and a half times as large.

```cpp
ui.setScale(1.5);
```

![The same widgets at scale 1 and at scale 1.5](images/widget-scale.png)

Many laptops have small pixels, so Windows makes everything larger there, such as 150%. To do the same, call this once in every frame, because the window can move to another monitor:

```cpp
ui.setScale(g.displayScale());
```

You can also let the player choose:

```cpp
double uiSize = 1;

Widgets ui(g, Corner::topLeft, VStack{
    Slider{"UI size", &uiSize, 0.75, 2},
});

while (g.draw()) {
    ui.setScale(uiSize);
    ui.draw();
}
```

A [`SettingsPanel`](settings.md) already has a "UI size" choice, which it saves for the next time. That changes every `Widgets` in the program, on top of its own `setScale`.

The pixels of a skin stay square, so its frame grows in steps. Whatever doesn't fit in the window is cut off, so try the largest size that you allow.

## Clicks that aren't for the game

A click on a button is still a click in your game, and typing a name still presses keys. Ask `ui` first:

```cpp
if (g.onMousePress(MouseButton::Left) && !ui.usesMouse()) {
    // the click is for the game
}
if (g.onKeyPress(Key::Space) && !ui.usesKeyboard()) {
    // the player isn't typing in a text box
}
```

See `widgets_example` in the examples for a small game with widgets.

Next: [3D games](3d-games.md)
