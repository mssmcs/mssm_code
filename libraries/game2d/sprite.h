#ifndef SPRITE_H
#define SPRITE_H

#include "shapes2d.h"
#include "spritesheet.h"

namespace mssm {

// A picture that moves and animates. Sprites can be copied, so a vector<Sprite> works.
class Sprite
{
    SpriteSheet sheet;
    Animation   animation;       // showing one frame is an animation from it to itself
    double      framesPassed{0}; // since the animation's first
public:
    Vec2d  pos;         // the center
    Vec2d  velocity;    // pixels per second
    double angle{0};    // radians, clockwise
    double scale{1};
    double alpha{1};    // 0 is invisible
    bool   flipX{false};
    bool   flipY{false};
    double hitScale{1}; // less than 1 makes box and circle smaller, to ignore a picture's empty edges

    explicit Sprite(const SpriteSheet& sheet, Vec2d pos = {0, 0});

    void play(const Animation& newAnimation); // carries on if it's already playing, so call it as often as you like
    void showFrame(int frame);                // stops the animation
    int  currentFrame() const;
    bool animationDone() const;               // only an animation that doesn't loop is ever done

    // Moves and animates. seconds is the time since the last frame, from g.elapsedSeconds().
    void update(double seconds);
    void draw(Canvas2d& g) const;

    // The size on screen
    double width() const;
    double height() const;

    Box    box() const;    // stays upright when the sprite turns
    Circle circle() const; // as wide as the sprite's shorter side

    bool touches(const Sprite& other) const; // compares the boxes
    bool contains(Vec2d point) const;        // for clicking on it
};

} // namespace mssm

#endif // SPRITE_H
