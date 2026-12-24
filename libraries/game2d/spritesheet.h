#ifndef SPRITESHEET_H
#define SPRITESHEET_H

#include "canvas2d.h"
#include "image.h"

#include <string>

namespace mssm {

// Frames first to last of a sprite sheet, one after the other
struct Animation {
    int    first{0};
    int    last{0};
    double framesPerSecond{10};
    bool   loop{true}; // false stops at the last frame

    bool operator==(const Animation&) const = default;
};

// An image cut into frames of the same size. They're numbered from 0, left to right and
// then down. Copies share the image, so it's cheap to pass one around.
class SpriteSheet
{
    Image image;
    int   frameW;
    int   frameH;
public:
    // The whole image is one frame
    SpriteSheet(ImageLoader& g, const std::string& file, ImageStyle style = ImageStyle::smooth);

    SpriteSheet(ImageLoader& g, const std::string& file, int frameWidth, int frameHeight,
                ImageStyle style = ImageStyle::smooth);

    int frameWidth() const { return frameW; }
    int frameHeight() const { return frameH; }
    int frameCount() const;

    // A negative w or h mirrors the frame
    void draw(Canvas2d& g, int frame, Vec2d center, double w, double h, double angle = 0, double alpha = 1) const;

    // Throws an exception that says which frames there are
    void checkFrame(int frame) const;
};

} // namespace mssm

#endif // SPRITESHEET_H
