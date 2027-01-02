#include "player3d.h"

#include "physics3dinternal.h"
#include "solidland.h"

#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mssm {

PhysicsPlayer3d::PhysicsPlayer3d(std::shared_ptr<PhysicsWorld3d> world, const JPH::CharacterVirtualSettings& settings, Vec3d pos)
    : world{std::move(world)},
      character{new JPH::CharacterVirtual(&settings, toJolt(pos), JPH::Quat::sIdentity(), &this->world->system)}
{
    if (character->GetInnerBodyID().IsInvalid()) {
        throw std::runtime_error("There are too many bodies and walls in a World3d to add a player.");
    }
    character->SetListener(this);
    this->world->players.push_back(this);
}

PhysicsPlayer3d::~PhysicsPlayer3d()
{
    std::erase(world->players, this);
    world->wakeAround(character->GetInnerBodyID());
}

bool PhysicsPlayer3d::isSteady() const
{
    // Jolt's WalkStairs says OnGround even on the edge of a step
    return character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround && !character->IsSlopeTooSteep(character->GetGroundNormal());
}

void PhysicsPlayer3d::update(float seconds)
{
    auto      broadLayer = world->system.GetDefaultBroadPhaseLayerFilter(layers::Players);
    auto      layer = world->system.GetDefaultLayerFilter(layers::Players);
    JPH::Vec3 gravity = world->system.GetGravity();
    JPH::Vec3 up = JPH::Vec3::sAxisY();
    JPH::Vec3 before = character->GetPosition();

    bool isJumping = isStanding() && !isLaunched && jump.has_value();
    bool wasStanding = isStanding() && !isLaunched;
    if (isOnEdge && walk.IsNearZero() && !isJumping) {
        wasStanding = false; // it slides off, instead of floating next to the edge
    }
    JPH::Vec3 velocity = walk;
    if (wasStanding) {
        character->UpdateGroundVelocity();
        JPH::Vec3 ground = character->GetGroundVelocity();
        JPH::Vec3 normal = character->GetGroundNormal();
        carried = ground - ground.GetY() * up;
        fallSpeed = isJumping ? std::max(0.0f, ground.GetY()) + *jump : 0;
        velocity += carried;
        if (isJumping) {
            velocity += fallSpeed * up;
        }
        else {
            // Along the slope, so that it's as fast uphill as on flat ground and doesn't hop downhill
            float rise = -normal.Dot(walk) / std::max(normal.GetY(), 0.2f);
            if (character->IsSlopeTooSteep(normal)) {
                rise = std::min(rise, 0.0f); // the edge of a step. It can only go down there by itself.
            }
            velocity += (ground.GetY() + rise) * up;
        }
    }
    else {
        fallSpeed += gravity.GetY() * seconds;
        carried += (gravity - gravity.GetY() * up) * seconds;
        // It can't walk up a slope that it slides down
        velocity = character->CancelVelocityTowardsSteepSlopes(walk) + carried + fallSpeed * up;
    }
    jump.reset();
    isLaunched = false;

    character->SetLinearVelocity(velocity);
    character->Update(seconds, gravity, broadLayer, layer, {}, {}, world->memory);
    bool climbed = false;
    if (wasStanding && !isJumping) {
        climbed = climbStep(velocity - velocity.GetY() * up, before, seconds);
        if (!climbed && !isSteady()) {
            character->StickToFloor(-stepHeight * up, broadLayer, layer, {}, {}, world->memory);
        }
    }
    isOnEdge = wasStanding && !isJumping && !isSteady() && (climbed || isAboveFloor());
    moved = (character->GetPosition() - before) / seconds;

    // Something stopped it, such as a ceiling, or a slope that it slides down
    if (fallSpeed > 0) {
        fallSpeed = std::clamp(moved.GetY(), 0.0f, fallSpeed);
    }
    else {
        fallSpeed = std::clamp(moved.GetY(), fallSpeed, 0.0f);
    }
    if (character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnSteepGround) {
        // It gets faster while it slides, also sideways
        JPH::Vec3 normal = character->GetGroundNormal();
        JPH::Vec3 downhill = (normal - normal.GetY() * up).NormalizedOr(JPH::Vec3::sZero());
        carried = std::max(0.0f, moved.Dot(downhill) - std::max(0.0f, walk.Dot(downhill))) * downhill;
    }

    if (moved.LengthSq() > 1e-6f) {
        // What rests on it has to notice that it's gone
        JPH::AABox top = world->bodies().GetTransformedShape(character->GetInnerBodyID()).GetWorldSpaceBounds();
        top.mMin.SetY(top.GetCenter().GetY());
        top.ExpandBy(JPH::Vec3::sReplicate(0.1f) + moved.Abs() * seconds);
        world->bodies().ActivateBodiesInAABox(top, broadLayer, layer);
    }
}

// Is there something that it can stand on right below its center, not more than a step below its feet?
bool PhysicsPlayer3d::isAboveFloor() const
{
    JPH::Vec3                   center = character->GetPosition();
    JPH::RRayCast               ray{center, {0, -(halfHeight + stepHeight + 0.05f), 0}};
    JPH::RayCastResult          hit;
    JPH::IgnoreSingleBodyFilter others{character->GetInnerBodyID()};
    if (!world->system.GetNarrowPhaseQueryNoLock().CastRay(ray, hit, {}, {}, others)) {
        return false;
    }
    JPH::Vec3        place = ray.GetPointOnRay(hit.mFraction);
    const JPH::Body* body = world->system.GetBodyLockInterfaceNoLock().TryGetBody(hit.mBodyID);
    return !character->IsSlopeTooSteep(body->GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, place));
}

// If a low step stopped it, this moves it up there. It can take a few updates. Says if it did.
bool PhysicsPlayer3d::climbStep(JPH::Vec3 wanted, JPH::Vec3 before, float seconds)
{
    float speed = wanted.Length();
    if (speed == 0) {
        return false;
    }
    JPH::Vec3 direction = wanted / speed;
    float     missing = speed * seconds - (character->GetPosition() - before).Dot(direction);
    if (missing < 1e-4f) {
        return false; // nothing stopped it
    }

    // It goes straight at the step, even if it walks along it at an angle
    float     best = 0.25f; // almost along the step doesn't count
    JPH::Vec3 toStep = JPH::Vec3::sZero();
    JPH::Vec3 edge = JPH::Vec3::sZero();
    for (const JPH::CharacterContact& contact : character->GetActiveContacts()) {
        if (!contact.mHadCollision || contact.mWasDiscarded || !character->IsSlopeTooSteep(contact.mSurfaceNormal)) {
            continue;
        }
        JPH::Vec3 toContact = -contact.mContactNormal;
        toContact.SetY(0);
        toContact = toContact.NormalizedOr(JPH::Vec3::sZero());
        if (float part = toContact.Dot(direction); part > best) {
            best = part;
            toStep = toContact;
            edge = contact.mPosition;
        }
    }
    if (toStep.IsNearZero()) {
        return false;
    }

    // Jolt's WalkStairs doesn't know how high the whole step is, because round feet can get up in
    // several parts. This looks down in front of the step, and then onto it from the highest place
    // that's allowed.
    constexpr float Aside = 0.05f;
    constexpr float Rounding = 0.01f;
    const auto&     query = world->system.GetNarrowPhaseQueryNoLock();
    float           floor = character->GetPosition().GetY() - halfHeight;

    JPH::IgnoreSingleBodyFilter others{character->GetInnerBodyID()};
    JPH::RayCastResult          hit;
    JPH::RRayCast               inFront{edge - Aside * toStep, {0, -2 * halfHeight, 0}};
    if (query.CastRay(inFront, hit, {}, {}, others)) {
        floor = inFront.GetPointOnRay(hit.mFraction).GetY();
    }
    JPH::Vec3 above = edge + Aside * toStep;
    above.SetY(floor + stepHeight + Rounding);
    hit = {};
    if (query.CastRay({above, {0, -stepHeight, 0}}, hit, {}, {}, others) && hit.mFraction == 0) {
        return false; // that's inside the step
    }

    constexpr float Shortest = 0.02f; // with short frames, it wouldn't get over the edge
    constexpr float Ahead = 0.15f;    // this is where it looks for something flat
    return character->WalkStairs(seconds, stepHeight * JPH::Vec3::sAxisY(), std::max(Shortest, missing) * toStep, Ahead * toStep, JPH::Vec3::sZero(),
                          world->system.GetDefaultBroadPhaseLayerFilter(layers::Players), world->system.GetDefaultLayerFilter(layers::Players), {}, {},
                          world->memory);
}

bool PhysicsPlayer3d::OnContactValidate(const JPH::CharacterVirtual*, const JPH::CharacterContact& contact)
{
    const JPH::Body* body = world->system.GetBodyLockInterfaceNoLock().TryGetBody(contact.mBodyB);
    return !world->land || !body || !world->land->isSideOfTile(*body, contact.mSubShapeIDB, contact.mPosition, contact.mContactNormal);
}

void PhysicsPlayer3d::OnContactSolve(const JPH::CharacterVirtual*, const JPH::BodyID&, const JPH::SubShapeID&, JPH::RVec3Arg, JPH::Vec3Arg normal,
                                     JPH::Vec3Arg contactVelocity, const JPH::PhysicsMaterial*, JPH::Vec3Arg, JPH::Vec3& newVelocity)
{
    // Without this, it would slide down a hill a little when it lands
    if (walk.IsNearZero() && carried.IsNearZero() && contactVelocity.IsNearZero() && !character->IsSlopeTooSteep(normal)) {
        newVelocity = JPH::Vec3::sZero();
    }
}

// -------------------------------------------------------------------- Player3d

Player3d::Player3d(std::shared_ptr<PhysicsPlayer3d> player) : player{std::move(player)}
{
}

PhysicsPlayer3d& Player3d::get() const
{
    if (!player) {
        throw std::logic_error("This Player3d is empty. Assign one to it from World3d::addPlayer.");
    }
    return *player;
}

void Player3d::walk(Vec3d velocity)
{
    checkNumbers(velocity, "The velocity for Player3d::walk");
    get().walk = toJolt({velocity.x, 0, velocity.z});
}

void Player3d::jump(double speed)
{
    checkNumber(speed, "The speed for Player3d::jump");
    if (isStanding()) {
        get().jump = static_cast<float>(speed);
    }
}

void Player3d::launch(Vec3d velocity)
{
    checkNumbers(velocity, "The velocity for Player3d::launch");
    PhysicsPlayer3d& p = get();
    p.carried = toJolt({velocity.x, 0, velocity.z});
    p.fallSpeed = static_cast<float>(velocity.y);
    p.isLaunched = true;
}

bool Player3d::isStanding() const
{
    return get().isStanding();
}

Vec3d Player3d::pos() const
{
    return fromJolt(get().character->GetPosition());
}

Vec3d Player3d::velocity() const
{
    return fromJolt(get().moved);
}

void Player3d::setPos(Vec3d pos)
{
    checkNumbers(pos, "The position of a Player3d");
    PhysicsPlayer3d& p = get();
    p.world->wakeAround(p.character->GetInnerBodyID());
    p.character->SetPosition(toJolt(pos));
    p.character->SetLinearVelocity(JPH::Vec3::sZero());
    p.character->RefreshContacts(p.world->system.GetDefaultBroadPhaseLayerFilter(layers::Players),
                                 p.world->system.GetDefaultLayerFilter(layers::Players), {}, {}, p.world->memory);
    p.carried = JPH::Vec3::sZero();
    p.moved = JPH::Vec3::sZero();
    p.fallSpeed = 0;
    p.jump.reset();
    p.isLaunched = false;
    p.isOnEdge = false;
}

void Player3d::setStrength(double newtons)
{
    checkNumber(newtons, "The strength of a Player3d");
    get().character->SetMaxStrength(static_cast<float>(std::max(0.0, newtons)));
}

void Player3d::setStepHeight(double height)
{
    checkNumber(height, "The step height of a Player3d");
    get().stepHeight = static_cast<float>(std::max(0.0, height));
}

bool Player3d::touches(const Body3d& body) const
{
    const PhysicsBody3d&   wanted = body.get();
    const PhysicsPlayer3d& p = get();
    if (p.world != wanted.world) {
        return false;
    }
    bool found = false;
    p.world->forEachContact(p.character->GetInnerBodyID(), p.character->GetCharacterPadding() + 0.02f,
                            [&](JPH::BodyID touched, Vec3d) { found |= touched == wanted.id; });
    return found;
}

void Player3d::place(Object3d& object) const
{
    object.pos = pos();
}

} // namespace mssm
