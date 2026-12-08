#pragma once

#include "forge/core/Math.hpp"
#include "forge/gameplay/CharacterMotor.hpp"
#include "forge/render/Renderer.hpp"

#include <functional>

namespace forge::gameplay {

struct FirstPersonCameraConfig {
    float eyeHeight{1.62f};
    float baseFovDeg{70.0f};
    float sprintFovBoostDeg{5.0f};
    float aimFovScale{0.80f};
    float nearClip{0.08f};
    float farClip{200.0f};
    bool headBobEnabled{true};
    float bobFrequency{10.5f};
    float bobAmplitudeY{0.032f};
    float bobAmplitudeX{0.018f};
};

class FirstPersonCamera {
public:
    void Reset(const forge::math::Vec3& eyePos);
    void Update(float dt,
                const forge::math::Vec3& basePos,
                float yawRad,
                float pitchRad,
                float planarSpeed,
                bool grounded,
                bool sprinting,
                bool aiming,
                const FirstPersonCameraConfig& cfg);

    [[nodiscard]] forge::render::RenderCamera BuildRenderCamera(float aspectRatio) const;
    [[nodiscard]] float CurrentFovDeg() const { return m_currentFovDeg; }

private:
    forge::math::Vec3 m_eyePos{0.0f, 1.62f, 0.0f};
    forge::math::Vec3 m_lookDir{0.0f, 0.0f, -1.0f};
    float m_bobPhase{0.0f};
    float m_currentFovDeg{70.0f};
    float m_nearClip{0.08f};
    float m_farClip{200.0f};
};

struct ThirdPersonCameraConfig {
    float pivotHeight{1.45f};
    float baseFovDeg{70.0f};
    float aimFovDeg{50.0f};
    float armLength{4.6f};
    float aimArmLength{2.4f};
    float shoulderOffsetRight{0.58f};
    float followSmoothing{16.0f};
    float aimBlendSpeed{12.0f};
    float shoulderSwapSpeed{12.0f};
    float collisionSkin{0.24f};
    float nearClip{0.08f};
    float farClip{280.0f};
};

class ThirdPersonCamera {
public:
    using RayProbeFn = std::function<CharacterRayHit(
        const forge::math::Vec3& origin, const forge::math::Vec3& dir, float maxDist)>;

    void Snap(const forge::math::Vec3& pivotPos,
              float yawRad,
              float pitchRad,
              const ThirdPersonCameraConfig& cfg);
    void ToggleShoulderSwap() { m_targetShoulderSign = -m_targetShoulderSign; }
    void SetShoulderRight(bool right) { m_targetShoulderSign = right ? 1.0f : -1.0f; }
    [[nodiscard]] float ShoulderSign() const { return m_shoulderSign; }

    void Update(float dt,
                const forge::math::Vec3& targetPos,
                float yawRad,
                float pitchRad,
                bool aiming,
                const ThirdPersonCameraConfig& cfg,
                const RayProbeFn& rayProbe = nullptr);

    [[nodiscard]] forge::render::RenderCamera BuildRenderCamera(float aspectRatio) const;
    [[nodiscard]] forge::math::Vec3 Position() const { return m_camPos; }
    [[nodiscard]] float EffectiveArmLength() const { return m_currentArmDist; }
    [[nodiscard]] float CurrentFovDeg() const { return m_currentFovDeg; }

private:
    forge::math::Vec3 m_smoothedPivot{0.0f, 1.45f, 0.0f};
    forge::math::Vec3 m_camPos{0.0f, 2.5f, 5.0f};
    forge::math::Vec3 m_lookTarget{0.0f, 1.45f, -5.0f};
    float m_shoulderSign{1.0f};
    float m_targetShoulderSign{1.0f};
    float m_aimBlend{0.0f};
    float m_currentArmDist{4.6f};
    float m_currentFovDeg{70.0f};
    float m_nearClip{0.08f};
    float m_farClip{280.0f};
};

struct RunnerCameraConfig {
    float baseFovDeg{60.0f};
    float boostFovDeg{8.0f};
    float laneFollowSpeed{14.0f};
    float heightFollowSpeed{10.0f};
    float camDistance{6.2f};
    float camHeightOffset{3.2f};
    float lookAheadDist{14.0f};
    float nearClip{0.08f};
    float farClip{220.0f};
};

class RunnerCamera {
public:
    void Snap(const forge::math::Vec3& runnerPos, const RunnerCameraConfig& cfg);
    void Update(float dt,
                const forge::math::Vec3& runnerPos,
                float speedFraction,
                const RunnerCameraConfig& cfg);

    [[nodiscard]] forge::render::RenderCamera BuildRenderCamera(float aspectRatio) const;
    [[nodiscard]] float CurrentX() const { return m_camX; }
    [[nodiscard]] float CurrentY() const { return m_camY; }

private:
    float m_camX{0.0f};
    float m_camY{3.2f};
    float m_camZ{6.2f};
    float m_targetZ{-14.0f};
    float m_playerY{0.0f};
    float m_currentFovDeg{60.0f};
    float m_nearClip{0.08f};
    float m_farClip{220.0f};
};

} // namespace forge::gameplay
