#include "fontset.h"

#include <cstdio>
#include <fstream>

#include "paths.h"

namespace {

struct BuiltInFont {
    FontFace face;
    const char* name;
    const char* file;
};

// In the same order as the FontFace enum
constexpr std::array<BuiltInFont, FontSet::NumBuiltIn> builtInFonts{{
    {FontFace::Roboto, "sans", "Roboto-Regular.ttf"},
    {FontFace::RobotoBold, "sans-bold", "Roboto-Bold.ttf"},
    {FontFace::RobotoLight, "sans-light", "Roboto-Light.ttf"},
    {FontFace::Pixel, "pixel", "PixelifySans-Regular.ttf"},
    {FontFace::PixelBold, "pixel-bold", "PixelifySans-Bold.ttf"},
}};

bool isBuiltIn(FontFace face)
{
    return static_cast<int>(face) < FontSet::NumBuiltIn;
}

} // namespace

std::string FontSet::fileName(FontFace face)
{
    return isBuiltIn(face) ? builtInFonts[static_cast<int>(face)].file : "";
}

std::string FontSet::findFile(FontFace face)
{
    const std::string file = fileName(face);
    if (file.empty()) {
        return "";
    }
    for (const std::string& candidate : {file, "fonts/" + file}) {
        // findAsset returns the name unchanged when it finds nothing
        const std::string path = Paths::findAsset(candidate);
        if (std::ifstream(path).good()) {
            return path;
        }
    }
    return "";
}

void FontSet::load(const Loader& loader)
{
    for (const auto& font : builtInFonts) {
        int& id = ids[static_cast<int>(font.face)];
        id = -1;
        const std::string path = findFile(font.face);
        if (path.empty()) {
            printf("Could not find font file %s in the assets folder.\n", font.file);
            continue;
        }
        id = loader(font.name, path);
        if (id < 0) {
            id = -1;
            printf("Could not load font file %s.\n", path.c_str());
        }
    }
}

int FontSet::id(FontFace face) const
{
    if (!isBuiltIn(face)) {
        return static_cast<int>(face);
    }
    if (ids[static_cast<int>(face)] >= 0) {
        return ids[static_cast<int>(face)];
    }
    for (int id : ids) { // regular is first
        if (id >= 0) {
            return id;
        }
    }
    return -1;
}
