#include "modelshapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>

namespace mssm {

namespace {

using std::numbers::pi;

struct Point {
    Vec3d pos;
    Vec3d normal;
};

// A direction away from the y axis. t goes from 0 to 1 around it, and 0.5 is in front.
Vec3d outward(double t)
{
    return {std::sin(2 * pi * t), 0, std::cos(2 * pi * t)};
}

// A picture bent into any shape. pointAt gets how far right and down it is in the picture,
// from 0 to 1.
void addSurface(Triangles& mesh, int columns, int rows, Color color, const std::function<Point(double u, double v)>& pointAt)
{
    auto first = static_cast<uint32_t>(mesh.vertices.size());
    for (int row = 0; row <= rows; row++) {
        for (int column = 0; column <= columns; column++) {
            double u = static_cast<double>(column) / columns;
            double v = static_cast<double>(row) / rows;
            Point p = pointAt(u, v);
            mesh.vertices.push_back(Vertex3dUV{p.pos, p.normal, color, Vec2f{u, v}});
        }
    }
    for (int row = 0; row < rows; row++) {
        for (int column = 0; column < columns; column++) {
            uint32_t topLeft = first + row * (columns + 1) + column;
            uint32_t bottomLeft = topLeft + columns + 1;
            for (uint32_t corner : {topLeft, bottomLeft, bottomLeft + 1, topLeft, bottomLeft + 1, topLeft + 1}) {
                mesh.indices.push_back(corner);
            }
        }
    }
}

// A flat circle that faces up or down, with a round piece of the picture
void addDisc(Triangles& mesh, double radius, double y, bool facesUp, Color color, int sides)
{
    double up = facesUp ? 1 : -1;
    auto center = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(Vertex3dUV{Vec3d{0, y, 0}, Vec3d{0, up, 0}, color, Vec2f{0.5, 0.5}});
    for (int i = 0; i <= sides; i++) {
        Vec3d out = outward(static_cast<double>(i) / sides);
        mesh.vertices.push_back(Vertex3dUV{out * radius + Vec3d{0, y, 0}, Vec3d{0, up, 0}, color,
                                           Vec2f{0.5 + out.x / 2, 0.5 + up * out.z / 2}});
    }
    for (uint32_t i = 1; i <= static_cast<uint32_t>(sides); i++) {
        mesh.indices.push_back(center);
        mesh.indices.push_back(center + (facesUp ? i : i + 1));
        mesh.indices.push_back(center + (facesUp ? i + 1 : i));
    }
}

} // namespace

Triangles boxTriangles(Vec3d size, Color color)
{
    // for each side: outward, then the directions to the right and down in the picture
    const std::array<std::array<Vec3d, 3>, 6> sides{{
        {{{0, 0, 1}, {1, 0, 0}, {0, -1, 0}}},
        {{{0, 0, -1}, {-1, 0, 0}, {0, -1, 0}}},
        {{{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}},
        {{{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}}},
        {{{0, 1, 0}, {1, 0, 0}, {0, 0, 1}}},
        {{{0, -1, 0}, {1, 0, 0}, {0, 0, -1}}},
    }};
    Triangles mesh;
    for (const auto& [normal, right, down] : sides) {
        addSurface(mesh, 1, 1, color, [&](double u, double v) {
            Vec3d p = normal + right * (2 * u - 1) + down * (2 * v - 1);
            return Point{{p.x * size.x / 2, p.y * size.y / 2, p.z * size.z / 2}, normal};
        });
    }
    return mesh;
}

Triangles sphereTriangles(double radius, Color color, int sides)
{
    Triangles mesh;
    addSurface(mesh, sides, std::max(sides / 2, 2), color, [&](double u, double v) {
        Vec3d out = outward(u) * std::sin(pi * v) + Vec3d{0, std::cos(pi * v), 0};
        return Point{out * radius, out};
    });
    return mesh;
}

Triangles cylinderTriangles(double radius, double height, Color color, int sides)
{
    Triangles mesh;
    addSurface(mesh, sides, 1, color, [&](double u, double v) {
        Vec3d out = outward(u);
        return Point{out * radius + Vec3d{0, height * (0.5 - v), 0}, out};
    });
    addDisc(mesh, radius, height / 2, true, color, sides);
    addDisc(mesh, radius, -height / 2, false, color, sides);
    return mesh;
}

Triangles coneTriangles(double radius, double height, Color color, int sides)
{
    Triangles mesh;
    // Several rows, because a triangle has to be small near the tip for the light to look right
    addSurface(mesh, sides, std::max(sides / 8, 1), color, [&](double u, double v) {
        Vec3d out = outward(u);
        Vec3d normal = (out * height + Vec3d{0, radius, 0}).unit();
        return Point{out * (radius * v) + Vec3d{0, height * (0.5 - v), 0}, normal};
    });
    addDisc(mesh, radius, -height / 2, false, color, sides);
    return mesh;
}

Triangles torusTriangles(double radius, double thickness, Color color, int sides)
{
    Triangles mesh;
    addSurface(mesh, sides, std::max(sides / 2, 3), color, [&](double u, double v) {
        // The picture starts and ends on the inside, and its middle is on the outside
        Vec3d out = outward(u);
        Vec3d normal = out * -std::cos(2 * pi * v) + Vec3d{0, std::sin(2 * pi * v), 0};
        return Point{out * radius + normal * (thickness / 2), normal};
    });
    return mesh;
}

Triangles floorTriangles(double width, double depth, double pictureSize, Color color)
{
    Triangles mesh;
    addSurface(mesh, 1, 1, color, [&](double u, double v) {
        return Point{{width * (u - 0.5), 0, depth * (v - 0.5)}, {0, 1, 0}};
    });
    for (auto& vertex : mesh.vertices) {
        vertex.uv = Vec2f{vertex.uv.x * width / pictureSize, vertex.uv.y * depth / pictureSize};
    }
    return mesh;
}

Triangles landscapeTriangles(double width, double depth, const HeightFunction& height, Color color, double pictureSize, int squares)
{
    double square = std::max(width, depth) / squares;
    int    columns = std::max(static_cast<int>(std::lround(width / square)), 1);
    int    rows = std::max(static_cast<int>(std::lround(depth / square)), 1);

    Triangles mesh;
    addSurface(mesh, columns, rows, color, [&](double u, double v) {
        double x = width * (u - 0.5);
        double z = depth * (v - 0.5);
        // Straight away from the ground, from how much higher it is on one side than on the other
        double slopeX = (height(x + square / 2, z) - height(x - square / 2, z)) / square;
        double slopeZ = (height(x, z + square / 2) - height(x, z - square / 2)) / square;
        return Point{{x, height(x, z), z}, Vec3d{-slopeX, 1, -slopeZ}.unit()};
    });
    for (auto& vertex : mesh.vertices) {
        vertex.uv = Vec2f{vertex.uv.x * width / pictureSize, vertex.uv.y * depth / pictureSize};
    }
    return mesh;
}

} // namespace mssm
