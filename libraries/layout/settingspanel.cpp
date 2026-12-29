#include "settingspanel.h"

#include "paths.h"

#include <filesystem>

using namespace mssm;

SettingsPanel::~SettingsPanel()
{
    setOpen(false);
}

std::string SettingsPanel::defaultFile()
{
    return (std::filesystem::path(Paths::executablePath()).parent_path() / "graphics_settings.txt").string();
}

LayoutHelper::Wrapper SettingsPanel::makeShadowButton(const std::string& label, ShadowQuality quality)
{
    LayoutHelper::Builder button = Button{label, [this, quality] { window.settings().shadows = quality; }};
    return LayoutHelper::Builder{[this, button](LayoutContext* context) {
        LayoutPtr widget = button(context);
        shadowButtons.push_back(static_cast<LayoutButton*>(widget.get()));
        return widget;
    }};
}

// Only shows what works in this program
LayoutHelper::Wrapper SettingsPanel::makeWidgets(bool is3d)
{
    GraphicsSettings& settings = window.settings();
    std::vector<LayoutHelper::Wrapper> rows{Heading{"Graphics settings"}};
    if (window.isVsyncForced()) {
        rows.push_back(Label{"MSSM_VSYNC sets vsync"});
    }
    else {
        rows.push_back(CheckBox{"Wait for the monitor (vsync)", &settings.vsync});
    }
    rows.push_back(CheckBox{"Full screen", &settings.fullScreen});
    if (window.hasQualitySettings()) {
        rows.push_back(CheckBox{"Smooth edges", &settings.smoothEdges});
        if (is3d) {
            rows.push_back(HStack{
                Label{"Shadows"},
                makeShadowButton("Off", ShadowQuality::Off),
                makeShadowButton("Low", ShadowQuality::Low),
                makeShadowButton("High", ShadowQuality::High),
            });
        }
        rows.push_back(CheckBox{"Show frame times", &settings.showFrameTimes});
    }
    rows.push_back(Separator{});
    rows.push_back(HStack{
        Button{"Defaults", [this] { window.settings() = defaults; }},
        MainButton{"Close", [this] { setOpen(false); }},
    });
    return VStack{rows};
}

void SettingsPanel::load()
{
    window.settings().load(filename);
    saved = window.settings();
}

void SettingsPanel::setOpen(bool shouldBeOpen)
{
    if (open == shouldBeOpen) {
        return;
    }
    open = shouldBeOpen;
    window.muteInput(open);
    if (!open) {
        window.setCursor(CoreWindowCursor::arrow); // it could be a hand from a button
    }
}

void SettingsPanel::draw()
{
    if (window.onKeyPress(key)) {
        setOpen(!open);
    }
    else if (open && window.onKeyPress(Key::ESC)) {
        setOpen(false);
    }
    if (!open) {
        return;
    }
    for (size_t i = 0; i < shadowButtons.size(); i++) {
        shadowButtons[i]->standsOut = static_cast<ShadowQuality>(i) == window.settings().shadows;
    }
    ui.draw();

    // If the file can't be written, the settings still last until the program ends
    if (window.settings() != saved) {
        saved = window.settings();
        saved.save(filename);
    }
}
