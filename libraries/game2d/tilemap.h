#ifndef TILEMAP_H
#define TILEMAP_H

#include "camera2d.h"
#include "shapes2d.h"
#include "spritesheet.h"

#include <map>
#include <string>
#include <vector>

namespace mssm {

// Which sides of something ran into a wall
struct Sides {
    bool left{false};
    bool right{false};
    bool top{false};
    bool bottom{false};

    bool any() const { return left || right || top || bottom; }
};

// A level typed as rows of letters, with its top left corner at {0, 0}:
//
//     TileMap level(tileSheet, 48, {{'#', 0}, {'=', 2}}, {
//         "....===...",
//         "..........",
//         "####..####",
//     });
//     level.setSolid("#=");
//
// Each tile is 48 pixels wide and high here. A # shows frame 0 of the sheet, and a = shows
// frame 2. Letters without a frame, such as the dots, are empty space.
class TileMap
{
    SpriteSheet              sheet;
    double                   size;
    std::map<char, int>      pictures;
    std::vector<std::string> rows;
    std::string              solid;
public:
    TileMap(const SpriteSheet& tiles, double tileSize, const std::map<char, int>& pictures,
            const std::vector<std::string>& rows);

    void setSolid(const std::string& letters); // these stop a sprite that's updated with this level

    double tileSize() const { return size; }
    Box    bounds() const;

    char at(Vec2d pos) const;         // a space outside the level
    void set(Vec2d pos, char letter); // to break a block or open a door. Does nothing outside the level.
    bool isSolid(Vec2d pos) const;

    // Replaces these letters with spaces and returns the centers of their tiles, to put a
    // sprite at each
    std::vector<Vec2d> take(char letter);

    void draw(Canvas2d& g) const;
    void draw(Camera2d& camera) const; // only the tiles in view

    // Moves a box, but not into solid tiles. Says which of its sides were stopped.
    Sides move(Box& box, Vec2d distance) const;

private:
    int  index(double position) const; // of the row or column there
    char letterAt(int column, int row) const;
    bool isSolid(int column, int row) const;
    void drawTile(Canvas2d& g, int column, int row, Vec2d corner, Vec2d oppositeCorner) const;
};

} // namespace mssm

#endif // TILEMAP_H
