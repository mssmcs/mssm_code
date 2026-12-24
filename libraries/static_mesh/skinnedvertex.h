#ifndef SKINNEDVERTEX_H
#define SKINNEDVERTEX_H

#include "vertex3duv.h"

#include <array>
#include <cstdint>
#include <vector>

// How a bone moves the vertices that belong to it. A 4 x 4 matrix, stored by column as in linmath.h.
using BoneMatrix = std::array<float, 16>;

// A vertex that moves with up to 4 bones, for a mesh that bends. The weights say how much each
// bone counts, and add up to 1.
struct SkinnedVertex {
    Vertex3dUV              corner;
    std::array<uint16_t, 4> bones{}; // which of the bone matrices that are passed to drawMesh
    std::array<float, 4>    weights{1, 0, 0, 0};
};

// How many bone matrices a mesh needs
uint32_t countBones(const std::vector<SkinnedVertex>& vertices);
inline uint32_t countBones(const std::vector<Vertex3dUV>& /*vertices*/) { return 0; }

#endif // SKINNEDVERTEX_H
