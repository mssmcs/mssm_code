#include "sprite.h"

#include <algorithm>
#include <cmath>

namespace mssm {

Sprite::Sprite(const SpriteSheet& sheet, Vec2d pos)
    : sheet{sheet}, pos{pos}
{
}

void Sprite::play(const Animation& newAnimation)
{
    if (newAnimation == animation) {
        return;
    }
    sheet.checkFrame(newAnimation.first);
    sheet.checkFrame(newAnimation.last);
    animation = newAnimation;
    framesPassed = 0;
}

void Sprite::showFrame(int frame)
{
    play(Animation{frame, frame});
}

int Sprite::currentFrame() const
{
    return std::min(animation.first + static_cast<int>(framesPassed), std::max(animation.first, animation.last));
}

bool Sprite::animationDone() const
{
    return !animation.loop && framesPassed >= animation.last - animation.first + 1;
}

void Sprite::update(double seconds)
{
    pos += velocity * seconds;
    animate(seconds);
}

Sides Sprite::update(double seconds, const TileMap& level)
{
    Box   moved = box();
    Sides stopped = level.move(moved, velocity * seconds);
    pos = moved.center();

    if (stopped.left || stopped.right) {
        velocity.x = 0;
    }
    if (stopped.top || stopped.bottom) {
        velocity.y = 0;
    }
    animate(seconds);
    return stopped;
}

void Sprite::animate(double seconds)
{
    int count = std::max(1, animation.last - animation.first + 1);
    framesPassed += std::max(0.0, seconds * animation.framesPerSecond);
    framesPassed = animation.loop ? std::fmod(framesPassed, count) : std::min<double>(framesPassed, count);
}

void Sprite::draw(Canvas2d& g) const
{
    sheet.draw(g, currentFrame(), pos, flipX ? -width() : width(), flipY ? -height() : height(), angle, alpha);
}

double Sprite::width() const
{
    return sheet.frameWidth() * std::abs(scale);
}

double Sprite::height() const
{
    return sheet.frameHeight() * std::abs(scale);
}

Box Sprite::box() const
{
    double w = width() * hitScale;
    double h = height() * hitScale;
    return {pos - Vec2d{w / 2, h / 2}, w, h};
}

Circle Sprite::circle() const
{
    return {pos, std::min(width(), height()) * hitScale / 2};
}

bool Sprite::touches(const Sprite& other) const
{
    return mssm::touches(box(), other.box());
}

bool Sprite::contains(Vec2d point) const
{
    return mssm::contains(box(), point);
}

} // namespace mssm
