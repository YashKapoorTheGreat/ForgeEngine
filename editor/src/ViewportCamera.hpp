#pragma once

#include "forge/core/Math.hpp"
#include "forge/render/Renderer.hpp"

#include <algorithm>
#include <cmath>

namespace forge::editor {

/// @brief Smooth framerate-independent editor camera (Fly RMB+WASD, Orbit Alt+LMB, Pan MMB, Focus F).
class ViewportCamera {
public:
    forge::math::Vec3 focusTarget{0.0f, 1.0f, 0.0f};
    float distance{9.5f};
    float yawDeg{-32.0f};
    float pitchDeg{-22.0f};
    float flySpeed{7.0f};
    float fovDeg{70.0f};
    float nearClip{0.08f};
    float farClip{250.0f};

    forge::math::Vec3 currentPosition{5.0f, 5.0f, 8.0f};
    float currentYawDeg{-32.0f};
    float currentPitchDeg{-22.0f};
    forge::math::Vec3 currentTarget{0.0f, 1.0f, 0.0f};
    float currentDistance{9.5f};

    ViewportCamera() { Snap(); }

    void Snap() {
        currentTarget = focusTarget;
        currentDistance = distance;
        currentYawDeg = yawDeg;
        currentPitchDeg = pitchDeg;
        currentPosition = ComputeOrbitPosition(currentTarget, currentDistance, currentYawDeg,
                                               currentPitchDeg);
    }

    void FocusOn(const forge::math::Vec3& target, float radius = 2.0f) {
        focusTarget = target;
        distance = std::clamp(radius * 2.8f, 2.5f, 40.0f);
    }

    void OrbitDelta(float dx, float dy) {
        yawDeg -= dx * 0.28f;
        pitchDeg = std::clamp(pitchDeg - dy * 0.28f, -85.0f, 85.0f);
    }

    void PanDelta(float dx, float dy) {
        const auto basis = ComputeBasis(currentYawDeg, currentPitchDeg);
        const float scale = currentDistance * 0.0018f;
        focusTarget -= basis.right * (dx * scale);
        focusTarget += basis.up * (dy * scale);
    }

    void ZoomDelta(float wheelY) {
        distance = std::clamp(distance * std::pow(0.88f, wheelY), 1.0f, 120.0f);
    }

    void FlyMove(float forwardAxis, float rightAxis, float upAxis, float dt) {
        const auto basis = ComputeBasis(yawDeg, pitchDeg);
        const forge::math::Vec3 delta =
            (basis.forward * forwardAxis + basis.right * rightAxis +
             forge::math::Vec3(0.0f, 1.0f, 0.0f) * upAxis) *
            (flySpeed * dt);
        focusTarget += delta;
    }

    void Update(float dt) {
        const float alpha = 1.0f - std::exp(-16.0f * std::max(dt, 0.0001f));
        currentTarget = glm::mix(currentTarget, focusTarget, alpha);
        currentDistance += (distance - currentDistance) * alpha;
        currentYawDeg += (yawDeg - currentYawDeg) * alpha;
        currentPitchDeg += (pitchDeg - currentPitchDeg) * alpha;
        currentPosition =
            ComputeOrbitPosition(currentTarget, currentDistance, currentYawDeg, currentPitchDeg);
    }

    [[nodiscard]] forge::render::RenderCamera ToRenderCamera(std::uint32_t width,
                                                             std::uint32_t height) const {
        forge::render::RenderCamera cam;
        cam.position = currentPosition;
        cam.nearClip = nearClip;
        cam.farClip = farClip;
        cam.view = glm::lookAt(currentPosition, currentTarget, forge::math::Vec3(0.0f, 1.0f, 0.0f));
        const float aspect = static_cast<float>(width) / static_cast<float>(std::max(1U, height));
        cam.proj = forge::math::PerspectiveReversedZ(forge::math::Radians(fovDeg), aspect, nearClip,
                                                     farClip);
        return cam;
    }

private:
    struct Basis {
        forge::math::Vec3 forward;
        forge::math::Vec3 right;
        forge::math::Vec3 up;
    };

    static Basis ComputeBasis(float yaw, float pitch) {
        const float yr = forge::math::Radians(yaw);
        const float pr = forge::math::Radians(pitch);
        const forge::math::Vec3 fwd = glm::normalize(forge::math::Vec3(
            std::cos(pr) * std::sin(yr), std::sin(pr), -std::cos(pr) * std::cos(yr)));
        const forge::math::Vec3 right =
            glm::normalize(glm::cross(fwd, forge::math::Vec3(0.0f, 1.0f, 0.0f)));
        const forge::math::Vec3 up = glm::normalize(glm::cross(right, fwd));
        return {fwd, right, up};
    }

    static forge::math::Vec3 ComputeOrbitPosition(const forge::math::Vec3& target,
                                                  float dist,
                                                  float yaw,
                                                  float pitch) {
        const auto b = ComputeBasis(yaw, pitch);
        return target - b.forward * dist;
    }
};

} // namespace forge::editor
