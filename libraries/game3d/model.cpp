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

std::shared_ptr<const Model::Parts> Model::loadParts(Loader3d g, const std::string& file, std::optional<double> longestSide)
{
    auto fileParts = readModelFile(Paths::findAsset(file));

    BoxAround box;
    for (const auto& part : fileParts) {
        for (const auto& vertex : part.triangles.vertices) {
            box.add(Vec3d{vertex.pos});
        }
    }
    Vec3d  size = box.size();
    double longest = std::max({size.x, size.y, size.z});
    double scale = longestSide && longest > 0 ? *longestSide / longest : 1;

    auto made = std::make_shared<Parts>();
    for (auto& part : fileParts) {
        for (auto& vertex : part.triangles.vertices) {
            vertex.pos = Vec3f{(Vec3d{vertex.pos} - box.center()) * scale};
            made->corners.push_back(vertex.pos);
        }
        if (!part.pictureFile.empty()) {
            Image picture(g.images, part.pictureFile);
            made->meshes.push_back(std::make_unique<const StaticMesh>(g.meshes, part.triangles, picture));
        }
        else if (part.picture) {
            Image picture(g.images);
            picture.img = g.images.initImg(part.picture->width, part.picture->height, part.picture->pixels.release(), false);
            made->meshes.push_back(std::make_unique<const StaticMesh>(g.meshes, part.triangles, picture));
        }
        else {
            made->meshes.push_back(std::make_unique<const StaticMesh>(g.meshes, part.triangles));
        }
    }
    return made;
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
    for (const auto& mesh : parts->meshes) {
        g.drawMesh(*mesh, matrix, look);
    }
}

} // namespace mssm
