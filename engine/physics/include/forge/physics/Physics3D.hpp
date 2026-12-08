#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"

#include <cstdint>
#include <memory>

namespace forge::physics {

enum class BodyType3D : std::uint8_t {
    Static = 0,
    Dynamic,
    Kinematic
};

struct RigidBody3DComponent {
    BodyType3D type{BodyType3D::Dynamic};
    float mass{1.0f};
    float friction{0.5f};
    float restitution{0.1f};
    std::uint32_t runtimeBodyId{0xFFFFFFFFu};
};

struct BoxCollider3DComponent {
    forge::math::Vec3 halfExtents{0.5f, 0.5f, 0.5f};
};

struct SphereCollider3DComponent {
    float radius{0.5f};
};

struct CharacterController3DComponent {
    float moveSpeed{5.5f};
    float jumpSpeed{6.5f};
    float radius{0.35f};
    float height{1.6f};
    bool grounded{false};
    forge::math::Vec3 moveInput{0.0f};
    bool jumpRequested{false};
    std::uint32_t runtimeBodyId{0xFFFFFFFFu};

    float acceleration{42.0f};
    float deceleration{34.0f};
    float airControl{0.45f};
    float coyoteTimeSec{0.11f};
    float jumpBufferSec{0.14f};
    float maxSlopeDeg{46.0f};
    float coyoteTimer{0.0f};
    float jumpBufferTimer{0.0f};
};

struct RaycastHit3D {
    bool hit{false};
    forge::math::Vec3 point{0.0f};
    forge::math::Vec3 normal{0.0f};
    float fraction{1.0f};
};

/// @brief 3D rigid-body & character physics world backed by JoltPhysics.
class PhysicsWorld3D {
public:
    PhysicsWorld3D();
    ~PhysicsWorld3D();

    PhysicsWorld3D(const PhysicsWorld3D&) = delete;
    PhysicsWorld3D& operator=(const PhysicsWorld3D&) = delete;

    bool Init(const forge::math::Vec3& gravity = {0.0f, -9.81f, 0.0f});
    void Shutdown();
    void Reset(forge::ecs::Registry& registry,
               const forge::math::Vec3& gravity = {0.0f, -9.81f, 0.0f});

    void Step(float dt, forge::ecs::Registry& registry);

    void SetLinearVelocity(const RigidBody3DComponent& rb, const forge::math::Vec3& vel);
    [[nodiscard]] forge::math::Vec3 GetLinearVelocity(const RigidBody3DComponent& rb) const;

    [[nodiscard]] RaycastHit3D Raycast(const forge::math::Vec3& origin,
                                       const forge::math::Vec3& dir,
                                       float maxDistance) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace forge::physics
