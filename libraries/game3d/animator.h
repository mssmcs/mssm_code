#ifndef ANIMATOR_H
#define ANIMATOR_H

// Plays the animations of one object. Apps don't need this: Object3d has the same functions.

#include "skeleton.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mssm {

class Animator
{
    struct Playing {
        int    animation{-1}; // -1 is none
        double time{0};
    };

    std::shared_ptr<const Skeleton> skeleton; // empty if the model has no animations
    Playing                         repeating;
    Playing                         once; // comes before the repeating one
    Skeleton::Pose                  fadeFrom; // empty if there's no change going on
    double                          fadeTime{0};

public:
    explicit Animator(std::shared_ptr<const Skeleton> skeleton) : skeleton{std::move(skeleton)} {}

    void play(const std::string& animation);
    void playOnce(const std::string& animation);
    bool isPlayingOnce() const;
    void update(double seconds, double speed);

    std::vector<BoneMatrix> matrices() const; // empty if nothing has been played yet

private:
    int            find(const std::string& animation) const;
    bool           isPlaying() const;
    Skeleton::Pose pose() const; // only if something is playing
    void           startFade();
};

} // namespace mssm

#endif // ANIMATOR_H
