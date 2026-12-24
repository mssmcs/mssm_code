#include "model.h"

#include "modelshapes.h"

#include <algorithm>
#include <initializer_list>
#include <stdexcept>
#include <string>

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

} // namespace

Model::Model(Loader3d g, const TriangularMesh<Vertex3dUV>& triangles, const Paint& paint)
    : mesh{paint.picture ? std::make_shared<const StaticMesh>(g.meshes, triangles, *paint.picture)
                         : std::make_shared<const StaticMesh>(g.meshes, triangles)}
{
    if (!triangles.vertices.empty()) {
        Vec3f low = triangles.vertices[0].pos;
        Vec3f high = low;
        for (const auto& vertex : triangles.vertices) {
            low = Vec3f{std::min(low.x, vertex.pos.x), std::min(low.y, vertex.pos.y), std::min(low.z, vertex.pos.z)};
            high = Vec3f{std::max(high.x, vertex.pos.x), std::max(high.y, vertex.pos.y), std::max(high.z, vertex.pos.z)};
        }
        sizeOfBox = Vec3d{high - low};
    }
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

} // namespace mssm
