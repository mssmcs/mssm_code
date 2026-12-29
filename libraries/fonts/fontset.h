#ifndef FONTSET_H
#define FONTSET_H

#include <array>
#include <functional>
#include <string>

#include "textinfo.h"

// The fonts that every graphics back end shares: which file each FontFace uses,
// where that file is found, and what to use when it is missing.
//
// A back end calls load() once with a function that loads one font file, then
// calls id() to get the font to draw or measure with.
class FontSet
{
public:
    // Loads the font file at path and returns the back end's id for it,
    // or a negative number if it can't be loaded.
    using Loader = std::function<int(const std::string& name, const std::string& path)>;

    static constexpr int NumBuiltIn = 5; // Roboto, RobotoBold, RobotoLight, Pixel, PixelBold

    // File name of a built-in face, such as "Roboto-Bold.ttf" (empty for the User faces)
    static std::string fileName(FontFace face);

    // Full path of a built-in face's file, or an empty string if it isn't there.
    // The app's own copy (assets/<file>) wins over the shared one (assets/fonts/<file>).
    static std::string findFile(FontFace face);

    void load(const Loader& loader);

    // The back end's id for a face. A missing face falls back to regular, then to
    // any font that did load. Returns -1 if no font loaded.
    // User faces are the fonts an app loads itself after the built-in ones, so
    // their ids are their positions in the FontFace enum.
    int id(FontFace face) const;
    int id(const FontInfo& font) const { return id(font.getFace()); }

private:
    std::array<int, NumBuiltIn> ids{-1, -1, -1};
};

#endif // FONTSET_H
