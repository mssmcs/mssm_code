#include "expectnear.h"
#include "physics3d.h"
#include "softwarebackend.h"
#include "testloader.h"

#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace mssm;
using std::numbers::pi;

namespace {

class World3dTest : public ::testing::Test
{
protected:
    SoftwareBackend backend;
    TestLoader      loader{backend};
    World3d         world;

    static void run(World3d& world, double seconds)
    {
        for (int i = 0; i < std::lround(seconds * 60); i++) {
            world.update(1 / 60.0);
        }
    }
    void run(double seconds) { run(world, seconds); }

    // Its top is at 0
    static void addFloor(World3d& world) { world.addWall({{0, -1, 0}, {100, 2, 100}}); }

    Object3d box(Vec3d size, Vec3d pos = {0, 0, 0}) { return Object3d(Model::box(loader, size), pos); }
};

const Cuboid Crate{{0, 0.5, 0}, {1, 1, 1}};

} // namespace

TEST_F(World3dTest, ThingsFallAndLand)
{
    addFloor(world);
    Body3d crate = world.addBox({{0, 10, 0}, {1, 1, 1}}, 20);
    EXPECT_NEAR(crate.mass(), 20, 1e-4);
    expectNear(crate.pos(), {0, 10, 0});

    run(0.5);
    EXPECT_NEAR(crate.velocity().y, -4.9, 0.01);
    EXPECT_NEAR(crate.pos().y, 10 - 0.5 * 9.8 * 0.25, 0.05);
    EXPECT_FALSE(crate.blocked().any());

    run(3);
    EXPECT_NEAR(crate.pos().y, 0.5, 0.03);
    EXPECT_NEAR(crate.pos().x, 0, 0.01);
    Sides3d sides = crate.blocked();
    EXPECT_TRUE(sides.bottom);
    EXPECT_FALSE(sides.top || sides.left || sides.right || sides.front || sides.back);
    EXPECT_TRUE(crate.isResting());
}

TEST_F(World3dTest, BodiesAreWhereTheirObjectsAre)
{
    Object3d plank = box({4, 0.2, 1}, {1, 2, 3});
    plank.rotation = Rotation::yawPitchRoll(0.5, 0.3, -0.2);
    plank.scale = 2;
    World3d space({0, 0, 0});
    Body3d  body = space.addBox(plank, 5);
    run(space, 0.2);

    Object3d placed = box({4, 0.2, 1});
    body.place(placed);
    expectNear(placed.pos, plank.pos);
    expectNear(placed.forward(), plank.forward());
    expectNear(placed.up(), plank.up());

    // 8 long, along the plank
    Vec3d away = plank.forward() * 10;
    EXPECT_TRUE(space.bodyAt({plank.pos + plank.right() * 3.9 + away, away * -1}) == body);
    EXPECT_FALSE(space.bodyAt({plank.pos + plank.right() * 4.1 + away, away * -1}));

    body.setPos({0, 0, 0});
    body.setRotation(Rotation::yawPitchRoll(pi / 2, 0));
    expectNear(body.rotation() * Vec3d{0, 0, -1}, {-1, 0, 0});
}

TEST_F(World3dTest, SpinIsCounterclockwise)
{
    World3d space({0, 0, 0});
    Body3d  crate = space.addBox(Crate);
    crate.setSpin({0, 1, 0});
    run(space, 0.5);
    EXPECT_NEAR(crate.rotation().yaw(), 0.5, 0.02); // turns left

    // Pushing the right side away from the camera turns it left too
    Body3d other = space.addBox({{10, 0, 0}, {1, 1, 1}}, 2);
    other.applyImpulse({0, 0, -4}, {10.5, 0, 0});
    EXPECT_GT(other.spin().y, 0.1);
    EXPECT_NEAR(other.velocity().z, -2, 1e-4);
}

TEST_F(World3dTest, StacksStandAndFallWhenTheirBottomIsGone)
{
    addFloor(world);
    std::vector<Body3d> crates;
    for (int i = 0; i < 6; i++) {
        crates.push_back(world.addBox({{0, 0.5 + i, 0}, {1, 1, 1}}, 20));
    }
    run(4);
    for (int i = 0; i < 6; i++) {
        EXPECT_NEAR(crates[i].pos().y, 0.5 + i, 0.1);
    }
    EXPECT_TRUE(crates[2].touches(crates[3]));
    EXPECT_FALSE(crates[2].touches(crates[4]));
    EXPECT_TRUE(crates[5].isResting());

    crates.erase(crates.begin());
    EXPECT_FALSE(crates[0].isResting());
    run(3);
    EXPECT_NEAR(crates.back().pos().y, 4.5, 0.1);
}

TEST_F(World3dTest, ABodyStaysUntilItsLastCopyIsGone)
{
    World3d space({0, 0, 0});
    Ray     ray{{0, 0, 10}, {0, 0, -1}};
    Body3d  first = space.addSphere({{0, 0, 0}, 1});
    Body3d  second = first;
    EXPECT_TRUE(first == second);
    first = Body3d{};
    EXPECT_FALSE(first);
    EXPECT_TRUE(space.bodyAt(ray) == second);
    second = Body3d{};
    EXPECT_FALSE(space.bodyAt(ray));

    // Bodies can outlive their world
    std::optional<World3d> temporary{std::in_place};
    addFloor(*temporary);
    Body3d last = temporary->addSphere({{3, 4, 5}, 1});
    temporary.reset();
    EXPECT_NEAR(last.pos().y, 4, 1e-5);
    EXPECT_FALSE(last.touches(space.addBox(Crate)));
}

TEST_F(World3dTest, CylindersRollAndBoxesDont)
{
    // A ramp that goes down to the right by 15 degrees
    Object3d ramp = box({60, 1, 20});
    ramp.rollRight(15 * pi / 180);
    world.addWall(ramp);
    Vec3d up = ramp.up();

    Object3d barrel(Model::cylinder(loader, 0.5, 1.2), ramp.up() * 1.02 + ramp.right() * -20);
    barrel.rotation = Rotation::yawPitchRoll(0, pi / 2); // it lies on its side
    Body3d rolling = world.addCylinder(barrel, 50);
    Object3d crateObject = box({1, 1, 1}, up * 1.01 + Vec3d{0, 0, 5});
    crateObject.rotation = ramp.rotation;
    Body3d sliding = world.addBox(crateObject, 50);

    run(3);
    double distance = dot(rolling.pos() - barrel.pos, ramp.right());
    // A solid cylinder gets 2/3 as fast as something that slides without friction
    EXPECT_NEAR(distance, 0.5 * 9.8 * std::sin(15 * pi / 180) * 2 / 3 * 9, 1.2);
    EXPECT_NEAR(rolling.pos().z, 0, 0.1);
    EXPECT_NEAR(-rolling.spin().z * 0.5, rolling.velocity().magnitude(), 0.2); // it doesn't slip
    expectNear(sliding.pos(), crateObject.pos, 0.05);
}

TEST_F(World3dTest, ABallStopsSomeDay)
{
    addFloor(world);
    Body3d ball = world.addSphere({{0, 0.5, 0}, 0.5});
    ball.setVelocity({2, 0, 0});
    run(2);
    EXPECT_GT(ball.velocity().x, 0.5);
    run(30);
    EXPECT_TRUE(ball.isResting());
}

TEST_F(World3dTest, ForcesLastForAWholeUpdate)
{
    World3d space({0, 0, 0});
    Body3d  crate = space.addBox(Crate, 2);
    crate.applyForce({2 * 3, 0, 0});
    space.update(0.1); // more than one step
    EXPECT_NEAR(crate.velocity().x, 0.3, 0.001);
    space.update(0.1);
    EXPECT_NEAR(crate.velocity().x, 0.3, 0.001);

    // This one holds it up
    Body3d rocket = world.addBox({{0, 10, 0}, {1, 1, 1}}, 20);
    for (int i = 0; i < 100; i++) {
        rocket.applyForce({0, 9.8 * rocket.mass(), 0});
        world.update(1 / 30.0);
    }
    EXPECT_NEAR(rocket.pos().y, 10, 0.01);
}

TEST_F(World3dTest, BounceFrictionAndGravityScale)
{
    addFloor(world);
    Body3d ball = world.addSphere({{0, 4.5, 0}, 0.5});
    Body3d clay = world.addSphere({{5, 4.5, 0}, 0.5});
    Body3d balloon = world.addSphere({{10, 4.5, 0}, 0.5});
    ball.setBounce(0.8);
    balloon.setGravityScale(0);
    double highest = 0;
    bool   hasBounced = false;
    for (int i = 0; i < 100; i++) {
        world.update(1 / 60.0);
        hasBounced |= ball.velocity().y > 1;
        if (hasBounced) {
            highest = std::max(highest, ball.pos().y);
        }
    }
    EXPECT_NEAR(highest, 0.5 + 4 * 0.64, 0.3);
    EXPECT_NEAR(clay.pos().y, 0.5, 0.03);
    EXPECT_NEAR(balloon.pos().y, 4.5, 1e-4);

    Body3d ice = world.addBox({{0, 0.5, 10}, {1, 1, 1}});
    Body3d rubber = world.addBox({{0, 0.5, 20}, {1, 1, 1}});
    ice.setFriction(0);
    run(0.2);
    ice.setVelocity({3, 0, 0});
    rubber.setVelocity({3, 0, 0});
    run(1);
    EXPECT_NEAR(ice.velocity().x, 3, 0.05);
    EXPECT_NEAR(rubber.velocity().x, 0, 0.05);
}

TEST_F(World3dTest, HitSpeedIsForOneUpdate)
{
    World3d space({0, 0, 0});
    space.addWall({{10, 0, 0}, {2, 10, 10}});
    Body3d ball = space.addSphere({{0, 0, 0}, 0.5});
    ball.setVelocity({12, 0, 0});
    double fastest = 0;
    int    hits = 0;
    for (int i = 0; i < 90; i++) {
        space.update(1 / 60.0);
        fastest = std::max(fastest, ball.hitSpeed());
        hits += ball.hitSpeed() > 0.01;
    }
    EXPECT_NEAR(fastest, 12, 0.1);
    EXPECT_EQ(hits, 1);
}

TEST_F(World3dTest, FastThingsDontGoThroughWalls)
{
    World3d space({0, 0, 0});
    space.addWall({{10, 0, 0}, {0.1, 10, 10}});
    Body3d ball = space.addSphere({{0, 0, 0}, 0.1});
    ball.setVelocity({400, 0, 0}); // more than 6 m in a step
    run(space, 1);
    EXPECT_LT(ball.pos().x, 10);
}

TEST_F(World3dTest, SomethingThatCantTurnStaysUpright)
{
    addFloor(world);
    Body3d pillar = world.addBox({{0, 1, 0}, {0.3, 2, 0.3}}, 10);
    Body3d person = world.addBox({{5, 1, 0}, {0.3, 2, 0.3}}, 10);
    person.setCanTurn(false);
    EXPECT_NEAR(person.mass(), 10, 1e-4);
    for (Body3d body : {pillar, person}) {
        body.applyImpulse({15, 0, 0}, body.pos() + Vec3d{0, 0.9, 0});
    }
    run(2);
    EXPECT_LT(pillar.pos().y, 0.5);
    EXPECT_NEAR(person.pos().y, 1, 0.03);
    EXPECT_TRUE(person.blocked().bottom);

    person.setCanTurn(true);
    person.applyImpulse({15, 0, 0}, person.pos() + Vec3d{0, 0.9, 0});
    run(2);
    EXPECT_LT(person.pos().y, 0.5);
}

TEST_F(World3dTest, SidesAreDirectionsInTheWorld)
{
    World3d space({0, 0, 0});
    Body3d  crate = space.addBox({{0, 0, 0}, {1, 1, 1}});
    crate.setRotation(Rotation::yawPitchRoll(pi / 2, 0));
    space.addWall({{1, 0, 0}, {1, 1, 1}});
    EXPECT_TRUE(crate.blocked().right);
    EXPECT_FALSE(crate.blocked().left);
    space.clearWalls();
    space.addWall({{0, 0, -1}, {1, 1, 1}});
    space.addWall({{0, 1, 0}, {1, 1, 1}});
    Sides3d sides = crate.blocked();
    EXPECT_TRUE(sides.front && sides.top);
    EXPECT_FALSE(sides.back || sides.bottom || sides.right || sides.left);
}

TEST_F(World3dTest, PlatformsPushAndNothingStopsThem)
{
    Body3d lift = world.addPlatform({{0, 0, 0}, {4, 0.5, 4}});
    Body3d crate = world.addBox({{0, 0.75, 0}, {1, 1, 1}}, 5000);
    EXPECT_EQ(lift.mass(), 0);
    run(1);
    expectNear(lift.pos(), {0, 0, 0});
    lift.setVelocity({0, 2, 0});
    run(1);
    EXPECT_NEAR(lift.pos().y, 2, 0.01);
    EXPECT_NEAR(crate.pos().y, 2.75, 0.05);
    lift.setCanTurn(false); // these don't matter for it
    lift.setGravityScale(1);
}

TEST_F(World3dTest, RollsOnHillsAndStaysOnThem)
{
    auto     bowl = [](double x, double z) { return 0.02 * (x * x + z * z); };
    Object3d ground(Model::landscape(loader, 80, 80, bowl, GREEN, 1, 80), {5, -3, 0});
    world.addGround(ground);
    EXPECT_NEAR(world.groundBelow({5, 100, 0}).value(), -3, 1e-3);
    EXPECT_NEAR(world.groundBelow({15, 100, 0}).value(), -1, 1e-3);
    EXPECT_FALSE(world.groundBelow({5, -4, 0}));
    EXPECT_FALSE(world.groundBelow({100, 100, 0}));

    // They roll to the bottom from everywhere
    std::vector<Body3d> balls;
    for (int i = 0; i < 12; i++) {
        double angle = i * pi / 6;
        double x = 5 + 25 * std::cos(angle);
        double z = 25 * std::sin(angle);
        balls.push_back(world.addSphere({{x, world.groundBelow({x, 100, z}).value() + 0.6, z}, 0.5}, 5));
    }
    double lowest = 0; // compared to the ground
    for (int i = 0; i < 60 * 60; i++) {
        world.update(1 / 60.0);
        for (const Body3d& ball : balls) {
            Vec3d pos = ball.pos();
            lowest = std::min(lowest, pos.y - 0.5 - (bowl(pos.x - 5, pos.z) - 3));
        }
    }
    EXPECT_GT(lowest, -0.1);
    for (const Body3d& ball : balls) {
        EXPECT_LT(std::hypot(ball.pos().x - 5, ball.pos().z), 4);
    }

    world.clearWalls();
    EXPECT_FALSE(world.groundBelow({5, 100, 0}));
    run(1);
    EXPECT_LT(balls[0].pos().y, -5);
}

TEST_F(World3dTest, CopiesAreTurnedWalls)
{
    World3d space({0, 0, 0});
    // Its middle is 1 above its position
    Triangles shape = boxTriangles({4, 0.5, 0.5}, WHITE);
    for (auto& vertex : shape.vertices) {
        vertex.pos.y += 1;
    }
    Model       plank = Model::fromTriangles(loader, shape).turned(pi / 2); // now it's long in z
    ModelCopies planks(plank);
    planks.add({0, 0, 0});
    planks.add({20, 0, 0}, Rotation::yawPitchRoll(pi / 4, 0), 2);
    planks.add({40, 0, 0}, Rotation::yawPitchRoll(0, 0, pi / 2)); // its middle is to the right
    space.addWalls(planks);

    auto isInside = [&](Vec3d pos) {
        Body3d probe = space.addSphere({pos, 0.02});
        return probe.blocked().any();
    };
    EXPECT_TRUE(isInside({0, 1, 1.9}));
    EXPECT_FALSE(isInside({1.5, 1, 0}));
    EXPECT_TRUE(isInside({20 + 2.6, 2, 2.6}));
    EXPECT_FALSE(isInside({20 - 2.6, 2, 2.6}));
    EXPECT_TRUE(isInside({41, 0, 1.9}));
    EXPECT_FALSE(isInside({40, 1, 0}));

    space.clearWalls();
    space.addWalls(planks, {{0, 1, 0}, {0.5, 0.5, 1}});
    EXPECT_TRUE(isInside({0, 1, 0.4}));
    EXPECT_FALSE(isInside({0, 1, 1}));
}

TEST_F(World3dTest, GravityWakesWhatIsResting)
{
    addFloor(world);
    Body3d crate = world.addBox(Crate);
    run(3);
    ASSERT_TRUE(crate.isResting());
    world.setGravity({0, 10, 0});
    run(0.5);
    EXPECT_GT(crate.pos().y, 1);
}

TEST_F(World3dTest, LongAndShortFramesGiveTheSameResult)
{
    for (int framesPerSecond : {30, 60, 144}) {
        World3d falling;
        Body3d  ball = falling.addSphere({{0, 0, 0}, 0.5});
        for (int i = 0; i < framesPerSecond; i++) {
            falling.update(1.0 / framesPerSecond);
        }
        EXPECT_NEAR(ball.pos().y, -4.9, 0.1) << framesPerSecond;
    }
    Body3d ball = world.addSphere({{0, 0, 0}, 0.5});
    world.update(100); // the window was dragged
    EXPECT_GT(ball.pos().y, -0.2);
    world.update(0);
    world.update(-1);
}

TEST_F(World3dTest, SaysWhatIsWrong)
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_THROW((void)world.addBox({{0, 0, 0}, {1, 0, 1}}), std::invalid_argument);
    EXPECT_THROW((void)world.addBox({{0, nan, 0}, {1, 1, 1}}), std::invalid_argument);
    EXPECT_THROW((void)world.addSphere({{0, 0, 0}, 1}, 0), std::invalid_argument);
    EXPECT_THROW((void)world.addSphere({{0, 0, 0}, -1}), std::invalid_argument);
    EXPECT_THROW(world.addWall({{0, 0, 0}, {1, 1, nan}}), std::invalid_argument);
    EXPECT_THROW(world.update(nan), std::invalid_argument);
    EXPECT_THROW((void)Body3d{}.pos(), std::logic_error);
    Body3d crate = world.addBox(Crate);
    EXPECT_THROW(crate.setVelocity({nan, 0, 0}), std::invalid_argument);
    EXPECT_THROW(crate.applyForce({0, nan, 0}), std::invalid_argument);
}
