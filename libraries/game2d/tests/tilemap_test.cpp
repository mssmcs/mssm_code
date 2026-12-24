#include "game2dfixture.h"

using namespace mssm;

class TileMapTest : public Game2dTest
{
protected:
    // 10 x 10 pixel tiles
    TileMap makeLevel()
    {
        TileMap level(makeSheet(), 10, {{'#', 0}, {'=', 4}}, {
            "#......o.#",
            "#..==....#",
            "#o.......#",
            "####..####",
        });
        level.setSolid("#=");
        return level;
    }
    // 10 x 10 pixels
    Sprite makeSprite(Vec2d pos)
    {
        Sprite sprite(makeSheet(), pos);
        sprite.scale = 5;
        return sprite;
    }
};

TEST_F(TileMapTest, FindsAndChangesLetters)
{
    TileMap level = makeLevel();
    EXPECT_EQ(level.bounds().w, 100);
    EXPECT_EQ(level.bounds().h, 40);
    EXPECT_EQ(level.at({35, 15}), '=');
    EXPECT_TRUE(level.isSolid({35, 15}));
    EXPECT_FALSE(level.isSolid({15, 15}));
    EXPECT_EQ(level.at({-1, 5}), ' ');
    EXPECT_EQ(level.at({5, 40}), ' ');

    level.set({35, 15}, '.');
    EXPECT_FALSE(level.isSolid({35, 15}));
    level.set({-5, 500}, '#'); // outside, so nothing happens
}

TEST_F(TileMapTest, RowsCanHaveDifferentLengths)
{
    TileMap level(makeSheet(), 10, {}, {"#", "###"});
    EXPECT_EQ(level.bounds().w, 30);
    EXPECT_EQ(level.at({25, 5}), ' ');
    level.set({25, 5}, 'x');
    EXPECT_EQ(level.at({25, 5}), 'x');
    EXPECT_EQ(level.at({15, 5}), ' ');
}

TEST_F(TileMapTest, TakesLetters)
{
    TileMap level = makeLevel();
    auto spots = level.take('o');
    ASSERT_EQ(spots.size(), 2u);
    EXPECT_EQ(spots[0].x, 75);
    EXPECT_EQ(spots[0].y, 5);
    EXPECT_EQ(spots[1].x, 15);
    EXPECT_EQ(spots[1].y, 25);
    EXPECT_EQ(level.at({75, 5}), ' ');
    EXPECT_TRUE(level.take('o').empty());
}

TEST_F(TileMapTest, SaysWhatIsWrong)
{
    EXPECT_THROW(TileMap(makeSheet(), 10, {{'#', 6}}, {"#"}), std::runtime_error);
    EXPECT_THROW(TileMap(makeSheet(), 0, {{'#', 0}}, {"#"}), std::runtime_error);
}

TEST_F(TileMapTest, DrawsTiles)
{
    makeLevel().draw(*canvas); // 40 x 30, so it shows 4 x 3 tiles
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 4 * 100);
    EXPECT_EQ(backend.at(0, 0), RED);
    EXPECT_EQ(backend.at(9, 29), WHITE);
    EXPECT_EQ(backend.at(30, 10), CYAN);
}

TEST_F(TileMapTest, CameraDrawsOnlyTilesInView)
{
    Camera2d camera(*canvas);
    camera.follow({80, 25});
    makeLevel().draw(camera); // shows x from 60 to 100, and y from 10 to 40
    canvas->endFrame();
    EXPECT_EQ(backend.numDrawn(), 6 * 100);
    EXPECT_LE(backend.frame.vertices.size(), 6u * 6);
    EXPECT_EQ(backend.at(30, 0), RED);
}

TEST_F(TileMapTest, NoGapsAtAnyZoom)
{
    TileMap level(makeSheet(), 7, {{'#', 0}}, std::vector<std::string>(60, std::string(60, '#')));
    for (double zoom : {0.37, 0.9, 1.0, 1.3, 2.71}) {
        canvas->beginFrame(40, 30);
        Camera2d camera(*canvas);
        camera.zoom = zoom;
        camera.follow({200.3, 210.7});
        level.draw(camera);
        canvas->endFrame();
        EXPECT_EQ(backend.numDrawn(), 40 * 30) << "zoom " << zoom;
    }
}

TEST_F(TileMapTest, SpriteLandsOnFloor)
{
    TileMap level = makeLevel();
    Sprite sprite = makeSprite({25, 15});
    sprite.velocity = {0, 100};
    EXPECT_FALSE(sprite.update(0.05, level).any());
    EXPECT_DOUBLE_EQ(sprite.pos.y, 20);
    EXPECT_TRUE(sprite.update(0.1, level).bottom);
    EXPECT_DOUBLE_EQ(sprite.pos.y, 25);
    EXPECT_EQ(sprite.velocity.y, 0);

    // It can walk along the floor, and stays on it
    for (int i = 0; i < 10; i++) {
        sprite.velocity.x = 10;
        sprite.velocity.y += 1;
        Sides sides = sprite.update(0.1, level);
        EXPECT_TRUE(sides.bottom);
        EXPECT_FALSE(sides.right);
    }
    EXPECT_NEAR(sprite.pos.x, 35, 1e-9);
    EXPECT_NEAR(sprite.pos.y, 25, 1e-9);
}

TEST_F(TileMapTest, SpriteStopsAtWallsAndCeilings)
{
    TileMap level = makeLevel();
    Sprite sprite = makeSprite({35, 25}); // under the ==
    sprite.velocity = {0, -50};
    EXPECT_TRUE(sprite.update(0.1, level).top);
    EXPECT_DOUBLE_EQ(sprite.pos.y, 25);

    sprite.velocity = {-300, 0};
    Sides sides = sprite.update(0.1, level);
    EXPECT_TRUE(sides.left);
    EXPECT_FALSE(sides.bottom);
    EXPECT_DOUBLE_EQ(sprite.pos.x, 15);
    EXPECT_EQ(sprite.velocity.x, 0);

    sprite.velocity = {1000, 0};
    EXPECT_TRUE(sprite.update(1, level).right);
    EXPECT_DOUBLE_EQ(sprite.pos.x, 85);
}

TEST_F(TileMapTest, FastSpriteDoesNotJumpThroughTiles)
{
    TileMap level = makeLevel();
    Sprite sprite = makeSprite({35, 5});
    sprite.velocity = {0, 5000};
    EXPECT_TRUE(sprite.update(0.1, level).bottom);
    EXPECT_DOUBLE_EQ(sprite.pos.y, 5); // still on top of the ==
}

TEST_F(TileMapTest, SpriteFallsThroughGapAndOutOfTheLevel)
{
    TileMap level = makeLevel();
    Sprite sprite = makeSprite({45, 25}); // the gap is as wide as two sprites
    sprite.velocity = {0, 1000};
    EXPECT_FALSE(sprite.update(1, level).any());
    EXPECT_DOUBLE_EQ(sprite.pos.y, 1025);
}

TEST_F(TileMapTest, SpriteThatStartsInFloorIsLifted)
{
    TileMap level = makeLevel();
    Sprite sprite = makeSprite({15, 25});
    sprite.scale = 7; // 14 pixels, so 2 of them are in the floor
    sprite.pos.x = 20;
    sprite.velocity = {20, 10};
    Sides sides = sprite.update(0.1, level);
    EXPECT_TRUE(sides.bottom);
    EXPECT_FALSE(sides.right);
    EXPECT_DOUBLE_EQ(sprite.pos.x, 22);
    EXPECT_DOUBLE_EQ(sprite.pos.y, 23);
}
