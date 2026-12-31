#include "body3d.h"

#include "physics3dinternal.h"

#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <algorithm>
#include <stdexcept>

namespace mssm {

namespace {

// Everything that the body is against, with the direction to it
template <typename Function>
void forEachContact(const PhysicsBody3d& body, Function&& function)
{
    JPH::CollideShapeSettings settings;
    settings.mMaxSeparationDistance = 0.02f; // Jolt leaves a gap of up to 2 cm between things
    settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;

    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
    const JPH::Body&          own = body.joltBody();
    JPH::IgnoreSingleBodyFilter others{body.id};
    body.world->system.GetNarrowPhaseQueryNoLock().CollideShape(own.GetShape(), JPH::Vec3::sOne(), own.GetCenterOfMassTransform(), settings,
                                                                own.GetCenterOfMassPosition(), hits, {}, {}, others);
    for (const auto& hit : hits.mHits) {
        function(hit.mBodyID2, fromJolt(hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero())));
    }
}

} // namespace

Body3d::Body3d(std::shared_ptr<PhysicsBody3d> body) : body{std::move(body)}
{
}

PhysicsBody3d& Body3d::get() const
{
    if (!body) {
        throw std::logic_error("This Body3d is empty. Assign one to it from World3d::addBox or another add function.");
    }
    return *body;
}

Vec3d Body3d::pos() const
{
    return fromJolt(get().joltBody().GetPosition());
}

Rotation Body3d::rotation() const
{
    JPH::Quat q = get().joltBody().GetRotation();
    return Rotation::fromQuaternion(q.GetW(), q.GetX(), q.GetY(), q.GetZ());
}

Vec3d Body3d::velocity() const
{
    return fromJolt(get().joltBody().GetLinearVelocity());
}

Vec3d Body3d::spin() const
{
    return fromJolt(get().joltBody().GetAngularVelocity());
}

double Body3d::mass() const
{
    const JPH::Body& b = get().joltBody();
    return b.IsDynamic() ? 1.0 / b.GetMotionProperties()->GetInverseMass() : 0;
}

void Body3d::setPos(Vec3d pos)
{
    checkNumbers(pos, "The position of a Body3d");
    PhysicsBody3d& b = get();
    b.world->wakeAround(b.id);
    b.world->bodies().SetPosition(b.id, toJolt(pos), JPH::EActivation::Activate);
}

void Body3d::setRotation(const Rotation& rotation)
{
    PhysicsBody3d& b = get();
    b.world->wakeAround(b.id);
    b.world->bodies().SetRotation(b.id, toJolt(rotation), JPH::EActivation::Activate);
}

void Body3d::setVelocity(Vec3d velocity)
{
    checkNumbers(velocity, "The velocity of a Body3d");
    get().world->bodies().SetLinearVelocity(get().id, toJolt(velocity)); // also wakes it
}

void Body3d::setSpin(Vec3d spin)
{
    checkNumbers(spin, "The spin of a Body3d");
    get().world->bodies().SetAngularVelocity(get().id, toJolt(spin));
}

void Body3d::setBounce(double bounce)
{
    checkNumber(bounce, "The bounce of a Body3d");
    get().joltBody().SetRestitution(static_cast<float>(std::clamp(bounce, 0.0, 1.0)));
}

void Body3d::setFriction(double friction)
{
    checkNumber(friction, "The friction of a Body3d");
    get().joltBody().SetFriction(static_cast<float>(std::max(0.0, friction)));
}

void Body3d::setCanTurn(bool canTurn)
{
    using JPH::EAllowedDOFs;
    JPH::Body& b = get().joltBody();
    if (!b.IsDynamic()) {
        return; // a platform only turns when it's told to
    }
    JPH::MassProperties mass = b.GetShape()->GetMassProperties();
    mass.ScaleToMass(static_cast<float>(this->mass()));
    auto moves = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
    b.GetMotionProperties()->SetMassProperties(canTurn ? EAllowedDOFs::All : moves, mass);
    if (!canTurn) {
        b.SetAngularVelocity(JPH::Vec3::sZero());
    }
}

void Body3d::setGravityScale(double scale)
{
    checkNumber(scale, "The gravity scale of a Body3d");
    PhysicsBody3d& b = get();
    if (b.joltBody().IsDynamic()) {
        b.world->bodies().SetGravityFactor(b.id, static_cast<float>(scale));
        b.world->bodies().ActivateBody(b.id);
    }
}

void Body3d::applyForce(Vec3d force)
{
    checkNumbers(force, "The force on a Body3d");
    get().world->bodies().AddForce(get().id, toJolt(force)); // Jolt forgets it after the next update
}

void Body3d::applyForce(Vec3d force, Vec3d at)
{
    checkNumbers(force, "The force on a Body3d");
    checkNumbers(at, "The place of a force");
    get().world->bodies().AddForce(get().id, toJolt(force), toJolt(at));
}

void Body3d::applyImpulse(Vec3d impulse)
{
    checkNumbers(impulse, "The impulse on a Body3d");
    get().world->bodies().AddImpulse(get().id, toJolt(impulse));
}

void Body3d::applyImpulse(Vec3d impulse, Vec3d at)
{
    checkNumbers(impulse, "The impulse on a Body3d");
    checkNumbers(at, "The place of an impulse");
    get().world->bodies().AddImpulse(get().id, toJolt(impulse), toJolt(at));
}

Sides3d Body3d::blocked() const
{
    Sides3d sides;
    forEachContact(get(), [&](JPH::BodyID, Vec3d toOther) {
        const double steep = 0.7; // about 45 degrees
        sides.left |= toOther.x < -steep;
        sides.right |= toOther.x > steep;
        sides.top |= toOther.y > steep;
        sides.bottom |= toOther.y < -steep;
        sides.front |= toOther.z < -steep;
        sides.back |= toOther.z > steep;
    });
    return sides;
}

bool Body3d::touches(const Body3d& other) const
{
    JPH::BodyID wanted = other.get().id;
    if (get().world != other.get().world) {
        return false;
    }
    bool found = false;
    forEachContact(get(), [&](JPH::BodyID touched, Vec3d) { found |= touched == wanted; });
    return found;
}

double Body3d::hitSpeed() const
{
    const PhysicsBody3d& b = get();
    return b.hitUpdate == b.world->updates ? b.hitSpeed : 0;
}

bool Body3d::isResting() const
{
    return !get().joltBody().IsActive();
}

void Body3d::place(Object3d& object) const
{
    object.pos = pos();
    object.rotation = rotation();
}

} // namespace mssm
