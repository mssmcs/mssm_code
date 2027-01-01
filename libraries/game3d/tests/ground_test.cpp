#include "expectnear.h"
#include "ground.h"
#include "object3d.h"
#include "softwarebackend.h"
#include "stb_image_write.h"
#include "testloader.h"
#include "walls.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <numbers>
#include <stdexcept>

using namespace mssm;
using std::numbers::pi;
namespace fs = std::filesystem;

namespace {

double degrees(double angle)
{
    return angle * pi / 180;
}

class GroundTest : public ::testing::Test
{
protected:
    SoftwareBackend backend;
    TestLoader loader{backend};
    Walls walls;
    Cuboid player{{0, 1, 0}, {0.6, 2, 0.6}};
    double speedDown{0};

    // From -size/2 to size/2, with squares of 1
    Object3d landscape(const std::function<double(double x, double z)>& height, int size = 40)
    {
        TriangularMesh<Vertex3dUV> mesh;
        for (int row = 0; row <= size; row++) {
            for (int column = 0; column <= size; column++) {
                double x = column - size / 2.0;
                double z = row - size / 2.0;
                mesh.vertices.push_back(Vertex3dUV{Vec3d{x, height(x, z), z}, Vec3d{0, 1, 0}, WHITE, Vec2f{0, 0}});
                if (row < size && column < size) {
                    uint32_t corner = row * (size + 1) + column;
                    uint32_t below = corner + size + 1;
                    mesh.indices.insert(mesh.indices.end(), {corner, below, corner + 1, corner + 1, below, below + 1});
                }
            }
        }
        return Object3d(Model::fromTriangles(loader, mesh));
    }

    // Straight between the corners
    Object3d slope(double angle) { return landscape([=](double x, double) { return x * std::tan(angle); }); }

    double feet() const { return player.center.y - player.size.y / 2; }

    // One frame of a game with gravity
    Sides3d walk(Vec3d velocity, double seconds = 1 / 60.0)
    {
        speedDown += 25 * seconds;
        auto stopped = move(player, Vec3d{velocity.x, velocity.y - speedDown, velocity.z} * seconds, walls);
        if (stopped.bottom) {
            speedDown = 0;
        }
        return stopped;
    }
};

} // namespace

TEST_F(GroundTest, KnowsHowHighItIs)
{
    walls.addGround(landscape([](double x, double z) { return 0.25 * x - 0.5 * z; }));
    EXPECT_NEAR(walls.groundBelow({3.3, 100, 1.7}).value(), 0.825 - 0.85, 1e-5);
    EXPECT_NEAR(walls.groundBelow({-20, 100, 20}).value(), -15, 1e-5); // a corner
    EXPECT_FALSE(walls.groundBelow({3.3, -0.1, 1.7})); // it's above that
    EXPECT_FALSE(walls.groundBelow({21, 100, 0}));
    EXPECT_EQ(walls.size(), 0u);
    walls.clear();
    EXPECT_FALSE(walls.groundBelow({0, 100, 0}));
}

TEST_F(GroundTest, IsWhereItsObjectIs)
{
    auto ground = landscape([](double x, double) { return x; });
    ground.pos = {100, 10, 0};
    ground.scale = 2;
    ground.turnLeft(pi / 2); // positive x is toward negative z then
    walls.addGround(ground);
    EXPECT_NEAR(walls.groundBelow({100, 100, 0}).value(), 10, 1e-5);
    EXPECT_NEAR(walls.groundBelow({103, 100, -4}).value(), 14, 1e-5);
    ground.pos = {0, 0, 0}; // that doesn't change the walls
    EXPECT_NEAR(walls.groundBelow({103, 100, -4}).value(), 14, 1e-5);
}

TEST_F(GroundTest, ModelCanBeTurnedToo)
{
    TriangularMesh<Vertex3dUV> mesh;
    for (Vec3d pos : {Vec3d{0, 0, 0}, Vec3d{0, 0, 4}, Vec3d{4, 4, 0}}) {
        mesh.vertices.push_back(Vertex3dUV{pos, Vec3d{0, 1, 0}, WHITE, Vec2f{0, 0}});
    }
    mesh.indices = {0, 1, 2};
    walls.addGround(Object3d(Model::fromTriangles(loader, mesh).turned(pi)));
    EXPECT_NEAR(walls.groundBelow({-1, 10, -1}).value(), 1, 1e-5);
    EXPECT_FALSE(walls.groundBelow({1, 10, 1}));
}

TEST_F(GroundTest, CanComeFromAFunction)
{
    auto hills = [](double x, double z) { return 5 * std::sin(x / 40) * std::cos(z / 50); };
    Object3d ground(Model::landscape(loader, 200, 100, hills, GREEN));
    EXPECT_NEAR(ground.size().x, 200, 1e-4);
    EXPECT_NEAR(ground.size().z, 100, 1e-4);
    walls.addGround(ground);
    for (double x : {-99.0, -31.2, 0.0, 57.7}) {
        for (double z : {-49.0, 3.3, 28.1}) {
            EXPECT_NEAR(walls.groundBelow({x, 100, z}).value(), hills(x, z), 0.001);
        }
    }
}

TEST_F(GroundTest, CanComeFromAPicture)
{
    // The squares are 1 wide, so that they have corners at every pixel. Top: 0, 51, 255. Bottom: 0, 102, 0.
    uint8_t pixels[] = {0, 51, 255, 0, 102, 0};
    fs::path file = fs::path(::testing::TempDir()) / "heights.png";
    ASSERT_TRUE(stbi_write_png(file.string().c_str(), 3, 2, 1, pixels, 3));
    walls.addGround(Object3d(Model::landscape(loader, 20, 40, file.string(), 50, WHITE, 1, 40)));
    fs::remove(file);
    EXPECT_NEAR(walls.groundBelow({-10, 100, -20}).value(), 0, 1e-4);
    EXPECT_NEAR(walls.groundBelow({0, 100, -20}).value(), 10, 1e-4);
    EXPECT_NEAR(walls.groundBelow({10, 100, -20}).value(), 50, 1e-4);
    EXPECT_NEAR(walls.groundBelow({0, 100, 20}).value(), 20, 1e-4);
    EXPECT_NEAR(walls.groundBelow({0, 100, 0}).value(), 15, 1e-4); // in the middle between two pixels
    EXPECT_NEAR(walls.groundBelow({-5, 100, 20}).value(), 10, 1e-4);
    EXPECT_FALSE(walls.groundBelow({10.1, 100, 0}));
}

TEST_F(GroundTest, SaysWhatIsWrongWithALandscape)
{
    auto flat = [](double, double) { return 0.0; };
    EXPECT_THROW(Model::landscape(loader, 0, 10, flat), std::invalid_argument);
    EXPECT_THROW(Model::landscape(loader, 10, 10, flat, WHITE, 1, 0), std::invalid_argument);
    EXPECT_THROW(Model::landscape(loader, 10, 10, [](double x, double) { return std::sqrt(x); }), std::invalid_argument);
    EXPECT_THROW(Model::landscape(loader, 10, 10, "missing.png", 5), std::runtime_error);
}

// What Model::landscape sends to the back end for a Ground
class GroundPicturesTest : public GroundTest
{
protected:
    Image grass{loader, 1, 1, GREEN};
    Image dirt{loader, 1, 1, ORANGE};
    Image rock{loader, 1, 1, Color(128, 128, 128)};

    void SetUp() override { backend.allowsLayers = true; }

    // How much there is of each added picture at the corner at x and z
    Vec3d amountsAt(const Ground& ground, double x, double z, double slope = 0)
    {
        Model land = Model::landscape(loader, 20, 20, [=](double x, double) { return slope * x; }, ground, 1, 20);
        for (auto& vertex : backend.meshes.rbegin()->second.vertices) {
            if (std::abs(vertex.pos.x - x) < 0.01 && std::abs(vertex.pos.z - z) < 0.01) {
                EXPECT_EQ(vertex.color.w, 1);
                return {vertex.color.x, vertex.color.y, vertex.color.z};
            }
        }
        ADD_FAILURE() << "no corner there";
        return {};
    }
};

TEST_F(GroundPicturesTest, EachCoversTheOnesBefore)
{
    Ground ground(grass);
    expectNear(amountsAt(ground, 3, 4), {0, 0, 0});
    ground.addWhere(dirt, [](double x, double) { return x / 10; });
    expectNear(amountsAt(ground, 4, 2), {0.4, 0, 0});
    expectNear(amountsAt(ground, -4, 2), {0, 0, 0});
    ground.addWhere(rock, [](double, double z) { return z / 4; });
    expectNear(amountsAt(ground, 4, 1), {0.3, 0.25, 0});
    expectNear(amountsAt(ground, 4, 8), {0, 1, 0});
    ground.addWhere(grass, [](double x, double) { return x == 4 ? 0.5 : 0; });
    expectNear(amountsAt(ground, 4, 1), {0.15, 0.125, 0.5});
}

TEST_F(GroundPicturesTest, CanBeOnSlopes)
{
    Ground ground(grass);
    ground.addOnSlopes(rock, 0.6);
    expectNear(amountsAt(ground, 0, 0), {0, 0, 0});
    expectNear(amountsAt(ground, 0, 0, std::tan(0.45)), {0, 0, 0});
    expectNear(amountsAt(ground, 0, 0, std::tan(0.6)), {0.5, 0, 0});
    expectNear(amountsAt(ground, 0, 0, -std::tan(0.75)), {1, 0, 0});
}

TEST_F(GroundPicturesTest, SaysWhatIsWrong)
{
    Ground ground(grass);
    EXPECT_THROW(ground.addWhere(dirt, nullptr), std::invalid_argument);
    for (int i = 0; i < 3; i++) {
        ground.addOnSlopes(rock, 0.5);
    }
    EXPECT_THROW(ground.addOnSlopes(rock, 0.5), std::invalid_argument);

    Ground wrong(grass);
    wrong.addWhere(dirt, [](double x, double) { return std::sqrt(x); });
    EXPECT_THROW(Model::landscape(loader, 20, 20, [](double, double) { return 0.0; }, wrong), std::invalid_argument);
}

TEST_F(GroundPicturesTest, WorksWithWalls)
{
    Ground ground(grass);
    ground.addOnSlopes(rock, 0.6);
    walls.addGround(Object3d(Model::landscape(loader, 20, 20, [](double x, double) { return x; }, ground)));
    EXPECT_NEAR(walls.groundBelow({3, 50, 0}).value(), 3, 1e-5);
}

TEST_F(GroundTest, StandsOnItWhileWalking)
{
    auto height = [](double x, double z) { return 2 * std::sin(x / 5) * std::cos(z / 6); };
    walls.addGround(landscape(height, 60));
    player.center = {-25, 1 + *walls.groundBelow({-25, 100, -10}), -10};
    walk({0, 0, 0});
    for (double speed : {5.0, -5.0, 20.0, -20.0}) { // up and down
        for (double x = 0; x < 45; x += std::abs(speed) / 60) {
            auto stopped = walk({speed, 0, speed / 4});
            ASSERT_TRUE(stopped.bottom);
            ASSERT_FALSE(stopped.left || stopped.right || stopped.front || stopped.back || stopped.top);
            ASSERT_NEAR(feet(), walls.groundBelow({player.center.x, 100, player.center.z}).value(), 1e-6);
        }
    }
}

TEST_F(GroundTest, StandsStillOnASlope)
{
    walls.addGround(slope(degrees(45)));
    walk({0, 0, 0});
    Vec3d start = player.center;
    for (int i = 0; i < 1000; i++) {
        ASSERT_TRUE(walk({0, 0, 0}).bottom);
    }
    expectNear(player.center, start);
}

TEST_F(GroundTest, CanJump)
{
    walls.addGround(slope(degrees(30)));
    ASSERT_TRUE(walk({3, 0, 0}).bottom);
    speedDown = -10;
    double highest = 0;
    int    frames = 0;
    while (!walk({3, 0, 0}).bottom) {
        highest = std::max(highest, feet() - *walls.groundBelow({player.center.x, 100, 0}));
        ASSERT_LT(++frames, 200);
    }
    EXPECT_GT(highest, 1);
    EXPECT_NEAR(feet(), player.center.x * std::tan(degrees(30)), 1e-6);
}

TEST_F(GroundTest, FallsOffACliff)
{
    walls.addGround(landscape([](double x, double) { return x < 5 ? 0 : -10; })); // it's steep between 4 and 5
    for (int i = 0; i < 65; i++) { // to 5.4
        walk({5, 0, 0});
    }
    EXPECT_GT(player.center.x, 4.9);
    EXPECT_GT(feet(), -5); // still on its way down
    for (int i = 0; i < 100; i++) {
        walk({0, 0, 0});
    }
    EXPECT_NEAR(feet(), -10, 1e-6);
}

TEST_F(GroundTest, CantFallThroughHoweverFast)
{
    walls.addGround(slope(degrees(20)));
    player.center = {1.3, 500, 0.4};
    EXPECT_TRUE(move(player, {0, -5000, 0}, walls).bottom);
    EXPECT_NEAR(feet(), 1.3 * std::tan(degrees(20)), 1e-6);
}

TEST_F(GroundTest, SteepSlopesStopIt)
{
    // It's flat up to 5, and then very steep or not
    for (double angle : {45.0, 55.0, 75.0}) {
        walls.clear();
        walls.addGround(landscape([=](double x, double) { return std::max(0.0, x - 5) * std::tan(degrees(angle)); }));
        for (double speed : {2.0, 10.0, 60.0}) {
            player.center = {0, 1, 0};
            bool isStopped = false;
            for (double x = 0; x < 10; x += speed / 60) {
                isStopped |= walk({speed, 0, 0}).right;
            }
            if (angle < 50) {
                EXPECT_FALSE(isStopped);
                EXPECT_GT(player.center.x, 9);
            }
            else {
                EXPECT_TRUE(isStopped) << angle << " " << speed;
                EXPECT_LT(player.center.x, 5.1);
                EXPECT_LT(feet(), 0.15);
            }
        }
    }
}

TEST_F(GroundTest, SlidesAlongASteepSlope)
{
    walls.addGround(landscape([](double x, double z) { return std::max(0.0, x + z - 5) * 4; }));
    for (int i = 0; i < 120; i++) {
        walk({5, 0, 0});
    }
    EXPECT_NEAR(player.center.x + player.center.z, 5, 0.1);
    EXPECT_GT(player.center.x, 7); // it went sideways after 5
}

TEST_F(GroundTest, SlidesDownWhereItIsTooSteepToStand)
{
    walls.addGround(landscape([](double x, double) { return std::max(0.0, x - 5) * std::tan(degrees(65)); }));
    player.center = {10, 15, 0};
    int framesStanding = 0;
    for (int i = 0; i < 300; i++) {
        framesStanding += walk({0, 0, 0}).bottom;
        ASSERT_GE(feet(), *walls.groundBelow({player.center.x, 100, 0}) - 1e-6);
    }
    EXPECT_LT(player.center.x, 5.01);
    EXPECT_NEAR(feet(), 0, 0.01);
    EXPECT_GT(framesStanding, 100);
}

TEST_F(GroundTest, BridgesHaveTwoWays)
{
    walls.addGround(landscape([](double, double) { return 0; }));
    auto bridge = landscape([](double, double) { return 3; }, 4);
    walls.addGround(bridge);
    // Under it
    player.center = {-10, 1, 0};
    for (int i = 0; i < 240; i++) {
        ASSERT_TRUE(walk({5, 0, 0}).bottom);
        ASSERT_NEAR(feet(), 0, 1e-6);
    }
    // On it, and down at its end
    player.center = {0, 5, 0};
    for (int i = 0; i < 60; i++) {
        walk({0, 0, 0});
    }
    EXPECT_NEAR(feet(), 3, 1e-6);
    for (int i = 0; i < 120; i++) {
        walk({5, 0, 0});
    }
    EXPECT_NEAR(feet(), 0, 1e-6);
}

TEST_F(GroundTest, WorksTogetherWithBoxes)
{
    walls.addGround(slope(degrees(30)));
    walls.add({{5, 5 * std::tan(degrees(30)), 0}, {1, 6, 40}}); // a wall across the slope
    walls.add({{-5, 0, 0}, {2, 2, 2}});                         // a crate with its top at 1
    bool isStopped = false;
    for (int i = 0; i < 120; i++) {
        isStopped |= walk({5, 0, 0}).right;
    }
    EXPECT_TRUE(isStopped);
    EXPECT_NEAR(player.center.x, 4.2, 1e-6);

    player.center = {-5, 4, 0};
    for (int i = 0; i < 60; i++) {
        walk({0, 0, 0});
    }
    EXPECT_NEAR(feet(), 1, 1e-6);
}

TEST_F(GroundTest, LiftsWhatStartsALittleBelow)
{
    walls.addGround(landscape([](double, double) { return 0.5; }));
    EXPECT_TRUE(move(player, {0, 0, 0}, walls).bottom); // its feet are at 0
    EXPECT_NEAR(feet(), 0.5, 1e-6);
}

TEST_F(GroundTest, FlyingThingsArentPulledDown)
{
    walls.addGround(slope(degrees(-20)));
    player.center = {0, 1.01, 0};
    EXPECT_FALSE(move(player, {0.5, 0, 0}, walls).any());
    EXPECT_NEAR(player.center.y, 1.01, 1e-9);
}

TEST_F(GroundTest, RaysHitIt)
{
    walls.addGround(slope(degrees(45)));
    EXPECT_NEAR(hitDistance(Ray{{3.2, 10, 1.1}, {0, -2, 0}}, walls).value(), 6.8, 1e-5);
    EXPECT_NEAR(hitDistance(Ray{{-5, 1, 0.3}, {1, 0, 0}}, walls).value(), 6, 1e-5);
    EXPECT_FALSE(hitDistance(Ray{{3, 10, 1}, {0, 1, 0}}, walls));
    walls.add({{3.2, 6, 1.1}, {1, 1, 1}});
    EXPECT_NEAR(hitDistance(Ray{{3.2, 10, 1.1}, {0, -2, 0}}, walls).value(), 3.5, 1e-9);
}

TEST_F(GroundTest, ObjectsUseIt)
{
    walls.addGround(slope(degrees(10)));
    Object3d ball(Model::box(loader, {1, 1, 1}), {0, 5, 0});
    for (int i = 0; i < 100; i++) {
        ball.velocity.y -= 25 / 60.0;
        ball.update(1 / 60.0, walls);
    }
    EXPECT_NEAR(ball.pos.y, 0.5, 1e-6);
    EXPECT_EQ(ball.velocity.y, 0);
}
