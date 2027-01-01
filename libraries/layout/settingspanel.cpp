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

template <typename T>
LayoutHelper::Wrapper SettingsPanel::makeChoice(const std::string& label, T GraphicsSettings::* setting, T value)
{
    LayoutHelper::Builder button = Button{label, [this, setting, value] { window.settings().*setting = value; }};
    return LayoutHelper::Builder{[this, setting, value, button](LayoutContext* context) {
        LayoutPtr widget = button(context);
        choiceButtons.push_back({static_cast<LayoutButton*>(widget.get()),
                                 [this, setting, value] { return window.settings().*setting == value; }});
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
    // This is near the top, so it can always be made smaller again
    rows.push_back(HStack{
        Label{"UI size"},
        makeChoice("75%", &GraphicsSettings::uiSize, 0.75),
        makeChoice("100%", &GraphicsSettings::uiSize, 1.0),
        makeChoice("125%", &GraphicsSettings::uiSize, 1.25),
        makeChoice("150%", &GraphicsSettings::uiSize, 1.5),
        makeChoice("200%", &GraphicsSettings::uiSize, 2.0),
    });
    if (window.hasQualitySettings()) {
        rows.push_back(CheckBox{"Smooth edges", &settings.smoothEdges});
        if (is3d) {
            rows.push_back(HStack{
                Label{"Shadows"},
                makeChoice("Off", &GraphicsSettings::shadows, ShadowQuality::Off),
                makeChoice("Low", &GraphicsSettings::shadows, ShadowQuality::Low),
                makeChoice("High", &GraphicsSettings::shadows, ShadowQuality::High),
            });
            rows.push_back(HStack{
                Label{"Far detail"},
                makeChoice("Low", &GraphicsSettings::farDetail, FarDetail::Low),
                makeChoice("Normal", &GraphicsSettings::farDetail, FarDetail::Normal),
                makeChoice("High", &GraphicsSettings::farDetail, FarDetail::High),
            });
            rows.push_back(CheckBox{"Glow", &settings.glow});
            rows.push_back(CheckBox{"Dark corners (ambient occlusion)", &settings.ambientOcclusion});
        }
        rows.push_back(CheckBox{"Show frame times", &settings.showFrameTimes});
        if (is3d) {
            rows.push_back(CheckBox{"Show detail levels", &settings.showDetail});
        }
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
    for (auto& [button, isChosen] : choiceButtons) {
        button->standsOut = isChosen();
    }
    ui.draw();

    // If the file can't be written, the settings still last until the program ends
    if (window.settings() != saved) {
        saved = window.settings();
        saved.save(filename);
    }
}
