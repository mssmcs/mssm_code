#ifndef THEME_H
#define THEME_H

#include "color.h"
#include "textinfo.h"

namespace mssm {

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

    static Theme dark() { return {}; }
    static Theme light();
    static Theme parchment();
    static Theme arcade();

    FontInfo fontInfo() const { return {font, textSize}; }

    // Larger and, with Roboto, bold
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
