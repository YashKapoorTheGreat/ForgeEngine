#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"

#include <cstdint>
#include <memory>
#include <span>

namespace forge::physics {

enum class BodyType2D : std::uint8_t {
    Static = 0,
    Dynamic,
    Kinematic
};

struct RigidBody2DComponent {
    BodyType2D type{BodyType2D::Dynamic};
    float linearDamping{0.0f};
    float angularDamping{0.0f};
    float gravityScale{1.0f};
    bool fixedRotation{false};
    std::uint64_t runtimeBodyId{0};
};

struct BoxCollider2DComponent {
    forge::math::Vec2 halfSize{0.5f, 0.5f};
    forge::math::Vec2 offset{0.0f, 0.0f};
    float density{1.0f};
    float friction{0.5f};
    float restitution{0.1f};
    bool isSensor{false};
};

struct CircleCollider2DComponent {
    float radius{0.5f};
    forge::math::Vec2 offset{0.0f, 0.0f};
    float density{1.0f};
    float friction{0.5f};
    float restitution{0.1f};
    bool isSensor{false};
};

struct RaycastHit2D {
    bool hit{false};
    forge::math::Vec2 point{0.0f};
    forge::math::Vec2 normal{0.0f};
    float fraction{1.0f};
};

/// @brief Opaque handle to a static 2D Box2D chain collider (e.g., rolling terrain).
struct TerrainChainHandle {
    std::uint64_t bodyId{0};
    std::uint64_t chainId{0};
};

/// @brief Configuration for a 2D spring-damper wheel suspension + motor joint.
struct WheelJointDesc {
    forge::math::Vec2 localAnchorOnChassis{0.0f, 0.0f};
    forge::math::Vec2 localAxis{0.0f, 1.0f};
    float hertz{5.0f};
    float dampingRatio{0.6f};
    float lowerTranslation{-0.25f};
    float upperTranslation{0.25f};
    bool enableMotor{true};
    float maxMotorTorque{25.0f};
    float motorSpeed{0.0f};
};

/// @brief 2D rigid-body physics world backed by Box2D v3.
class PhysicsWorld2D {
public:
    PhysicsWorld2D();
    ~PhysicsWorld2D();

    PhysicsWorld2D(const PhysicsWorld2D&) = delete;
    PhysicsWorld2D& operator=(const PhysicsWorld2D&) = delete;

    bool Init(const forge::math::Vec2& gravity = {0.0f, -9.81f});
    void Shutdown();
    void SetGravity(const forge::math::Vec2& gravity);

    void Step(float dt, forge::ecs::Registry& registry);
    bool EnsureBodyCreated(forge::ecs::Registry& registry, forge::ecs::Entity entity);
    void DestroyEntityBody(forge::ecs::Registry& registry, forge::ecs::Entity entity);

    [[nodiscard]] TerrainChainHandle CreateTerrainChain(std::span<const forge::math::Vec2> points,
                                                        float friction = 0.9f,
                                                        float restitution = 0.05f);
    void DestroyTerrainChain(const TerrainChainHandle& handle);

    [[nodiscard]] std::uint64_t CreateWheelJoint(const RigidBody2DComponent& chassis,
                                                 const RigidBody2DComponent& wheel,
                                                 const WheelJointDesc& desc);
    [[nodiscard]] std::uint64_t CreateWeldJoint(const RigidBody2DComponent& bodyA,
                                                const RigidBody2DComponent& bodyB,
                                                const forge::math::Vec2& localAnchorOnA);
    void SetWheelJointMotor(std::uint64_t jointHandle, float motorSpeed, float maxTorque);
    void SetWheelJointSuspension(std::uint64_t jointHandle, float hertz, float dampingRatio);
    void DestroyJoint(std::uint64_t jointHandle);

    void SetLinearVelocity(const RigidBody2DComponent& rb, const forge::math::Vec2& vel);
    [[nodiscard]] forge::math::Vec2 GetLinearVelocity(const RigidBody2DComponent& rb) const;
    void ApplyForce(const RigidBody2DComponent& rb, const forge::math::Vec2& force);
    void ApplyTorque(const RigidBody2DComponent& rb, float torque);
    void SetAngularVelocity(const RigidBody2DComponent& rb, float omega);
    [[nodiscard]] float GetAngle(const RigidBody2DComponent& rb) const;
    [[nodiscard]] float GetAngularVelocity(const RigidBody2DComponent& rb) const;
    [[nodiscard]] bool HasAnyContact(const RigidBody2DComponent& rb) const;

    [[nodiscard]] RaycastHit2D Raycast(const forge::math::Vec2& origin,
                                       const forge::math::Vec2& dir,
                                       float maxDistance) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace forge::physics
