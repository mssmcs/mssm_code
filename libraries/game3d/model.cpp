#include "model.h"

#include "modelfile.h"
#include "modelshapes.h"
#include "paths.h"
#include "rotation.h"

#include <algorithm>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <utility>

namespace mssm {

namespace {

void checkSizes(const std::string& shape, std::initializer_list<double> sizes)
{
    for (double size : sizes) {
        if (!(size > 0)) {
            throw std::invalid_argument("Model::" + shape + ": every size has to be larger than 0");
        }
    }
}

// Grows to fit every point that's added
struct BoxAround {
    Vec3d low;
    Vec3d high;
    bool  isEmpty{true};

    void add(Vec3d p)
    {
        low = isEmpty ? p : Vec3d{std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = isEmpty ? p : Vec3d{std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        isEmpty = false;
    }
    Vec3d size() const { return high - low; }
    Vec3d center() const { return (low + high) / 2; }
};

} // namespace

Model::Model(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint)
{
    auto made = std::make_shared<Parts>();
    made->meshes.push_back(paint.picture ? std::make_unique<const StaticMesh>(g.meshes, triangles, *paint.picture)
                                         : std::make_unique<const StaticMesh>(g.meshes, triangles));
    for (const auto& vertex : triangles.vertices) {
        made->corners.push_back(vertex.pos);
    }
    *this = Model(made);
}

Model::Model(std::shared_ptr<const Parts> parts, double yaw) : parts{std::move(parts)}, yaw{yaw}
{
    auto turn = Rotation::yawPitchRoll(yaw, 0);
    BoxAround box;
    for (const auto& corner : this->parts->corners) {
        box.add(yaw == 0 ? Vec3d{corner} : turn * Vec3d{corner});
    }
    sizeOfBox = box.size();
}

Model Model::box(Loader3d g, Vec3d size, const Paint& paint)
{
    checkSizes("box", {size.x, size.y, size.z});
    return Model(g, boxTriangles(size, paint.color), paint);
}

Model Model::sphere(Loader3d g, double radius, const Paint& paint)
{
    checkSizes("sphere", {radius});
    return Model(g, sphereTriangles(radius, paint.color), paint);
}

Model Model::cylinder(Loader3d g, double radius, double height, const Paint& paint)
{
    checkSizes("cylinder", {radius, height});
    return Model(g, cylinderTriangles(radius, height, paint.color), paint);
}

Model Model::cone(Loader3d g, double radius, double height, const Paint& paint)
{
    checkSizes("cone", {radius, height});
    return Model(g, coneTriangles(radius, height, paint.color), paint);
}

Model Model::torus(Loader3d g, double radius, double thickness, const Paint& paint)
{
    checkSizes("torus", {radius, thickness});
    return Model(g, torusTriangles(radius, thickness, paint.color), paint);
}

Model Model::floor(Loader3d g, double width, double depth, const Paint& paint, double pictureSize)
{
    checkSizes("floor", {width, depth, pictureSize});
    return Model(g, floorTriangles(width, depth, pictureSize, paint.color), paint);
}

Model Model::fromTriangles(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint)
{
    if (triangles.indices.empty()) {
        throw std::invalid_argument("Model::fromTriangles needs at least one triangle");
    }
    auto painted = triangles;
    auto color = paint.color.toRealVec4<Vec4f>();
    for (auto& vertex : painted.vertices) {
        vertex.color = Vec4f{vertex.color.x * color.x, vertex.color.y * color.y, vertex.color.z * color.z, vertex.color.w * color.w};
    }
    return Model(g, painted, paint);
}

Model Model::load(Loader3d g, const std::string& file)
{
    return Model(loadParts(g, file, {}));
}

Model Model::load(Loader3d g, const std::string& file, double longestSide)
{
    checkSizes("load", {longestSide});
    return Model(loadParts(g, file, longestSide));
}

Model Model::load(Loader3d g, const std::string& file, double longestSide, const std::string& animation)
{
    checkSizes("load", {longestSide});
    return Model(loadParts(g, file, longestSide, animation));
}

std::shared_ptr<const Model::Parts> Model::loadParts(Loader3d g, const std::string& file, std::optional<double> longestSide,
                                                     const std::string& startOf)
{
    auto [fileParts, skeleton] = readModelFile(Paths::findAsset(file));
    if (!startOf.empty() && !skeleton) {
        throw std::invalid_argument("Model::load can't use " + startOf + ", because " + file + " has no animations");
    }

    // Where all of the corners are when nothing is playing
    auto           made = std::make_shared<Parts>();
    Skeleton::Pose pose;
    if (skeleton) {
        pose = startOf.empty() ? skeleton->rest : skeleton->poseAt(skeleton->findAnimation(startOf), 0);
        made->bones = skeleton->matrices(pose);
    }
    BoxAround box;
    for (const auto& part : fileParts) {
        for (const auto& vertex : part.triangles.vertices) {
            made->corners.push_back(vertex.pos);
        }
        for (const auto& vertex : part.skinned.vertices) {
            made->corners.push_back(bend(vertex, made->bones).pos);
        }
    }
    for (const auto& corner : made->corners) {
        box.add(Vec3d{corner});
    }

    // Center it, and resize it
    Vec3d  size = box.size();
    double longest = std::max({size.x, size.y, size.z});
    double scale = longestSide && longest > 0 ? *longestSide / longest : 1;
    auto   fit = [&](const Vec3f& corner) { return Vec3f{(Vec3d{corner} - box.center()) * scale}; };
    std::ranges::transform(made->corners, made->corners.begin(), fit);
    for (auto& part : fileParts) {
        for (auto& vertex : part.triangles.vertices) {
            vertex.pos = fit(vertex.pos);
        }
    }
    if (skeleton) {
        auto  s = static_cast<float>(scale);
        Vec3f middle = fit({0, 0, 0});
        skeleton->toModel = ModelMatrix{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, middle.x, middle.y, middle.z, 1} * skeleton->toModel;
        made->bones = skeleton->matrices(pose);
        made->skeleton = std::make_shared<const Skeleton>(std::move(*skeleton));
    }

    for (auto& part : fileParts) {
        std::optional<Image> picture;
        if (!part.pictureFile.empty()) {
            picture.emplace(g.images, part.pictureFile);
        }
        else if (part.picture) {
            picture.emplace(g.images);
            picture->img = g.images.initImg(part.picture->width, part.picture->height, part.picture->pixels.release(), false);
        }

        if (made->skeleton) {
            if (!picture) {
                picture.emplace(g.images, 1, 1, WHITE); // meshes with bones always have one
            }
            made->meshes.push_back(std::make_unique<const StaticMesh>(g.meshes, part.skinned, *picture));
        }
        else if (picture) {
            made->meshes.push_back(std::make_unique<const StaticMesh>(g.meshes, part.triangles, *picture));
        }
        else {
            made->meshes.push_back(std::make_unique<const StaticMesh>(g.meshes, part.triangles));
        }
    }
    return made;
}

std::vector<std::string> Model::animations() const
{
    std::vector<std::string> names;
    if (parts->skeleton) {
        for (const auto& animation : parts->skeleton->animations) {
            names.push_back(animation.name);
        }
    }
    return names;
}

Model Model::turned(double yaw) const
{
    return Model(parts, this->yaw + yaw);
}

void Model::draw(Canvas3d& g, const mat4x4& modelMatrix, const MeshLook& look) const
{
    mat4x4 turn;
    Rotation::yawPitchRoll(yaw, 0).toMatrix(turn);
    mat4x4 matrix;
    mat4x4_mul(matrix, modelMatrix, turn);
    MeshLook meshLook = look;
    if (look.bones.empty()) {
        meshLook.bones = parts->bones;
    }
    for (const auto& mesh : parts->meshes) {
        g.drawMesh(*mesh, matrix, meshLook);
    }
}

} // namespace mssm
