#ifndef SETTINGSPANEL_H
#define SETTINGSPANEL_H

// Lets the player change the graphics settings while the program runs. F10 opens and closes it:
//
//     SettingsPanel settings(g);
//
//     while (g.draw()) {
//         ... draw the game ...
//         settings.draw();
//     }
//
// To use this, add layout to the LIBRARIES in the app's CMakeLists.txt.

#include "graphicssettings.h"
#include "widgets.h"

#include <functional>
#include <string>
#include <vector>

namespace mssm {

class SettingsPanel
{
    CoreWindow&      window;
    std::string      filename;
    GraphicsSettings defaults;
    GraphicsSettings saved;
    Key              key{Key::F10};
    bool             open{false};
    struct ChoiceButton {
        LayoutButton*         button; // belongs to ui
        std::function<bool()> isChosen;
    };
    std::vector<ChoiceButton> choiceButtons;
    Widgets          ui;
public:
    // g is the program's Graphics or Graphics3d, and has to outlive this. The settings that it has
    // now are the defaults. This loads what the player chose the last time.
    template <typename GRAPHICS>
    explicit SettingsPanel(GRAPHICS& g, const Theme& theme = {}) : SettingsPanel(g, theme, defaultFile())
    {
    }
    template <typename GRAPHICS>
    SettingsPanel(GRAPHICS& g, const Theme& theme, const std::string& filename)
        : window{*g.getWindow()}
        , filename{filename}
        , defaults{window.settings()}
        , ui{g, Corner::topRight, theme, makeWidgets(requires { g.setShadowDistance(0.0); })}
    {
        load();
    }
    ~SettingsPanel();
    SettingsPanel(const SettingsPanel&) = delete;
    SettingsPanel& operator=(const SettingsPanel&) = delete;

    // Also handles the mouse and keyboard, so call this once in every frame, after everything
    // else, even while the panel is closed
    void draw();

    // While it's open, g has no key presses, clicks or controllers for the game, and the mouse
    // isn't captured. This starts and ends at the next g.draw(). The game keeps running, unless
    // the program checks this and pauses it.
    bool isOpen() const { return open; }
    void setOpen(bool shouldBeOpen);

    void setKey(Key newKey) { key = newKey; } // opens and closes it
    void setTheme(const Theme& theme) { ui.setTheme(theme); }
    void setScale(double scale) { ui.setScale(scale); } // 1.5 is one and a half times as large

    // graphics_settings.txt, next to the program
    static std::string defaultFile();

private:
    LayoutHelper::Wrapper makeWidgets(bool is3d);

    // Sets one of the window's settings to this value, and stands out while it has it
    template <typename T>
    LayoutHelper::Wrapper makeChoice(const std::string& label, T GraphicsSettings::* setting, T value);
    void load();
};

} // namespace mssm

#endif // SETTINGSPANEL_H
