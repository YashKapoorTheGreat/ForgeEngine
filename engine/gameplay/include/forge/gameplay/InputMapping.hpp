#pragma once

#include "forge/core/Math.hpp"
#include "forge/platform/Input.hpp"

#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace forge::gameplay {

enum class SwipeDirection : std::uint8_t {
    None = 0,
    Left,
    Right,
    Up,
    Down
};

struct DeadZoneConfig {
    float innerRadial{0.15f};
    float outerThreshold{0.95f};
    float responseExponent{1.65f};
};

struct LookConfig {
    float sensitivity{0.0024f};
    float gamepadLookRadPerSec{2.8f};
    float touchLookSensitivity{2.6f}; // Radians across full screen width swipe
    bool invertY{false};
    float minPitchRad{-1.48f};
    float maxPitchRad{1.48f};
    float smoothing{0.0f}; // 0 = zero-latency raw unsmoothed input
};

struct TouchControlsConfig {
    float leftZoneMaxX{0.46f};         ///< Normalized [0..1] screen split between stick and look
    forge::math::Vec2 defaultStickCenter{0.16f, 0.74f};
    float stickRadiusNorm{0.10f};
    float stickDeadZone{0.12f};
    bool floatingStickCenter{true};
    float swipeThresholdNorm{0.042f};
    float swipeBufferWindowSec{0.16f};
};

struct ActionBinding {
    std::vector<forge::platform::KeyCode> keys;
    std::vector<forge::platform::MouseButton> mouseButtons;
    std::vector<forge::platform::GamepadButton> gamepadButtons;
    std::optional<forge::platform::GamepadAxis> triggerAxis;
    float triggerThreshold{0.35f};
};

struct VirtualStickVisualState {
    bool active{false};
    forge::math::Vec2 originNorm{0.16f, 0.74f};
    forge::math::Vec2 currentNorm{0.16f, 0.74f};
    forge::math::Vec2 axis{0.0f};
};

/// @brief Processes raw unaccelerated mouse, gamepad stick, and touch deltas into yaw/pitch.
class LookController {
public:
    void SetAngles(float yawRad, float pitchRad, const LookConfig& cfg = {});
    void ResetSmoothing();

    void Update(float dt,
                const forge::platform::InputState& input,
                const forge::math::Vec2& touchLookNormDelta,
                const forge::math::Vec2& gamepadLookAxis,
                const LookConfig& cfg,
                bool mouseLookEnabled);

    [[nodiscard]] float Yaw() const { return m_yaw; }
    [[nodiscard]] float Pitch() const { return m_pitch; }
    [[nodiscard]] float RawTargetYaw() const { return m_targetYaw; }
    [[nodiscard]] float RawTargetPitch() const { return m_targetPitch; }
    [[nodiscard]] forge::math::Vec2 LastFrameDelta() const { return m_lastFrameDelta; }

private:
    float m_yaw{0.0f};
    float m_pitch{0.0f};
    float m_targetYaw{0.0f};
    float m_targetPitch{0.0f};
    forge::math::Vec2 m_lastFrameDelta{0.0f};
};

/// @brief Multi-touch virtual joystick, right-half look area, and buffered swipe detector.
class VirtualTouchController {
public:
    void Update(float dt,
                const forge::platform::InputState& input,
                const TouchControlsConfig& cfg,
                std::span<const forge::math::Vec4> blockedNormRects = {});

    [[nodiscard]] VirtualStickVisualState StickState() const { return m_stickVisual; }
    [[nodiscard]] forge::math::Vec2 StickAxis() const { return m_stickVisual.axis; }
    [[nodiscard]] forge::math::Vec2 LookDeltaNorm() const { return m_lookDeltaNorm; }
    [[nodiscard]] SwipeDirection LastSwipe() const { return m_lastSwipe; }
    [[nodiscard]] SwipeDirection ConsumeBufferedSwipe();

private:
    struct BufferedSwipe {
        SwipeDirection dir{SwipeDirection::None};
        float remainingSec{0.0f};
    };

    std::int64_t m_moveFingerId{-1};
    std::int64_t m_lookFingerId{-1};
    std::int64_t m_swipeFingerId{-1};
    forge::math::Vec2 m_swipeAnchor{0.0f};
    float m_swipeCooldown{0.0f};

    VirtualStickVisualState m_stickVisual{};
    forge::math::Vec2 m_lookDeltaNorm{0.0f};
    SwipeDirection m_lastSwipe{SwipeDirection::None};
    std::deque<BufferedSwipe> m_swipeQueue;
};

/// @brief Timed action/input buffer (e.g. buffer jump/dash/attack 120ms before landing).
class InputBuffer {
public:
    void Trigger(const std::string& action, float windowSec = 0.14f);
    void Tick(float dt);
    [[nodiscard]] bool Consume(const std::string& action);
    [[nodiscard]] bool HasBuffered(const std::string& action) const;
    void Clear();

private:
    std::unordered_map<std::string, float> m_timers;
};

/// @brief Rebindable action/axis input mapper with gamepad curves and JSON persistence.
class InputMapper {
public:
    [[nodiscard]] static forge::math::Vec2 ApplyStickDeadZoneAndCurve(
        forge::math::Vec2 raw, const DeadZoneConfig& cfg = {});

    void BindAction(const std::string& action, forge::platform::KeyCode key);
    void BindMouseAction(const std::string& action, forge::platform::MouseButton button);
    void BindGamepadAction(const std::string& action, forge::platform::GamepadButton button);
    void BindTriggerAction(const std::string& action,
                           forge::platform::GamepadAxis axis,
                           float threshold = 0.35f);
    void RebindPrimaryKey(const std::string& action, forge::platform::KeyCode key);
    void ClearAction(const std::string& action);

    [[nodiscard]] forge::platform::KeyCode PrimaryKeyForAction(const std::string& action) const;
    [[nodiscard]] const std::unordered_map<std::string, ActionBinding>& Bindings() const {
        return m_bindings;
    }

    void Update(const forge::platform::InputState& input,
                float dt = 1.0f / 60.0f,
                std::span<const forge::math::Vec4> blockedNormRects = {});

    [[nodiscard]] bool IsActionDown(const std::string& action,
                                    const forge::platform::InputState& input) const;
    [[nodiscard]] bool IsActionPressed(const std::string& action,
                                       const forge::platform::InputState& input) const;
    [[nodiscard]] bool IsActionReleased(const std::string& action,
                                        const forge::platform::InputState& input) const;

    [[nodiscard]] forge::math::Vec2 MoveAxis(const forge::platform::InputState& input,
                                             std::string_view leftAction = "MoveLeft",
                                             std::string_view rightAction = "MoveRight",
                                             std::string_view backAction = "MoveBack",
                                             std::string_view fwdAction = "MoveForward",
                                             const DeadZoneConfig& stickCfg = {}) const;

    [[nodiscard]] forge::math::Vec2 GamepadMoveAxis(
        const forge::platform::InputState& input, const DeadZoneConfig& cfg = {}) const;
    [[nodiscard]] forge::math::Vec2 GamepadLookAxis(
        const forge::platform::InputState& input, const DeadZoneConfig& cfg = {}) const;

    [[nodiscard]] SwipeDirection LastSwipe() const { return m_touch.LastSwipe(); }
    [[nodiscard]] SwipeDirection ConsumeBufferedSwipe() { return m_touch.ConsumeBufferedSwipe(); }
    [[nodiscard]] forge::math::Vec2 VirtualStickAxis() const { return m_touch.StickAxis(); }
    [[nodiscard]] VirtualStickVisualState VirtualStickVisual() const {
        return m_touch.StickState();
    }
    [[nodiscard]] forge::math::Vec2 TouchLookDeltaNorm() const { return m_touch.LookDeltaNorm(); }

    void SetTouchConfig(const TouchControlsConfig& cfg) { m_touchCfg = cfg; }
    [[nodiscard]] const TouchControlsConfig& TouchConfig() const { return m_touchCfg; }

    [[nodiscard]] std::string SerializeBindingsJson() const;
    bool DeserializeBindingsJson(const std::string& jsonText);

private:
    std::unordered_map<std::string, ActionBinding> m_bindings;
    TouchControlsConfig m_touchCfg;
    VirtualTouchController m_touch;
};

} // namespace forge::gameplay
