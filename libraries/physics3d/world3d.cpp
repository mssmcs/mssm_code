#include "world3d.h"

#include "physics3dinternal.h"
#include "solidland.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <tuple>

namespace mssm {

// ---------------------------------------------------------- shared with Body3d

void checkNumber(double number, const std::string& what)
{
    if (!std::isfinite(number)) {
        throw std::invalid_argument(what + " isn't a number. Was something divided by 0?");
    }
}

void checkNumbers(Vec3d numbers, const std::string& what)
{
    checkNumber(numbers.x, what);
    checkNumber(numbers.y, what);
    checkNumber(numbers.z, what);
}

JPH::Vec3 toJolt(Vec3d v)
{
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

JPH::Quat toJolt(const Rotation& rotation)
{
    JPH::Vec3 x = toJolt(rotation * Vec3d{1, 0, 0});
    JPH::Vec3 y = toJolt(rotation * Vec3d{0, 1, 0});
    JPH::Vec3 z = toJolt(rotation * Vec3d{0, 0, 1});
    return JPH::Mat44(JPH::Vec4(x, 0), JPH::Vec4(y, 0), JPH::Vec4(z, 0), JPH::Vec4(0, 0, 0, 1)).GetQuaternion().Normalized();
}

Vec3d fromJolt(JPH::Vec3 v)
{
    return {v.GetX(), v.GetY(), v.GetZ()};
}

JoltSetup::JoltSetup()
{
    [[maybe_unused]] static const bool isDone = [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory; // stays until the program ends
        JPH::RegisterTypes();
        return true;
    }();
}

LayerPairs::LayerPairs()
{
    for (JPH::ObjectLayer layer : {layers::Walls, layers::Moving, layers::Players}) {
        broad.MapObjectToBroadPhaseLayer(layer, JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(layer)));
        pairs.EnableCollision(layers::Moving, layer);
        pairs.EnableCollision(layers::Players, layer);
    }
}

namespace {

constexpr JPH::uint MostBodies = 200000;  // walls too
constexpr JPH::uint MostContacts = 65536; // at the same time

} // namespace

PhysicsWorld3d::PhysicsWorld3d(Vec3d gravity)
{
    checkNumbers(gravity, "The gravity of a World3d");
    system.Init(MostBodies, 0, MostContacts, MostContacts, layers.broad, layers.broadPairs, layers.pairs);
    system.SetGravity(toJolt(gravity));
    system.SetContactListener(this);
}

PhysicsWorld3d::~PhysicsWorld3d()
{
    land.reset(); // it has bodies here
    if (!walls.empty()) {
        bodies().RemoveBodies(walls.data(), static_cast<int>(walls.size()));
        bodies().DestroyBodies(walls.data(), static_cast<int>(walls.size()));
    }
}

void PhysicsWorld3d::wakeAround(const JPH::BodyID& id)
{
    JPH::AABox box = bodies().GetTransformedShape(id).GetWorldSpaceBounds();
    box.ExpandBy(JPH::Vec3::sReplicate(0.1f));
    bodies().ActivateBodiesInAABox(box, system.GetDefaultBroadPhaseLayerFilter(layers::Moving), system.GetDefaultLayerFilter(layers::Moving));
}

void PhysicsWorld3d::wakeAll()
{
    JPH::BodyIDVector all;
    system.GetBodies(all);
    for (JPH::BodyID id : all) {
        if (bodies().GetMotionType(id) == JPH::EMotionType::Dynamic) {
            bodies().ActivateBody(id);
        }
    }
}

void PhysicsWorld3d::OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& contact, JPH::ContactSettings&)
{
    // How fast they come together, at the first place where they touch
    JPH::RVec3 place = contact.GetWorldSpaceContactPointOn1(0);
    double     speed = (a.GetPointVelocity(place) - b.GetPointVelocity(place)).Dot(contact.mWorldSpaceNormal);
    for (const JPH::Body* body : {&a, &b}) {
        if (PhysicsBody3d* ours = PhysicsBody3d::of(*body)) {
            double before = ours->hitUpdate == updates ? ours->hitSpeed : 0;
            ours->hitSpeed = std::max(before, speed);
            ours->hitUpdate = updates;
        }
    }
}

JPH::ValidateResult PhysicsWorld3d::OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg base, const JPH::CollideShapeResult& result)
{
    // For Jolt, the body inside a player is like a wall. That's right for a ball, which bounces off,
    // but a heavy barrel shouldn't stop. The player notices it and gets out of its way.
    for (const PhysicsPlayer3d* player : players) {
        JPH::BodyID inside = player->character->GetInnerBodyID();
        if (inside == a.GetID() || inside == b.GetID()) {
            const JPH::Body& other = inside == a.GetID() ? b : a;
            if (other.IsDynamic() && other.GetMotionProperties()->GetInverseMass() * player->character->GetMass() < 1) {
                return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
            }
        }
    }
    if (land && b.IsStatic()) { // Jolt makes sure that it's never a
        const JPH::Vec3 away = -result.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero());
        return land->isSideOfTile(b, result.mSubShapeID2, base + result.mContactPointOn2, away) ? JPH::ValidateResult::RejectContact
                                                                                                 : JPH::ValidateResult::AcceptContact;
    }
    return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
}

PhysicsBody3d::PhysicsBody3d(std::shared_ptr<PhysicsWorld3d> world, JPH::BodyID id) : world{std::move(world)}, id{id}
{
    this->world->bodies().SetUserData(id, reinterpret_cast<JPH::uint64>(this));
    this->world->ours.push_back(this);
}

PhysicsBody3d::~PhysicsBody3d()
{
    std::erase(world->ours, this);
    world->wakeAround(id);
    world->bodies().RemoveBody(id);
    world->bodies().DestroyBody(id);
}

JPH::Body& PhysicsBody3d::joltBody() const
{
    return *world->system.GetBodyLockInterfaceNoLock().TryGetBody(id);
}

PhysicsBody3d* PhysicsBody3d::of(const JPH::Body& body)
{
    return reinterpret_cast<PhysicsBody3d*>(body.GetUserData());
}

// --------------------------------------------------------------------- World3d

namespace {

constexpr double SmallestSize = 0.01; // Jolt can't handle much smaller ones
constexpr float  Friction = 0.6f;

void checkSize(Vec3d size, const std::string& function)
{
    if (!(std::min({size.x, size.y, size.z}) >= SmallestSize) || !std::isfinite(size.x + size.y + size.z)) {
        throw std::invalid_argument("World3d::" + function + ": every size has to be at least 0.01, which is 1 cm");
    }
}

void checkMass(double mass, const std::string& function)
{
    if (!(mass > 0) || !std::isfinite(mass)) {
        throw std::invalid_argument("World3d::" + function + ": the mass has to be larger than 0");
    }
}

// Jolt makes edges a bit round, because it's faster
float edgeRadius(Vec3d size)
{
    return static_cast<float>(std::min(0.05, 0.1 * std::min({size.x, size.y, size.z})));
}

JPH::ShapeRefC boxShape(Vec3d size, const std::string& function)
{
    checkSize(size, function);
    return new JPH::BoxShape(toJolt(size / 2), edgeRadius(size));
}

JPH::ShapeRefC sphereShape(double radius)
{
    checkSize(Vec3d{2, 2, 2} * radius, "addSphere");
    return new JPH::SphereShape(static_cast<float>(radius));
}

JPH::BodyCreationSettings settingsFor(const JPH::Shape* shape, Vec3d pos, const Rotation& rotation, JPH::EMotionType type)
{
    checkNumbers(pos, "The position of a Body3d or a wall");
    JPH::BodyCreationSettings settings(shape, toJolt(pos), toJolt(rotation), type,
                                       type == JPH::EMotionType::Static ? layers::Walls : layers::Moving);
    settings.mFriction = Friction;
    return settings;
}

JPH::BodyID create(PhysicsWorld3d& world, const JPH::BodyCreationSettings& settings)
{
    JPH::Body* body = world.bodies().CreateBody(settings);
    if (!body) {
        throw std::runtime_error("There are too many bodies and walls in a World3d. It can have " + std::to_string(MostBodies) + ".");
    }
    return body->GetID();
}

JPH::BodyID addMoving(PhysicsWorld3d& world, const JPH::Shape* shape, Vec3d pos, const Rotation& rotation, double mass, const std::string& function)
{
    checkMass(mass, function);
    bool isRound = shape->GetSubType() != JPH::EShapeSubType::Box;
    auto settings = settingsFor(shape, pos, rotation, JPH::EMotionType::Dynamic);
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = static_cast<float>(mass);
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast; // so that fast things don't go through walls
    settings.mEnhancedInternalEdgeRemoval = true;              // so that the edges between triangles don't stop things
    settings.mLinearDamping = 0;
    settings.mAngularDamping = isRound ? 0.5f : 0.05f; // so that a ball on flat ground stops some day
    JPH::BodyID id = create(world, settings);
    world.bodies().AddBody(id, JPH::EActivation::Activate);
    return id;
}

JPH::BodyID addMovingPlatform(PhysicsWorld3d& world, Vec3d size, Vec3d pos, const Rotation& rotation)
{
    JPH::ShapeRefC shape = boxShape(size, "addPlatform");
    JPH::BodyID    id = create(world, settingsFor(shape, pos, rotation, JPH::EMotionType::Kinematic));
    world.bodies().AddBody(id, JPH::EActivation::Activate);
    return id;
}

// Something that never moves
struct Wall {
    JPH::ShapeRefC shape;
    Vec3d          pos;
    Rotation       rotation;
};

// Adding all of them together is faster
void addToWalls(PhysicsWorld3d& world, const std::vector<Wall>& walls)
{
    if (walls.empty()) {
        return;
    }
    std::vector<JPH::BodyID> ids;
    ids.reserve(walls.size());
    try {
        for (const Wall& wall : walls) {
            ids.push_back(world.createWall(wall.shape, wall.pos, wall.rotation));
        }
    }
    catch (...) {
        world.bodies().DestroyBodies(ids.data(), static_cast<int>(ids.size()));
        throw;
    }
    int  count = static_cast<int>(ids.size());
    auto prepared = world.bodies().AddBodiesPrepare(ids.data(), count);
    world.bodies().AddBodiesFinalize(ids.data(), count, prepared, JPH::EActivation::DontActivate);
    world.walls.insert(world.walls.end(), ids.begin(), ids.end());
    world.hasNewWalls = true;
}

} // namespace

JPH::BodyID PhysicsWorld3d::createWall(const JPH::Shape* shape, Vec3d pos, const Rotation& rotation)
{
    return create(*this, settingsFor(shape, pos, rotation, JPH::EMotionType::Static));
}

World3d::World3d(Vec3d gravity) : world{std::make_shared<PhysicsWorld3d>(gravity)}
{
}

void World3d::setGravity(Vec3d gravity)
{
    checkNumbers(gravity, "The gravity of a World3d");
    world->system.SetGravity(toJolt(gravity));
    world->wakeAll();
}

Body3d World3d::addBox(const Object3d& object, double mass)
{
    JPH::ShapeRefC shape = boxShape(object.box().size, "addBox");
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMoving(*world, shape, object.pos, object.rotation, mass, "addBox"))};
}

Body3d World3d::addBox(const Cuboid& box, double mass)
{
    JPH::ShapeRefC shape = boxShape(box.size, "addBox");
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMoving(*world, shape, box.center, {}, mass, "addBox"))};
}

Body3d World3d::addSphere(const Object3d& object, double mass)
{
    JPH::ShapeRefC shape = sphereShape(object.sphere().radius);
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMoving(*world, shape, object.pos, object.rotation, mass, "addSphere"))};
}

Body3d World3d::addSphere(const Sphere& sphere, double mass)
{
    JPH::ShapeRefC shape = sphereShape(sphere.radius);
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMoving(*world, shape, sphere.center, {}, mass, "addSphere"))};
}

Body3d World3d::addCylinder(const Object3d& object, double mass)
{
    Vec3d size = object.box().size;
    checkSize(size, "addCylinder");
    auto           radius = static_cast<float>((size.x + size.z) / 4);
    JPH::ShapeRefC shape = new JPH::CylinderShape(static_cast<float>(size.y / 2), radius, edgeRadius(size));
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMoving(*world, shape, object.pos, object.rotation, mass, "addCylinder"))};
}

Body3d World3d::addPlatform(const Object3d& object)
{
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMovingPlatform(*world, object.box().size, object.pos, object.rotation))};
}

Body3d World3d::addPlatform(const Cuboid& box)
{
    return Body3d{std::make_shared<PhysicsBody3d>(world, addMovingPlatform(*world, box.size, box.center, {}))};
}

Player3d World3d::addPlayer(const Object3d& object, double mass)
{
    Vec3d size = object.box().size;
    checkSize(size, "addPlayer");
    checkNumbers(object.pos, "The position of a Player3d");
    checkMass(mass, "addPlayer");

    // A capsule: a cylinder with half a ball at both ends. The gap around it is part of its size.
    double height = size.y;
    double radius = std::min((size.x + size.z) / 4, height / 2);
    double gap = std::min(0.02, radius / 5);
    double straight = height / 2 - radius; // half of the part between the balls
    radius -= gap;

    JPH::ShapeRefC shape;
    if (straight > 0.001) {
        shape = new JPH::CapsuleShape(static_cast<float>(straight), static_cast<float>(radius));
    }
    else {
        shape = new JPH::SphereShape(static_cast<float>(radius));
    }
    JPH::CharacterVirtualSettings settings;
    settings.mShape = shape;
    settings.mInnerBodyShape = shape;
    settings.mInnerBodyLayer = layers::Players;
    settings.mShapeOffset = {0, static_cast<float>(-gap), 0}; // because Jolt moves it up by the gap
    settings.mCharacterPadding = static_cast<float>(gap);
    settings.mMass = static_cast<float>(mass);
    settings.mMaxStrength = 300;
    settings.mBackFaceMode = JPH::EBackFaceMode::IgnoreBackFaces; // as for the other things on the ground
    settings.mEnhancedInternalEdgeRemoval = true;
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), static_cast<float>(straight)); // only the ball at the bottom can stand

    auto player = std::make_shared<PhysicsPlayer3d>(world, settings, object.pos);
    player->stepHeight = static_cast<float>(std::min(0.3, 0.2 * height));
    player->halfHeight = static_cast<float>(height / 2);
    return Player3d{player};
}

void World3d::addWall(const Object3d& object)
{
    addToWalls(*world, {{boxShape(object.box().size, "addWall"), object.pos, object.rotation}});
}

void World3d::addWall(const Cuboid& box)
{
    addToWalls(*world, {{boxShape(box.size, "addWall"), box.center, {}}});
}

void World3d::addWalls(const ModelCopies& copies)
{
    addWalls(copies, copies.wholeModel());
}

void World3d::addWalls(const ModelCopies& copies, const Cuboid& part)
{
    // Most copies have one of a few sizes, or all of them have the same. They can share a shape.
    std::map<std::tuple<double, double, double>, JPH::ShapeRefC> shapes;

    std::vector<Wall> walls;
    for (const auto& copy : copies.places()) {
        Vec3d size = part.size * copy.scale;
        auto& shape = shapes[{size.x, size.y, size.z}];
        if (!shape) {
            shape = boxShape(size, "addWalls");
        }
        walls.push_back({shape, copy.pos + copy.rotation * (part.center * copy.scale), copy.rotation});
    }
    addToWalls(*world, walls);
}

void World3d::addGround(const Object3d& ground)
{
    JPH::TriangleList triangles;
    auto              corners = ground.triangleCorners();
    for (size_t i = 0; i + 2 < corners.size(); i += 3) {
        for (size_t corner = i; corner < i + 3; corner++) {
            checkNumbers(corners[corner], "A corner of the ground");
        }
        triangles.push_back({toJolt(corners[i]), toJolt(corners[i + 1]), toJolt(corners[i + 2])});
    }
    auto shape = JPH::MeshShapeSettings(triangles).Create();
    if (shape.HasError()) {
        throw std::invalid_argument("World3d::addGround: this model can't be ground. Jolt says: " + std::string(shape.GetError().c_str()));
    }
    addToWalls(*world, {{shape.Get(), {0, 0, 0}, {}}});
    world->grounds.addGround(ground);
}

void World3d::addLand(const Land& land)
{
    world->wakeAll();
    world->land = std::make_unique<SolidLand>(*world, land.ground);
}

void World3d::clearWalls()
{
    if (world->walls.empty()) {
        return;
    }
    int count = static_cast<int>(world->walls.size());
    world->wakeAll();
    world->bodies().RemoveBodies(world->walls.data(), count);
    world->bodies().DestroyBodies(world->walls.data(), count);
    world->walls.clear();
    world->grounds.clear();
}

std::optional<double> World3d::groundBelow(Vec3d pos) const
{
    checkNumbers(pos, "The place for World3d::groundBelow");
    auto height = world->grounds.groundBelow(pos);
    if (world->land) {
        if (auto onLand = world->land->walls().groundBelow(pos); onLand && (!height || *onLand > *height)) {
            height = onLand;
        }
    }
    return height;
}

void World3d::update(double seconds)
{
    checkNumber(seconds, "The time for World3d::update");
    world->updates++;
    if (world->hasNewWalls) {
        world->system.OptimizeBroadPhase();
        world->hasNewWalls = false;
    }

    // After a long pause, such as when the window is dragged, it goes on from where it was
    seconds = std::clamp(seconds, 0.0, 0.1);
    if (seconds == 0) {
        return;
    }
    if (world->land) {
        world->land->update(seconds);
    }
    // Long steps are less exact. This is one step for each frame at 60 frames per second, even
    // if some frames are a bit longer.
    int steps = static_cast<int>(std::ceil(seconds * 48));
    for (PhysicsPlayer3d* player : world->players) {
        for (int i = 0; i < steps && !player->isWaiting; i++) {
            player->update(static_cast<float>(seconds / steps));
        }
    }
    world->system.Update(static_cast<float>(seconds), steps, &world->memory, &world->jobs);
}

namespace {

// For a ray from the player's eyes, which starts inside the player
struct NotPlayers : JPH::ObjectLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer != layers::Players; }
};

} // namespace

Body3d World3d::bodyAt(const Ray& ray) const
{
    checkNumbers(ray.start, "The start of a ray");
    checkNumbers(ray.direction, "The direction of a ray");
    double length = ray.direction.magnitude();
    if (length == 0) {
        return {};
    }
    double farthest = 10000;
    if (world->land) { // only a part of it is solid, but it always hides what's behind it
        farthest = std::min(farthest, hitDistance(ray, world->land->walls()).value_or(farthest) + 0.01);
    }
    JPH::RayCastResult hit;
    if (!world->system.GetNarrowPhaseQueryNoLock().CastRay({toJolt(ray.start), toJolt(ray.direction * (farthest / length))}, hit, {}, NotPlayers{})) {
        return {};
    }
    PhysicsBody3d* found = PhysicsBody3d::of(*world->system.GetBodyLockInterfaceNoLock().TryGetBody(hit.mBodyID));
    return found ? Body3d{found->shared_from_this()} : Body3d{};
}

} // namespace mssm
