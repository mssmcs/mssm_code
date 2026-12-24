#ifndef TILEOUTLINE_H
#define TILEOUTLINE_H

#include "tilemap.h"
#include "vec2d.h"

#include <vector>

namespace mssm {

// The lines around each group of solid tiles, and around each hole inside one. With a box for
// each tile, things that slide along them would trip over the seams.
//
// Each outline has only its corners, and the solid side is on the right, going forward. Tiles
// that only share a corner have separate outlines.
std::vector<std::vector<Vec2d>> tileOutlines(const TileMap& level);

} // namespace mssm

#endif // TILEOUTLINE_H
