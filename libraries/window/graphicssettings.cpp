#include "graphicssettings.h"

#include <fstream>
#include <span>
#include <sstream>
#include <type_traits>

namespace mssm {

namespace {

// Calls use(name, value) for each setting, for both loading and saving
template <typename SETTINGS, typename USE>
void forEachSetting(SETTINGS& settings, USE use)
{
    use("vsync", settings.vsync);
    use("fullScreen", settings.fullScreen);
    use("shadows", settings.shadows);
    use("smoothEdges", settings.smoothEdges);
    use("showFrameTimes", settings.showFrameTimes);
}

struct Name {
    const char* name;
    int         value;
};
constexpr Name BoolNames[] = {{"off", false}, {"on", true}};
constexpr Name ShadowNames[] = {{"off", static_cast<int>(ShadowQuality::Off)},
                                {"low", static_cast<int>(ShadowQuality::Low)},
                                {"high", static_cast<int>(ShadowQuality::High)}};

std::span<const Name> namesFor(bool) { return BoolNames; }
std::span<const Name> namesFor(ShadowQuality) { return ShadowNames; }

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
        if (equals != "=") {
            continue;
        }
        forEachSetting(*this, [&](const char* settingName, auto& setting) {
            if (name != settingName) {
                return;
            }
            for (const Name& possible : namesFor(setting)) {
                if (value == possible.name) {
                    setting = static_cast<std::remove_reference_t<decltype(setting)>>(possible.value);
                }
            }
        });
    }
}

bool GraphicsSettings::save(const std::string& filename) const
{
    std::ofstream file(filename);
    forEachSetting(*this, [&](const char* settingName, auto setting) {
        for (const Name& possible : namesFor(setting)) {
            if (possible.value == static_cast<int>(setting)) {
                file << settingName << " = " << possible.name << '\n';
            }
        }
    });
    file.close();
    return !file.fail();
}

} // namespace mssm
