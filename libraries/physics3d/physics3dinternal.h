#ifndef PHYSICS3DINTERNAL_H
#define PHYSICS3DINTERNAL_H

// What World3d and Body3d share. Apps don't need this.

#include "rotation.h"
#include "vec3d.h"
#include "walls.h"

#include <Jolt/Jolt.h> // always the first of Jolt's files

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <memory>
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
constexpr JPH::uint        Count = 2;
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

struct PhysicsWorld3d : JPH::ContactListener {
    JoltSetup                         setup; // before the rest
    Layers                            layers;
    JPH::TempAllocatorMalloc          memory;
    JPH::JobSystemSingleThreaded      jobs{JPH::cMaxPhysicsJobs};
    JPH::PhysicsSystem                system;
    std::vector<JPH::BodyID>          walls;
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

    // Jolt calls this when something starts to touch
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& contact, JPH::ContactSettings& settings) override;
};

struct PhysicsBody3d : std::enable_shared_from_this<PhysicsBody3d> {
    std::shared_ptr<PhysicsWorld3d> world;
    JPH::BodyID                     id;
    double                          hitSpeed{0};
    int                             hitUpdate{-1}; // the update when that was

    PhysicsBody3d(std::shared_ptr<PhysicsWorld3d> world, JPH::BodyID id);
    ~PhysicsBody3d();
    PhysicsBody3d(const PhysicsBody3d&) = delete;
    PhysicsBody3d& operator=(const PhysicsBody3d&) = delete;

    JPH::Body& joltBody() const;

    static PhysicsBody3d* of(const JPH::Body& body); // null for a wall
};

} // namespace mssm

#endif // PHYSICS3DINTERNAL_H
