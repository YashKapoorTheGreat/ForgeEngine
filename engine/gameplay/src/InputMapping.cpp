#include "forge/gameplay/InputMapping.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace forge::gameplay {

namespace {

bool ContainsNormPoint(const forge::math::Vec4& r, const forge::math::Vec2& p) {
    return p.x >= r.x && p.x <= r.z && p.y >= r.y && p.y <= r.w;
}

bool IsPointBlocked(const forge::math::Vec2& p, std::span<const forge::math::Vec4> rects) {
    for (const auto& r : rects) {
        if (ContainsNormPoint(r, p)) {
            return true;
        }
    }
    return false;
}

const forge::platform::TouchPoint* FindTouchById(const std::vector<forge::platform::TouchPoint>& pts,
                                                 std::int64_t id) {
    for (const auto& tp : pts) {
        if (tp.active && tp.id == id) {
            return &tp;
        }
    }
    return nullptr;
}

} // namespace

void LookController::SetAngles(float yawRad, float pitchRad, const LookConfig& cfg) {
    const float clamped = std::clamp(pitchRad, cfg.minPitchRad, cfg.maxPitchRad);
    m_yaw = yawRad;
    m_pitch = clamped;
    m_targetYaw = yawRad;
    m_targetPitch = clamped;
    m_lastFrameDelta = {0.0f, 0.0f};
}

void LookController::ResetSmoothing() {
    m_yaw = m_targetYaw;
    m_pitch = m_targetPitch;
    m_lastFrameDelta = {0.0f, 0.0f};
}

void LookController::Update(float dt,
                            const forge::platform::InputState& input,
                            const forge::math::Vec2& touchLookNormDelta,
                            const forge::math::Vec2& gamepadLookAxis,
                            const LookConfig& cfg,
                            bool mouseLookEnabled) {
    const float signY = cfg.invertY ? -1.0f : 1.0f;
    float dYaw = 0.0f;
    float dPitch = 0.0f;

    if (mouseLookEnabled) {
        // Raw unaccelerated mouse counts: +X turns right (+yaw), -Y tilts pitch up (+pitch)
        dYaw += input.RawMouseDeltaX() * cfg.sensitivity;
        dPitch -= input.RawMouseDeltaY() * cfg.sensitivity * signY;
    }

    // Touch look area delta (normalized viewport units)
    dYaw += touchLookNormDelta.x * cfg.touchLookSensitivity;
    dPitch -= touchLookNormDelta.y * cfg.touchLookSensitivity * signY;

    // Gamepad analog right stick (radians per second, already deadzone + curve shaped)
    dYaw += gamepadLookAxis.x * cfg.gamepadLookRadPerSec * dt;
    dPitch -= gamepadLookAxis.y * cfg.gamepadLookRadPerSec * dt * signY;

    m_targetYaw += dYaw;
    m_targetPitch = std::clamp(m_targetPitch + dPitch, cfg.minPitchRad, cfg.maxPitchRad);

    const float prevYaw = m_yaw;
    const float prevPitch = m_pitch;
    if (cfg.smoothing > 0.01f && dt > 0.0f) {
        const float alpha = 1.0f - std::exp(-cfg.smoothing * dt);
        m_yaw += (m_targetYaw - m_yaw) * alpha;
        m_pitch += (m_targetPitch - m_pitch) * alpha;
    } else {
        m_yaw = m_targetYaw;
        m_pitch = m_targetPitch;
    }
    m_lastFrameDelta = {m_yaw - prevYaw, m_pitch - prevPitch};
}

void VirtualTouchController::Update(float dt,
                                    const forge::platform::InputState& input,
                                    const TouchControlsConfig& cfg,
                                    std::span<const forge::math::Vec4> blockedNormRects) {
    m_lastSwipe = SwipeDirection::None;
    m_lookDeltaNorm = {0.0f, 0.0f};
    m_swipeCooldown = std::max(0.0f, m_swipeCooldown - dt);

    for (auto& sw : m_swipeQueue) {
        sw.remainingSec -= dt;
    }
    while (!m_swipeQueue.empty() && m_swipeQueue.front().remainingSec <= 0.0f) {
        m_swipeQueue.pop_front();
    }

    const auto& touches = input.TouchPoints();

    // Release fingers that lifted
    if (m_moveFingerId >= 0 && FindTouchById(touches, m_moveFingerId) == nullptr) {
        m_moveFingerId = -1;
    }
    if (m_lookFingerId >= 0 && FindTouchById(touches, m_lookFingerId) == nullptr) {
        m_lookFingerId = -1;
    }
    if (m_swipeFingerId >= 0 && FindTouchById(touches, m_swipeFingerId) == nullptr) {
        m_swipeFingerId = -1;
    }

    // Assign newly pressed touches without stealing existing roles or HUD buttons
    for (const auto& tp : touches) {
        if (!tp.active) {
            continue;
        }
        if (tp.id == m_moveFingerId || tp.id == m_lookFingerId) {
            continue;
        }
        const forge::math::Vec2 startPos{tp.startX, tp.startY};
        if (IsPointBlocked(startPos, blockedNormRects)) {
            continue;
        }
        if (m_swipeFingerId < 0) {
            m_swipeFingerId = tp.id;
            m_swipeAnchor = {tp.x, tp.y};
        }
        if (startPos.x <= cfg.leftZoneMaxX && m_moveFingerId < 0) {
            m_moveFingerId = tp.id;
            m_stickVisual.originNorm = cfg.floatingStickCenter ? startPos : cfg.defaultStickCenter;
        } else if (startPos.x > cfg.leftZoneMaxX && m_lookFingerId < 0) {
            m_lookFingerId = tp.id;
        }
    }

    // Update virtual joystick axis
    if (const auto* mv = FindTouchById(touches, m_moveFingerId)) {
        m_stickVisual.active = true;
        m_stickVisual.currentNorm = {mv->x, mv->y};
        const forge::math::Vec2 offset =
            (m_stickVisual.currentNorm - m_stickVisual.originNorm) /
            std::max(0.02f, cfg.stickRadiusNorm);
        const float mag = glm::length(offset);
        if (mag <= cfg.stickDeadZone) {
            m_stickVisual.axis = {0.0f, 0.0f};
        } else {
            const float clipped = std::min(mag, 1.0f);
            const float normMag = (clipped - cfg.stickDeadZone) / (1.0f - cfg.stickDeadZone);
            const forge::math::Vec2 dir = offset / mag;
            // Screen Y points down; push up (-Y) yields positive forward stick Y (+1)
            m_stickVisual.axis = {dir.x * normMag, -dir.y * normMag};
        }
    } else {
        m_stickVisual.active = false;
        m_stickVisual.originNorm = cfg.defaultStickCenter;
        m_stickVisual.currentNorm = cfg.defaultStickCenter;
        m_stickVisual.axis = {0.0f, 0.0f};
    }

    // Update independent multi-touch look pad
    if (const auto* lk = FindTouchById(touches, m_lookFingerId)) {
        m_lookDeltaNorm = {lk->x - lk->prevX, lk->y - lk->prevY};
    }

    // Update buffered swipe gesture detector (re-arms immediately so multi-swipes stay snappy)
    if (const auto* sw = FindTouchById(touches, m_swipeFingerId)) {
        const forge::math::Vec2 cur{sw->x, sw->y};
        const forge::math::Vec2 delta = cur - m_swipeAnchor;
        const float dist = glm::length(delta);
        if (m_swipeCooldown <= 0.0f && dist >= cfg.swipeThresholdNorm) {
            SwipeDirection detected = SwipeDirection::None;
            if (std::abs(delta.x) >= std::abs(delta.y)) {
                detected = delta.x > 0.0f ? SwipeDirection::Right : SwipeDirection::Left;
            } else {
                // Up on screen is negative normalized Y
                detected = delta.y < 0.0f ? SwipeDirection::Up : SwipeDirection::Down;
            }
            m_lastSwipe = detected;
            m_swipeQueue.push_back({detected, cfg.swipeBufferWindowSec});
            m_swipeAnchor = cur;
            m_swipeCooldown = 0.055f;
        }
    }
}

SwipeDirection VirtualTouchController::ConsumeBufferedSwipe() {
    if (m_swipeQueue.empty()) {
        return SwipeDirection::None;
    }
    const SwipeDirection d = m_swipeQueue.front().dir;
    m_swipeQueue.pop_front();
    return d;
}

void InputBuffer::Trigger(const std::string& action, float windowSec) {
    m_timers[action] = std::max(m_timers[action], windowSec);
}

void InputBuffer::Tick(float dt) {
    for (auto it = m_timers.begin(); it != m_timers.end();) {
        it->second -= dt;
        if (it->second <= 0.0f) {
            it = m_timers.erase(it);
        } else {
            ++it;
        }
    }
}

bool InputBuffer::Consume(const std::string& action) {
    if (const auto it = m_timers.find(action); it != m_timers.end() && it->second > 0.0f) {
        m_timers.erase(it);
        return true;
    }
    return false;
}

bool InputBuffer::HasBuffered(const std::string& action) const {
    const auto it = m_timers.find(action);
    return it != m_timers.end() && it->second > 0.0f;
}

void InputBuffer::Clear() {
    m_timers.clear();
}

forge::math::Vec2 InputMapper::ApplyStickDeadZoneAndCurve(forge::math::Vec2 raw,
                                                          const DeadZoneConfig& cfg) {
    const float mag = glm::length(raw);
    if (mag <= cfg.innerRadial || mag < 1e-5f) {
        return {0.0f, 0.0f};
    }
    const float clipped = std::min(mag, cfg.outerThreshold);
    const float span = std::max(0.01f, cfg.outerThreshold - cfg.innerRadial);
    const float normalized = std::clamp((clipped - cfg.innerRadial) / span, 0.0f, 1.0f);
    const float shaped = std::pow(normalized, std::max(0.25f, cfg.responseExponent));
    return (raw / mag) * shaped;
}

void InputMapper::BindAction(const std::string& action, forge::platform::KeyCode key) {
    auto& keys = m_bindings[action].keys;
    if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
        keys.push_back(key);
    }
}

void InputMapper::BindMouseAction(const std::string& action, forge::platform::MouseButton button) {
    auto& btns = m_bindings[action].mouseButtons;
    if (std::find(btns.begin(), btns.end(), button) == btns.end()) {
        btns.push_back(button);
    }
}

void InputMapper::BindGamepadAction(const std::string& action,
                                    forge::platform::GamepadButton button) {
    auto& gbtns = m_bindings[action].gamepadButtons;
    if (std::find(gbtns.begin(), gbtns.end(), button) == gbtns.end()) {
        gbtns.push_back(button);
    }
}

void InputMapper::BindTriggerAction(const std::string& action,
                                    forge::platform::GamepadAxis axis,
                                    float threshold) {
    m_bindings[action].triggerAxis = axis;
    m_bindings[action].triggerThreshold = threshold;
}

void InputMapper::RebindPrimaryKey(const std::string& action, forge::platform::KeyCode key) {
    auto& keys = m_bindings[action].keys;
    if (keys.empty()) {
        keys.push_back(key);
    } else {
        keys[0] = key;
    }
}

void InputMapper::ClearAction(const std::string& action) {
    m_bindings.erase(action);
}

forge::platform::KeyCode InputMapper::PrimaryKeyForAction(const std::string& action) const {
    const auto it = m_bindings.find(action);
    if (it == m_bindings.end() || it->second.keys.empty()) {
        return forge::platform::KeyCode::Unknown;
    }
    return it->second.keys[0];
}

void InputMapper::Update(const forge::platform::InputState& input,
                         float dt,
                         std::span<const forge::math::Vec4> blockedNormRects) {
    m_touch.Update(dt, input, m_touchCfg, blockedNormRects);
}

bool InputMapper::IsActionDown(const std::string& action,
                               const forge::platform::InputState& input) const {
    const auto it = m_bindings.find(action);
    if (it == m_bindings.end()) {
        return false;
    }
    for (auto k : it->second.keys) {
        if (input.IsKeyDown(k)) return true;
    }
    for (auto b : it->second.mouseButtons) {
        if (input.IsMouseDown(b)) return true;
    }
    for (auto gb : it->second.gamepadButtons) {
        if (input.IsGamepadButtonDown(gb)) return true;
    }
    if (it->second.triggerAxis.has_value() &&
        input.GetGamepadAxis(*it->second.triggerAxis) >= it->second.triggerThreshold) {
        return true;
    }
    return false;
}

bool InputMapper::IsActionPressed(const std::string& action,
                                  const forge::platform::InputState& input) const {
    const auto it = m_bindings.find(action);
    if (it == m_bindings.end()) {
        return false;
    }
    for (auto k : it->second.keys) {
        if (input.IsKeyPressed(k)) return true;
    }
    for (auto b : it->second.mouseButtons) {
        if (input.IsMousePressed(b)) return true;
    }
    for (auto gb : it->second.gamepadButtons) {
        if (input.IsGamepadButtonPressed(gb)) return true;
    }
    return false;
}

bool InputMapper::IsActionReleased(const std::string& action,
                                   const forge::platform::InputState& input) const {
    const auto it = m_bindings.find(action);
    if (it == m_bindings.end()) {
        return false;
    }
    for (auto k : it->second.keys) {
        if (input.IsKeyReleased(k)) return true;
    }
    for (auto b : it->second.mouseButtons) {
        if (input.IsMouseReleased(b)) return true;
    }
    for (auto gb : it->second.gamepadButtons) {
        if (input.IsGamepadButtonReleased(gb)) return true;
    }
    return false;
}

forge::math::Vec2 InputMapper::GamepadMoveAxis(const forge::platform::InputState& input,
                                               const DeadZoneConfig& cfg) const {
    if (!input.IsGamepadConnected()) {
        return {0.0f, 0.0f};
    }
    const forge::math::Vec2 raw{
        input.GetGamepadAxis(forge::platform::GamepadAxis::LeftX),
        -input.GetGamepadAxis(forge::platform::GamepadAxis::LeftY),
    };
    return ApplyStickDeadZoneAndCurve(raw, cfg);
}

forge::math::Vec2 InputMapper::GamepadLookAxis(const forge::platform::InputState& input,
                                               const DeadZoneConfig& cfg) const {
    if (!input.IsGamepadConnected()) {
        return {0.0f, 0.0f};
    }
    const forge::math::Vec2 raw{
        input.GetGamepadAxis(forge::platform::GamepadAxis::RightX),
        input.GetGamepadAxis(forge::platform::GamepadAxis::RightY),
    };
    return ApplyStickDeadZoneAndCurve(raw, cfg);
}

forge::math::Vec2 InputMapper::MoveAxis(const forge::platform::InputState& input,
                                        std::string_view leftAction,
                                        std::string_view rightAction,
                                        std::string_view backAction,
                                        std::string_view fwdAction,
                                        const DeadZoneConfig& stickCfg) const {
    forge::math::Vec2 axis{0.0f, 0.0f};
    if (IsActionDown(std::string(rightAction), input)) axis.x += 1.0f;
    if (IsActionDown(std::string(leftAction), input)) axis.x -= 1.0f;
    if (IsActionDown(std::string(fwdAction), input)) axis.y += 1.0f;
    if (IsActionDown(std::string(backAction), input)) axis.y -= 1.0f;

    const auto gp = GamepadMoveAxis(input, stickCfg);
    const auto tc = m_touch.StickAxis();
    if (glm::length(gp) > 0.01f) {
        axis += gp;
    }
    if (glm::length(tc) > 0.01f) {
        axis += tc;
    }
    const float len = glm::length(axis);
    if (len > 1.0f) {
        axis /= len;
    }
    return axis;
}

std::string InputMapper::SerializeBindingsJson() const {
    nlohmann::json root;
    nlohmann::json actions = nlohmann::json::object();
    for (const auto& [name, bind] : m_bindings) {
        nlohmann::json keysArr = nlohmann::json::array();
        for (auto k : bind.keys) {
            keysArr.push_back(std::string(forge::platform::KeyCodeName(k)));
        }
        actions[name] = {{"keys", keysArr}};
    }
    root["actions"] = actions;
    return root.dump(2);
}

bool InputMapper::DeserializeBindingsJson(const std::string& jsonText) {
    try {
        const auto root = nlohmann::json::parse(jsonText);
        if (!root.contains("actions") || !root["actions"].is_object()) {
            return false;
        }
        for (const auto& [name, val] : root["actions"].items()) {
            if (val.contains("keys") && val["keys"].is_array()) {
                m_bindings[name].keys.clear();
                for (const auto& item : val["keys"]) {
                    if (item.is_string()) {
                        const auto k = forge::platform::KeyCodeFromName(item.get<std::string>());
                        if (k != forge::platform::KeyCode::Unknown) {
                            m_bindings[name].keys.push_back(k);
                        }
                    }
                }
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace forge::gameplay
