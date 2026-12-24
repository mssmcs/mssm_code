#include "physics2d.h"

#include "game2dfixture.h"

#include "box2d/box2d.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace mssm;
using std::numbers::pi;

namespace {

void run(World2d& world, double seconds)
{
    for (int i = 0; i < std::lround(seconds * 60); i++) {
        world.update(1 / 60.0);
    }
}

// The ground's top is at 100
void addGround(World2d& world)
{
    world.addWall({{-1000, 100}, 2000, 50});
}

} // namespace

TEST(World2dTest, ThingsFallAndLand)
{
    World2d world;
    addGround(world);
    Body2d box = world.addBox(Box{{-10, -110}, 20, 20}, 3);
    EXPECT_NEAR(box.mass(), 3, 1e-5);
    EXPECT_NEAR(box.pos().y, -100, 1e-4);

    run(world, 0.25);
    EXPECT_NEAR(box.velocity().y, 250, 1);
    EXPECT_NEAR(box.pos().y, -100 + 0.5 * 1000 * 0.25 * 0.25, 3);
    EXPECT_FALSE(box.blocked().any());

    run(world, 3);
    EXPECT_NEAR(box.pos().y, 90, 0.6);
    EXPECT_NEAR(box.pos().x, 0, 0.1);
    EXPECT_TRUE(box.blocked().bottom);
    EXPECT_FALSE(box.blocked().top || box.blocked().left || box.blocked().right);
    EXPECT_TRUE(box.isResting());
}

TEST(World2dTest, AnglesAreClockwise)
{
    World2d world({0, 0});
    Body2d box = world.addBox(Box{{0, 0}, 40, 10});
    box.setAngle(pi / 2);
    EXPECT_NEAR(box.angle(), pi / 2, 1e-3);
    EXPECT_TRUE(box.contains({20, 24}));
    EXPECT_FALSE(box.contains({39, 5}));
    box.setAngle(0);
    box.applyImpulse({0, 100}, {40, 5}); // pushes the right end down
    EXPECT_GT(box.spin(), 0);
    EXPECT_NEAR(box.velocity().y, 100, 0.01);
}

TEST(World2dTest, StacksStandAndFallWhenTheirBottomIsGone)
{
    World2d world;
    addGround(world);
    std::vector<Body2d> crates;
    for (int i = 0; i < 8; i++) {
        crates.push_back(world.addBox(Box{{0, 60.0 - 40 * i}, 40, 40}));
    }
    run(world, 4);
    for (int i = 0; i < 8; i++) {
        EXPECT_NEAR(crates[i].pos().y, 80 - 40 * i, 2);
    }
    EXPECT_TRUE(crates[3].touches(crates[4]));
    EXPECT_FALSE(crates[3].touches(crates[5]));
    EXPECT_TRUE(crates[7].isResting());

    crates.erase(crates.begin());
    run(world, 3);
    EXPECT_NEAR(crates.back().pos().y, 80 - 40 * 6, 2);
}

TEST(World2dTest, ABodyStaysUntilItsLastCopyIsGone)
{
    World2d world({0, 0});
    Body2d  first = world.addCircle(Circle{{0, 0}, 10});
    Body2d  second = first;
    EXPECT_TRUE(first == second);
    first = Body2d{};
    EXPECT_FALSE(first);
    EXPECT_TRUE(world.bodyAt({5, 5}) == second);
    second = Body2d{};
    EXPECT_FALSE(world.bodyAt({5, 5}));

    // Bodies can outlive their world
    std::optional<World2d> temporary{std::in_place, Vec2d{0, 0}};
    Body2d last = temporary->addCircle(Circle{{3, 4}, 10});
    temporary.reset();
    EXPECT_NEAR(last.pos().y, 4, 1e-5);
}

TEST(World2dTest, ForcesLastForAWholeUpdate)
{
    World2d world({0, 0});
    Body2d box = world.addBox(Box{{0, 0}, 20, 20}, 2);
    box.applyForce({2 * 300, 0});
    world.update(0.1); // more than one step
    EXPECT_NEAR(box.velocity().x, 30, 0.1);
    world.update(0.1);
    EXPECT_NEAR(box.velocity().x, 30, 0.1);

    // This one holds it up
    World2d heavy;
    Body2d rocket = heavy.addBox(Box{{0, 0}, 20, 20}, 2);
    for (int i = 0; i < 100; i++) {
        rocket.applyForce({0, -1000 * rocket.mass()});
        heavy.update(1 / 30.0);
    }
    EXPECT_NEAR(rocket.pos().y, 10, 0.1);
}

TEST(World2dTest, BounceAndFriction)
{
    World2d world;
    addGround(world);
    Body2d ball = world.addCircle(Circle{{0, 0}, 10});
    Body2d clay = world.addCircle(Circle{{100, 0}, 10});
    ball.setBounce(0.8);
    double highest = 100;
    bool   hasBounced = false;
    for (int i = 0; i < 90; i++) {
        world.update(1 / 60.0);
        hasBounced |= ball.velocity().y < -100;
        if (hasBounced) {
            highest = std::min(highest, ball.pos().y);
        }
    }
    EXPECT_NEAR(highest, 90 - 90 * 0.64, 8);
    EXPECT_NEAR(clay.pos().y, 90, 0.6);

    Body2d ice = world.addBox(Box{{500, 80}, 20, 20});
    Body2d rubber = world.addBox(Box{{400, 80}, 20, 20});
    ice.setFriction(0);
    run(world, 0.2);
    ice.setVelocity({100, 0});
    rubber.setVelocity({100, 0});
    run(world, 1);
    EXPECT_NEAR(ice.velocity().x, 100, 1);
    EXPECT_NEAR(rubber.velocity().x, 0, 1);
}

TEST(World2dTest, HitSpeedIsForOneUpdate)
{
    World2d world({0, 0});
    world.addWall({{100, -50}, 20, 100});
    Body2d ball = world.addCircle(Circle{{0, 0}, 10});
    ball.setVelocity({400, 0});
    double fastest = 0;
    int    hits = 0;
    for (int i = 0; i < 60; i++) {
        world.update(1 / 60.0);
        fastest = std::max(fastest, ball.hitSpeed());
        hits += ball.hitSpeed() > 0;
    }
    EXPECT_NEAR(fastest, 400, 5);
    EXPECT_EQ(hits, 1);
}

TEST(World2dTest, PlayerWalksJumpsAndPushes)
{
    World2d world;
    addGround(world);
    world.addWall({{200, 0}, 20, 100});
    Body2d player = world.addBox(Box{{-10, 60}, 20, 40});
    Body2d crate = world.addBox(Box{{60, 80}, 20, 20}, 0.3);
    player.setCanTurn(false);
    player.setFriction(0);
    run(world, 0.5);
    ASSERT_TRUE(player.blocked().bottom);

    for (int i = 0; i < 180; i++) {
        player.setVelocity({150, player.velocity().y});
        world.update(1 / 60.0);
    }
    EXPECT_NEAR(crate.pos().x, 190, 1); // against the wall
    EXPECT_NEAR(player.pos().x, 170, 2);
    EXPECT_TRUE(player.blocked().right);
    EXPECT_TRUE(crate.blocked().left && crate.blocked().right);
    EXPECT_EQ(player.angle(), 0);

    player.setVelocity({0, -400});
    run(world, 0.1);
    EXPECT_FALSE(player.blocked().bottom);
    run(world, 0.2);
    EXPECT_LT(player.pos().y, 30);
}

TEST(World2dTest, PlatformsPushAndNothingStopsThem)
{
    World2d world;
    Body2d lift = world.addPlatform(Box{{0, 100}, 100, 10});
    Body2d box = world.addBox(Box{{40, 80}, 20, 20}, 1000);
    run(world, 0.5);
    EXPECT_NEAR(lift.pos().y, 105, 1e-3);
    lift.setVelocity({0, -60});
    run(world, 1);
    EXPECT_NEAR(lift.pos().y, 45, 0.5);
    EXPECT_NEAR(box.pos().y, 30, 1);
}

TEST(World2dTest, WallsCanBeLinesAndCanGoAway)
{
    World2d world;
    world.addWall({0, 0}, {300, 300});
    Body2d ball = world.addCircle(Circle{{50, 0}, 10});
    run(world, 0.5);
    EXPECT_GT(ball.pos().x, 60); // it rolled down
    EXPECT_NEAR((ball.pos().x - ball.pos().y) / std::sqrt(2), 10, 1);
    world.clearWalls();
    double x = ball.velocity().x;
    run(world, 0.5);
    EXPECT_NEAR(ball.velocity().x, x, 0.1);
    world.clearWalls(); // nothing left to clear
}

TEST(World2dTest, GravityWakesWhatIsResting)
{
    World2d world;
    addGround(world);
    Body2d box = world.addBox(Box{{0, 80}, 20, 20});
    run(world, 3);
    ASSERT_TRUE(box.isResting());
    world.setGravity({0, -1000});
    run(world, 0.5);
    EXPECT_LT(box.pos().y, 0);
    box.setPos({500, 80});
    EXPECT_NEAR(box.pos().x, 500, 1e-3);
}

TEST(World2dTest, PolygonsTurnAroundTheirCenter)
{
    World2d world({0, 0});
    Body2d triangle = world.addPolygon({{1000, 1000}, {1060, 1000}, {1000, 1030}}, 5);
    EXPECT_NEAR(triangle.pos().x, 1020, 0.01);
    EXPECT_NEAR(triangle.pos().y, 1010, 0.01);
    EXPECT_NEAR(triangle.mass(), 5, 1e-3);
    EXPECT_TRUE(triangle.contains({1005, 1025}));
    EXPECT_FALSE(triangle.contains({1055, 1025}));

    // Counterclockwise is fine too. A dent isn't.
    EXPECT_TRUE(world.addPolygon({{0, 0}, {0, 50}, {50, 50}, {50, 0}}));
    EXPECT_THROW((void)world.addPolygon({{0, 0}, {50, 0}, {10, 10}, {0, 50}}), std::invalid_argument);
    EXPECT_THROW((void)world.addPolygon({{0, 0}, {50, 0}}), std::invalid_argument);
}

TEST(World2dTest, LongAndShortFramesGiveTheSameResult)
{
    std::vector<double> ends;
    for (int framesPerSecond : {30, 60, 144}) {
        World2d world;
        Body2d ball = world.addCircle(Circle{{0, 0}, 10});
        for (int i = 0; i < framesPerSecond; i++) {
            world.update(1.0 / framesPerSecond);
        }
        EXPECT_NEAR(ball.pos().y, 500, 5) << framesPerSecond;
    }
    World2d world;
    Body2d ball = world.addCircle(Circle{{0, 0}, 10});
    world.update(100); // the window was dragged
    EXPECT_LT(ball.pos().y, 20);
    world.update(0);
    world.update(-1);
}

TEST(World2dTest, SaysWhatIsWrong)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    World2d world;
    EXPECT_THROW((void)world.addBox(Box{{0, 0}, 0, 10}), std::invalid_argument);
    EXPECT_THROW((void)world.addBox(Box{{0, nan}, 10, 10}), std::invalid_argument);
    EXPECT_THROW((void)world.addCircle(Circle{{0, 0}, 10}, 0), std::invalid_argument);
    EXPECT_THROW(world.addWall({5, 5}, {5, 5}), std::invalid_argument);
    EXPECT_THROW(world.update(nan), std::invalid_argument);
    EXPECT_THROW((void)Body2d{}.pos(), std::logic_error);
    Body2d box = world.addBox(Box{{0, 0}, 10, 10});
    EXPECT_THROW(box.setVelocity({nan, 0}), std::invalid_argument);
    EXPECT_THROW(box.applyForce({0, nan}), std::invalid_argument);
}

// Box2D's own functions, for a pendulum
TEST(World2dTest, WorksWithJointsFromBox2D)
{
    World2d world;
    Body2d hook = world.addPlatform(Box{{-5, -5}, 10, 10});
    Body2d ball = world.addCircle(Circle{{100, 0}, 10});
    b2DistanceJointDef def = b2DefaultDistanceJointDef();
    def.base.bodyIdA = hook.id();
    def.base.bodyIdB = ball.id();
    def.length = static_cast<float>(100 / World2d::PixelsPerMeter);
    b2CreateDistanceJoint(world.id(), &def);
    double lowest = 0;
    for (int i = 0; i < 60; i++) {
        world.update(1 / 60.0);
        lowest = std::max(lowest, ball.pos().y);
        EXPECT_NEAR(ball.pos().magnitude(), 100, 2);
    }
    EXPECT_NEAR(lowest, 100, 3);
}

// ------------------------------------------------- with sprites, levels and drawing

class Physics2dDrawingTest : public Game2dTest
{
};

TEST_F(Physics2dDrawingTest, SpritesFollowTheirBodies)
{
    Sprite sprite(makeSheet(), {100, 50});
    sprite.scale = 10;
    sprite.angle = 0.5;
    World2d world({0, 0});
    Body2d  box = world.addBox(sprite);
    Body2d  ball = world.addCircle(sprite);
    EXPECT_NEAR(box.angle(), 0.5, 1e-3);
    EXPECT_TRUE(ball.contains({109, 50}));
    EXPECT_FALSE(ball.contains({111, 50}));

    box.setPos({30, 20});
    box.setAngle(-1);
    box.place(sprite);
    EXPECT_NEAR(sprite.pos.x, 30, 1e-4);
    EXPECT_NEAR(sprite.pos.y, 20, 1e-4);
    EXPECT_NEAR(sprite.angle, -1, 1e-3);
}

TEST_F(Physics2dDrawingTest, ThingsSlideOverTheSeamsOfTiles)
{
    TileMap level(makeSheet(), 20, {}, {
        "#..................................#",
        "#..................................#",
        "####################################",
    });
    level.setSolid("#");
    World2d world;
    world.addWalls(level);
    Body2d box = world.addBox(Box{{30, 20}, 20, 20});
    box.setFriction(0);
    run(world, 0.3);
    box.setVelocity({300, 0});
    for (int i = 0; i < 100; i++) {
        world.update(1 / 60.0);
        EXPECT_NEAR(box.angle(), 0, 0.01);
        EXPECT_NEAR(box.velocity().x, 300, 1);
        EXPECT_NEAR(box.pos().y, 30, 0.6);
    }
    run(world, 1);
    EXPECT_NEAR(box.pos().x, 690, 1); // the wall at the end stopped it
}

TEST_F(Physics2dDrawingTest, DrawsShapesWhereTheyAre)
{
    World2d world({0, 0});
    Body2d  box = world.addBox(Box{{10, 5}, 20, 4});
    box.setAngle(pi / 2);
    world.addWall({{0, 25}, 40, 5});
    box.draw(*canvas, TRANSPARENT, RED);
    world.drawWalls(*canvas, GREEN);
    canvas->endFrame();
    EXPECT_EQ(backend.at(20, 14), RED); // it's 4 wide and 20 high now
    EXPECT_EQ(backend.at(20, 0), RED);
    EXPECT_EQ(backend.at(25, 7), BLACK);
    int green = 0;
    for (int y = 23; y < 28; y++) {
        green += backend.at(20, y) == GREEN;
    }
    EXPECT_EQ(green, 1); // only its edge
}
