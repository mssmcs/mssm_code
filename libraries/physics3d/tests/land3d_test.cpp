#include "expectnear.h"
#include "physics3d.h"
#include "softwarebackend.h"
#include "testloader.h"

#include <chrono>
#include <cmath>
#include <numbers>
#include <optional>
#include <thread>
#include <vector>

using namespace mssm;

namespace {

double hills(double x, double z)
{
    return 3 * std::sin(x / 15) * std::cos(z / 18);
}

class Land3dTest : public ::testing::Test
{
protected:
    SoftwareBackend backend;
    TestLoader      loader{backend};
    LandSettings    small{.distance = 100, .tileSize = 32, .squares = 16};

    static void makeAll(Land& land, Vec3d pos)
    {
        land.update(pos);
        while (land.numLoading() > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            land.update(pos);
        }
    }
    static void run(World3d& world, double seconds)
    {
        for (int i = 0; i < std::lround(seconds * 60); i++) {
            world.update(1 / 60.0);
        }
    }
};

} // namespace

TEST_F(Land3dTest, ThingsLandOnIt)
{
    Land land(loader, hills, GREEN, small);
    makeAll(land, {0, 0, 0});
    World3d world;
    world.addLand(land);
    std::vector<Body3d> crates;
    for (double x : {-70.0, -32.0, 0.0, 15.0, 64.0}) { // three of them are where tiles meet
        for (double z : {-32.0, 7.0, 32.0}) {
            crates.push_back(world.addBox({{x, hills(x, z) + 5, z}, {1, 1, 1}}, 10));
        }
    }
    run(world, 4);
    for (const Body3d& crate : crates) {
        const Vec3d pos = crate.pos();
        EXPECT_NEAR(pos.y, hills(pos.x, pos.z) + 0.5, 0.2);
        EXPECT_NEAR(world.groundBelow(pos).value(), hills(pos.x, pos.z), 0.05);
    }
}

// Where tiles meet, a ball or a crate goes on as if there was nothing
TEST_F(Land3dTest, HasNoBumpsBetweenTiles)
{
    for (double slope : {0.0, -0.1}) {
        Land land(loader, [&](double x, double) { return slope * x; }, GREEN, small);
        makeAll(land, {0, 0, 0});
        World3d world;
        world.addLand(land);
        for (double z : {-32.0, 3.0, 31.8, 64.3}) { // some are on two tiles all the time
            const double above = std::sqrt(1 + slope * slope) * 0.5;
            Body3d       ball = world.addSphere({{-50, slope * -50 + above, z}, 0.5}, 5);
            Object3d     box(Model::box(loader, {1, 1, 1}), {-50, slope * -50 + above, z + 5});
            box.rotation = Rotation::yawPitchRoll(0, 0, std::atan(slope));
            Body3d crate = world.addBox(box, 5);
            crate.setFriction(0);
            for (Body3d body : {ball, crate}) {
                body.setVelocity({14, slope * 14, 0});
            }
            double before = 14;
            for (int i = 0; i < 300; i++) {
                world.update(1 / 60.0);
                for (Vec3d pos : {ball.pos(), crate.pos()}) {
                    ASSERT_NEAR(pos.y - slope * pos.x, above, 0.03) << "slope " << slope << " z " << z << " x " << pos.x;
                }
                ASSERT_GT(crate.velocity().x, before - 0.1) << "slope " << slope << " z " << z << " x " << crate.pos().x;
                before = crate.velocity().x;
            }
            EXPECT_GT(ball.pos().x, -20); // the sides are at -32, 0 and 32
            EXPECT_GT(crate.pos().x, 0);
        }

        // And a player
        const double above = std::sqrt(1 + slope * slope) * 0.3 + 0.6; // a capsule
        Object3d     person(Model::box(loader, {0.6, 1.8, 0.6}), {-50, slope * -50 + above, 32});
        Player3d     player = world.addPlayer(person);
        run(world, 0.5);
        const double height = player.pos().y - slope * player.pos().x;
        for (int i = 0; i < 600; i++) {
            player.walk({6, 0, 0});
            const double x = player.pos().x;
            world.update(1 / 60.0);
            ASSERT_NEAR(player.pos().x - x, 0.1, 0.001) << "x " << x;
            ASSERT_NEAR(player.pos().y - slope * player.pos().x, height, 0.02) << "x " << x;
        }
    }
}

// A real ridge where tiles meet still holds things up
TEST_F(Land3dTest, HasRidgesBetweenTiles)
{
    Land land(loader, [](double x, double) { return 8 - std::abs(x - 32) * 0.7; }, GREEN, small);
    makeAll(land, {0, 0, 0});
    World3d world;
    world.addLand(land);
    Body3d beam = world.addBox({{32, 9, 10}, {6, 0.4, 0.4}}, 10); // it balances for a moment
    Body3d ball = world.addSphere({{32, 8.6, 20}, 0.5}, 10);
    for (int i = 0; i < 60; i++) {
        world.update(1 / 60.0);
        EXPECT_GT(ball.pos().y, 8 - std::abs(ball.pos().x - 32) * 0.7 + 0.4);
        EXPECT_GT(beam.pos().y, 8 - std::abs(beam.pos().x - 32) * 0.7 + 0.1);
    }
}

// It does the same as a landscape without tiles
TEST_F(Land3dTest, IsLikeGround)
{
    const auto low = [](double x, double z) { return hills(x, z) / 4; };
    Object3d   ground(Model::landscape(loader, 256, 256, low, GREEN, 1, 128)); // with the same squares
    World3d    whole;
    whole.addGround(ground);
    Land land(loader, low, GREEN, small);
    makeAll(land, {0, 0, 0});
    World3d tiled;
    tiled.addLand(land);

    for (double z : {3.0, 31.0, 32.3}) {
        const Sphere start{{-60, low(-60, z) + 0.6, z}, 0.5};
        Body3d       a = whole.addSphere(start, 5);
        Body3d       b = tiled.addSphere(start, 5);
        a.setVelocity({14, 0, 0});
        b.setVelocity({14, 0, 0});
        run(whole, 4);
        run(tiled, 4);
        EXPECT_GT(a.pos().x, -30) << "z " << z;
        EXPECT_LT((a.pos() - b.pos()).magnitude(), 0.3) << "z " << z;
    }
}

TEST_F(Land3dTest, ThingsWaitWhereThereIsNoLand)
{
    Land land(loader, hills, GREEN, small);
    World3d world;
    world.addLand(land);
    Body3d   early = world.addBox({{0, 8, 0}, {1, 1, 1}}, 10); // before any of it is there
    Object3d person(Model::box(loader, {0.6, 1.8, 0.6}), {5, 8, 0});
    Player3d player = world.addPlayer(person);
    run(world, 1);
    expectNear(early.pos(), {0, 8, 0});
    expectNear(player.pos(), {5, 8, 0});

    makeAll(land, {0, 0, 0});
    Body3d away = world.addSphere({{300, 5, 0}, 0.5}, 10);
    away.setVelocity({0, 2, 3});
    run(world, 3);
    EXPECT_NEAR(early.pos().y, hills(early.pos().x, early.pos().z) + 0.5, 0.2);
    EXPECT_NEAR(player.pos().y, hills(player.pos().x, player.pos().z) + 0.9, 0.2);
    expectNear(away.pos(), {300, 5, 0});

    makeAll(land, {300, 0, 0}); // it goes on as fast as it was, and the others wait
    world.update(1 / 60.0);
    EXPECT_NEAR(away.velocity().z, 3, 0.01);
    EXPECT_NEAR(away.velocity().y, 2 - 9.8 / 60, 0.02);
    run(world, 3);
    EXPECT_GT(away.pos().y, hills(away.pos().x, away.pos().z) + 0.2);
    EXPECT_LT(away.pos().y, hills(away.pos().x, away.pos().z) + 2);
    const double before = early.pos().y;
    run(world, 2);
    EXPECT_NEAR(early.pos().y, before, 0.02);

    makeAll(land, {0, 0, 0});
    run(world, 2);
    EXPECT_NEAR(early.pos().y, hills(early.pos().x, early.pos().z) + 0.5, 0.2);
}

TEST_F(Land3dTest, NothingFallsThroughHoweverFast)
{
    Land land(loader, hills, GREEN, small);
    land.update({0, 0, 0});
    World3d world;
    world.addLand(land);
    Object3d person(Model::box(loader, {0.6, 1.8, 0.6}), {0, hills(0, 0) + 1, 0});
    Player3d player = world.addPlayer(person);
    Body3d   ball = world.addSphere({{0, 10, 3}, 0.5}, 10);
    ball.setVelocity({60, -40, 20});
    for (int i = 0; i < 600; i++) {
        land.update(player.pos()); // without a pause, so the other threads can hardly keep up
        player.walk({40, 0, 9});
        world.update(1 / 60.0);
        ASSERT_GT(player.pos().y, hills(player.pos().x, player.pos().z) + 0.3) << i;
        ASSERT_GT(ball.pos().y, hills(ball.pos().x, ball.pos().z) - 0.1) << i;
    }
    EXPECT_GT(player.pos().x, 200);
}

TEST_F(Land3dTest, TrunksStopThings)
{
    Land  land(loader, [](double, double) { return 0.0; }, GREEN, small);
    Model tree = Model::box(loader, {2, 6, 2});
    bool  hasTree = true;
    land.onNewTile([&](LandTile& tile) {
        if (hasTree) {
            tile.add(tree, tile.center(), {.trunk = Cuboid{{0, 0, 0}, {1, 6, 1}}});
        }
    });
    makeAll(land, {0, 0, 0});
    World3d world;
    world.addLand(land);
    Body3d ball = world.addSphere({{8, 0.5, 16}, 0.5}, 10); // the trunk is at 16, 16
    ball.setVelocity({10, 0, 0});
    run(world, 2);
    EXPECT_LT(ball.pos().x, 15.1);

    // More things on a tile that is solid already
    land.onNewTile([&](LandTile& tile) { tile.add(tree, tile.center() + Vec3d{0, 0, 8}, {.trunk = Cuboid{{0, 0, 0}, {1, 6, 1}}}); });
    makeAll(land, {0, 0, 0});
    ball.setPos({8, 0.5, 24});
    ball.setVelocity({10, 0, 0});
    run(world, 2);
    EXPECT_LT(ball.pos().x, 15.1);
}

TEST_F(Land3dTest, HidesWhatIsBehindIt)
{
    Land land(loader, [](double x, double) { return std::abs(x - 64) < 5 ? 20.0 : 0.0; }, GREEN, small); // a wall of rock
    makeAll(land, {50, 0, 0});
    World3d world;
    world.addLand(land);
    Body3d front = world.addBox({{40, 0.5, 0}, {1, 1, 1}}, 10);
    Body3d behind = world.addBox({{90, 0.5, 0}, {1, 1, 1}}, 10);
    run(world, 0.1);
    EXPECT_TRUE(world.bodyAt(Ray{{0, 0.6, 0}, {1, 0, 0}}) == front);
    EXPECT_FALSE(world.bodyAt(Ray{{45, 0.6, 0}, {1, 0, 0}}));
    EXPECT_TRUE(world.bodyAt(Ray{{75, 0.6, 0}, {1, 0, 0}}) == behind);
}

TEST_F(Land3dTest, WorksWhenTheLandIsGone)
{
    World3d world;
    Body3d  crate;
    {
        Land land(loader, hills, GREEN, small);
        makeAll(land, {0, 0, 0});
        world.addLand(land);
        crate = world.addBox({{0, 3, 0}, {1, 1, 1}}, 10);
    }
    run(world, 2); // the last of it stays
    EXPECT_NEAR(crate.pos().y, hills(crate.pos().x, crate.pos().z) + 0.5, 0.2);

    Land flat(loader, [](double, double) { return 1.0; }, GREEN, small);
    makeAll(flat, {0, 0, 0});
    world.addLand(flat); // this takes its place
    crate.setPos({0, 5, 0});
    run(world, 2);
    EXPECT_NEAR(crate.pos().y, 1.5, 0.05);
}
