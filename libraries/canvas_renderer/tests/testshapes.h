#ifndef TESTSHAPES_H
#define TESTSHAPES_H

#include <cmath>
#include <cstdint>
#include <numbers>

#include "triangularmesh.h"
#include "vertex3duv.h"

// A ball around 0, 0, 0 that has 4096 triangles, unless its number of sides isn't 64
inline TriangularMesh<Vertex3dUV> ballTriangles(double radius, mssm::Color color, uint32_t sides = 64)
{
    TriangularMesh<Vertex3dUV> mesh;
    for (uint32_t row = 0; row <= sides / 2; row++) {
        for (uint32_t i = 0; i <= sides; i++) {
            double down = 2 * std::numbers::pi * row / sides;
            double around = 2 * std::numbers::pi * i / sides;
            Vec3d normal{std::sin(down) * std::sin(around), std::cos(down), std::sin(down) * std::cos(around)};
            Vec2f uv{static_cast<float>(i) / sides, 2 * static_cast<float>(row) / sides};
            mesh.vertices.push_back(Vertex3dUV{normal * radius, normal, color, uv});
            if (row < sides / 2 && i < sides) {
                uint32_t above = row * (sides + 1) + i;
                uint32_t below = above + sides + 1;
                mesh.indices.insert(mesh.indices.end(), {above, below, above + 1, above + 1, below, below + 1});
            }
        }
    }
    return mesh;
}

#endif // TESTSHAPES_H
