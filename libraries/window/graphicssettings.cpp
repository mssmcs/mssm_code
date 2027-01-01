#include "graphicssettings.h"

#include <fstream>
#include <span>
#include <sstream>

namespace mssm {

namespace {

// Calls use(name, value) for each setting, for both loading and saving
template <typename SETTINGS, typename USE>
void forEachSetting(SETTINGS& settings, USE use)
{
    use("vsync", settings.vsync);
    use("fullScreen", settings.fullScreen);
    use("uiSize", settings.uiSize);
    use("shadows", settings.shadows);
    use("smoothEdges", settings.smoothEdges);
    use("glow", settings.glow);
    use("ambientOcclusion", settings.ambientOcclusion);
    use("farDetail", settings.farDetail);
    use("showFrameTimes", settings.showFrameTimes);
    use("showDetail", settings.showDetail);
}

struct Name {
    const char* name;
    int         value;
};
constexpr Name BoolNames[] = {{"off", false}, {"on", true}};
constexpr Name ShadowNames[] = {{"off", static_cast<int>(ShadowQuality::Off)},
                                {"low", static_cast<int>(ShadowQuality::Low)},
                                {"high", static_cast<int>(ShadowQuality::High)}};
constexpr Name FarDetailNames[] = {{"low", static_cast<int>(FarDetail::Low)},
                                   {"normal", static_cast<int>(FarDetail::Normal)},
                                   {"high", static_cast<int>(FarDetail::High)}};

std::span<const Name> namesFor(bool) { return BoolNames; }
std::span<const Name> namesFor(ShadowQuality) { return ShadowNames; }
std::span<const Name> namesFor(FarDetail) { return FarDetailNames; }

// These change the setting only if the text makes sense for it
template <typename SETTING>
void readSetting(const std::string& text, SETTING& setting)
{
    for (const Name& possible : namesFor(setting)) {
        if (text == possible.name) {
            setting = static_cast<SETTING>(possible.value);
        }
    }
}

void readSetting(const std::string& text, double& setting)
{
    std::istringstream stream(text);
    double             number = 0;
    if (stream >> number && number >= 0.5 && number <= 3) {
        setting = number;
    }
}

template <typename SETTING>
std::string settingText(SETTING setting)
{
    for (const Name& possible : namesFor(setting)) {
        if (possible.value == static_cast<int>(setting)) {
            return possible.name;
        }
    }
    return "";
}

std::string settingText(double setting)
{
    std::ostringstream text;
    text << setting;
    return text.str();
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
        if (equals != "=") {
            continue;
        }
        forEachSetting(*this, [&](const char* settingName, auto& setting) {
            if (name == settingName) {
                readSetting(value, setting);
            }
        });
    }
}

bool GraphicsSettings::save(const std::string& filename) const
{
    std::ofstream file(filename);
    forEachSetting(*this, [&](const char* settingName, auto setting) {
        file << settingName << " = " << settingText(setting) << '\n';
    });
    file.close();
    return !file.fail();
}

} // namespace mssm
