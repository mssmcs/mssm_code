#ifndef WIDGETS_H
#define WIDGETS_H

// Buttons, sliders and other widgets in a corner of the window, on top of a game:
//
//     double speed = 5;
//     int    score = 0;
//
//     Widgets ui(g, Corner::topLeft, VStack{
//         Label{"Score", &score},
//         Slider{"Speed", &speed, 0, 10},
//         Button{"Restart", [&] { score = 0; }},
//     });
//
//     while (g.draw()) {
//         ... draw the game ...
//         ui.draw();
//     }
//
// To use this, add layout to the LIBRARIES in the app's CMakeLists.txt.

#include "layouthelper.h"
#include "layoutmanager.h"
#include "theme.h"
#include "windowlayoutcontext.h"

#include <functional>
#include <memory>

namespace mssm {

using LayoutHelper::Button;
using LayoutHelper::CheckBox;
using LayoutHelper::Heading;
using LayoutHelper::HStack;
using LayoutHelper::Label;
using LayoutHelper::MainButton;
using LayoutHelper::Separator;
using LayoutHelper::Slider;
using LayoutHelper::TextBox;
using LayoutHelper::VStack;

enum class Corner {
    topLeft,
    topRight,
    bottomLeft,
    bottomRight
};

class Widgets
{
    class Panel;

    CoreWindow& window;
    Canvas2d& canvas;
    std::function<void()> prepareCanvas;
    WindowLayoutContext context;
    std::shared_ptr<Panel> panel;
    LayoutManager manager;
    double scale{1}; // what the program chose
public:
    // g is the program's Graphics or Graphics3d. It has to outlive this, and so do the
    // variables that the widgets use.
    template <typename GRAPHICS>
    Widgets(GRAPHICS& g, Corner corner, LayoutHelper::Wrapper widgets)
        : Widgets(g, corner, Theme{}, widgets)
    {
    }
    template <typename GRAPHICS>
    Widgets(GRAPHICS& g, Corner corner, const Theme& theme, LayoutHelper::Wrapper widgets)
        : Widgets(*g.getWindow(), g, corner, theme, widgets)
    {
        if constexpr (requires { g.resetModelMatrix(); }) {
            // Some back ends still use the last mesh's matrix, which would move the widgets
            prepareCanvas = [&g] { g.resetModelMatrix(); };
        }
    }
    Widgets(CoreWindow& window, Canvas2d& canvas, Corner corner, const Theme& theme, LayoutHelper::Builder widgets);
    ~Widgets();
    Widgets(const Widgets&) = delete;
    Widgets& operator=(const Widgets&) = delete;

    // Also handles the mouse and keyboard, so call this once in every frame, after drawing the game
    void draw();

    // Changes how the widgets look. This can also be done while the program runs.
    void setTheme(const Theme& theme);
    const Theme& getTheme() const { return context.getUnscaledTheme(); }

    // Makes everything larger or smaller: 1.5 is one and a half times as large. This can also be
    // done while the program runs. To follow the size that the player chose for the whole computer:
    //     ui.setScale(g.displayScale());
    // The player can also choose a size in the SettingsPanel. That goes on top of this one.
    void setScale(double scale);
    double getScale() const { return scale; }

    // Is the mouse on a widget? While a button is held down, this is about where it was pressed.
    bool usesMouse() const;

    // Is the user typing in a text box?
    bool usesKeyboard() const { return context.isAnyKeyboardFocus(); }

private:
    void applyScale(double newScale);
};

} // namespace mssm

#endif // WIDGETS_H
