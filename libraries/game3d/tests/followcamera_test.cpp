#include "expectnear.h"
#include "followcamera.h"
#include "softwarebackend.h"
#include "testloader.h"

#include <numbers>

using namespace mssm;
using std::numbers::pi;

class FollowCameraTest : public ::testing::Test
{
protected:
    SoftwareBackend backend;
    TestLoader      loader{backend};
    Object3d        player{Model::box(loader, {1, 1, 1}), {10, 1, 20}};
    FollowCamera    camera;
};

TEST_F(FollowCameraTest, StartsBehindAndAbove)
{
    camera.follow(player, 0.01);
    expectNear(camera.target, {10, 1, 20});
    expectNear(camera.camera, {10, 4, 28}); // the player faces negative z
    FollowCamera other;
    player.turnLeft(pi / 2);
    other.follow(player, 0.01);
    expectNear(other.camera, {18, 4, 20});
}

TEST_F(FollowCameraTest, CatchesUpAtTheSameSpeedAtAnyFrameRate)
{
    camera.follow(player, 0);
    FollowCamera slow = camera;
    player.pos = {15, 1, 20};
    player.turnLeft(1);
    for (int i = 0; i < 10; i++) {
        camera.follow(player, 0.01);
    }
    slow.follow(player, 0.1);
    expectNear(camera.camera, slow.camera);
    EXPECT_GT(camera.target.x, 12);
    EXPECT_LT(camera.target.x, 15);
    camera.follow(player, 100);
    expectNear(camera.target, {15, 1, 20});
}

TEST_F(FollowCameraTest, TurnsTheShorterWay)
{
    player.rotation = Rotation::yawPitchRoll(3, 0);
    camera.follow(player, 0);
    player.rotation = Rotation::yawPitchRoll(-3, 0);
    camera.follow(player, 0.1);
    EXPECT_LT((camera.camera - camera.target).z, -7.9); // it stays near a yaw of pi
}

TEST_F(FollowCameraTest, JumpsWhenAsked)
{
    camera.follow(player, 0);
    player.pos = {-50, 1, 0};
    camera.jumpTo(player);
    expectNear(camera.camera, {-50, 4, 8});
}
