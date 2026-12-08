#pragma once

#include "forge/core/Math.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>

namespace forge::gameplay {

/// @brief Fixed-timestep simulation accumulator with spiral-of-death guard and render alpha.
struct FixedTimestepLoop {
    float fixedDt{1.0f / 60.0f};
    std::uint32_t maxSubsteps{5U};
    float accumulator{0.0f};

    void Reset() { accumulator = 0.0f; }

    template <typename StepFn>
    std::uint32_t Advance(float frameDt, StepFn&& stepFn) {
        const float clamped = std::clamp(frameDt, 0.0f, 0.1f);
        accumulator += clamped;
        std::uint32_t steps = 0U;
        while (accumulator >= fixedDt && steps < maxSubsteps) {
            stepFn(fixedDt);
            accumulator -= fixedDt;
            ++steps;
        }
        if (steps >= maxSubsteps && accumulator > fixedDt) {
            accumulator = std::fmod(accumulator, fixedDt);
        }
        return steps;
    }

    [[nodiscard]] float Alpha() const {
        return fixedDt > 1e-6f ? std::clamp(accumulator / fixedDt, 0.0f, 1.0f) : 0.0f;
    }
};

struct CharacterMotorConfig {
    float walkSpeed{5.4f};
    float sprintSpeed{7.8f};
    float groundAccel{46.0f};
    float groundDecel{38.0f};
    float airAccel{16.0f};
    float airDrag{1.5f};
    float airControl{0.48f};
    float gravity{25.0f};
    float maxFallSpeed{34.0f};
    float jumpVelocity{8.6f};
    float coyoteTimeSec{0.11f};
    float jumpBufferSec{0.14f};
    float stepHeight{0.55f};
    float maxSlopeDeg{46.0f};
    float radius{0.34f};
    float height{1.75f};
    bool variableJumpCut{true};
};

struct CharacterMotorInput {
    forge::math::Vec2 moveWish{0.0f}; // x=right [-1..1], y=forward [-1..1]
    float yawRad{0.0f};
    bool sprint{false};
    bool jumpPressed{false};
    bool jumpHeld{false};
};

struct CharacterRayHit {
    bool hit{false};
    float fraction{1.0f};
    forge::math::Vec3 point{0.0f};
    forge::math::Vec3 normal{0.0f, 1.0f, 0.0f};
};

struct CharacterWorldQuery {
    /// @brief Returns true if an axis-aligned box [minB, maxB] intersects solid geometry.
    std::function<bool(const forge::math::Vec3& minB, const forge::math::Vec3& maxB)> isSolidAabb;
    /// @brief Optional raycast against geometry (heightfields / Jolt meshes / stairs).
    std::function<CharacterRayHit(const forge::math::Vec3& origin,
                                    const forge::math::Vec3& dir,
                                    float maxDist)>
        raycast;
};

struct CharacterStepResult {
    bool grounded{false};
    bool jumped{false};
    bool landed{false};
    bool steppedUp{false};
    float planarSpeed{0.0f};
};

/// @brief Shared responsive character controller (accel/decel, air control, coyote, buffer, step-up, slopes).
class CharacterMotor {
public:
    void SetPosition(const forge::math::Vec3& pos);
    void SetVelocity(const forge::math::Vec3& vel) { m_velocity = vel; }

    CharacterStepResult Step(float dt,
                             const CharacterMotorInput& input,
                             const CharacterMotorConfig& cfg,
                             const CharacterWorldQuery& world);

    [[nodiscard]] forge::math::Vec3 Position() const { return m_position; }
    [[nodiscard]] forge::math::Vec3 PreviousPosition() const { return m_prevPosition; }
    [[nodiscard]] forge::math::Vec3 RenderPosition(float alpha) const {
        return glm::mix(m_prevPosition, m_position, std::clamp(alpha, 0.0f, 1.0f));
    }
    [[nodiscard]] forge::math::Vec3 Velocity() const { return m_velocity; }
    [[nodiscard]] bool IsGrounded() const { return m_grounded; }
    [[nodiscard]] float CoyoteRemaining() const { return m_coyoteTimer; }
    [[nodiscard]] float JumpBufferRemaining() const { return m_jumpBufferTimer; }

private:
    bool CollidesAt(const forge::math::Vec3& footPos,
                    const CharacterMotorConfig& cfg,
                    const CharacterWorldQuery& world) const;
    bool MoveHorizontal(forge::math::Vec3& pos,
                        float dx,
                        float dz,
                        const CharacterMotorConfig& cfg,
                        const CharacterWorldQuery& world);

    forge::math::Vec3 m_position{0.0f};
    forge::math::Vec3 m_prevPosition{0.0f};
    forge::math::Vec3 m_velocity{0.0f};
    bool m_grounded{false};
    float m_coyoteTimer{0.0f};
    float m_jumpBufferTimer{0.0f};
};

} // namespace forge::gameplay
