#include "tileoutline.h"

#include "game2dfixture.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace mssm;

class TileOutlineTest : public Game2dTest
{
protected:
    std::vector<std::vector<Vec2d>> outlines(const std::vector<std::string>& rows)
    {
        TileMap level(makeSheet(), 10, {}, rows);
        level.setSolid("#");
        return tileOutlines(level);
    }

    // Positive if it goes clockwise on the screen
    static double area(const std::vector<Vec2d>& outline)
    {
        double sum = 0;
        for (size_t i = 0; i < outline.size(); i++) {
            Vec2d a = outline[i];
            Vec2d b = outline[(i + 1) % outline.size()];
            sum += (a.x * b.y - b.x * a.y) / 2;
        }
        return sum;
    }
};

TEST_F(TileOutlineTest, RowsHaveOnlyTheirCorners)
{
    auto found = outlines({"....", ".##."});
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].size(), 4u);
    EXPECT_DOUBLE_EQ(area(found[0]), 200);
    for (Vec2d corner : {Vec2d{10, 10}, Vec2d{30, 10}, Vec2d{30, 20}, Vec2d{10, 20}}) {
        EXPECT_TRUE(std::ranges::any_of(found[0], [&](Vec2d c) { return c.exactlyEquals(corner); }));
    }
}

TEST_F(TileOutlineTest, HolesGoTheOtherWay)
{
    auto found = outlines({"####", "#..#", "####"});
    ASSERT_EQ(found.size(), 2u);
    double areas[] = {area(found[0]), area(found[1])};
    std::ranges::sort(areas);
    EXPECT_DOUBLE_EQ(areas[0], -200);
    EXPECT_DOUBLE_EQ(areas[1], 1200);
}

TEST_F(TileOutlineTest, TilesThatShareACornerAreSeparate)
{
    auto found = outlines({"#.", ".#"});
    ASSERT_EQ(found.size(), 2u);
    EXPECT_DOUBLE_EQ(area(found[0]), 100);
    EXPECT_DOUBLE_EQ(area(found[1]), 100);

    // An empty pair does the same inside solid ones
    found = outlines({"####", "#.##", "##.#", "####"});
    double sum = 0;
    for (const auto& outline : found) {
        sum += area(outline);
    }
    EXPECT_DOUBLE_EQ(sum, 1400);
}

TEST_F(TileOutlineTest, NothingSolidHasNone)
{
    EXPECT_TRUE(outlines({"..", ".."}).empty());
}
