#include "skinnedvertex.h"

#include <algorithm>

uint32_t countBones(const std::vector<SkinnedVertex>& vertices)
{
    uint32_t count = 0;
    for (const auto& vertex : vertices) {
        for (uint32_t bone : vertex.bones) {
            count = std::max(count, bone + 1);
        }
    }
    return count;
}
