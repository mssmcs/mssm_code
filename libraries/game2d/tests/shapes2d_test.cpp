#include "shapes2d.h"

#include <gtest/gtest.h>

using namespace mssm;

namespace {

void expectVec(Vec2d actual, Vec2d expected)
{
    EXPECT_NEAR(actual.x, expected.x, 1e-9);
    EXPECT_NEAR(actual.y, expected.y, 1e-9);
}

const Box wall{{100, 100}, 50, 20};

} // namespace

TEST(Shapes2dTest, BoxesTouchOnlyWhenTheyOverlap)
{
    EXPECT_TRUE(touches(Box{{90, 90}, 11, 11}, wall));
    EXPECT_FALSE(touches(Box{{90, 90}, 10, 11}, wall)); // shares an edge
    EXPECT_FALSE(touches(Box{{90, 90}, 11, 5}, wall));  // above
    EXPECT_TRUE(touches(Box{{0, 0}, 500, 500}, wall));  // around it
}

TEST(Shapes2dTest, CircleTouchesBoxCornerByDistance)
{
    // 5 left of and 5 above the corner, so 7.07 away
    EXPECT_FALSE(touches(Circle{{95, 95}, 7}, wall));
    EXPECT_TRUE(touches(Circle{{95, 95}, 7.1}, wall));
    EXPECT_TRUE(touches(wall, Circle{{120, 110}, 1})); // inside
}

TEST(Shapes2dTest, CirclesTouch)
{
    EXPECT_TRUE(touches(Circle{{0, 0}, 3}, Circle{{3, 4}, 2.1}));
    EXPECT_FALSE(touches(Circle{{0, 0}, 3}, Circle{{3, 4}, 2}));
}

TEST(Shapes2dTest, ContainsPoint)
{
    EXPECT_TRUE(contains(wall, {100, 100}));
    EXPECT_FALSE(contains(wall, {150, 110}));
    EXPECT_TRUE(contains(Circle{{0, 0}, 5}, {3, 3}));
    EXPECT_FALSE(contains(Circle{{0, 0}, 5}, {4, 4}));
}

TEST(Shapes2dTest, PushesBoxOutTheShortestWay)
{
    expectVec(pushOut(Box{{120, 85}, 10, 20}, wall), {0, -5});
    expectVec(pushOut(Box{{120, 117}, 10, 20}, wall), {0, 3});
    expectVec(pushOut(Box{{92, 105}, 10, 10}, wall), {-2, 0});
    expectVec(pushOut(Box{{149, 105}, 10, 10}, wall), {1, 0});
    expectVec(pushOut(Box{{0, 0}, 10, 10}, wall), {0, 0});
}

TEST(Shapes2dTest, PushesCircleOut)
{
    expectVec(pushOut(Circle{{125, 95}, 8}, wall), {0, -3});
    expectVec(pushOut(Circle{{125, 102}, 8}, wall), {0, -10}); // center inside the box
    expectVec(pushOut(Circle{{0, 0}, 8}, wall), {0, 0});
    expectVec(pushOut(Circle{{3, 4}, 5}, Circle{{0, 0}, 5}), {3, 4});
    expectVec(pushOut(Circle{{0, 0}, 5}, Circle{{0, 0}, 5}), {0, -10}); // same center
}

TEST(Shapes2dTest, PushedShapeNoLongerOverlaps)
{
    Circle ball{{97, 96}, 8}; // over the corner
    ASSERT_TRUE(touches(ball, wall));
    ball.center += pushOut(ball, wall);
    EXPECT_NEAR((ball.center - wall.corner).magnitude(), 8, 1e-9);
}
