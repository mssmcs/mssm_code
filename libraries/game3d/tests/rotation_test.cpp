#include "expectnear.h"
#include "rotation.h"

#include <numbers>
#include <stdexcept>

using namespace mssm;
using std::numbers::pi;

namespace {
constexpr Vec3d Forward{0, 0, -1};
constexpr Vec3d Right{1, 0, 0};
constexpr Vec3d Up{0, 1, 0};
} // namespace

TEST(RotationTest, StartsUnturned)
{
    Rotation r;
    expectNear(r * Vec3d{1, 2, 3}, {1, 2, 3});
    EXPECT_EQ(r.yaw(), 0);
    EXPECT_EQ(r.pitch(), 0);
    EXPECT_EQ(r.roll(), 0);
}

TEST(RotationTest, YawTurnsLeftPitchRaisesTheFrontAndRollLeansRight)
{
    expectNear(Rotation::yawPitchRoll(pi / 2, 0) * Forward, {-1, 0, 0});
    expectNear(Rotation::yawPitchRoll(0, pi / 2) * Forward, {0, 1, 0});
    expectNear(Rotation::yawPitchRoll(0, 0, pi / 2) * Up, {1, 0, 0});
    expectNear(Rotation::yawPitchRoll(0, 0, pi / 2) * Right, {0, -1, 0});
    // The pitch is relative to the ground after any yaw
    expectNear(Rotation::yawPitchRoll(pi / 2, pi / 4) * Forward, {-std::sqrt(0.5), std::sqrt(0.5), 0});
}

TEST(RotationTest, GivesTheAnglesBack)
{
    for (double yaw : {-3.0, -1.0, 0.0, 2.5}) {
        for (double pitch : {-1.5, 0.0, 0.7}) {
            for (double roll : {-3.0, 0.0, 1.2}) {
                auto r = Rotation::yawPitchRoll(yaw, pitch, roll);
                EXPECT_NEAR(r.yaw(), yaw, 1e-9);
                EXPECT_NEAR(r.pitch(), pitch, 1e-9);
                EXPECT_NEAR(r.roll(), roll, 1e-9);
            }
        }
    }
}

TEST(RotationTest, GoesCounterclockwiseAroundAnAxisOfAnyLength)
{
    expectNear(Rotation::around({0, 0, 5}, pi / 2) * Right, Up);
    expectNear(Rotation::around({1, 1, 1}, 2 * pi / 3) * Vec3d{1, 2, 3}, {3, 1, 2});
    EXPECT_THROW(Rotation::around({0, 0, 0}, 1), std::invalid_argument);
}

TEST(RotationTest, ProductTurnsByTheRightOneFirst)
{
    auto a = Rotation::around({0, 1, 0}, 0.4);
    auto b = Rotation::around({1, 2, 0}, 1.3);
    Vec3d v{3, -1, 2};
    expectNear((a * b) * v, a * (b * v));
}

TEST(RotationTest, MatrixDoesTheSame)
{
    auto r = Rotation::yawPitchRoll(1, 0.5, -2);
    mat4x4 matrix;
    r.toMatrix(matrix);
    const vec4 point = {3, -1, 2, 1};
    vec4 result;
    mat4x4_mul_vec4(result, matrix, point);
    expectNear(Vec3d{result[0], result[1], result[2]}, r * Vec3d{3, -1, 2});
    EXPECT_EQ(result[3], 1);
}

TEST(RotationTest, BetweenTakesTheShorterWay)
{
    auto a = Rotation::yawPitchRoll(3, 0);
    auto b = Rotation::yawPitchRoll(-3, 0); // 0.28 further left
    EXPECT_NEAR(Rotation::between(a, b, 0).yaw(), 3, 1e-9);
    EXPECT_NEAR(Rotation::between(a, b, 0.25).yaw(), 3 + (2 * pi - 6) / 4, 1e-9);
    EXPECT_NEAR(Rotation::between(a, b, 1).yaw(), -3, 1e-9);
    EXPECT_NEAR(Rotation::between(a, a, 0.5).yaw(), 3, 1e-9);
    EXPECT_NEAR(Rotation::between(a, Rotation::yawPitchRoll(3 + 1e-6, 0), 0.5).yaw(), 3 + 5e-7, 1e-9);
}

TEST(RotationTest, FromQuaternion)
{
    expectNear(Rotation::fromQuaternion(2, 0, 2, 0) * Vec3d{0, 0, -1}, {-1, 0, 0}); // a quarter turn left
    EXPECT_THROW(Rotation::fromQuaternion(0, 0, 0, 0), std::invalid_argument);
}

TEST(RotationTest, ManySmallTurnsDontStretchAnything)
{
    Rotation r;
    auto small = Rotation::around({1, 2, 3}, 0.01);
    for (int i = 0; i < 100000; i++) {
        r = r * small;
    }
    EXPECT_NEAR((r * Vec3d{3, 4, 0}).magnitude(), 5, 1e-9);
}
