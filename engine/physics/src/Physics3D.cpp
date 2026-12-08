#include "forge/physics/Physics3D.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace forge::physics {

namespace {

namespace Layers {
static constexpr JPH::ObjectLayer NON_MOVING = 0;
static constexpr JPH::ObjectLayer MOVING = 1;
static constexpr JPH::ObjectLayer NUM_LAYERS = 2;
} // namespace Layers

namespace BroadPhaseLayers {
static constexpr JPH::BroadPhaseLayer NON_MOVING(0);
static constexpr JPH::BroadPhaseLayer MOVING(1);
static constexpr JPH::uint NUM_LAYERS(2);
} // namespace BroadPhaseLayers

class BPLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    BPLayerInterfaceImpl() {
        m_objectToBroadPhase[Layers::NON_MOVING] = BroadPhaseLayers::NON_MOVING;
        m_objectToBroadPhase[Layers::MOVING] = BroadPhaseLayers::MOVING;
    }
    JPH::uint GetNumBroadPhaseLayers() const override { return BroadPhaseLayers::NUM_LAYERS; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override {
        return m_objectToBroadPhase[inLayer];
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override {
        return inLayer == BroadPhaseLayers::NON_MOVING ? "NON_MOVING" : "MOVING";
    }
#endif

private:
    JPH::BroadPhaseLayer m_objectToBroadPhase[Layers::NUM_LAYERS];
};

class ObjectVsBroadPhaseLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::BroadPhaseLayer inLayer2) const override {
        if (inLayer1 == Layers::NON_MOVING) {
            return inLayer2 == BroadPhaseLayers::MOVING;
        }
        return true;
    }
};

class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer inObject1, JPH::ObjectLayer inObject2) const override {
        if (inObject1 == Layers::NON_MOVING) {
            return inObject2 == Layers::MOVING;
        }
        return true;
    }
};

std::atomic<int> g_joltRefCount{0};

void EnsureJoltGlobalInit() {
    if (g_joltRefCount.fetch_add(1) == 0) {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }
}

void ReleaseJoltGlobal() {
    if (g_joltRefCount.fetch_sub(1) == 1) {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
}

JPH::EMotionType ToJoltMotion(BodyType3D t) {
    switch (t) {
    case BodyType3D::Static: return JPH::EMotionType::Static;
    case BodyType3D::Dynamic: return JPH::EMotionType::Dynamic;
    case BodyType3D::Kinematic: return JPH::EMotionType::Kinematic;
    default: return JPH::EMotionType::Dynamic;
    }
}

RaycastHit3D CastRayImpl(JPH::PhysicsSystem& system,
                         const forge::math::Vec3& origin,
                         const forge::math::Vec3& dir,
                         float maxDistance,
                         JPH::BodyID ignoreBody) {
    RaycastHit3D out;
    const JPH::RRayCast ray({origin.x, origin.y, origin.z},
                            {dir.x * maxDistance, dir.y * maxDistance, dir.z * maxDistance});
    JPH::RayCastResult hit;
    JPH::IgnoreSingleBodyFilter bodyFilter(ignoreBody);
    const bool gotHit =
        ignoreBody.IsInvalid()
            ? system.GetNarrowPhaseQuery().CastRay(ray, hit)
            : system.GetNarrowPhaseQuery().CastRay(ray, hit, {}, {}, bodyFilter);
    if (gotHit) {
        out.hit = true;
        out.fraction = hit.mFraction;
        out.point = origin + dir * (maxDistance * hit.mFraction);
        JPH::BodyLockRead lock(system.GetBodyLockInterface(), hit.mBodyID);
        if (lock.Succeeded()) {
            const JPH::Vec3 n = lock.GetBody().GetWorldSpaceSurfaceNormal(
                hit.mSubShapeID2, ray.GetPointOnRay(hit.mFraction));
            out.normal = {n.GetX(), n.GetY(), n.GetZ()};
        } else {
            out.normal = {0.0f, 1.0f, 0.0f};
        }
    }
    return out;
}

} // namespace

struct PhysicsWorld3D::Impl {
    BPLayerInterfaceImpl bpInterface;
    ObjectVsBroadPhaseLayerFilterImpl objVsBpFilter;
    ObjectLayerPairFilterImpl objPairFilter;
    std::unique_ptr<JPH::TempAllocatorImpl> tempAlloc;
    std::unique_ptr<JPH::JobSystemThreadPool> jobSys;
    std::unique_ptr<JPH::PhysicsSystem> system;
    bool initialized{false};
};

PhysicsWorld3D::PhysicsWorld3D() : m_impl(std::make_unique<Impl>()) {
    EnsureJoltGlobalInit();
}

PhysicsWorld3D::~PhysicsWorld3D() {
    Shutdown();
    ReleaseJoltGlobal();
}

bool PhysicsWorld3D::Init(const forge::math::Vec3& gravity) {
    Shutdown();
    m_impl->tempAlloc = std::make_unique<JPH::TempAllocatorImpl>(10 * 1024 * 1024);
    m_impl->jobSys = std::make_unique<JPH::JobSystemThreadPool>(
        JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 2);
    m_impl->system = std::make_unique<JPH::PhysicsSystem>();
    m_impl->system->Init(2048, 0, 2048, 2048, m_impl->bpInterface, m_impl->objVsBpFilter,
                         m_impl->objPairFilter);
    m_impl->system->SetGravity({gravity.x, gravity.y, gravity.z});
    m_impl->initialized = true;
    return true;
}

void PhysicsWorld3D::Shutdown() {
    if (m_impl != nullptr && m_impl->initialized) {
        m_impl->system.reset();
        m_impl->jobSys.reset();
        m_impl->tempAlloc.reset();
        m_impl->initialized = false;
    }
}

void PhysicsWorld3D::Reset(forge::ecs::Registry& registry, const forge::math::Vec3& gravity) {
    for (auto [entity, rb] : registry.View<RigidBody3DComponent>().each()) {
        rb.runtimeBodyId = 0xFFFFFFFFu;
    }
    for (auto [entity, cc] : registry.View<CharacterController3DComponent>().each()) {
        cc.runtimeBodyId = 0xFFFFFFFFu;
        cc.grounded = false;
    }
    Init(gravity);
}

void PhysicsWorld3D::Step(float dt, forge::ecs::Registry& registry) {
    if (!m_impl->initialized) {
        return;
    }
    auto& bodyIf = m_impl->system->GetBodyInterface();
    auto view = registry.View<forge::math::Transform, RigidBody3DComponent>();

    for (auto [entity, tr, rb] : view.each()) {
        if (rb.runtimeBodyId == 0xFFFFFFFFu) {
            JPH::ShapeRefC shape;
            if (registry.Has<BoxCollider3DComponent>(entity)) {
                const auto& box = registry.Get<BoxCollider3DComponent>(entity);
                shape = new JPH::BoxShape({box.halfExtents.x, box.halfExtents.y, box.halfExtents.z});
            } else if (registry.Has<SphereCollider3DComponent>(entity)) {
                const auto& sph = registry.Get<SphereCollider3DComponent>(entity);
                shape = new JPH::SphereShape(sph.radius);
            } else {
                shape = new JPH::BoxShape({0.5f, 0.5f, 0.5f});
            }

            const JPH::ObjectLayer layer =
                rb.type == BodyType3D::Static ? Layers::NON_MOVING : Layers::MOVING;
            const forge::math::Quat qNorm = glm::normalize(tr.rotation);
            JPH::BodyCreationSettings settings(
                shape, {tr.position.x, tr.position.y, tr.position.z},
                {qNorm.x, qNorm.y, qNorm.z, qNorm.w}, ToJoltMotion(rb.type), layer);
            settings.mFriction = rb.friction;
            settings.mRestitution = rb.restitution;

            const JPH::BodyID id = bodyIf.CreateAndAddBody(
                settings,
                rb.type == BodyType3D::Static ? JPH::EActivation::DontActivate
                                              : JPH::EActivation::Activate);
            rb.runtimeBodyId = id.GetIndexAndSequenceNumber();
        }
    }

    // Character controllers (upright dynamic capsules with locked rotation)
    auto ccView = registry.View<forge::math::Transform, CharacterController3DComponent>();
    for (auto [entity, tr, cc] : ccView.each()) {
        const float halfCyl = std::max(0.1f, (cc.height * 0.5f) - cc.radius);
        const float centerOffset = halfCyl + cc.radius;

        if (cc.runtimeBodyId == 0xFFFFFFFFu) {
            JPH::ShapeRefC shape = new JPH::CapsuleShape(halfCyl, cc.radius);
            JPH::BodyCreationSettings settings(
                shape, {tr.position.x, tr.position.y + centerOffset, tr.position.z},
                JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, Layers::MOVING);
            settings.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX |
                                    JPH::EAllowedDOFs::TranslationY |
                                    JPH::EAllowedDOFs::TranslationZ;
            settings.mFriction = 0.2f;
            settings.mRestitution = 0.0f;
            const JPH::BodyID id = bodyIf.CreateAndAddBody(settings, JPH::EActivation::Activate);
            cc.runtimeBodyId = id.GetIndexAndSequenceNumber();
        }

        const JPH::BodyID id(cc.runtimeBodyId);
        const JPH::RVec3 curPos = bodyIf.GetCenterOfMassPosition(id);
        const JPH::Vec3 curVel = bodyIf.GetLinearVelocity(id);

        // Ground & slope raycast just below capsule feet (ignoring character's own capsule)
        const float rayStartY = static_cast<float>(curPos.GetY()) - halfCyl;
        const auto groundHit = CastRayImpl(
            *m_impl->system,
            {static_cast<float>(curPos.GetX()), rayStartY, static_cast<float>(curPos.GetZ())},
            {0.0f, -1.0f, 0.0f}, cc.radius + 0.14f, id);
        const float minSlopeY = std::cos(forge::math::Radians(cc.maxSlopeDeg));
        cc.grounded = groundHit.hit && groundHit.normal.y >= minSlopeY;

        if (cc.grounded) {
            cc.coyoteTimer = cc.coyoteTimeSec;
        } else {
            cc.coyoteTimer = std::max(0.0f, cc.coyoteTimer - dt);
        }

        if (cc.jumpRequested) {
            cc.jumpBufferTimer = cc.jumpBufferSec;
            cc.jumpRequested = false;
        } else {
            cc.jumpBufferTimer = std::max(0.0f, cc.jumpBufferTimer - dt);
        }

        float vy = curVel.GetY();
        if (cc.jumpBufferTimer > 0.0f && cc.coyoteTimer > 0.0f) {
            vy = cc.jumpSpeed;
            cc.grounded = false;
            cc.coyoteTimer = 0.0f;
            cc.jumpBufferTimer = 0.0f;
        }

        const float wishLen =
            std::sqrt(cc.moveInput.x * cc.moveInput.x + cc.moveInput.z * cc.moveInput.z);
        const float normScale = wishLen > 1.0f ? (1.0f / wishLen) : 1.0f;
        const float targetVx = cc.moveInput.x * normScale * cc.moveSpeed;
        const float targetVz = cc.moveInput.z * normScale * cc.moveSpeed;
        const float rate = cc.grounded
                               ? ((wishLen > 0.01f) ? cc.acceleration : cc.deceleration)
                               : ((wishLen > 0.01f) ? (cc.acceleration * cc.airControl) : 2.0f);
        const float dvx = targetVx - curVel.GetX();
        const float dvz = targetVz - curVel.GetZ();
        const float dvLen = std::sqrt(dvx * dvx + dvz * dvz);
        const float maxStep = rate * dt;
        const float factor = (dvLen > maxStep && dvLen > 1e-5f) ? (maxStep / dvLen) : 1.0f;
        const float vx = curVel.GetX() + dvx * factor;
        const float vz = curVel.GetZ() + dvz * factor;

        bodyIf.SetLinearVelocity(id, {vx, vy, vz});
        bodyIf.ActivateBody(id);
    }

    m_impl->system->Update(dt, 1, m_impl->tempAlloc.get(), m_impl->jobSys.get());

    for (auto [entity, tr, rb] : view.each()) {
        if (rb.runtimeBodyId == 0xFFFFFFFFu || rb.type == BodyType3D::Static) {
            continue;
        }
        const JPH::BodyID id(rb.runtimeBodyId);
        const JPH::RVec3 p = bodyIf.GetCenterOfMassPosition(id);
        const JPH::Quat q = bodyIf.GetRotation(id);
        tr.position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()),
                       static_cast<float>(p.GetZ())};
        tr.rotation = {q.GetW(), q.GetX(), q.GetY(), q.GetZ()};
    }

    for (auto [entity, tr, cc] : ccView.each()) {
        if (cc.runtimeBodyId == 0xFFFFFFFFu) {
            continue;
        }
        const float halfCyl = std::max(0.1f, (cc.height * 0.5f) - cc.radius);
        const float centerOffset = halfCyl + cc.radius;
        const JPH::RVec3 p = bodyIf.GetCenterOfMassPosition(JPH::BodyID(cc.runtimeBodyId));
        tr.position = {static_cast<float>(p.GetX()), static_cast<float>(p.GetY()) - centerOffset,
                       static_cast<float>(p.GetZ())};
    }
}

void PhysicsWorld3D::SetLinearVelocity(const RigidBody3DComponent& rb,
                                       const forge::math::Vec3& vel) {
    if (m_impl->initialized && rb.runtimeBodyId != 0xFFFFFFFFu) {
        m_impl->system->GetBodyInterface().SetLinearVelocity(JPH::BodyID(rb.runtimeBodyId),
                                                             {vel.x, vel.y, vel.z});
    }
}

forge::math::Vec3 PhysicsWorld3D::GetLinearVelocity(const RigidBody3DComponent& rb) const {
    if (!m_impl->initialized || rb.runtimeBodyId == 0xFFFFFFFFu) {
        return {0.0f, 0.0f, 0.0f};
    }
    const JPH::Vec3 v =
        m_impl->system->GetBodyInterface().GetLinearVelocity(JPH::BodyID(rb.runtimeBodyId));
    return {v.GetX(), v.GetY(), v.GetZ()};
}

RaycastHit3D PhysicsWorld3D::Raycast(const forge::math::Vec3& origin,
                                     const forge::math::Vec3& dir,
                                     float maxDistance) const {
    if (!m_impl->initialized) {
        return {};
    }
    return CastRayImpl(*m_impl->system, origin, dir, maxDistance, JPH::BodyID());
}

} // namespace forge::physics
