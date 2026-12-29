#ifndef THEME_H
#define THEME_H

#include "color.h"
#include "skin.h"
#include "textinfo.h"

#include <algorithm>
#include <cmath>

namespace mssm {

// Rounded to whole pixels. What has a size keeps at least one pixel.
inline int scaledSize(int size, double scale)
{
    const int result = static_cast<int>(std::lround(size * scale));
    return size > 0 ? std::max(result, 1) : result;
}

// How widgets look. Start from one of the themes below, and change what you like:
//
//     Theme theme = Theme::dark();
//     theme.accent = ORANGE;
//     theme.corners = 0;
//     Widgets ui(g, Corner::topLeft, theme, VStack{ ... });
struct Theme
{
    Color background{24, 26, 32, 240};   // of the panel
    Color border{62, 67, 80};            // around the panel
    Color text{232, 234, 240};
    Color mutedText{160, 167, 184};      // the names of values
    Color control{43, 47, 58};           // buttons, text boxes and empty check boxes
    Color controlBorder{84, 91, 109};
    Color accent{61, 132, 240};          // the filled part of a slider, and what is turned on
    int corners{6};                      // how round they are, in pixels. 0 for square ones.
    int spacing{6};                      // between widgets
    int padding{12};                     // between the panel's border and its widgets
    int textSize{20};
    FontFace font{FontFace::Roboto};

    // Pictures of frames, which are drawn instead of the plain shapes above. What has no picture
    // keeps its plain shape. Text on all of these has the color text.
    Skin panelSkin{};
    Skin buttonSkin{};
    Skin mainButtonSkin{};               // also for a slider's handle, and a check box that is on
    Skin textBoxSkin{};                  // also for a slider's line, and an empty check box

    static Theme dark() { return {}; }
    static Theme light();
    static Theme parchment();
    static Theme arcade();

    // These have skins. g is the program's Graphics or Graphics3d.
    static Theme wood(ImageLoader& g);
    static Theme stone(ImageLoader& g);
    static Theme pixel(ImageLoader& g);

    // Between the edge of the panel and its widgets, which stay off the skin's frame
    int panelInset() const { return panelSkin ? std::max(padding, panelSkin.cornerSize() + padding / 3) : padding; }

    // The same theme with every size multiplied by scale. Widgets::setScale() does this.
    Theme scaled(double scale) const;

    FontInfo fontInfo() const { return {font, textSize}; }

    // Larger, and bold if the font is Roboto or Pixel
    FontInfo headingFont() const;

    // Black or white, whichever is easier to read on the accent color
    Color textOnAccent() const;

    // A control's color while the mouse is on it, and while it is pressed
    Color hovered(Color color) const { return mix(color, text, 0.12); }
    Color pressed(Color color) const { return mix(color, text, 0.25); }

    // From a (amount 0) to b (amount 1). It keeps the opacity of a.
    static Color mix(Color a, Color b, double amount);
};

} // namespace mssm

#endif // THEME_H
