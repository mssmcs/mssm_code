#include "animator.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mssm {

namespace {
constexpr double FadeSeconds = 0.15; // how long it takes to change to another animation
}

void Animator::play(const std::string& animation)
{
    int wanted = find(animation);
    if (wanted == repeating.animation) {
        return;
    }
    if (!isPlayingOnce()) {
        startFade();
        once = {};
    }
    repeating = {wanted, 0};
}

void Animator::playOnce(const std::string& animation)
{
    int wanted = find(animation);
    startFade();
    once = {wanted, 0};
}

bool Animator::isPlayingOnce() const
{
    return once.animation >= 0 && once.time < skeleton->animations[once.animation].length;
}

void Animator::update(double seconds, double speed)
{
    fadeTime += seconds;
    if (fadeTime >= FadeSeconds) {
        fadeFrom.clear();
    }

    if (repeating.animation >= 0) {
        double length = skeleton->animations[repeating.animation].length;
        repeating.time = length > 0 ? std::fmod(repeating.time + seconds * speed, length) : 0;
        if (repeating.time < 0) {
            repeating.time += length; // it plays backward
        }
    }
    if (once.animation >= 0) {
        once.time = std::clamp(once.time + seconds * speed, 0.0, skeleton->animations[once.animation].length);
        if (!isPlayingOnce() && repeating.animation >= 0) {
            startFade();
            once = {};
        }
    }
}

std::vector<BoneMatrix> Animator::matrices() const
{
    return isPlaying() ? skeleton->matrices(pose()) : std::vector<BoneMatrix>{};
}

int Animator::find(const std::string& animation) const
{
    if (!skeleton) {
        throw std::invalid_argument("Can't play " + animation + ", because the model has no animations");
    }
    return skeleton->findAnimation(animation);
}

bool Animator::isPlaying() const
{
    return once.animation >= 0 || repeating.animation >= 0;
}

Skeleton::Pose Animator::pose() const
{
    const Playing& playing = once.animation >= 0 ? once : repeating;
    Skeleton::Pose now = skeleton->poseAt(playing.animation, playing.time);
    return fadeFrom.empty() ? now : Skeleton::between(fadeFrom, now, fadeTime / FadeSeconds);
}

void Animator::startFade()
{
    // The first animation starts at once, because the pose before that often isn't a natural one
    fadeFrom = isPlaying() ? pose() : Skeleton::Pose{};
    fadeTime = 0;
}

} // namespace mssm
