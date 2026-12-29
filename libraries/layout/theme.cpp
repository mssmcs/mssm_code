#include "theme.h"
#include "paths.h"

#include <cmath>

using namespace mssm;

namespace {

// The pictures are in assets/skins. panelCorner is how many of its pixels the
// panel's corners have, and each of them is drawn panelPixelSize pixels wide.
void addSkins(Theme& theme, ImageLoader& g, const std::string& name, int panelCorner, int panelPixelSize)
{
    constexpr int pixelSize = 2;
    constexpr int corner = 3;
    auto file = [&](const char* part) { return Paths::findAsset("skins/" + name + part); };
    theme.panelSkin = Skin{g, file("_panel.png"), panelCorner, panelPixelSize};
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
    addSkins(theme, g, "wood", 8, 2);
    return theme;
}

Theme Theme::stone(ImageLoader& g)
{
    Theme theme;
    theme.background = Color{80, 84, 92};
    theme.border = Color{134, 140, 151};
    theme.text = Color{242, 245, 249};
    theme.mutedText = Color{200, 208, 219};
    theme.control = Color{46, 49, 55};
    theme.controlBorder = Color{30, 32, 37};
    theme.accent = Color{79, 208, 220};
    theme.corners = 2;
    addSkins(theme, g, "stone", 8, 2);
    return theme;
}

Theme Theme::pixel(ImageLoader& g)
{
    Theme theme;
    theme.background = Color{36, 44, 110};
    theme.border = Color{112, 128, 204};
    theme.text = WHITE;
    theme.mutedText = Color{174, 188, 242};
    theme.control = Color{22, 24, 62};
    theme.controlBorder = Color{84, 104, 196};
    theme.accent = Color{255, 154, 74};
    theme.corners = 0;
    theme.font = FontFace::Pixel;
    theme.textSize = 22;
    addSkins(theme, g, "pixel", 4, 3);
    return theme;
}

Theme Theme::scaled(double scale) const
{
    Theme theme = *this;
    for (int* size : {&theme.corners, &theme.spacing, &theme.padding, &theme.textSize}) {
        *size = scaledSize(*size, scale);
    }
    for (Skin* skin : {&theme.panelSkin, &theme.buttonSkin, &theme.mainButtonSkin, &theme.textBoxSkin}) {
        *skin = skin->scaled(scale);
    }
    return theme;
}

FontInfo Theme::headingFont() const
{
    FontFace face = font;
    if (font == FontFace::Roboto || font == FontFace::RobotoLight) {
        face = FontFace::RobotoBold;
    }
    else if (font == FontFace::Pixel) {
        face = FontFace::PixelBold;
    }
    return {face, textSize + (textSize + 2) / 5};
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
