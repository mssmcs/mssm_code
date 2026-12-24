#ifndef SKELETON_H
#define SKELETON_H

// The moving parts of a model file. Apps don't need this: Object3d::play uses it.

#include "matrix3d.h"
#include "rotation.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace mssm {

// Joints that hang from each other, and the bones that move a mesh's vertices along with them
class Skeleton
{
public:
    // Where a joint is, relative to its parent
    struct Place {
        Vec3d    pos;
        Rotation rotation;
        Vec3d    scale{1, 1, 1};
    };
    using Pose = std::vector<Place>; // one for each joint

    struct Joint {
        int                        parent{-1}; // its number is lower than this one's. -1 is none.
        std::optional<ModelMatrix> matrix;     // some never move, and have this instead of a place
    };

    struct Bone {
        int         joint{0};
        ModelMatrix fromMesh{IdentityMatrix}; // from the mesh's coordinates to the joint's
    };

    // How one joint moves, turns or grows during an animation
    struct Track {
        enum class Changes { pos, rotation, scale };
        enum class Steps {
            linear,
            jump,  // stays at each value until the next one
            smooth // each value has the slope into it before it, and the slope out of it after it
        };
        using Value = std::array<float, 4>; // x, y, z, and w for a rotation

        int                joint{0};
        Changes            changes{Changes::pos};
        Steps              steps{Steps::linear};
        std::vector<float> times;  // in seconds, going up, and at least one
        std::vector<Value> values; // one for each time, or 3 if it's smooth

        void apply(double time, Place& place) const;
    };

    struct Animation {
        std::string        name;
        double             length{0}; // in seconds
        std::vector<Track> tracks;
    };

    std::vector<Joint>     joints;
    std::vector<Bone>      bones;
    std::vector<Animation> animations;
    Pose                   rest;                    // where the joints are that an animation doesn't move
    ModelMatrix            toModel{IdentityMatrix}; // comes last, to turn, center and resize everything

    int findAnimation(const std::string& name) const; // throws an error with all the names if there's none

    Pose                    poseAt(int animation, double time) const;
    std::vector<BoneMatrix> matrices(const Pose& pose) const; // one for each bone

    // Part of the way from one pose to another. 0 is the first one, and 1 the second.
    static Pose between(const Pose& a, const Pose& b, double part);
};

// Where the bones put a vertex. The GPU does the same, except when a program needs to know.
Vertex3dUV bend(const SkinnedVertex& vertex, const std::vector<BoneMatrix>& matrices);

} // namespace mssm

#endif // SKELETON_H
