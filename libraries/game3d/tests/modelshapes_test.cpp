#include "expectnear.h"
#include "modelshapes.h"

#include <algorithm>
#include <numbers>

using namespace mssm;
using std::numbers::pi;

namespace {

Vec3d sizeOf(const Triangles& mesh)
{
    Vec3f low = mesh.vertices.at(0).pos;
    Vec3f high = low;
    for (auto& v : mesh.vertices) {
        low = {std::min(low.x, v.pos.x), std::min(low.y, v.pos.y), std::min(low.z, v.pos.z)};
        high = {std::max(high.x, v.pos.x), std::max(high.y, v.pos.y), std::max(high.z, v.pos.z)};
    }
    expectNear(Vec3d{high + low}, {0, 0, 0}); // it's centered
    return Vec3d{high - low};
}

struct Triangle {
    Vertex3dUV a, b, c;
    Vec3d cross() const { return crossProduct(Vec3d{b.pos - a.pos}, Vec3d{c.pos - a.pos}); } // points out of its front
};

std::vector<Triangle> trianglesOf(const Triangles& mesh)
{
    std::vector<Triangle> triangles;
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        Triangle t{mesh.vertices.at(mesh.indices[i]), mesh.vertices.at(mesh.indices[i + 1]), mesh.vertices.at(mesh.indices[i + 2])};
        if (t.cross().magnitude() > 1e-7) { // a sphere has some without an area at the top and the bottom
            triangles.push_back(t);
        }
    }
    return triangles;
}

double volume(const Triangles& mesh)
{
    double sum = 0;
    for (auto& t : trianglesOf(mesh)) {
        sum += dot(Vec3d{t.a.pos}, t.cross()) / 6;
    }
    return sum;
}

void checkSurface(const Triangles& mesh)
{
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    for (auto& t : trianglesOf(mesh)) {
        Vec3d front = t.cross().unit();
        for (auto& v : {t.a, t.b, t.c}) {
            ASSERT_NEAR(v.normal.magnitude(), 1, 1e-5);
            ASSERT_GT(dot(Vec3d{v.normal}, front), 0.7) << "the front isn't where the light thinks it is";
        }
        // Pictures have v going down, so a picture that isn't mirrored goes the other way around
        Vec2f ab = t.b.uv - t.a.uv;
        Vec2f ac = t.c.uv - t.a.uv;
        ASSERT_LT(ab.x * ac.y - ab.y * ac.x, 0) << "the picture is mirrored";
    }
}

// Where a place in the picture ends up
Vec3d find(const Triangles& mesh, double u, double v)
{
    for (auto& vertex : mesh.vertices) {
        if (std::abs(vertex.uv.x - u) < 1e-6 && std::abs(vertex.uv.y - v) < 1e-6) {
            return Vec3d{vertex.pos};
        }
    }
    ADD_FAILURE() << "no corner at " << u << ", " << v;
    return {};
}

} // namespace

TEST(ModelShapesTest, FrontsAreOutsideAndPicturesArentMirrored)
{
    checkSurface(boxTriangles({1, 2, 3}, WHITE));
    checkSurface(sphereTriangles(2, WHITE));
    checkSurface(cylinderTriangles(1, 3, WHITE));
    checkSurface(coneTriangles(1, 3, WHITE));
    checkSurface(torusTriangles(3, 1, WHITE));
    checkSurface(floorTriangles(4, 5, 1, WHITE));
}

TEST(ModelShapesTest, HaveTheRightSize)
{
    expectNear(sizeOf(boxTriangles({1, 2, 3}, WHITE)), {1, 2, 3});
    expectNear(sizeOf(sphereTriangles(2, WHITE)), {4, 4, 4});
    expectNear(sizeOf(cylinderTriangles(1, 3, WHITE)), {2, 3, 2});
    expectNear(sizeOf(coneTriangles(1, 3, WHITE)), {2, 3, 2});
    expectNear(sizeOf(torusTriangles(3, 1, WHITE)), {7, 1, 7});
    expectNear(sizeOf(floorTriangles(4, 5, 1, WHITE)), {4, 0, 5});
}

TEST(ModelShapesTest, HaveNoHolesOrInsideOutParts)
{
    // A bit less than round shapes have
    EXPECT_NEAR(volume(boxTriangles({1, 2, 3}, WHITE)), 6, 1e-5);
    EXPECT_NEAR(volume(sphereTriangles(1, WHITE)), 4 * pi / 3, 0.03);
    EXPECT_NEAR(volume(cylinderTriangles(1, 3, WHITE)), 3 * pi, 0.03);
    EXPECT_NEAR(volume(coneTriangles(1, 3, WHITE)), pi, 0.01);
    EXPECT_NEAR(volume(torusTriangles(3, 1, WHITE)), 2 * pi * 3 * pi / 4, 0.3);
}

TEST(ModelShapesTest, MapOfTheWorldFitsAroundASphere)
{
    auto sphere = sphereTriangles(1, WHITE);
    expectNear(find(sphere, 0.5, 0.5), {0, 0, -1}); // the middle is in front
    expectNear(find(sphere, 0.5, 0), {0, 1, 0});
    expectNear(find(sphere, 0.75, 0.5), {-1, 0, 0}); // to the right for someone who looks at its front
}

TEST(ModelShapesTest, FloorRepeatsItsPicture)
{
    auto floor = floorTriangles(4, 6, 2, WHITE);
    expectNear(find(floor, 0, 0), {-2, 0, -3});
    expectNear(find(floor, 2, 3), {2, 0, 3});
}

TEST(ModelShapesTest, HaveTheirColor)
{
    for (auto& v : boxTriangles({1, 1, 1}, Color(255, 0, 51)).vertices) {
        EXPECT_FLOAT_EQ(v.color.x, 1);
        EXPECT_FLOAT_EQ(v.color.y, 0);
        EXPECT_FLOAT_EQ(v.color.z, 0.2f);
        EXPECT_FLOAT_EQ(v.color.w, 1);
    }
}

TEST(ModelShapesTest, CanHaveFewerSides)
{
    for (int sides : {3, 12, 16}) {
        auto wholeTurn = [sides](auto&& shape) { return shape.indices.size() / 3 / static_cast<size_t>(sides); }; // triangles for each side
        EXPECT_EQ(wholeTurn(cylinderTriangles(1, 3, WHITE, sides)), 4u); // 2 around it, and 1 at each end
        EXPECT_LE(wholeTurn(coneTriangles(1, 3, WHITE, sides)), 5u);
        EXPECT_LE(wholeTurn(sphereTriangles(1, WHITE, sides)), 16u);
        EXPECT_LE(wholeTurn(torusTriangles(3, 1, WHITE, sides)), 16u);
    }
    for (int sides : {12, 16}) {
        checkSurface(sphereTriangles(2, WHITE, sides));
        checkSurface(cylinderTriangles(1, 3, WHITE, sides));
        checkSurface(coneTriangles(1, 3, WHITE, sides));
        checkSurface(torusTriangles(3, 1, WHITE, sides));
    }
    EXPECT_NEAR(volume(sphereTriangles(1, WHITE, 16)), 4 * pi / 3, 0.3);
    EXPECT_NEAR(volume(coneTriangles(1, 3, WHITE, 16)), pi, 0.1);
}

TEST(ModelShapesTest, LandscapeHasTheHeights)
{
    auto height = [](double x, double z) { return 0.5 * x - 0.25 * z + 3; };
    auto hills = landscapeTriangles(40, 20, height, WHITE, 2, 10);
    checkSurface(hills);
    EXPECT_EQ(hills.vertices.size(), 11u * 6u); // the squares are 4 wide and deep
    for (auto& v : hills.vertices) {
        EXPECT_NEAR(v.pos.y, height(v.pos.x, v.pos.z), 1e-5);
        expectNear(Vec3d{v.normal}, Vec3d{-0.5, 1, 0.25}.unit());
    }
    expectNear(find(hills, 0, 0), {-20, height(-20, -10), -10});
    expectNear(find(hills, 20, 10), {20, height(20, 10), 10});
}
