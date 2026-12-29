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

LayoutHelper::Wrapper SettingsPanel::makeWidgets()
{
    GraphicsSettings& settings = window.settings();
    LayoutHelper::Wrapper vsync = CheckBox{"Wait for the monitor (vsync)", &settings.vsync};
    if (window.isVsyncForced()) {
        vsync = Label{"MSSM_VSYNC sets vsync"};
    }
    return VStack{
        Heading{"Graphics settings"},
        vsync,
        CheckBox{"Full screen", &settings.fullScreen},
        Separator{},
        HStack{
            Button{"Defaults", [this] { window.settings() = defaults; }},
            MainButton{"Close", [this] { setOpen(false); }},
        },
    };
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
    ui.draw();

    // If the file can't be written, the settings still last until the program ends
    if (window.settings() != saved) {
        saved = window.settings();
        saved.save(filename);
    }
}
