#include "expectnear.h"
#include "walls.h"

#include <cmath>
#include <random>

using namespace mssm;

namespace {

// The same boxes in both
struct Both {
    std::vector<Cuboid> list;
    Walls               walls;

    void add(const Cuboid& wall)
    {
        list.push_back(wall);
        walls.add(wall);
    }
};

class Random {
    std::mt19937 generator{12345};
public:
    double number(double low, double high) { return std::uniform_real_distribution<double>(low, high)(generator); }
    Vec3d  vec(double most) { return {number(-most, most), number(-most, most), number(-most, most)}; }
    Vec3d  size(double least, double most) { return {number(least, most), number(least, most), number(least, most)}; }
    int    whole(int low, int high) { return std::uniform_int_distribution<int>(low, high)(generator); }
};

void expectSameMove(const Both& both, const Cuboid& start, Vec3d distance)
{
    Cuboid  a = start;
    Cuboid  b = start;
    Sides3d stoppedA = move(a, distance, both.list);
    Sides3d stoppedB = move(b, distance, both.walls);
    EXPECT_EQ(a.center.x, b.center.x); // exactly
    EXPECT_EQ(a.center.y, b.center.y);
    EXPECT_EQ(a.center.z, b.center.z);
    EXPECT_EQ(stoppedA.left, stoppedB.left);
    EXPECT_EQ(stoppedA.right, stoppedB.right);
    EXPECT_EQ(stoppedA.top, stoppedB.top);
    EXPECT_EQ(stoppedA.bottom, stoppedB.bottom);
    EXPECT_EQ(stoppedA.front, stoppedB.front);
    EXPECT_EQ(stoppedA.back, stoppedB.back);
}

} // namespace

TEST(WallsTest, StopThingsLikeAVectorDoes)
{
    Random random;
    for (int numWalls : {0, 1, 8, 9, 100, 2000}) {
        Both   both;
        double space = 2 * std::cbrt(numWalls) + 1; // crowded, so many start in several walls
        for (int i = 0; i < numWalls; i++) {
            both.add({random.vec(space), random.size(0.1, 3)});
        }
        for (int i = 0; i < 1000; i++) {
            expectSameMove(both, {random.vec(space), random.size(0.1, 2)}, random.vec(i % 10 == 0 ? 30 : 0.5));
        }
    }
}

// Things that exactly share a side are where rounding matters the most
TEST(WallsTest, StopThingsLikeAVectorDoesOnAGrid)
{
    Random random;
    Both   both;
    both.add({{0, -1, 0}, {100, 2, 100}});
    for (int i = 0; i < 600; i++) {
        both.add({Vec3d(random.whole(-15, 15), random.whole(0, 3) + 0.5, random.whole(-15, 15)), {1, 1, 1}});
    }
    for (int i = 0; i < 100; i++) {
        Cuboid box{Vec3d(random.whole(-15, 15), 4.5, random.whole(-15, 15)), {1, 1, 1}};
        for (int step = 0; step < 100; step++) {
            Vec3d distance{0.1 * random.whole(-3, 3), -0.1, 0.1 * random.whole(-3, 3)};
            expectSameMove(both, box, distance);
            move(box, distance, both.walls);
        }
    }
}

TEST(WallsTest, RaysHitTheSameWall)
{
    Random random;
    int    numHits = 0;
    for (int numWalls : {0, 1, 9, 1000}) {
        Both both;
        for (int i = 0; i < numWalls; i++) {
            both.add({random.vec(20), random.size(0, 4)});
        }
        for (int i = 0; i < 2000; i++) {
            Ray ray{random.vec(25), random.vec(1)};
            if (i % 4 == 0) {
                ray.direction = Vec3d(random.whole(-1, 1), random.whole(-1, 1), random.whole(-1, 1)); // along an axis, or nowhere
            }
            auto expected = hitDistance(ray, both.list);
            auto distance = hitDistance(ray, both.walls);
            ASSERT_EQ(distance, expected);
            numHits += distance.has_value();
        }
    }
    EXPECT_GT(numHits, 1000);
}

TEST(WallsTest, FindsWhatIsNearInTheOrderItWasAdded)
{
    Walls walls;
    for (int i = 0; i < 100; i++) {
        walls.add({Vec3d(99 - i, 0, 0), {1, 1, 1}});
    }
    auto near = walls.near({{20, 0, 0}, {2, 1, 1}});
    ASSERT_EQ(near.size(), 3u);
    expectNear(near[0].center, {21, 0, 0});
    expectNear(near[1].center, {20, 0, 0});
    expectNear(near[2].center, {19, 0, 0});
    EXPECT_TRUE(walls.near({{20, 1, 0}, {2, 1, 1}}).empty()); // they only share a side
}

TEST(WallsTest, CanChange)
{
    Walls walls;
    Ray   ray{{0, 0, 0}, {1, 0, 0}};
    EXPECT_FALSE(hitDistance(ray, walls));
    walls.add({{10, 0, 0}, {2, 2, 2}});
    EXPECT_EQ(hitDistance(ray, walls), 9);
    walls.add({{5, 0, 0}, {2, 2, 2}});
    EXPECT_EQ(hitDistance(ray, walls), 4);
    EXPECT_EQ(walls.size(), 2u);
    walls.clear();
    EXPECT_EQ(walls.size(), 0u);
    EXPECT_FALSE(hitDistance(ray, walls));
    EXPECT_TRUE(walls.near({{5, 0, 0}, {1, 1, 1}}).empty());
}

TEST(WallsTest, ManyInTheSamePlaceAreFine)
{
    Both both;
    for (int i = 0; i < 1000; i++) {
        both.add({{0, 0, 0}, {1, 1, 1}});
    }
    EXPECT_EQ(both.walls.near({{0, 0, 0}, {1, 1, 1}}).size(), 1000u);
    expectSameMove(both, {{0.2, 0, 0}, {1, 1, 1}}, {-3, 0, 0});
}
