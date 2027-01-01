#ifndef GPUTARGETKIND_H
#define GPUTARGETKIND_H

#include <cstddef>

namespace mssm {

// What a pass draws to. The pipelines must know this. Only frames with 3D in them have depths, and only
// those with CanvasFrame::hasBrightHalos have a second picture, because these use a lot of memory.
enum class TargetKind { OnlyColor, WithDepth, WithBright };
constexpr size_t NumTargetKinds = 3;

} // namespace mssm

#endif // GPUTARGETKIND_H
