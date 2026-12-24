#include "world2d.h"

#include "physicsinternal.h"
#include "tileoutline.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace mssm {

// ---------------------------------------------------------- shared with Body2d

void checkNumber(double number, const std::string& what)
{
    if (!std::isfinite(number)) {
        throw std::invalid_argument(what + " isn't a number. Was something divided by 0?");
    }
}

void checkNumbers(Vec2d numbers, const std::string& what)
{
    checkNumber(numbers.x, what);
    checkNumber(numbers.y, what);
}

b2Vec2 toMeters(Vec2d pixels)
{
    return {static_cast<float>(pixels.x / World2d::PixelsPerMeter), static_cast<float>(pixels.y / World2d::PixelsPerMeter)};
}

Vec2d toPixels(b2Vec2 meters)
{
    return Vec2d{meters.x, meters.y} * World2d::PixelsPerMeter;
}

PhysicsWorld::PhysicsWorld(Vec2d gravity)
{
    checkNumbers(gravity, "The gravity of a World2d");
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = toMeters(gravity);
    id = b2CreateWorld(&def);
    if (!b2World_IsValid(id)) {
        throw std::runtime_error("There are too many World2d objects. Make one before the loop, not in it.");
    }
}

PhysicsWorld::~PhysicsWorld()
{
    b2DestroyWorld(id);
}

PhysicsBody::PhysicsBody(std::shared_ptr<PhysicsWorld> world, b2BodyId id) : world{std::move(world)}, id{id}
{
    b2Body_SetUserData(id, this);
}

PhysicsBody::~PhysicsBody()
{
    if (b2Body_IsValid(id)) { // a program with Box2D's own functions could have destroyed it
        b2DestroyBody(id);
    }
}

PhysicsBody* PhysicsBody::of(b2ShapeId shape)
{
    return static_cast<PhysicsBody*>(b2Body_GetUserData(b2Shape_GetBody(shape)));
}

std::vector<b2ShapeId> shapesOf(b2BodyId body)
{
    std::vector<b2ShapeId> shapes(b2Body_GetShapeCount(body));
    b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    return shapes;
}

void drawShape(Canvas2d& g, b2ShapeId shape, Color border, Color fill)
{
    b2BodyId body = b2Shape_GetBody(shape);
    auto     inWorld = [&](b2Vec2 point) { return toPixels(b2Body_GetWorldPoint(body, point)); };

    switch (b2Shape_GetType(shape)) {
    case b2_circleShape: {
        b2Circle circle = b2Shape_GetCircle(shape);
        Vec2d    center = inWorld(circle.center);
        double   width = 2 * circle.radius * World2d::PixelsPerMeter;
        g.ellipse(center, width, width, border, fill);
        g.line(center, inWorld({circle.center.x + circle.radius, circle.center.y}), border); // shows how it's turned
        break;
    }
    case b2_polygonShape: {
        b2Polygon          polygon = b2Shape_GetPolygon(shape);
        std::vector<Vec2d> corners;
        for (int i = 0; i < polygon.count; i++) {
            corners.push_back(inWorld(polygon.vertices[i]));
        }
        g.polygon(corners, border, fill);
        break;
    }
    case b2_segmentShape: {
        b2Segment segment = b2Shape_GetSegment(shape);
        g.line(inWorld(segment.point1), inWorld(segment.point2), border);
        break;
    }
    case b2_chainSegmentShape: {
        b2Segment segment = b2Shape_GetChainSegment(shape).segment;
        g.line(inWorld(segment.point1), inWorld(segment.point2), border);
        break;
    }
    default:
        break; // only an app that uses Box2D's own functions has others
    }
}

// --------------------------------------------------------------------- World2d

namespace {

const double SmallestSize = 1; // in pixels. Box2D can't handle much smaller ones.

void checkSize(double size, const std::string& function)
{
    if (!(size >= SmallestSize) || !std::isfinite(size)) {
        throw std::invalid_argument("World2d::" + function + ": every size has to be at least 1 pixel");
    }
}

void checkMass(double mass, const std::string& function)
{
    if (!(mass > 0) || !std::isfinite(mass)) {
        throw std::invalid_argument("World2d::" + function + ": the mass has to be larger than 0");
    }
}

b2BodyId createBody(b2WorldId world, b2BodyType type, Vec2d pos, double angle = 0)
{
    checkNumbers(pos, "The position of a Body2d");
    checkNumber(angle, "The angle of a Body2d");
    b2BodyDef def = b2DefaultBodyDef();
    def.type = type;
    def.position = toMeters(pos);
    def.rotation = b2MakeRot(static_cast<float>(std::remainder(angle, 2 * std::numbers::pi)));
    return b2CreateBody(world, &def);
}

b2ShapeDef movingShape(double mass, double squareMeters)
{
    b2ShapeDef def = b2DefaultShapeDef();
    def.density = static_cast<float>(mass / squareMeters);
    def.enableHitEvents = true;
    return def;
}

b2Polygon boxShape(double w, double h)
{
    b2Vec2 half = toMeters({w / 2, h / 2});
    return b2MakeBox(half.x, half.y);
}

b2BodyId createBox(b2WorldId world, const Box& box, double angle, double mass)
{
    checkSize(box.w, "addBox");
    checkSize(box.h, "addBox");
    checkMass(mass, "addBox");
    b2BodyId   id = createBody(world, b2_dynamicBody, box.center(), angle);
    b2Vec2     size = toMeters({box.w, box.h});
    b2ShapeDef def = movingShape(mass, size.x * size.y);
    b2Polygon  shape = boxShape(box.w, box.h);
    b2CreatePolygonShape(id, &def, &shape);
    return id;
}

b2BodyId createCircle(b2WorldId world, const Circle& circle, double angle, double mass)
{
    checkSize(2 * circle.radius, "addCircle");
    checkMass(mass, "addCircle");
    b2BodyId   id = createBody(world, b2_dynamicBody, circle.center, angle);
    b2Circle   shape{{0, 0}, static_cast<float>(circle.radius / World2d::PixelsPerMeter)};
    b2ShapeDef def = movingShape(mass, std::numbers::pi * shape.radius * shape.radius);
    def.material.rollingResistance = 0.02f; // so that a ball on flat ground stops some day
    b2CreateCircleShape(id, &def, &shape);
    return id;
}

// The body that has all of the walls
b2BodyId wallsOf(PhysicsWorld& world)
{
    if (B2_IS_NULL(world.walls)) {
        world.walls = createBody(world.id, b2_staticBody, {0, 0});
    }
    return world.walls;
}

b2ShapeDef wallShape()
{
    b2ShapeDef def = b2DefaultShapeDef();
    def.invokeContactCreation = true; // so that a wall which is added later stops what's there already
    return def;
}

} // namespace

World2d::World2d(Vec2d gravity) : world{std::make_shared<PhysicsWorld>(gravity)}
{
}

b2WorldId World2d::id() const
{
    return world->id;
}

void World2d::setGravity(Vec2d gravity)
{
    checkNumbers(gravity, "The gravity of a World2d");
    b2World_SetGravity(id(), toMeters(gravity));

    // This wakes up everything that's resting
    b2World_EnableSleeping(id(), false);
    b2World_EnableSleeping(id(), true);
}

Body2d World2d::addBody(b2BodyId id)
{
    return Body2d{std::make_shared<PhysicsBody>(world, id)};
}

Body2d World2d::addBox(const Box& box, double mass)
{
    return addBody(createBox(id(), box, 0, mass));
}

Body2d World2d::addBox(const Sprite& sprite, double mass)
{
    return addBody(createBox(id(), sprite.box(), sprite.angle, mass));
}

Body2d World2d::addCircle(const Circle& circle, double mass)
{
    return addBody(createCircle(id(), circle, 0, mass));
}

Body2d World2d::addCircle(const Sprite& sprite, double mass)
{
    return addBody(createCircle(id(), sprite.circle(), sprite.angle, mass));
}

Body2d World2d::addPolygon(const std::vector<Vec2d>& corners, double mass)
{
    checkMass(mass, "addPolygon");
    if (corners.size() < 3 || corners.size() > B2_MAX_POLYGON_VERTICES) {
        throw std::invalid_argument("World2d::addPolygon needs 3 to 8 corners");
    }
    std::vector<b2Vec2> points;
    for (Vec2d corner : corners) {
        checkNumbers(corner, "A corner of a polygon");
        points.push_back(toMeters(corner - corners[0])); // small numbers are more exact
    }
    b2Hull hull = b2ComputeHull(points.data(), static_cast<int>(points.size()));
    if (hull.count != static_cast<int>(corners.size())) {
        throw std::invalid_argument("World2d::addPolygon: the polygon is too thin, or has a dent. Use more than one for that.");
    }

    // The center of mass becomes the position
    b2Vec2     center = b2MakePolygon(&hull, 0).centroid;
    b2Polygon  shape = b2MakeOffsetPolygon(&hull, {-center.x, -center.y}, b2MakeRot(0));
    b2ShapeDef def = movingShape(mass, b2ComputePolygonMass(&shape, 1).mass);
    b2BodyId   id = createBody(world->id, b2_dynamicBody, corners[0] + toPixels(center));
    b2CreatePolygonShape(id, &def, &shape);
    return addBody(id);
}

Body2d World2d::addPlatform(const Box& box)
{
    checkSize(box.w, "addPlatform");
    checkSize(box.h, "addPlatform");
    b2BodyId   id = createBody(world->id, b2_kinematicBody, box.center());
    b2ShapeDef def = b2DefaultShapeDef();
    def.enableHitEvents = true;
    b2Polygon  shape = boxShape(box.w, box.h);
    b2CreatePolygonShape(id, &def, &shape);
    return addBody(id);
}

void World2d::addWall(const Box& box)
{
    checkSize(box.w, "addWall");
    checkSize(box.h, "addWall");
    checkNumbers(box.corner, "The position of a wall");
    b2ShapeDef def = wallShape();
    b2Vec2     half = toMeters({box.w / 2, box.h / 2});
    b2Polygon  shape = b2MakeOffsetBox(half.x, half.y, toMeters(box.center()), b2MakeRot(0));
    b2CreatePolygonShape(wallsOf(*world), &def, &shape);
}

void World2d::addWall(Vec2d from, Vec2d to)
{
    checkNumbers(from, "The position of a wall");
    checkNumbers(to, "The position of a wall");
    checkSize((to - from).magnitude(), "addWall");
    b2ShapeDef def = wallShape();
    b2Segment  shape{toMeters(from), toMeters(to)};
    b2CreateSegmentShape(wallsOf(*world), &def, &shape);
}

void World2d::addWalls(const TileMap& level)
{
    for (const auto& outline : tileOutlines(level)) {
        std::vector<b2Vec2> points;
        std::ranges::transform(outline, std::back_inserter(points), toMeters);
        b2ChainDef def = b2DefaultChainDef();
        def.points = points.data();
        def.pointCount = static_cast<int>(points.size());
        def.isLoop = true;
        b2CreateChain(wallsOf(*world), &def);
    }
}

void World2d::clearWalls()
{
    if (B2_IS_NON_NULL(world->walls)) {
        b2DestroyBody(world->walls);
        world->walls = {};
    }
}

void World2d::update(double seconds)
{
    checkNumber(seconds, "The time for World2d::update");
    world->updates++;

    // After a long pause, such as when the window is dragged, it goes on from where it was
    seconds = std::clamp(seconds, 0.0, 0.1);
    // Long steps are less exact. This is one step for each frame at 60 frames per second, even
    // if some frames are a bit longer.
    int steps = static_cast<int>(std::ceil(seconds * 48));
    for (int i = 0; i < steps; i++) {
        for (const auto& [body, force, at] : world->forces) {
            if (b2Body_IsValid(body)) {
                b2Body_ApplyForce(body, force, at, true);
            }
        }
        b2World_Step(id(), static_cast<float>(seconds / steps), 4);

        b2ContactEvents events = b2World_GetContactEvents(id());
        for (int h = 0; h < events.hitCount; h++) {
            const b2ContactHitEvent& hit = events.hitEvents[h];
            for (b2ShapeId shape : {hit.shapeIdA, hit.shapeIdB}) {
                if (PhysicsBody* body = PhysicsBody::of(shape)) {
                    double before = body->hitUpdate == world->updates ? body->hitSpeed : 0;
                    body->hitSpeed = std::max(before, hit.approachSpeed * PixelsPerMeter);
                    body->hitUpdate = world->updates;
                }
            }
        }
    }
    world->forces.clear();
}

Body2d World2d::bodyAt(Vec2d point) const
{
    checkNumbers(point, "The point for World2d::bodyAt");
    struct Search {
        b2Vec2       point;
        PhysicsBody* found{nullptr};
    } search{toMeters(point)};

    auto check = [](b2ShapeId shape, void* context) {
        auto& search = *static_cast<Search*>(context);
        PhysicsBody* body = PhysicsBody::of(shape);
        if (body && b2Shape_TestPoint(shape, search.point)) {
            search.found = body;
        }
        return !search.found; // go on until there's one
    };
    b2World_OverlapAABB(id(), search.point, {{0, 0}, {0, 0}}, b2DefaultQueryFilter(), check, &search);
    return search.found ? Body2d{search.found->shared_from_this()} : Body2d{};
}

void World2d::drawWalls(Canvas2d& g, Color color) const
{
    if (B2_IS_NON_NULL(world->walls)) {
        for (b2ShapeId shape : shapesOf(world->walls)) {
            drawShape(g, shape, color, TRANSPARENT);
        }
    }
}

} // namespace mssm
