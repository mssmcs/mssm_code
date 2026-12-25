#include "skeleton.h"

#include <algorithm>
#include <stdexcept>

namespace mssm {

namespace {

ModelMatrix toMatrix(const Skeleton::Place& place)
{
    // The columns are where the x, y and z directions end up, and then the position
    const Vec3d x = place.rotation * Vec3d{place.scale.x, 0, 0};
    const Vec3d y = place.rotation * Vec3d{0, place.scale.y, 0};
    const Vec3d z = place.rotation * Vec3d{0, 0, place.scale.z};
    auto f = [](double value) { return static_cast<float>(value); };
    return {f(x.x), f(x.y), f(x.z), 0, f(y.x), f(y.y), f(y.z), 0, f(z.x), f(z.y), f(z.z), 0,
            f(place.pos.x), f(place.pos.y), f(place.pos.z), 1};
}

Vec3d toVec(const Skeleton::Track::Value& v)
{
    return {v[0], v[1], v[2]};
}

Rotation toRotation(const Skeleton::Track::Value& v)
{
    return Rotation::fromQuaternion(v[3], v[0], v[1], v[2]);
}

} // namespace

Skeleton::Pose Skeleton::between(const Pose& a, const Pose& b, double part)
{
    Pose result(a.size());
    for (size_t i = 0; i < a.size(); i++) {
        result[i].pos = a[i].pos + (b[i].pos - a[i].pos) * part;
        result[i].rotation = Rotation::between(a[i].rotation, b[i].rotation, part);
        result[i].scale = a[i].scale + (b[i].scale - a[i].scale) * part;
    }
    return result;
}

void Skeleton::Track::apply(double time, Place& place) const
{
    auto set = [&](const Value& value) {
        switch (changes) {
        case Changes::pos:      place.pos = toVec(value); break;
        case Changes::rotation: place.rotation = toRotation(value); break;
        case Changes::scale:    place.scale = toVec(value); break;
        }
    };
    auto valueAt = [&](size_t i) { return values[steps == Steps::smooth ? 3 * i + 1 : i]; };

    // Before the first time and after the last one, it stays where it is then
    size_t next = std::ranges::upper_bound(times, static_cast<float>(time)) - times.begin();
    if (next == 0 || next == times.size()) {
        set(valueAt(next == 0 ? 0 : next - 1));
        return;
    }
    size_t i = next - 1;
    double seconds = times[next] - times[i];
    double t = (time - times[i]) / seconds;

    switch (steps) {
    case Steps::jump:
        set(valueAt(i));
        break;
    case Steps::linear:
        if (changes == Changes::rotation) {
            place.rotation = Rotation::between(toRotation(values[i]), toRotation(values[next]), t);
        }
        else {
            Value value;
            for (int k = 0; k < 4; k++) {
                value[k] = static_cast<float>(values[i][k] + (values[next][k] - values[i][k]) * t);
            }
            set(value);
        }
        break;
    case Steps::smooth: {
        // A cubic curve (Hermite) through both values, with their slopes
        const Value& slopeOut = values[3 * i + 2];
        const Value& slopeIn = values[3 * next];
        Value value;
        for (int k = 0; k < 4; k++) {
            value[k] = static_cast<float>((2 * t * t * t - 3 * t * t + 1) * valueAt(i)[k] + (t * t * t - 2 * t * t + t) * seconds * slopeOut[k]
                                          + (3 * t * t - 2 * t * t * t) * valueAt(next)[k] + (t * t * t - t * t) * seconds * slopeIn[k]);
        }
        set(value);
        break;
    }
    }
}

int Skeleton::findAnimation(const std::string& name) const
{
    std::string names;
    for (size_t i = 0; i < animations.size(); i++) {
        if (animations[i].name == name) {
            return static_cast<int>(i);
        }
        names += (i > 0 ? ", " : "") + animations[i].name;
    }
    throw std::invalid_argument("The model has no animation called " + name + ". It has: " + names);
}

Skeleton::Pose Skeleton::poseAt(int animation, double time) const
{
    Pose pose = rest;
    for (const Track& track : animations.at(animation).tracks) {
        track.apply(time, pose[track.joint]);
    }
    return pose;
}

std::vector<BoneMatrix> Skeleton::matrices(const Pose& pose) const
{
    std::vector<ModelMatrix> places(joints.size()); // in the model
    for (size_t i = 0; i < joints.size(); i++) {
        const Joint& joint = joints[i];
        places[i] = (joint.parent >= 0 ? places[joint.parent] : toModel) * (joint.matrix ? *joint.matrix : toMatrix(pose[i]));
    }
    std::vector<BoneMatrix> result;
    result.reserve(bones.size());
    for (const Bone& bone : bones) {
        result.push_back(places[bone.joint] * bone.fromMesh);
    }
    return result;
}

Vertex3dUV bend(const SkinnedVertex& vertex, const std::vector<BoneMatrix>& matrices)
{
    ModelMatrix blended{};
    for (int b = 0; b < 4; b++) {
        if (vertex.weights[b] > 0) {
            for (int k = 0; k < 16; k++) {
                blended[k] += vertex.weights[b] * matrices[vertex.bones[b]][k];
            }
        }
    }
    Vertex3dUV result = vertex.corner;
    transform(result, blended);
    return result;
}

} // namespace mssm
