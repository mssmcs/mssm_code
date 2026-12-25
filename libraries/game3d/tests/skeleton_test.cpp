#include "animator.h"
#include "expectnear.h"
#include "skeleton.h"

#include <cmath>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>

using namespace mssm;
using std::numbers::pi;
using Track = Skeleton::Track;

// Two joints: a shoulder, and an elbow that's 1 above it. Each has a bone.
class SkeletonTest : public ::testing::Test
{
protected:
    Skeleton arm;

    void SetUp() override
    {
        arm.joints = {{-1, {}}, {0, {}}};
        arm.rest = {{}, {.pos = {0, 1, 0}}};
        arm.bones = {{0}, {1}};
        // Slide goes from x = 0 to x = 1 in 1 second, and Lift stays at y = 5 for 2 seconds
        arm.animations = {{"Slide", 1, {{.times = {0, 1}, .values = {{0, 0, 0}, {1, 0, 0}}}}},
                          {"Lift", 2, {{.times = {0, 2}, .values = {{0, 5, 0}, {0, 5, 0}}}}}};
    }

    static Skeleton::Place at(const Track& track, double time)
    {
        Skeleton::Place place;
        track.apply(time, place);
        return place;
    }

    // Where an animator puts the shoulder
    static Vec3d shoulder(const Animator& animator) { return column(animator.matrices().at(0), 3); }

    Animator makeAnimator() const { return Animator{std::make_shared<Skeleton>(arm)}; }
};

TEST_F(SkeletonTest, TracksGoFromValueToValue)
{
    Track track{.times = {1, 2, 4}, .values = {{0, 0, 0}, {10, 0, 0}, {20, 2, 0}}};
    expectNear(at(track, 0).pos, {0, 0, 0}); // it waits for the first one
    expectNear(at(track, 1.5).pos, {5, 0, 0});
    expectNear(at(track, 3).pos, {15, 1, 0});
    expectNear(at(track, 9).pos, {20, 2, 0});

    track.steps = Track::Steps::jump;
    expectNear(at(track, 1.9).pos, {0, 0, 0});
    expectNear(at(track, 2).pos, {10, 0, 0});

    track.changes = Track::Changes::scale;
    expectNear(at(track, 2).scale, {10, 0, 0});
}

TEST_F(SkeletonTest, SmoothTracksUseTheirSlopes)
{
    // x follows time squared, from 1 to 3 seconds. A cubic curve can do that exactly.
    Track track{.steps = Track::Steps::smooth, .times = {1, 3}, .values = {{}, {1, 0, 0}, {2, 0, 0}, {6, 0, 0}, {9, 0, 0}, {}}};
    expectNear(at(track, 0).pos, {1, 0, 0});
    expectNear(at(track, 1.5).pos, {2.25, 0, 0});
    expectNear(at(track, 2).pos, {4, 0, 0});
    expectNear(at(track, 3).pos, {9, 0, 0});
}

TEST_F(SkeletonTest, RotationsTakeTheShorterWay)
{
    // From no turn to a quarter turn around y, whose numbers are negative here
    const float half = std::sqrt(0.5f);
    Track track{.changes = Track::Changes::rotation, .times = {0, 1}, .values = {{0, 0, 0, 1}, {0, -half, 0, -half}}};
    EXPECT_NEAR(at(track, 0.5).rotation.yaw(), pi / 4, 1e-6);
    EXPECT_NEAR(at(track, 1).rotation.yaw(), pi / 2, 1e-6);
}

TEST_F(SkeletonTest, JointsCarryTheOnesThatHangFromThem)
{
    auto pose = arm.rest;
    pose[0].rotation = Rotation::around({0, 0, 1}, pi / 2); // up becomes left
    pose[0].scale = {1, 3, 1};
    arm.bones[1].fromMesh[13] = -1; // the mesh was made with the elbow at 0, 1, 0
    arm.toModel[12] = 100;

    auto matrices = arm.matrices(pose);
    ASSERT_EQ(matrices.size(), 2u);
    expectNear(column(matrices[1], 3), {100, 0, 0}, 1e-5); // the elbow is at 97, and 0, 0, 0 was 1 below it

    // Half of its weight is on a bone that's 3 further right
    pose = arm.rest;
    arm.toModel = IdentityMatrix;
    arm.bones[1] = {0};
    arm.bones[1].fromMesh[12] = 3;
    SkinnedVertex vertex{Vertex3dUV{Vec3d{1, 1, 1}, Vec3d{0, 0, 1}, WHITE, Vec2f{0, 0}}, {0, 1, 0, 0}, {0.5, 0.5, 0, 0}};
    expectNear(Vec3d{bend(vertex, arm.matrices(pose)).pos}, {2.5, 1, 1}, 1e-5);
}

TEST_F(SkeletonTest, PlayRepeats)
{
    auto animator = makeAnimator();
    EXPECT_TRUE(animator.matrices().empty());
    animator.play("Slide");
    animator.update(0.75, 1);
    animator.play("Slide"); // goes on
    expectNear(shoulder(animator), {0.75, 0, 0});
    animator.update(0.5, 1);
    expectNear(shoulder(animator), {0.25, 0, 0});
    animator.update(0.25, 2);
    expectNear(shoulder(animator), {0.75, 0, 0});
    animator.update(1, -1.5);
    expectNear(shoulder(animator), {0.25, 0, 0}, 1e-5);
}

TEST_F(SkeletonTest, ChangesSmoothly)
{
    auto animator = makeAnimator();
    animator.play("Slide");
    animator.update(0.5, 1);
    animator.play("Lift");
    expectNear(shoulder(animator), {0.5, 0, 0}); // nothing jumps
    animator.update(0.075, 1);
    Vec3d halfway = shoulder(animator);
    EXPECT_GT(halfway.y, 1);
    EXPECT_LT(halfway.y, 4);
    animator.play("Slide"); // changing again in the middle of a change doesn't jump either
    expectNear(shoulder(animator), halfway, 1e-5);
    animator.update(0.5, 1);
    expectNear(shoulder(animator), {0.5, 0, 0}, 1e-5);
}

TEST_F(SkeletonTest, PlayOnceGoesBackToTheRepeatingOne)
{
    auto animator = makeAnimator();
    animator.play("Lift");
    animator.playOnce("Slide");
    EXPECT_TRUE(animator.isPlayingOnce());
    animator.update(0.5, 1);
    animator.play("Lift"); // as in every frame
    expectNear(shoulder(animator), {0.5, 0, 0});
    animator.playOnce("Slide"); // starts again
    animator.update(0.25, 1);
    expectNear(shoulder(animator), {0.25, 0, 0});
    animator.update(0.8, 1);
    EXPECT_FALSE(animator.isPlayingOnce());
    expectNear(shoulder(animator), {1, 0, 0}); // it leaves from its end
    animator.update(0.5, 1);
    expectNear(shoulder(animator), {0, 5, 0}, 1e-5);
}

TEST_F(SkeletonTest, PlayOnceStaysAtItsEndIfNothingRepeats)
{
    auto animator = makeAnimator();
    animator.playOnce("Slide");
    animator.update(5, 1);
    EXPECT_FALSE(animator.isPlayingOnce());
    animator.update(5, 1);
    expectNear(shoulder(animator), {1, 0, 0});
    animator.play("Lift");
    animator.update(1, 1);
    expectNear(shoulder(animator), {0, 5, 0}, 1e-5);
}

TEST_F(SkeletonTest, SaysWhichAnimationsThereAre)
{
    auto animator = makeAnimator();
    try {
        animator.play("slide");
        FAIL();
    }
    catch (const std::invalid_argument& e) {
        EXPECT_NE(std::string(e.what()).find("Slide, Lift"), std::string::npos);
    }
    EXPECT_THROW(Animator{nullptr}.play("Slide"), std::invalid_argument);
    EXPECT_FALSE(Animator{nullptr}.isPlayingOnce());
}
