#include "graphicssettings.h"

#include <fstream>
#include <sstream>

namespace mssm {

namespace {

// Calls use(name, value) for each setting, for both loading and saving
template <typename SETTINGS, typename USE>
void forEachSetting(SETTINGS& settings, USE use)
{
    use("vsync", settings.vsync);
    use("fullScreen", settings.fullScreen);
}

} // namespace

void GraphicsSettings::load(const std::string& filename)
{
    std::ifstream file(filename);
    std::string   line;
    while (std::getline(file, line)) {
        std::istringstream words(line);
        std::string        name;
        std::string        equals;
        std::string        value;
        words >> name >> equals >> value;
        if (equals != "=" || (value != "on" && value != "off")) {
            continue;
        }
        forEachSetting(*this, [&](const char* settingName, bool& setting) {
            if (name == settingName) {
                setting = value == "on";
            }
        });
    }
}

bool GraphicsSettings::save(const std::string& filename) const
{
    std::ofstream file(filename);
    forEachSetting(*this, [&](const char* name, bool setting) {
        file << name << " = " << (setting ? "on" : "off") << '\n';
    });
    file.close();
    return !file.fail();
}

} // namespace mssm
