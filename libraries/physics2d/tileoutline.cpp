#include "tileoutline.h"

#include <cmath>
#include <map>
#include <utility>

namespace mssm {

namespace {

// The corner of a tile, counted in tiles
struct Corner {
    int column{0};
    int row{0};
    auto operator<=>(const Corner&) const = default;
};

enum Direction { right, down, left, up }; // each is a right turn from the one before it

Corner next(Corner corner, Direction direction)
{
    switch (direction) {
    case right: return {corner.column + 1, corner.row};
    case down:  return {corner.column, corner.row + 1};
    case left:  return {corner.column - 1, corner.row};
    case up:    return {corner.column, corner.row - 1};
    }
    return corner;
}

} // namespace

std::vector<std::vector<Vec2d>> tileOutlines(const TileMap& level)
{
    const double size = level.tileSize();
    const int    columns = static_cast<int>(std::lround(level.bounds().w / size));
    const int    rows = static_cast<int>(std::lround(level.bounds().h / size));

    auto isSolid = [&](int column, int row) { return level.isSolid({(column + 0.5) * size, (row + 0.5) * size}); };

    // Every side between a solid tile and an empty one, going clockwise around the solid one
    std::map<std::pair<Corner, Direction>, bool> sides; // true when it's part of an outline
    for (int row = 0; row < rows; row++) {
        for (int column = 0; column < columns; column++) {
            if (!isSolid(column, row)) {
                continue;
            }
            if (!isSolid(column, row - 1)) {
                sides[{{column, row}, right}] = false;
            }
            if (!isSolid(column + 1, row)) {
                sides[{{column + 1, row}, down}] = false;
            }
            if (!isSolid(column, row + 1)) {
                sides[{{column + 1, row + 1}, left}] = false;
            }
            if (!isSolid(column - 1, row)) {
                sides[{{column, row + 1}, up}] = false;
            }
        }
    }

    std::vector<std::vector<Vec2d>> outlines;
    for (auto& [side, isUsed] : sides) {
        std::vector<Vec2d> outline;
        auto [corner, direction] = side;
        while (!sides.at({corner, direction})) {
            sides.at({corner, direction}) = true;
            corner = next(corner, direction);

            // Turning right comes first, because that stays with the same tile
            Direction turned = direction;
            for (int turn : {1, 0, 3}) {
                turned = static_cast<Direction>((direction + turn) % 4);
                if (sides.contains({corner, turned})) {
                    break;
                }
            }
            if (turned != direction) {
                outline.push_back(Vec2d{corner.column, corner.row} * size);
            }
            direction = turned;
        }
        if (!outline.empty()) {
            outlines.push_back(std::move(outline));
        }
    }
    return outlines;
}

} // namespace mssm
