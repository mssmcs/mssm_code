#include "spritesheet.h"

#include <stdexcept>

namespace mssm {

SpriteSheet::SpriteSheet(ImageLoader& g, const std::string& file, ImageStyle style)
    : image{g, file, style}, frameW{image.width()}, frameH{image.height()}
{
}

SpriteSheet::SpriteSheet(ImageLoader& g, const std::string& file, int frameWidth, int frameHeight, ImageStyle style)
    : image{g, file, style}, frameW{frameWidth}, frameH{frameHeight}
{
    if (frameW <= 0 || frameH <= 0 || frameW > image.width() || frameH > image.height()) {
        throw std::runtime_error("The frames of " + file + " can't be " + std::to_string(frameW) + " x " +
                                 std::to_string(frameH) + ", because the image is " + std::to_string(image.width()) +
                                 " x " + std::to_string(image.height()));
    }
}

int SpriteSheet::frameCount() const
{
    return (image.width() / frameW) * (image.height() / frameH);
}

void SpriteSheet::draw(Canvas2d& g, int frame, Vec2d center, double w, double h, double angle, double alpha) const
{
    checkFrame(frame);
    int   columns = image.width() / frameW;
    Vec2d corner{frame % columns * frameW, frame / columns * frameH};
    g.imageC(center, angle, w, h, image, corner, frameW, frameH, alpha);
}

void SpriteSheet::checkFrame(int frame) const
{
    if (frame < 0 || frame >= frameCount()) {
        throw std::runtime_error("There is no frame " + std::to_string(frame) + ". The sprite sheet has frames 0 to " +
                                 std::to_string(frameCount() - 1));
    }
}

} // namespace mssm
