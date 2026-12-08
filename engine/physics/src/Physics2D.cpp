#include "forge/physics/Physics2D.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace forge::physics {

namespace {

static_assert(sizeof(b2BodyId) <= sizeof(std::uint64_t));
static_assert(sizeof(b2ChainId) <= sizeof(std::uint64_t));
static_assert(sizeof(b2JointId) <= sizeof(std::uint64_t));

b2BodyId ToB2BodyId(std::uint64_t raw) {
    b2BodyId id{};
    std::memcpy(&id, &raw, sizeof(b2BodyId));
    return id;
}

std::uint64_t FromB2BodyId(b2BodyId id) {
    std::uint64_t raw = 0;
    std::memcpy(&raw, &id, sizeof(b2BodyId));
    return raw;
}

b2ChainId ToB2ChainId(std::uint64_t raw) {
    b2ChainId id{};
    std::memcpy(&id, &raw, sizeof(b2ChainId));
    return id;
}

std::uint64_t FromB2ChainId(b2ChainId id) {
    std::uint64_t raw = 0;
    std::memcpy(&raw, &id, sizeof(b2ChainId));
    return raw;
}

b2JointId ToB2JointId(std::uint64_t raw) {
    b2JointId id{};
    std::memcpy(&id, &raw, sizeof(b2JointId));
    return id;
}

std::uint64_t FromB2JointId(b2JointId id) {
    std::uint64_t raw = 0;
    std::memcpy(&raw, &id, sizeof(b2JointId));
    return raw;
}

b2BodyType ToB2Type(BodyType2D t) {
    switch (t) {
    case BodyType2D::Static: return b2_staticBody;
    case BodyType2D::Dynamic: return b2_dynamicBody;
    case BodyType2D::Kinematic: return b2_kinematicBody;
    default: return b2_dynamicBody;
    }
}

bool CreateBodyForEntity(b2WorldId worldId,
                         forge::ecs::Registry& registry,
                         forge::ecs::Entity entity,
                         forge::math::Transform& tr,
                         RigidBody2DComponent& rb) {
    if (!B2_IS_NON_NULL(worldId)) {
        return false;
    }
    if (rb.runtimeBodyId != 0) {
        return true;
    }
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = ToB2Type(rb.type);
    bd.position = {tr.position.x, tr.position.y};
    const float angleZ = 2.0f * std::atan2(tr.rotation.z, tr.rotation.w);
    bd.rotation = b2MakeRot(angleZ);
    bd.linearDamping = rb.linearDamping;
    bd.angularDamping = rb.angularDamping;
    bd.gravityScale = rb.gravityScale;
    bd.motionLocks.angularZ = rb.fixedRotation;
    const b2BodyId bodyId = b2CreateBody(worldId, &bd);
    rb.runtimeBodyId = FromB2BodyId(bodyId);

    if (registry.Has<BoxCollider2DComponent>(entity)) {
        const auto& box = registry.Get<BoxCollider2DComponent>(entity);
        b2ShapeDef sd = b2DefaultShapeDef();
        sd.density = box.density;
        sd.material.friction = box.friction;
        sd.material.restitution = box.restitution;
        sd.isSensor = box.isSensor;
        const b2Polygon poly = b2MakeOffsetBox(box.halfSize.x, box.halfSize.y,
                                               {box.offset.x, box.offset.y},
                                               b2MakeRot(0.0f));
        b2CreatePolygonShape(bodyId, &sd, &poly);
    }
    if (registry.Has<CircleCollider2DComponent>(entity)) {
        const auto& circle = registry.Get<CircleCollider2DComponent>(entity);
        b2ShapeDef sd = b2DefaultShapeDef();
        sd.density = circle.density;
        sd.material.friction = circle.friction;
        sd.material.restitution = circle.restitution;
        sd.isSensor = circle.isSensor;
        const b2Circle c{{circle.offset.x, circle.offset.y}, circle.radius};
        b2CreateCircleShape(bodyId, &sd, &c);
    }
    return true;
}

} // namespace

struct PhysicsWorld2D::Impl {
    b2WorldId worldId{b2_nullWorldId};
};

PhysicsWorld2D::PhysicsWorld2D() : m_impl(std::make_unique<Impl>()) {}
PhysicsWorld2D::~PhysicsWorld2D() { Shutdown(); }

bool PhysicsWorld2D::Init(const forge::math::Vec2& gravity) {
    Shutdown();
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = {gravity.x, gravity.y};
    m_impl->worldId = b2CreateWorld(&def);
    return B2_IS_NON_NULL(m_impl->worldId);
}

void PhysicsWorld2D::Shutdown() {
    if (m_impl != nullptr && B2_IS_NON_NULL(m_impl->worldId)) {
        b2DestroyWorld(m_impl->worldId);
        m_impl->worldId = b2_nullWorldId;
    }
}

void PhysicsWorld2D::SetGravity(const forge::math::Vec2& gravity) {
    if (m_impl != nullptr && B2_IS_NON_NULL(m_impl->worldId)) {
        b2World_SetGravity(m_impl->worldId, {gravity.x, gravity.y});
    }
}

bool PhysicsWorld2D::EnsureBodyCreated(forge::ecs::Registry& registry, forge::ecs::Entity entity) {
    if (m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return false;
    }
    if (!registry.Has<forge::math::Transform>(entity) || !registry.Has<RigidBody2DComponent>(entity)) {
        return false;
    }
    auto& tr = registry.Get<forge::math::Transform>(entity);
    auto& rb = registry.Get<RigidBody2DComponent>(entity);
    return CreateBodyForEntity(m_impl->worldId, registry, entity, tr, rb);
}

void PhysicsWorld2D::DestroyEntityBody(forge::ecs::Registry& registry, forge::ecs::Entity entity) {
    if (m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return;
    }
    if (!registry.Valid(entity) || !registry.Has<RigidBody2DComponent>(entity)) {
        return;
    }
    auto& rb = registry.Get<RigidBody2DComponent>(entity);
    if (rb.runtimeBodyId != 0) {
        const b2BodyId bodyId = ToB2BodyId(rb.runtimeBodyId);
        if (b2Body_IsValid(bodyId)) {
            b2DestroyBody(bodyId);
        }
        rb.runtimeBodyId = 0;
    }
}

TerrainChainHandle PhysicsWorld2D::CreateTerrainChain(std::span<const forge::math::Vec2> points,
                                                      float friction,
                                                      float restitution) {
    TerrainChainHandle out{};
    if (m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId) || points.size() < 2) {
        return out;
    }

    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_staticBody;
    bd.position = {0.0f, 0.0f};
    const b2BodyId bodyId = b2CreateBody(m_impl->worldId, &bd);

    // Box2D v3 chains are one-sided with normal pointing right of segment direction.
    // Callers pass terrain left-to-right (+X); store vertices right-to-left (-X) so
    // the ground normal points upward (+Y).
    std::vector<b2Vec2> pts;
    pts.reserve(points.size());
    if (points.back().x > points.front().x) {
        for (auto it = points.rbegin(); it != points.rend(); ++it) {
            pts.push_back({it->x, it->y});
        }
    } else {
        for (const auto& p : points) {
            pts.push_back({p.x, p.y});
        }
    }

    b2SurfaceMaterial mat = b2DefaultSurfaceMaterial();
    mat.friction = friction;
    mat.restitution = restitution;

    b2ChainDef cd = b2DefaultChainDef();
    cd.points = pts.data();
    cd.pointCount = static_cast<int>(pts.size());
    cd.ghost1 = {2.0f * pts[0].x - pts[1].x, 2.0f * pts[0].y - pts[1].y};
    cd.ghost2 = {2.0f * pts.back().x - pts[pts.size() - 2].x,
                 2.0f * pts.back().y - pts[pts.size() - 2].y};
    cd.materials = &mat;
    cd.materialCount = 1;
    cd.isLoop = false;

    const b2ChainId chainId = b2CreateChain(bodyId, &cd);
    out.bodyId = FromB2BodyId(bodyId);
    out.chainId = FromB2ChainId(chainId);
    return out;
}

void PhysicsWorld2D::DestroyTerrainChain(const TerrainChainHandle& handle) {
    if (m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return;
    }
    if (handle.chainId != 0) {
        const b2ChainId cid = ToB2ChainId(handle.chainId);
        if (b2Chain_IsValid(cid)) {
            b2DestroyChain(cid);
        }
    }
    if (handle.bodyId != 0) {
        const b2BodyId bid = ToB2BodyId(handle.bodyId);
        if (b2Body_IsValid(bid)) {
            b2DestroyBody(bid);
        }
    }
}

std::uint64_t PhysicsWorld2D::CreateWheelJoint(const RigidBody2DComponent& chassis,
                                               const RigidBody2DComponent& wheel,
                                               const WheelJointDesc& desc) {
    if (m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId) ||
        chassis.runtimeBodyId == 0 || wheel.runtimeBodyId == 0) {
        return 0;
    }

    b2WheelJointDef wd = b2DefaultWheelJointDef();
    wd.base.bodyIdA = ToB2BodyId(chassis.runtimeBodyId);
    wd.base.bodyIdB = ToB2BodyId(wheel.runtimeBodyId);
    wd.base.collideConnected = false;

    const float axisAngle = std::atan2(desc.localAxis.y, desc.localAxis.x);
    wd.base.localFrameA.p = {desc.localAnchorOnChassis.x, desc.localAnchorOnChassis.y};
    wd.base.localFrameA.q = b2MakeRot(axisAngle);
    wd.base.localFrameB.p = {0.0f, 0.0f};
    wd.base.localFrameB.q = b2MakeRot(0.0f);

    wd.enableSpring = true;
    wd.hertz = desc.hertz;
    wd.dampingRatio = desc.dampingRatio;
    wd.enableLimit = true;
    wd.lowerTranslation = desc.lowerTranslation;
    wd.upperTranslation = desc.upperTranslation;
    wd.enableMotor = desc.enableMotor;
    wd.maxMotorTorque = desc.maxMotorTorque;
    wd.motorSpeed = desc.motorSpeed;

    const b2JointId jid = b2CreateWheelJoint(m_impl->worldId, &wd);
    return FromB2JointId(jid);
}

std::uint64_t PhysicsWorld2D::CreateWeldJoint(const RigidBody2DComponent& bodyA,
                                              const RigidBody2DComponent& bodyB,
                                              const forge::math::Vec2& localAnchorOnA) {
    if (m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId) ||
        bodyA.runtimeBodyId == 0 || bodyB.runtimeBodyId == 0) {
        return 0;
    }

    b2WeldJointDef wd = b2DefaultWeldJointDef();
    wd.base.bodyIdA = ToB2BodyId(bodyA.runtimeBodyId);
    wd.base.bodyIdB = ToB2BodyId(bodyB.runtimeBodyId);
    wd.base.collideConnected = false;
    wd.base.localFrameA.p = {localAnchorOnA.x, localAnchorOnA.y};
    wd.base.localFrameA.q = b2MakeRot(0.0f);
    wd.base.localFrameB.p = {0.0f, 0.0f};
    wd.base.localFrameB.q = b2MakeRot(0.0f);
    wd.linearHertz = 0.0f;
    wd.angularHertz = 0.0f;
    wd.linearDampingRatio = 1.0f;
    wd.angularDampingRatio = 1.0f;

    const b2JointId jid = b2CreateWeldJoint(m_impl->worldId, &wd);
    return FromB2JointId(jid);
}

void PhysicsWorld2D::SetWheelJointMotor(std::uint64_t jointHandle,
                                        float motorSpeed,
                                        float maxTorque) {
    if (jointHandle == 0 || m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return;
    }
    const b2JointId jid = ToB2JointId(jointHandle);
    if (b2Joint_IsValid(jid)) {
        b2WheelJoint_SetMaxMotorTorque(jid, maxTorque);
        b2WheelJoint_SetTargetMotorSpeed(jid, motorSpeed);
    }
}

void PhysicsWorld2D::SetWheelJointSuspension(std::uint64_t jointHandle,
                                             float hertz,
                                             float dampingRatio) {
    if (jointHandle == 0 || m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return;
    }
    const b2JointId jid = ToB2JointId(jointHandle);
    if (b2Joint_IsValid(jid)) {
        b2WheelJoint_SetSpringHertz(jid, hertz);
        b2WheelJoint_SetSpringDampingRatio(jid, dampingRatio);
    }
}

void PhysicsWorld2D::DestroyJoint(std::uint64_t jointHandle) {
    if (jointHandle == 0 || m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return;
    }
    const b2JointId jid = ToB2JointId(jointHandle);
    if (b2Joint_IsValid(jid)) {
        b2DestroyJoint(jid);
    }
}

void PhysicsWorld2D::Step(float dt, forge::ecs::Registry& registry) {
    if (!B2_IS_NON_NULL(m_impl->worldId)) {
        return;
    }

    auto view = registry.View<forge::math::Transform, RigidBody2DComponent>();
    for (auto [entity, tr, rb] : view.each()) {
        if (rb.runtimeBodyId == 0) {
            CreateBodyForEntity(m_impl->worldId, registry, entity, tr, rb);
        }
    }

    b2World_Step(m_impl->worldId, dt, 4);

    for (auto [entity, tr, rb] : view.each()) {
        if (rb.runtimeBodyId == 0 || rb.type == BodyType2D::Static) {
            continue;
        }
        const b2BodyId bodyId = ToB2BodyId(rb.runtimeBodyId);
        const b2Vec2 pos = b2Body_GetPosition(bodyId);
        const b2Rot rot = b2Body_GetRotation(bodyId);
        tr.position.x = pos.x;
        tr.position.y = pos.y;
        const float angle = b2Rot_GetAngle(rot);
        tr.rotation = glm::angleAxis(angle, forge::math::Vec3(0.0f, 0.0f, 1.0f));
    }
}

void PhysicsWorld2D::SetLinearVelocity(const RigidBody2DComponent& rb,
                                       const forge::math::Vec2& vel) {
    if (rb.runtimeBodyId != 0) {
        b2Body_SetLinearVelocity(ToB2BodyId(rb.runtimeBodyId), {vel.x, vel.y});
    }
}

forge::math::Vec2 PhysicsWorld2D::GetLinearVelocity(const RigidBody2DComponent& rb) const {
    if (rb.runtimeBodyId == 0) {
        return {0.0f, 0.0f};
    }
    const b2Vec2 v = b2Body_GetLinearVelocity(ToB2BodyId(rb.runtimeBodyId));
    return {v.x, v.y};
}

void PhysicsWorld2D::ApplyForce(const RigidBody2DComponent& rb, const forge::math::Vec2& force) {
    if (rb.runtimeBodyId != 0) {
        b2Body_ApplyForceToCenter(ToB2BodyId(rb.runtimeBodyId), {force.x, force.y}, true);
    }
}

void PhysicsWorld2D::ApplyTorque(const RigidBody2DComponent& rb, float torque) {
    if (rb.runtimeBodyId != 0) {
        b2Body_ApplyTorque(ToB2BodyId(rb.runtimeBodyId), torque, true);
    }
}

void PhysicsWorld2D::SetAngularVelocity(const RigidBody2DComponent& rb, float omega) {
    if (rb.runtimeBodyId != 0) {
        b2Body_SetAngularVelocity(ToB2BodyId(rb.runtimeBodyId), omega);
    }
}

float PhysicsWorld2D::GetAngle(const RigidBody2DComponent& rb) const {
    if (rb.runtimeBodyId == 0) {
        return 0.0f;
    }
    return b2Rot_GetAngle(b2Body_GetRotation(ToB2BodyId(rb.runtimeBodyId)));
}

float PhysicsWorld2D::GetAngularVelocity(const RigidBody2DComponent& rb) const {
    if (rb.runtimeBodyId == 0) {
        return 0.0f;
    }
    return b2Body_GetAngularVelocity(ToB2BodyId(rb.runtimeBodyId));
}

bool PhysicsWorld2D::HasAnyContact(const RigidBody2DComponent& rb) const {
    if (rb.runtimeBodyId == 0 || m_impl == nullptr || !B2_IS_NON_NULL(m_impl->worldId)) {
        return false;
    }
    const b2BodyId bodyId = ToB2BodyId(rb.runtimeBodyId);
    if (!b2Body_IsValid(bodyId)) {
        return false;
    }
    const int cap = b2Body_GetContactCapacity(bodyId);
    if (cap <= 0) {
        return false;
    }
    std::vector<b2ContactData> contacts(static_cast<std::size_t>(cap));
    const int count = b2Body_GetContactData(bodyId, contacts.data(), cap);
    for (int i = 0; i < count; ++i) {
        if (contacts[static_cast<std::size_t>(i)].manifold.pointCount > 0) {
            return true;
        }
    }
    return false;
}

RaycastHit2D PhysicsWorld2D::Raycast(const forge::math::Vec2& origin,
                                     const forge::math::Vec2& dir,
                                     float maxDistance) const {
    RaycastHit2D out;
    if (!B2_IS_NON_NULL(m_impl->worldId)) {
        return out;
    }
    const b2Vec2 translation{dir.x * maxDistance, dir.y * maxDistance};
    const b2RayResult res =
        b2World_CastRayClosest(m_impl->worldId, {origin.x, origin.y}, translation,
                               b2DefaultQueryFilter());
    if (res.hit) {
        out.hit = true;
        out.point = {res.point.x, res.point.y};
        out.normal = {res.normal.x, res.normal.y};
        out.fraction = res.fraction;
    }
    return out;
}

} // namespace forge::physics
