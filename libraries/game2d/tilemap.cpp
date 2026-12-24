#include "tilemap.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mssm {

namespace {

// A box that is only this far into a tile is beside it. This allows for rounding.
constexpr double Tiny = 1e-7;

Vec2d rounded(Vec2d p)
{
    return {std::round(p.x), std::round(p.y)};
}

} // namespace

TileMap::TileMap(const SpriteSheet& tiles, double tileSize, const std::map<char, int>& pictures,
                 const std::vector<std::string>& rows)
    : sheet{tiles}, size{tileSize}, pictures{pictures}, rows{rows}
{
    if (!(size > 0)) {
        throw std::runtime_error("A TileMap's tile size must be more than 0");
    }
    for (auto& [letter, frame] : pictures) {
        sheet.checkFrame(frame);
    }
}

void TileMap::setSolid(const std::string& letters)
{
    solid = letters;
}

Box TileMap::bounds() const
{
    size_t columns = 0;
    for (auto& row : rows) {
        columns = std::max(columns, row.size());
    }
    return {{0, 0}, columns * size, rows.size() * size};
}

int TileMap::index(double position) const
{
    // Far outside any level, but still an int
    return static_cast<int>(std::clamp(std::floor(position / size), -1e9, 1e9));
}

char TileMap::letterAt(int column, int row) const
{
    if (row < 0 || row >= std::ssize(rows) || column < 0 || column >= std::ssize(rows[row])) {
        return ' ';
    }
    return rows[row][column];
}

char TileMap::at(Vec2d pos) const
{
    return letterAt(index(pos.x), index(pos.y));
}

void TileMap::set(Vec2d pos, char letter)
{
    int column = index(pos.x);
    int row = index(pos.y);
    if (!contains(bounds(), pos)) {
        return;
    }
    if (column >= std::ssize(rows[row])) {
        rows[row].resize(column + 1, ' '); // this row was shorter than the longest one
    }
    rows[row][column] = letter;
}

bool TileMap::isSolid(int column, int row) const
{
    return solid.find(letterAt(column, row)) != std::string::npos;
}

bool TileMap::isSolid(Vec2d pos) const
{
    return isSolid(index(pos.x), index(pos.y));
}

std::vector<Vec2d> TileMap::take(char letter)
{
    std::vector<Vec2d> centers;
    for (size_t row = 0; row < rows.size(); row++) {
        for (size_t column = 0; column < rows[row].size(); column++) {
            if (rows[row][column] == letter) {
                rows[row][column] = ' ';
                centers.push_back(Vec2d{(column + 0.5) * size, (row + 0.5) * size});
            }
        }
    }
    return centers;
}

// ------------------------------------------------------------------ drawing

void TileMap::drawTile(Canvas2d& g, int column, int row, Vec2d corner, Vec2d oppositeCorner) const
{
    auto picture = pictures.find(letterAt(column, row));
    if (picture != pictures.end()) {
        Vec2d tile = oppositeCorner - corner;
        sheet.draw(g, picture->second, (corner + oppositeCorner) / 2, tile.x, tile.y);
    }
}

// Both of these put the edges of the tiles on whole pixels of the screen, because there
// could be thin gaps between them otherwise

void TileMap::draw(Canvas2d& g) const
{
    for (int row = 0; row < std::ssize(rows); row++) {
        for (int column = 0; column < std::ssize(rows[row]); column++) {
            drawTile(g, column, row, rounded({column * size, row * size}),
                     rounded({(column + 1) * size, (row + 1) * size}));
        }
    }
}

void TileMap::draw(Camera2d& camera) const
{
    auto edge = [&](int column, int row) {
        return camera.toWorld(rounded(camera.toScreen({column * size, row * size})));
    };

    Box view = camera.view();
    int firstRow = std::max(0, index(view.corner.y));
    int lastRow = std::min(static_cast<int>(rows.size()) - 1, index(view.corner.y + view.h));
    for (int row = firstRow; row <= lastRow; row++) {
        int firstColumn = std::max(0, index(view.corner.x));
        int lastColumn = std::min(static_cast<int>(rows[row].size()) - 1, index(view.corner.x + view.w));
        for (int column = firstColumn; column <= lastColumn; column++) {
            drawTile(camera, column, row, edge(column, row), edge(column + 1, row + 1));
        }
    }
}

// ------------------------------------------------------------------- moving

Sides TileMap::move(Box& box, Vec2d distance) const
{
    Sides stopped;

    auto firstColumn = [&] { return index(box.corner.x + Tiny); };
    auto lastColumn = [&] { return index(box.corner.x + box.w - Tiny); };
    auto firstRow = [&] { return index(box.corner.y + Tiny); };
    auto lastRow = [&] { return index(box.corner.y + box.h - Tiny); };

    auto columnBlocks = [&](int column) {
        for (int row = firstRow(); row <= lastRow(); row++) {
            if (isSolid(column, row)) {
                return true;
            }
        }
        return false;
    };
    auto rowBlocks = [&](int row) {
        for (int column = firstColumn(); column <= lastColumn(); column++) {
            if (isSolid(column, row)) {
                return true;
            }
        }
        return false;
    };

    // Steps of at most half a tile, so that nothing jumps over a tile
    double longest = std::max(std::abs(distance.x), std::abs(distance.y));
    int    steps = static_cast<int>(std::clamp(std::ceil(longest / (size / 2)), 1.0, 1000.0));
    Vec2d  step = distance / steps;

    for (int i = 0; i < steps; i++) {
        // Across. Only a column that the box wasn't in before can stop it. Otherwise, a box
        // that starts partly in the floor would be stopped by the floor.
        if (step.x > 0) {
            int before = lastColumn();
            box.corner.x += step.x;
            int column = lastColumn();
            if (column > before && columnBlocks(column)) {
                box.corner.x = column * size - box.w;
                stopped.right = true;
                step.x = 0;
            }
        }
        else if (step.x < 0) {
            int before = firstColumn();
            box.corner.x += step.x;
            int column = firstColumn();
            if (column < before && columnBlocks(column)) {
                box.corner.x = (column + 1) * size;
                stopped.left = true;
                step.x = 0;
            }
        }

        // Down or up. This also lifts a box that starts partly in the floor.
        box.corner.y += step.y;
        if (step.y > 0 && rowBlocks(lastRow())) {
            box.corner.y = lastRow() * size - box.h;
            stopped.bottom = true;
            step.y = 0;
        }
        else if (step.y < 0 && rowBlocks(firstRow())) {
            box.corner.y = (firstRow() + 1) * size;
            stopped.top = true;
            step.y = 0;
        }
    }
    return stopped;
}

} // namespace mssm
