#include "theme.h"
#include "paths.h"

#include <cmath>

using namespace mssm;

namespace {

// The pictures are in assets/skins. panelCorner is how many of their pixels its corners have.
void addSkins(Theme& theme, ImageLoader& g, const std::string& name, int panelCorner)
{
    constexpr int pixelSize = 2;
    constexpr int corner = 3;
    auto file = [&](const char* part) { return Paths::findAsset("skins/" + name + part); };
    theme.panelSkin = Skin{g, file("_panel.png"), panelCorner, pixelSize};
    theme.buttonSkin = Skin{g, file("_button.png"), corner, pixelSize};
    theme.mainButtonSkin = Skin{g, file("_main.png"), corner, pixelSize};
    theme.textBoxSkin = Skin{g, file("_text.png"), corner, pixelSize};
}

} // namespace

Theme Theme::light()
{
    Theme theme;
    theme.background = Color{246, 247, 250, 245};
    theme.border = Color{198, 204, 215};
    theme.text = Color{31, 36, 48};
    theme.mutedText = Color{92, 102, 122};
    theme.control = Color{255, 255, 255};
    theme.controlBorder = Color{180, 188, 202};
    theme.accent = Color{47, 111, 237};
    return theme;
}

Theme Theme::parchment()
{
    Theme theme;
    theme.background = Color{239, 224, 189, 247};
    theme.border = Color{138, 106, 58};
    theme.text = Color{58, 41, 20};
    theme.mutedText = Color{115, 88, 48};
    theme.control = Color{226, 205, 157};
    theme.controlBorder = Color{167, 134, 80};
    theme.accent = Color{156, 61, 34};
    theme.corners = 3;
    return theme;
}

Theme Theme::arcade()
{
    Theme theme;
    theme.background = Color{11, 6, 24, 245};
    theme.border = Color{255, 63, 164};
    theme.text = Color{233, 251, 255};
    theme.mutedText = Color{143, 216, 232};
    theme.control = Color{28, 16, 56};
    theme.controlBorder = Color{91, 53, 176};
    theme.accent = Color{39, 224, 255};
    theme.corners = 0;
    return theme;
}

Theme Theme::wood(ImageLoader& g)
{
    Theme theme;
    theme.background = Color{90, 58, 34};
    theme.border = Color{150, 104, 60};
    theme.text = Color{253, 241, 219};
    theme.mutedText = Color{226, 196, 148};
    theme.control = Color{58, 37, 21};
    theme.controlBorder = Color{36, 22, 12};
    theme.accent = Color{232, 169, 60};
    theme.corners = 2;
    addSkins(theme, g, "wood", 8);
    return theme;
}

FontInfo Theme::headingFont() const
{
    const bool isRoboto = font == FontFace::Roboto || font == FontFace::RobotoLight;
    return {isRoboto ? FontFace::RobotoBold : font, textSize + (textSize + 2) / 5};
}

Color Theme::textOnAccent() const
{
    const double brightness = 0.299 * accent.r + 0.587 * accent.g + 0.114 * accent.b;
    return brightness > 145 ? BLACK : WHITE;
}

Color Theme::mix(Color a, Color b, double amount)
{
    auto between = [amount](int from, int to) { return static_cast<int>(std::lround(from + (to - from) * amount)); };
    return Color{between(a.r, b.r), between(a.g, b.g), between(a.b, b.b), static_cast<int>(a.a)};
}
