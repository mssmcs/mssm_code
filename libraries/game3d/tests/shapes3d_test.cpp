#include "expectnear.h"
#include "shapes3d.h"

#include <cmath>

using namespace mssm;

namespace {
const Cuboid Ground{{0, -1, 0}, {40, 2, 40}}; // the top is at 0
}

TEST(Shapes3dTest, ShapesThatOnlyShareASideDontTouch)
{
    Cuboid box{{0, 0, 0}, {2, 4, 6}};
    EXPECT_TRUE(touches(box, Cuboid{{1.9, 2.9, 3.9}, {2, 2, 2}}));
    EXPECT_FALSE(touches(box, Cuboid{{2, 0, 0}, {2, 2, 2}}));
    EXPECT_FALSE(touches(box, Cuboid{{0, 0, 4.1}, {2, 2, 2}}));
    EXPECT_TRUE(touches(Sphere{{0, 0, 0}, 1}, Sphere{{1, 1, 1}, 1}));
    EXPECT_FALSE(touches(Sphere{{0, 0, 0}, 1}, Sphere{{2, 0, 0}, 1}));
    EXPECT_TRUE(touches(box, Sphere{{1.5, 0, 0}, 0.6}));
    EXPECT_FALSE(touches(Sphere{{1.5, 2.5, 0}, 0.6}, box)); // near a corner
}

TEST(Shapes3dTest, KnowsWhichPointsAreInside)
{
    Cuboid box{{1, 0, 0}, {2, 2, 2}};
    EXPECT_TRUE(contains(box, {0, 0, 0}));
    EXPECT_FALSE(contains(box, {2, 0, 0}));
    EXPECT_FALSE(contains(box, {1, 0, 1.5}));
    EXPECT_TRUE(contains(Sphere{{1, 0, 0}, 2}, {2, 1, 1}));
    EXPECT_FALSE(contains(Sphere{{1, 0, 0}, 2}, {3, 0, 0}));
}

TEST(Shapes3dTest, PushesOutTheShortestWay)
{
    Cuboid box{{0, 0, 0}, {4, 4, 4}};
    expectNear(pushOut(Cuboid{{2.5, 0, 1}, {2, 2, 2}}, box), {0.5, 0, 0});
    expectNear(pushOut(Cuboid{{0, 0.5, -2.75}, {2, 2, 2}}, box), {0, 0, -0.25});
    expectNear(pushOut(Cuboid{{5, 0, 0}, {2, 2, 2}}, box), {0, 0, 0});
    expectNear(pushOut(Sphere{{0, 2.5, 0}, 1}, box), {0, 0.5, 0});
    expectNear(pushOut(Sphere{{0, -1.5, 0}, 1}, box), {0, -1.5, 0}); // its center is inside
    expectNear(pushOut(Sphere{{0, 0, 3}, 2}, Sphere{{0, 0, 0}, 2}), {0, 0, 1});
    expectNear(pushOut(Sphere{{0, 0, 0}, 2}, Sphere{{0, 0, 0}, 2}), {0, 4, 0});
}

TEST(Shapes3dTest, StopsAtAWallAndSlidesAlongIt)
{
    Cuboid box{{0, 1, 0}, {2, 2, 2}};
    std::vector<Cuboid> walls{Ground, {{5, 1, 0}, {2, 2, 40}}};
    auto stopped = move(box, {10, -1, -3}, walls);
    expectNear(box.center, {3, 1, -3});
    EXPECT_TRUE(stopped.right);
    EXPECT_TRUE(stopped.bottom);
    EXPECT_FALSE(stopped.left || stopped.top || stopped.front || stopped.back);

    // Away from the wall again
    stopped = move(box, {-1, 0, 0}, walls);
    expectNear(box.center, {2, 1, -3});
    EXPECT_FALSE(stopped.any());
}

TEST(Shapes3dTest, StopsOnEverySide)
{
    std::vector<Cuboid> walls{{{9, 0, 0}, {2, 40, 40}}, {{-9, 0, 0}, {2, 40, 40}}, {{0, 9, 0}, {40, 2, 40}},
                              {{0, -9, 0}, {40, 2, 40}}, {{0, 0, 9}, {40, 40, 2}}, {{0, 0, -9}, {40, 40, 2}}};
    Cuboid box{{0, 0, 0}, {2, 2, 2}};
    auto stopped = move(box, {100, 100, 100}, walls);
    expectNear(box.center, {7, 7, 7});
    EXPECT_TRUE(stopped.right && stopped.top && stopped.back);
    EXPECT_FALSE(stopped.left || stopped.bottom || stopped.front);
    stopped = move(box, {-100, -100, -100}, walls);
    expectNear(box.center, {-7, -7, -7});
    EXPECT_TRUE(stopped.left && stopped.bottom && stopped.front);
    EXPECT_FALSE(stopped.right || stopped.top || stopped.back);
}

TEST(Shapes3dTest, CantJumpOverAThinWall)
{
    Cuboid box{{0, 1, 0}, {0.5, 0.5, 0.5}};
    EXPECT_TRUE(move(box, {0, 0, -1e6}, {{{0, 1, -10}, {5, 5, 0.01}}}).front);
    expectNear(box.center, {0, 1, -9.745});
}

TEST(Shapes3dTest, StandsStillAndWalksOnTheGroundForALongTime)
{
    // The ground is made of tiles, and their edges shouldn't stop anything
    std::vector<Cuboid> tiles;
    for (int i = 0; i < 40; i++) {
        tiles.push_back({{i * 0.7, 0.1, 0}, {0.7, 0.2, 3}});
    }
    Cuboid box{{0, 1.1, 0}, {0.6, 1.8, 0.6}};
    for (int i = 0; i < 2000; i++) {
        auto stopped = move(box, {0.01, -0.0055, 0}, tiles);
        ASSERT_TRUE(stopped.bottom);
        ASSERT_FALSE(stopped.right) << i;
    }
    expectNear(box.center, {20, 1.1, 0});
}

TEST(Shapes3dTest, GetsOutOfAWallThatItStartsIn)
{
    Cuboid box{{0, 0.7, 0}, {2, 2, 2}}; // 0.3 into the ground
    auto stopped = move(box, {1, -0.1, 0}, {Ground});
    expectNear(box.center, {1, 1, 0});
    EXPECT_TRUE(stopped.bottom);
}

TEST(Shapes3dTest, RaysHitBoxes)
{
    Cuboid box{{10, 0, 0}, {2, 4, 6}};
    Ray ray{{0, 1, 2}, {5, 0, 0}}; // the length of the direction doesn't matter
    ASSERT_TRUE(hitDistance(ray, box));
    EXPECT_NEAR(*hitDistance(ray, box), 9, 1e-9);
    EXPECT_FALSE(hitDistance(Ray{{0, 1, 2}, {-1, 0, 0}}, box)); // it's behind
    EXPECT_FALSE(hitDistance(Ray{{0, 3, 0}, {1, 0, 0}}, box));  // above
    EXPECT_FALSE(hitDistance(Ray{{0, 0, 0}, {1, 1, 0}}, box));
    EXPECT_FALSE(hitDistance(Ray{{0, 0, 0}, {0, 0, 0}}, box));
    EXPECT_NEAR(*hitDistance(Ray{{0, -9, 0}, {1, 1, 0}}, box), 9 * std::sqrt(2), 1e-9); // diagonally into the left side
    EXPECT_EQ(*hitDistance(Ray{{10, 0, 0}, {0, 1, 0}}, box), 0); // from the inside
}

TEST(Shapes3dTest, RaysHitSpheres)
{
    Sphere sphere{{0, 0, -10}, 5};
    EXPECT_NEAR(*hitDistance(Ray{{0, 0, 0}, {0, 0, -2}}, sphere), 5, 1e-9);
    EXPECT_NEAR(*hitDistance(Ray{{3, 0, 0}, {0, 0, -1}}, sphere), 6, 1e-9);
    EXPECT_FALSE(hitDistance(Ray{{0, 0, 0}, {0, 0, 1}}, sphere)); // it's behind
    EXPECT_FALSE(hitDistance(Ray{{5.1, 0, 0}, {0, 0, -1}}, sphere));
    EXPECT_FALSE(hitDistance(Ray{{0, 0, 0}, {0, 0, 0}}, sphere));
    EXPECT_EQ(*hitDistance(Ray{{0, 0, -12}, {0, 0, 1}}, sphere), 0); // from the inside
}

TEST(Shapes3dTest, RaysHitTheNearestWall)
{
    std::vector<Cuboid> walls{{{0, 0, -20}, {2, 2, 2}}, {{0, 0, -10}, {2, 2, 2}}, {{0, 0, 5}, {2, 2, 2}}};
    EXPECT_NEAR(*hitDistance(Ray{{0, 0, 0}, {0, 0, -1}}, walls), 9, 1e-9);
    EXPECT_FALSE(hitDistance(Ray{{0, 0, 0}, {1, 0, 0}}, walls));
    EXPECT_FALSE(hitDistance(Ray{{0, 0, 0}, {1, 0, 0}}, std::vector<Cuboid>{}));
}
