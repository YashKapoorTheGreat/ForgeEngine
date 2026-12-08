#include "forge/gameplay/GameCameras.hpp"

#include <algorithm>
#include <cmath>

namespace forge::gameplay {

void FirstPersonCamera::Reset(const forge::math::Vec3& eyePos) {
    m_eyePos = eyePos;
    m_bobPhase = 0.0f;
}

void FirstPersonCamera::Update(float dt,
                               const forge::math::Vec3& basePos,
                               float yawRad,
                               float pitchRad,
                               float planarSpeed,
                               bool grounded,
                               bool sprinting,
                               bool aiming,
                               const FirstPersonCameraConfig& cfg) {
    m_nearClip = cfg.nearClip;
    m_farClip = cfg.farClip;

    const forge::math::Vec3 fwd{std::sin(yawRad) * std::cos(pitchRad), std::sin(pitchRad),
                                -std::cos(yawRad) * std::cos(pitchRad)};
    const forge::math::Vec3 right{std::cos(yawRad), 0.0f, std::sin(yawRad)};
    m_lookDir = glm::normalize(fwd);

    forge::math::Vec3 bob{0.0f};
    if (cfg.headBobEnabled && grounded && planarSpeed > 0.35f) {
        const float weight = std::clamp(planarSpeed / 6.0f, 0.0f, 1.3f);
        m_bobPhase += dt * cfg.bobFrequency * (0.65f + 0.45f * weight);
        bob = right * (std::cos(m_bobPhase * 0.5f) * cfg.bobAmplitudeX * weight) +
              forge::math::Vec3(0.0f, std::abs(std::sin(m_bobPhase)) * cfg.bobAmplitudeY * weight,
                                0.0f);
    }

    m_eyePos = basePos + forge::math::Vec3(0.0f, cfg.eyeHeight, 0.0f) + bob;

    float targetFov = cfg.baseFovDeg + (sprinting ? cfg.sprintFovBoostDeg : 0.0f);
    if (aiming) {
        targetFov *= cfg.aimFovScale;
    }
    const float fovAlpha = 1.0f - std::exp(-12.0f * std::max(dt, 0.0f));
    m_currentFovDeg += (targetFov - m_currentFovDeg) * fovAlpha;
}

forge::render::RenderCamera FirstPersonCamera::BuildRenderCamera(float aspectRatio) const {
    forge::render::RenderCamera cam;
    cam.position = m_eyePos;
    cam.view = glm::lookAt(m_eyePos, m_eyePos + m_lookDir, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    cam.proj = forge::math::PerspectiveReversedZ(
        forge::math::Radians(m_currentFovDeg), std::max(0.2f, aspectRatio), m_nearClip, m_farClip);
    cam.nearClip = m_nearClip;
    cam.farClip = m_farClip;
    return cam;
}

void ThirdPersonCamera::Snap(const forge::math::Vec3& pivotPos,
                             float yawRad,
                             float pitchRad,
                             const ThirdPersonCameraConfig& cfg) {
    m_smoothedPivot = pivotPos + forge::math::Vec3(0.0f, cfg.pivotHeight, 0.0f);
    m_currentArmDist = cfg.armLength;
    m_currentFovDeg = cfg.baseFovDeg;
    Update(0.0f, pivotPos, yawRad, pitchRad, false, cfg, nullptr);
}

void ThirdPersonCamera::Update(float dt,
                               const forge::math::Vec3& targetPos,
                               float yawRad,
                               float pitchRad,
                               bool aiming,
                               const ThirdPersonCameraConfig& cfg,
                               const RayProbeFn& rayProbe) {
    m_nearClip = cfg.nearClip;
    m_farClip = cfg.farClip;

    const forge::math::Vec3 desiredPivot =
        targetPos + forge::math::Vec3(0.0f, cfg.pivotHeight, 0.0f);
    const float pivotAlpha =
        (dt > 0.0f) ? (1.0f - std::exp(-cfg.followSmoothing * dt)) : 1.0f;
    m_smoothedPivot = glm::mix(m_smoothedPivot, desiredPivot, pivotAlpha);

    const float aimAlpha = (dt > 0.0f) ? (1.0f - std::exp(-cfg.aimBlendSpeed * dt)) : 1.0f;
    m_aimBlend += ((aiming ? 1.0f : 0.0f) - m_aimBlend) * aimAlpha;

    const float swapAlpha = (dt > 0.0f) ? (1.0f - std::exp(-cfg.shoulderSwapSpeed * dt)) : 1.0f;
    m_shoulderSign += (m_targetShoulderSign - m_shoulderSign) * swapAlpha;

    const forge::math::Vec3 fwd = glm::normalize(forge::math::Vec3(
        std::sin(yawRad) * std::cos(pitchRad), std::sin(pitchRad),
        -std::cos(yawRad) * std::cos(pitchRad)));
    const forge::math::Vec3 right = glm::normalize(forge::math::Vec3(std::cos(yawRad), 0.0f, std::sin(yawRad)));

    const forge::math::Vec3 shoulderPivot =
        m_smoothedPivot + right * (cfg.shoulderOffsetRight * m_shoulderSign);
    const float desiredArm = glm::mix(cfg.armLength, cfg.aimArmLength, m_aimBlend);

    // Prevent wall clipping with ray collision trace from pivot to camera
    float resolvedArm = desiredArm;
    if (rayProbe) {
        const auto hit = rayProbe(m_smoothedPivot, -fwd, desiredArm + cfg.collisionSkin);
        if (hit.hit) {
            const float hitDist = hit.fraction * (desiredArm + cfg.collisionSkin) - cfg.collisionSkin;
            resolvedArm = std::clamp(hitDist, 0.45f, desiredArm);
        }
    }

    if (resolvedArm < m_currentArmDist || dt <= 0.0f) {
        // Snap inward quickly so walls never interpenetrate the near plane
        m_currentArmDist = resolvedArm;
    } else {
        // Ease outward smoothly when leaving tight corridors
        const float recover = 1.0f - std::exp(-8.0f * dt);
        m_currentArmDist += (resolvedArm - m_currentArmDist) * recover;
    }

    m_camPos = shoulderPivot - fwd * m_currentArmDist;
    m_lookTarget = shoulderPivot + fwd * 12.0f;
    m_currentFovDeg = glm::mix(cfg.baseFovDeg, cfg.aimFovDeg, m_aimBlend);
}

forge::render::RenderCamera ThirdPersonCamera::BuildRenderCamera(float aspectRatio) const {
    forge::render::RenderCamera cam;
    cam.position = m_camPos;
    cam.view = glm::lookAt(m_camPos, m_lookTarget, forge::math::Vec3(0.0f, 1.0f, 0.0f));
    cam.proj = forge::math::PerspectiveReversedZ(
        forge::math::Radians(m_currentFovDeg), std::max(0.2f, aspectRatio), m_nearClip, m_farClip);
    cam.nearClip = m_nearClip;
    cam.farClip = m_farClip;
    return cam;
}

void RunnerCamera::Snap(const forge::math::Vec3& runnerPos, const RunnerCameraConfig& cfg) {
    m_camX = runnerPos.x;
    m_camY = runnerPos.y + cfg.camHeightOffset;
    m_camZ = runnerPos.z + cfg.camDistance;
    m_targetZ = runnerPos.z - cfg.lookAheadDist;
    m_playerY = runnerPos.y;
    m_currentFovDeg = cfg.baseFovDeg;
    m_nearClip = cfg.nearClip;
    m_farClip = cfg.farClip;
}

void RunnerCamera::Update(float dt,
                          const forge::math::Vec3& runnerPos,
                          float speedFraction,
                          const RunnerCameraConfig& cfg) {
    m_nearClip = cfg.nearClip;
    m_farClip = cfg.farClip;
    const float ax = 1.0f - std::exp(-cfg.laneFollowSpeed * std::max(dt, 0.0f));
    const float ay = 1.0f - std::exp(-cfg.heightFollowSpeed * std::max(dt, 0.0f));
    m_camX += (runnerPos.x - m_camX) * ax;
    m_camY += ((runnerPos.y + cfg.camHeightOffset) - m_camY) * ay;
    m_camZ = runnerPos.z + cfg.camDistance;
    m_targetZ = runnerPos.z - cfg.lookAheadDist;
    m_playerY = runnerPos.y;
    const float targetFov = cfg.baseFovDeg + std::clamp(speedFraction, 0.0f, 1.0f) * cfg.boostFovDeg;
    m_currentFovDeg += (targetFov - m_currentFovDeg) * ax;
}

forge::render::RenderCamera RunnerCamera::BuildRenderCamera(float aspectRatio) const {
    forge::render::RenderCamera cam;
    cam.position = {m_camX, m_camY, m_camZ};
    cam.view = glm::lookAt(cam.position, {m_camX * 0.85f, m_playerY + 1.5f, m_targetZ},
                           forge::math::Vec3(0.0f, 1.0f, 0.0f));
    cam.proj = forge::math::PerspectiveReversedZ(
        forge::math::Radians(m_currentFovDeg), std::max(0.2f, aspectRatio), m_nearClip, m_farClip);
    cam.nearClip = m_nearClip;
    cam.farClip = m_farClip;
    return cam;
}

} // namespace forge::gameplay
