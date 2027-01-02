#ifndef PHYSICS3DINTERNAL_H
#define PHYSICS3DINTERNAL_H

// What World3d, Body3d and Player3d share. Apps don't need this.

#include "rotation.h"
#include "vec3d.h"
#include "walls.h"

#include <Jolt/Jolt.h> // always the first of Jolt's files

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mssm {

// Throws an error if a number is infinite or not a number, because Jolt could crash with it
void checkNumber(double number, const std::string& what);
void checkNumbers(Vec3d numbers, const std::string& what);

JPH::Vec3 toJolt(Vec3d v);
JPH::Quat toJolt(const Rotation& rotation);
Vec3d     fromJolt(JPH::Vec3 v);

// Jolt keeps some things for the whole program. This sets them up once, before anything else.
struct JoltSetup {
    JoltSetup();
};

namespace layers {
constexpr JPH::ObjectLayer Walls = 0; // never move
constexpr JPH::ObjectLayer Moving = 1;
constexpr JPH::ObjectLayer Players = 2;
constexpr JPH::uint        Count = 3;
}

// Which layers stop each other
struct LayerPairs {
    JPH::BroadPhaseLayerInterfaceTable broad{layers::Count, layers::Count};
    JPH::ObjectLayerPairFilterTable    pairs{layers::Count};

    LayerPairs();
};
struct Layers : LayerPairs {
    // This reads the others only once, so they have to be complete before it's made
    JPH::ObjectVsBroadPhaseLayerFilterTable broadPairs{broad, layers::Count, pairs, layers::Count};
};

struct PhysicsBody3d;
struct PhysicsPlayer3d;
class SolidLand;

struct PhysicsWorld3d : JPH::ContactListener {
    JoltSetup                         setup; // before the rest
    Layers                            layers;
    JPH::TempAllocatorMalloc          memory;
    JPH::JobSystemSingleThreaded      jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem                system;
    std::vector<JPH::BodyID>          walls;
    std::vector<PhysicsPlayer3d*>     players; // each one adds and removes itself
    std::vector<PhysicsBody3d*>       ours;    // all others that can move, also
    std::unique_ptr<SolidLand>        land;    // empty if there is none
    Walls                             grounds; // for how high they are. Jolt has them too, but its rays can go through an edge.
    bool                              hasNewWalls{false};
    int                               updates{0};

    explicit PhysicsWorld3d(Vec3d gravity);
    ~PhysicsWorld3d() override;
    PhysicsWorld3d(const PhysicsWorld3d&) = delete;
    PhysicsWorld3d& operator=(const PhysicsWorld3d&) = delete;

    JPH::BodyInterface& bodies() { return system.GetBodyInterfaceNoLock(); } // there's only one thread

    void wakeAround(const JPH::BodyID& id); // what stood on it can fall now
    void wakeAll();

    // Makes something that never moves, but doesn't add it yet
    JPH::BodyID createWall(const JPH::Shape* shape, Vec3d pos, const Rotation& rotation = {});

    // Everything within a distance of a body, with the direction to it
    template <typename Function>
    void forEachContact(const JPH::BodyID& id, float distance, Function&& function) const;

    // Jolt asks this for each pair that's about to touch
    JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg base, const JPH::CollideShapeResult& result) override;

    // Jolt calls this when something starts to touch
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& contact, JPH::ContactSettings& settings) override;
};

struct PhysicsBody3d : std::enable_shared_from_this<PhysicsBody3d> {
    std::shared_ptr<PhysicsWorld3d> world;
    JPH::BodyID                     id;
    double                          hitSpeed{0};
    int                             hitUpdate{-1}; // the update when that was

    // It stays where it is until there is land below it, and then goes on with these
    bool      isWaiting{false};
    JPH::Vec3 velocityBefore{JPH::Vec3::sZero()};
    JPH::Vec3 spinBefore{JPH::Vec3::sZero()};

    PhysicsBody3d(std::shared_ptr<PhysicsWorld3d> world, JPH::BodyID id);
    ~PhysicsBody3d();
    PhysicsBody3d(const PhysicsBody3d&) = delete;
    PhysicsBody3d& operator=(const PhysicsBody3d&) = delete;

    JPH::Body& joltBody() const;

    static PhysicsBody3d* of(const JPH::Body& body); // null for a wall or a player
};

// Jolt's character isn't a body, but looks around and moves by itself. So that other things notice
// it, there's a body inside it, which always goes along.
struct PhysicsPlayer3d : JPH::CharacterContactListener {
    std::shared_ptr<PhysicsWorld3d>  world;
    JPH::Ref<JPH::CharacterVirtual>  character;
    float                            stepHeight{0.3f};
    float                            halfHeight{0}; // from the center to the feet
    JPH::Vec3                        walk{JPH::Vec3::sZero()};
    JPH::Vec3                        carried{JPH::Vec3::sZero()}; // from a platform it was on, or a throw. Only along the ground.
    float                            fallSpeed{0};                // up is positive
    JPH::Vec3                        moved{JPH::Vec3::sZero()};   // its real velocity
    std::optional<float>             jump;                        // the speed, if it should jump in the next update
    bool                             isLaunched{false};
    bool                             isOnEdge{false}; // of a step, on the way up or down
    bool                             isWaiting{false}; // until there is land below it

    PhysicsPlayer3d(std::shared_ptr<PhysicsWorld3d> world, const JPH::CharacterVirtualSettings& settings, Vec3d pos);
    ~PhysicsPlayer3d() override;
    PhysicsPlayer3d(const PhysicsPlayer3d&) = delete;
    PhysicsPlayer3d& operator=(const PhysicsPlayer3d&) = delete;

    bool isSteady() const; // on something that isn't too steep where it touches it
    bool isStanding() const { return isOnEdge || isSteady(); }
    void update(float seconds);
    bool climbStep(JPH::Vec3 wanted, JPH::Vec3 before, float seconds);
    bool isAboveFloor() const;

    // Jolt asks this for everything that the character touches
    bool OnContactValidate(const JPH::CharacterVirtual* character, const JPH::CharacterContact& contact) override;

    // Jolt calls this before it moves along something that's in the way
    void OnContactSolve(const JPH::CharacterVirtual* character, const JPH::BodyID& body, const JPH::SubShapeID& part, JPH::RVec3Arg place,
                        JPH::Vec3Arg normal, JPH::Vec3Arg contactVelocity, const JPH::PhysicsMaterial* material, JPH::Vec3Arg velocity,
                        JPH::Vec3& newVelocity) override;
};

template <typename Function>
void PhysicsWorld3d::forEachContact(const JPH::BodyID& id, float distance, Function&& function) const
{
    JPH::CollideShapeSettings settings;
    settings.mMaxSeparationDistance = distance;
    settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;

    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
    const JPH::Body&            own = *system.GetBodyLockInterfaceNoLock().TryGetBody(id);
    JPH::IgnoreSingleBodyFilter others{id};
    system.GetNarrowPhaseQueryNoLock().CollideShape(own.GetShape(), JPH::Vec3::sOne(), own.GetCenterOfMassTransform(), settings,
                                                    own.GetCenterOfMassPosition(), hits, {}, {}, others);
    for (const auto& hit : hits.mHits) {
        function(hit.mBodyID2, fromJolt(hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero())));
    }
}

} // namespace mssm

#endif // PHYSICS3DINTERNAL_H
