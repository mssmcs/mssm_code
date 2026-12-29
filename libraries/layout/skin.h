#ifndef SKIN_H
#define SKIN_H

#include "canvas2d.h"
#include "image.h"

#include <memory>
#include <string>

namespace mssm {

// A picture of a frame, such as a wooden button, that can be drawn at any size. Its corners keep
// their shape, and its edges and its middle are repeated.
//
//     Theme theme = Theme::dark();
//     theme.panelSkin = Skin{g, "frame.png", 8, 2};
//
// Copies share the pictures. They are freed after the last copy is gone, or together with the window.
class Skin
{
    struct Pictures;
    struct Source;
    std::shared_ptr<Source> source;
    std::shared_ptr<const Pictures> pictures; // none if there is no skin
    int corner{0};
public:
    enum class Look { normal, hovered, pressed };

    Skin() = default;

    // cornerSize is how many of the file's pixels the corners are wide and high, and each of its
    // pixels is drawn as pixelSize by pixelSize pixels
    Skin(ImageLoader& g, const std::string& file, int cornerSize, int pixelSize = 1);

    explicit operator bool() const { return pictures != nullptr; }

    // How far the corners and the edges go into what is drawn
    int cornerSize() const { return corner; }

    // The same skin with larger or smaller pixels. They are still squares of whole pixels, so this
    // goes in steps: a skin with pixelSize 2 gets 3 for scales from 1.25 up to 1.75.
    Skin scaled(double scale) const;

    void draw(Canvas2d& g, Vec2d topLeft, int width, int height, Look look = Look::normal) const;
};

} // namespace mssm

#endif // SKIN_H
