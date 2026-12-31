#include "expectnear.h"
#include "physics3d.h"
#include "softwarebackend.h"
#include "testloader.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace mssm;
using std::numbers::pi;

namespace {

class Player3dTest : public ::testing::Test
{
protected:
    SoftwareBackend backend;
    TestLoader      loader{backend};
    World3d         world;
    Object3d        hero{Model::box(loader, {0.8, 1.8, 0.8})};

    void run(double seconds, const std::function<void()>& check = [] {})
    {
        for (int i = 0; i < std::lround(seconds * 60); i++) {
            world.update(1 / 60.0);
            check();
        }
    }

    // Its top is at 0
    void addFloor() { world.addWall({{0, -1, 0}, {200, 2, 200}}); }

    Player3d addPlayer(Vec3d pos = {0, 0.9, 0})
    {
        hero.pos = pos;
        return world.addPlayer(hero);
    }

    // Rises toward positive x, and is at 0 at x = 0
    void addSlope(double degrees)
    {
        double steepness = std::tan(degrees * pi / 180);
        world.addGround(Object3d(Model::landscape(loader, 80, 80, [=](double x, double) { return steepness * x; }, GREEN, 1, 40)));
    }
};

} // namespace

TEST_F(Player3dTest, FallsStandsAndWalks)
{
    addFloor();
    Player3d player = addPlayer({0, 3, 0});
    EXPECT_FALSE(player.isStanding());
    run(0.2);
    EXPECT_FALSE(player.isStanding());
    EXPECT_NEAR(player.velocity().y, -1.96, 0.02);
    run(2);
    EXPECT_TRUE(player.isStanding());
    expectNear(player.pos(), {0, 0.9, 0}, 0.03);
    expectNear(player.velocity(), {0, 0, 0}, 1e-3);

    player.walk({3, 5, -4}); // the y doesn't count
    run(2);
    expectNear(player.pos(), {6, 0.9, -8}, 0.03);
    expectNear(player.velocity(), {3, 0, -4}, 0.01);
    player.place(hero);
    expectNear(hero.pos, player.pos());

    player.walk({0, 0, 0});
    run(1);
    expectNear(player.pos(), {6, 0.9, -8}, 0.03);
}

TEST_F(Player3dTest, JumpsOnlyFromTheGround)
{
    addFloor();
    Player3d player = addPlayer();
    run(0.5);
    player.jump(5);
    double highest = 0;
    run(0.5, [&] {
        highest = std::max(highest, player.pos().y);
        player.jump(5); // too late
    });
    EXPECT_NEAR(highest, 0.9 + 25 / (2 * 9.8), 0.08);
    run(1);
    EXPECT_TRUE(player.isStanding());

    // It doesn't stick to a ceiling
    world.addWall({{0, 2.6, 0}, {4, 1, 4}}); // 0.3 above its head
    player.jump(6);
    run(0.4);
    EXPECT_TRUE(player.isStanding());
}

TEST_F(Player3dTest, StandsStillOnASlope)
{
    addSlope(35);
    Player3d player = addPlayer({0, 3, 0});
    run(2);
    EXPECT_TRUE(player.isStanding());
    Vec3d before = player.pos();
    run(20);
    expectNear(player.pos(), before, 0.001);
}

TEST_F(Player3dTest, WalksUpAndDownWithoutHopping)
{
    addSlope(40);
    Player3d player = addPlayer({0, 2, 0});
    run(2);
    double startX = player.pos().x;
    double height = player.pos().y - startX * std::tan(40 * pi / 180);
    for (double direction : {1.0, -1.0}) {
        player.walk({5 * direction, 0, 0});
        run(2, [&] {
            EXPECT_TRUE(player.isStanding());
            EXPECT_NEAR(player.pos().y - player.pos().x * std::tan(40 * pi / 180), height, 0.03);
        });
        EXPECT_NEAR(player.pos().x, direction > 0 ? startX + 10 : startX, 0.2);
    }
}

TEST_F(Player3dTest, StaysOnTheGroundOverHills)
{
    auto hills = [](double x, double z) { return 3 * std::sin(x / 5) * std::cos(z / 6); };
    world.addGround(Object3d(Model::landscape(loader, 80, 80, hills, GREEN, 1, 160)));
    Player3d player = addPlayer({0, hills(0, -28) + 1, -28});
    run(1);
    int    inAir = 0;
    double lowest = 100;
    double highest = 0;
    int    frame = 0;
    run(30, [&] {
        double angle = frame++ * 2 * pi / 1800;
        player.walk({6 * std::cos(angle), 0, 6 * std::sin(angle)});
        inAir += !player.isStanding();
        double feet = player.pos().y - 0.9 - world.groundBelow({player.pos().x, 100, player.pos().z}).value();
        lowest = std::min(lowest, feet);
        highest = std::max(highest, feet);
    });
    EXPECT_EQ(inAir, 0);
    EXPECT_GT(lowest, -0.05);
    EXPECT_LT(highest, 0.2); // round feet are above the ground on a slope
}

TEST_F(Player3dTest, SteepSlopesAreTooSteep)
{
    addSlope(60);
    Player3d player = addPlayer({0, 2, 0});
    player.walk({4, 0, 0});
    run(1);
    double before = player.pos().y;
    run(1);
    EXPECT_FALSE(player.isStanding());
    EXPECT_LT(player.pos().y, before - 1);
}

TEST_F(Player3dTest, ClimbsStepsButNotWalls)
{
    addFloor();
    for (int i = 0; i < 8; i++) {
        double top = 0.25 * (i + 1);
        world.addWall({{2 + 0.4 * i + 5, top / 2, 0}, {10, top, 4}}); // steps of 0.25, 0.4 apart
    }
    Player3d player = addPlayer();
    player.walk({3, 0, 0});
    run(3);
    EXPECT_NEAR(player.pos().y, 2 + 0.9, 0.05);
    player.walk({-3, 0, 0}); // down again
    int inAir = 0;
    run(3, [&] { inAir += !player.isStanding(); });
    EXPECT_EQ(inAir, 0);
    EXPECT_NEAR(player.pos().y, 0.9, 0.05);

    for (double higher : {0.05, -0.05}) {
        for (double limit : {0.2, 0.3, 0.5}) {
            world.clearWalls();
            addFloor();
            world.addWall({{5, 0, 0}, {4, 2 * (limit + higher), 4}});
            player.setPos({0, 0.92, 0});
            player.setStepHeight(limit);
            player.walk({3, 0, 0});
            run(1.5);
            EXPECT_NEAR(player.pos().y, 0.9 + (higher > 0 ? 0 : limit + higher), 0.1) << limit << " " << higher;
        }
    }
    world.clearWalls();
    addFloor();
    world.addWall({{7, 0.5, 0}, {10, 1, 4}});
    player.setPos({0, 0.92, 0});
    player.walk({3, 0, 0});
    run(3);
    EXPECT_NEAR(player.pos().y, 0.9, 0.05);
    EXPECT_NEAR(player.pos().x, 2 - 0.4, 0.05);
    EXPECT_NEAR(player.velocity().x, 0, 0.01);
}

TEST_F(Player3dTest, ClimbsStairsAtAnySpeedAngleAndFrameRate)
{
    for (double speed : {1.5, 5.0, 10.0}) {
        for (double angle : {0.0, 0.7}) {
            for (int perSecond : {30, 60, 200}) {
                world.clearWalls();
                addFloor();
                for (int i = 0; i < 6; i++) {
                    double top = 0.28 * (i + 1);
                    world.addWall({{2 + 0.3 * i + 10, top / 2, 0}, {20, top, 60}});
                }
                Player3d player = addPlayer();
                player.walk({speed * std::cos(angle), 0, speed * std::sin(angle)});
                for (int i = 0; i < perSecond * 7 / speed; i++) {
                    world.update(1.0 / perSecond);
                }
                EXPECT_NEAR(player.pos().y, 0.9 + 6 * 0.28, 0.05) << speed << " m/s, " << angle << ", " << perSecond << " fps";
            }
        }
    }
}

TEST_F(Player3dTest, SlidesAlongWalls)
{
    addFloor();
    world.addWall({{2, 1, 0}, {1, 4, 40}});
    Player3d player = addPlayer();
    player.walk({4, 0, 4});
    run(2);
    EXPECT_NEAR(player.pos().x, 1.5 - 0.4, 0.05);
    EXPECT_NEAR(player.pos().z, 8, 0.1);
}

TEST_F(Player3dTest, PushesWhatIsNotTooHeavy)
{
    addFloor();
    auto push = [&](double mass, double strength) {
        Player3d player = addPlayer();
        player.setStrength(strength);
        Body3d crate = world.addBox({{1.5, 0.5, 0}, {1, 1, 1}}, mass);
        player.walk({3, 0, 0});
        run(3);
        EXPECT_LT(player.pos().x + 0.4, crate.pos().x - 0.4) << mass << " kg";
        return crate.pos().x - 1.5;
    };
    EXPECT_GT(push(10, 300), 4);
    EXPECT_GT(push(40, 300), 1);
    EXPECT_NEAR(push(200, 300), 0, 0.05);
    EXPECT_GT(push(200, 3000), 2);
}

TEST_F(Player3dTest, HeavyThingsPushItAndLightOnesBounceOff)
{
    World3d space({0, 0, 0});
    auto    hit = [&](double mass) {
        hero.pos = {0, 0, 0};
        Player3d player = space.addPlayer(hero);
        Body3d   ball = space.addSphere({{-3, 0, 0}, 0.5}, mass);
        ball.setVelocity({5, 0, 0});
        bool touched = false;
        for (int i = 0; i < 90; i++) {
            space.update(1 / 60.0);
            touched |= player.touches(ball);
        }
        EXPECT_TRUE(touched) << mass << " kg";
        EXPECT_LT(ball.pos().x, player.pos().x - 0.7);
        return player.pos().x;
    };
    EXPECT_NEAR(hit(1), 0, 0.1);
    EXPECT_GT(hit(500), 2);
}

TEST_F(Player3dTest, AHeavyThingCantPushItThroughAWall)
{
    addFloor();
    world.addWall({{1, 2, 0}, {1, 4, 20}});
    Player3d player = addPlayer({0, 0.9, 0});
    Body3d   block = world.addBox({{-3, 1, 0}, {2, 2, 2}}, 2000);
    block.setFriction(0);
    block.setVelocity({4, 0, 0});
    run(3, [&] {
        EXPECT_LT(player.pos().x, 0.2);
        EXPECT_GT(player.pos().y, 0.8);
    });
}

TEST_F(Player3dTest, SurvivesAPileOfThings)
{
    auto hills = [](double x, double z) { return 2 * std::sin(x / 5) * std::cos(z / 6); };
    world.addGround(Object3d(Model::landscape(loader, 60, 60, hills, GREEN, 1, 60)));
    std::vector<Body3d> things;
    for (int i = 0; i < 150; i++) {
        Vec3d pos{i % 10 - 4.5, 3.0 + i / 50, (i / 10) % 5 - 2.0};
        things.push_back(i % 3 ? world.addBox({pos, {0.9, 0.9, 0.9}}, i % 2 ? 10 : 200) : world.addSphere({pos, 0.45}, 30));
    }
    Player3d player = addPlayer({0, 7, 0});
    int      frame = 0;
    run(20, [&] {
        double angle = 0.02 * frame++;
        player.walk({5 * std::cos(angle), 0, 5 * std::sin(1.7 * angle)});
        player.jump(4);
        Vec3d pos = player.pos();
        auto  ground = world.groundBelow({pos.x, 100, pos.z});
        ASSERT_TRUE(ground.has_value());
        EXPECT_GT(pos.y - 0.9, *ground - 0.1);
        EXPECT_LT(player.velocity().magnitude(), 30);
    });
}

TEST_F(Player3dTest, RidesOnPlatforms)
{
    Body3d   lift = world.addPlatform({{0, -0.5, 0}, {4, 1, 4}});
    Player3d player = addPlayer();
    run(0.5);
    lift.setVelocity({2, 1, 0});
    int inAir = 0;
    run(2, [&] { inAir += !player.isStanding(); });
    EXPECT_EQ(inAir, 0);
    expectNear(player.pos(), {4, 0.9 + 2, 0}, 0.06);
    EXPECT_TRUE(player.touches(lift));

    player.jump(4); // it keeps the speed of the lift, so it lands on it again
    run(1.5);
    EXPECT_TRUE(player.isStanding());
    EXPECT_NEAR(player.pos().x - lift.pos().x, 0, 0.1);

    lift.setVelocity({0, -3, 0}); // and down
    inAir = 0;
    run(2, [&] { inAir += !player.isStanding(); });
    EXPECT_EQ(inAir, 0);
}

TEST_F(Player3dTest, FallsWhenTheGroundIsGone)
{
    addFloor();
    Body3d   crate = world.addBox({{0, 0.5, 0}, {1, 1, 1}}, 100);
    Player3d player = addPlayer({0, 1.9, 0});
    run(1);
    EXPECT_TRUE(player.isStanding());
    EXPECT_NEAR(player.pos().y, 1.9, 0.05);
    crate = {};
    run(1);
    EXPECT_NEAR(player.pos().y, 0.9, 0.03);

    // And what rests on the player falls when that leaves
    Body3d plank = world.addBox({{0, 2, 0}, {2, 0.1, 2}}, 5);
    plank.setCanTurn(false);
    run(3);
    EXPECT_NEAR(plank.pos().y, 1.85, 0.05);
    player = {};
    run(1);
    EXPECT_NEAR(plank.pos().y, 0.05, 0.03);
}

TEST_F(Player3dTest, CanBeThrownAndMoved)
{
    addFloor();
    Player3d player = addPlayer();
    run(0.5);
    player.launch({3, 8, 0});
    run(1);
    expectNear(player.pos(), {3, 0.9 + 8 - 4.9, 0}, 0.15);
    run(2);
    EXPECT_TRUE(player.isStanding());
    double x = player.pos().x;
    EXPECT_NEAR(x, 3 * 2 * 8 / 9.8, 0.2);
    run(1);
    EXPECT_NEAR(player.pos().x, x, 0.01);

    player.setPos({-5, 10, 2});
    expectNear(player.pos(), {-5, 10, 2});
    EXPECT_FALSE(player.isStanding());
    run(3);
    expectNear(player.pos(), {-5, 0.9, 2}, 0.03);
}

TEST_F(Player3dTest, RaysFromItsEyesGoThroughIt)
{
    addFloor();
    Player3d player = addPlayer();
    Body3d   crate = world.addBox({{0, 1, -5}, {1, 2, 1}});
    EXPECT_EQ(world.bodyAt({{0, 1.5, 0}, {0, 0, -1}}), crate);
}

TEST_F(Player3dTest, PlayersStopEachOther)
{
    addFloor();
    Player3d left = addPlayer({-3, 0.9, 0});
    Player3d right = addPlayer({3, 0.9, 0});
    left.walk({3, 0, 0});
    right.walk({-3, 0, 0});
    run(3);
    EXPECT_GT(right.pos().x - left.pos().x, 0.75);
}

TEST_F(Player3dTest, LongAndShortFramesGiveTheSameResult)
{
    addFloor();
    world.addWall({{6, 0.1, 0}, {4, 0.2, 4}});
    std::vector<Vec3d> ends;
    for (int perSecond : {20, 60, 240}) {
        Player3d player = addPlayer();
        player.walk({3, 0, 0});
        for (int i = 0; i < perSecond * 2; i++) {
            world.update(1.0 / perSecond);
        }
        ends.push_back(player.pos());
    }
    expectNear(ends[0], {6, 1.1, 0}, 0.1);
    expectNear(ends[1], ends[0], 0.05);
    expectNear(ends[2], ends[0], 0.05);
}

TEST_F(Player3dTest, SaysWhatIsWrong)
{
    double   nan = std::numeric_limits<double>::quiet_NaN();
    Player3d empty;
    EXPECT_FALSE(empty);
    EXPECT_THROW(empty.pos(), std::logic_error);
    Player3d player = addPlayer();
    EXPECT_TRUE(player);
    EXPECT_THROW(player.walk({nan, 0, 0}), std::invalid_argument);
    EXPECT_THROW(player.jump(nan), std::invalid_argument);
    EXPECT_THROW(player.setPos({0, nan, 0}), std::invalid_argument);
    EXPECT_THROW(player.touches(Body3d{}), std::logic_error);
    EXPECT_THROW((void)world.addPlayer(hero, 0), std::invalid_argument);
    hero.scale = 0;
    EXPECT_THROW((void)world.addPlayer(hero), std::invalid_argument);
}
