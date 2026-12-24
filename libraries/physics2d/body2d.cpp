#include "body2d.h"

#include "physicsinternal.h"

#include <algorithm>
#include <numbers>
#include <stdexcept>

namespace mssm {

namespace {

// Everything that the body is really against. Box2D also lists what's only very close.
template <typename Function>
void forEachContact(b2BodyId id, Function&& function)
{
    std::vector<b2ContactData> contacts(b2Body_GetContactCapacity(id));
    contacts.resize(b2Body_GetContactData(id, contacts.data(), static_cast<int>(contacts.size())));
    for (const auto& contact : contacts) {
        const b2Manifold& manifold = contact.manifold;
        bool isClose = std::any_of(manifold.points, manifold.points + manifold.pointCount, [](const b2ManifoldPoint& point) {
            return point.separation < 0.01f; // half a pixel
        });
        if (isClose) {
            bool     isFirst = B2_ID_EQUALS(b2Shape_GetBody(contact.shapeIdA), id);
            b2ShapeId other = isFirst ? contact.shapeIdB : contact.shapeIdA;
            Vec2d    toOther = Vec2d{manifold.normal.x, manifold.normal.y} * (isFirst ? 1 : -1);
            function(b2Shape_GetBody(other), toOther);
        }
    }
}

} // namespace

Body2d::Body2d(std::shared_ptr<PhysicsBody> body) : body{std::move(body)}
{
}

PhysicsBody& Body2d::get() const
{
    if (!body) {
        throw std::logic_error("This Body2d is empty. Assign one to it from World2d::addBox or another add function.");
    }
    return *body;
}

b2BodyId Body2d::id() const
{
    return get().id;
}

Vec2d Body2d::pos() const
{
    return toPixels(b2Body_GetPosition(id()));
}

double Body2d::angle() const
{
    return b2Rot_GetAngle(b2Body_GetRotation(id()));
}

Vec2d Body2d::velocity() const
{
    return toPixels(b2Body_GetLinearVelocity(id()));
}

double Body2d::spin() const
{
    return b2Body_GetAngularVelocity(id());
}

double Body2d::mass() const
{
    return b2Body_GetMass(id());
}

void Body2d::setPos(Vec2d pos)
{
    checkNumbers(pos, "The position of a Body2d");
    b2Body_WakeTouching(id()); // what stood on it can fall now
    b2Body_SetTransform(id(), toMeters(pos), b2Body_GetRotation(id()));
    b2Body_SetAwake(id(), true);
}

void Body2d::setAngle(double angle)
{
    checkNumber(angle, "The angle of a Body2d");
    b2Body_WakeTouching(id());
    double turns = std::remainder(angle, 2 * std::numbers::pi);
    b2Body_SetTransform(id(), b2Body_GetPosition(id()), b2MakeRot(static_cast<float>(turns)));
    b2Body_SetAwake(id(), true);
}

void Body2d::setVelocity(Vec2d velocity)
{
    checkNumbers(velocity, "The velocity of a Body2d");
    b2Body_SetLinearVelocity(id(), toMeters(velocity));
}

void Body2d::setSpin(double spin)
{
    checkNumber(spin, "The spin of a Body2d");
    b2Body_SetAngularVelocity(id(), static_cast<float>(spin));
}

void Body2d::setBounce(double bounce)
{
    checkNumber(bounce, "The bounce of a Body2d");
    for (b2ShapeId shape : shapesOf(id())) {
        b2Shape_SetRestitution(shape, static_cast<float>(std::max(0.0, bounce)));
    }
}

void Body2d::setFriction(double friction)
{
    checkNumber(friction, "The friction of a Body2d");
    for (b2ShapeId shape : shapesOf(id())) {
        b2Shape_SetFriction(shape, static_cast<float>(std::max(0.0, friction)));
    }
}

void Body2d::setCanTurn(bool canTurn)
{
    b2MotionLocks locks = b2Body_GetMotionLocks(id());
    locks.angularZ = !canTurn;
    b2Body_SetMotionLocks(id(), locks);
}

void Body2d::setGravityScale(double scale)
{
    checkNumber(scale, "The gravity scale of a Body2d");
    b2Body_SetGravityScale(id(), static_cast<float>(scale));
    b2Body_SetAwake(id(), true);
}

void Body2d::applyForce(Vec2d force)
{
    applyForce(force, toPixels(b2Body_GetWorldCenter(id())));
}

void Body2d::applyForce(Vec2d force, Vec2d at)
{
    checkNumbers(force, "The force on a Body2d");
    checkNumbers(at, "The place of a force");
    get().world->forces.push_back({id(), toMeters(force), toMeters(at)});
}

void Body2d::applyImpulse(Vec2d impulse)
{
    applyImpulse(impulse, toPixels(b2Body_GetWorldCenter(id())));
}

void Body2d::applyImpulse(Vec2d impulse, Vec2d at)
{
    checkNumbers(impulse, "The impulse on a Body2d");
    checkNumbers(at, "The place of an impulse");
    b2Body_ApplyLinearImpulse(id(), toMeters(impulse), toMeters(at), true);
}

Sides Body2d::blocked() const
{
    Sides sides;
    forEachContact(id(), [&](b2BodyId, Vec2d toOther) {
        const double steep = 0.7; // about 45 degrees
        sides.left |= toOther.x < -steep;
        sides.right |= toOther.x > steep;
        sides.top |= toOther.y < -steep;
        sides.bottom |= toOther.y > steep;
    });
    return sides;
}

bool Body2d::touches(const Body2d& other) const
{
    bool found = false;
    forEachContact(id(), [&](b2BodyId touched, Vec2d) { found |= B2_ID_EQUALS(touched, other.id()); });
    return found;
}

double Body2d::hitSpeed() const
{
    const PhysicsBody& b = get();
    return b.hitUpdate == b.world->updates ? b.hitSpeed : 0;
}

bool Body2d::isResting() const
{
    return !b2Body_IsAwake(id());
}

bool Body2d::contains(Vec2d point) const
{
    return std::ranges::any_of(shapesOf(id()), [&](b2ShapeId shape) { return b2Shape_TestPoint(shape, toMeters(point)); });
}

void Body2d::place(Sprite& sprite) const
{
    sprite.pos = pos();
    sprite.angle = angle();
}

void Body2d::draw(Canvas2d& g, Color border, Color fill) const
{
    for (b2ShapeId shape : shapesOf(id())) {
        drawShape(g, shape, border, fill);
    }
}

} // namespace mssm
