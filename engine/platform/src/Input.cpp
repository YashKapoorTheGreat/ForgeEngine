#include "forge/platform/Input.hpp"

#include <algorithm>
#include <array>

namespace forge::platform {

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(KeyCode::Count)> kKeyNames = {
    "Unknown", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
    "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "Escape", "Space", "Enter", "Tab", "Backspace",
    "Left", "Right", "Up", "Down",
    "LShift", "RShift", "LCtrl", "RCtrl", "LAlt", "RAlt",
    "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
};

constexpr std::array<std::string_view, static_cast<std::size_t>(GamepadButton::Count)>
    kGamepadBtnNames = {"A/Cross",  "B/Circle", "X/Square", "Y/Triangle", "LB",   "RB",
                        "LS",       "RS",       "Back",     "Start",      "Guide", "D-Up",
                        "D-Down",   "D-Left",   "D-Right"};

} // namespace

std::string_view KeyCodeName(KeyCode key) {
    const auto idx = static_cast<std::size_t>(key);
    return idx < kKeyNames.size() ? kKeyNames[idx] : "Unknown";
}

KeyCode KeyCodeFromName(std::string_view name) {
    for (std::size_t i = 0; i < kKeyNames.size(); ++i) {
        if (kKeyNames[i] == name) {
            return static_cast<KeyCode>(i);
        }
    }
    return KeyCode::Unknown;
}

std::string_view GamepadButtonName(GamepadButton btn) {
    const auto idx = static_cast<std::size_t>(btn);
    return idx < kGamepadBtnNames.size() ? kGamepadBtnNames[idx] : "Unknown";
}

void InputState::BeginFrame() {
    m_keysPrevious = m_keysCurrent;
    m_mousePrevious = m_mouseCurrent;
    m_gamepadPrevious = m_gamepadCurrent;
    m_prevTouches = m_touches;
    for (auto& tp : m_touches) {
        tp.prevX = tp.x;
        tp.prevY = tp.y;
    }
    m_lastPressedKey = KeyCode::Unknown;
    m_mouseDeltaX = 0.0f;
    m_mouseDeltaY = 0.0f;
    m_rawMouseDeltaX = 0.0f;
    m_rawMouseDeltaY = 0.0f;
    m_wheelX = 0.0f;
    m_wheelY = 0.0f;
}

void InputState::SetKeyState(KeyCode key, bool down) {
    const auto idx = static_cast<std::size_t>(key);
    if (idx < kKeyCount) {
        if (down && !m_keysCurrent[idx]) {
            m_lastPressedKey = key;
        }
        m_keysCurrent[idx] = down;
    }
}

void InputState::SetMouseButtonState(MouseButton button, bool down) {
    const auto idx = static_cast<std::size_t>(button);
    if (idx < kMouseButtonCount) {
        m_mouseCurrent[idx] = down;
    }
}

void InputState::SetMousePosition(float x, float y) {
    m_mouseDeltaX += (x - m_mouseX);
    m_mouseDeltaY += (y - m_mouseY);
    m_mouseX = x;
    m_mouseY = y;
}

void InputState::AddRawMouseDelta(float dx, float dy) {
    m_rawMouseDeltaX += dx;
    m_rawMouseDeltaY += dy;
}

void InputState::AddMouseWheel(float deltaX, float deltaY) {
    m_wheelX += deltaX;
    m_wheelY += deltaY;
}

void InputState::SetTouchPoint(std::int64_t id, float x, float y, bool active) {
    auto it = std::find_if(m_touches.begin(), m_touches.end(),
                           [id](const TouchPoint& tp) { return tp.id == id; });
    if (active) {
        if (it != m_touches.end()) {
            it->x = x;
            it->y = y;
            it->active = true;
        } else {
            m_touches.push_back(TouchPoint{id, x, y, x, y, x, y, true});
        }
    } else if (it != m_touches.end()) {
        m_touches.erase(it);
    }
}

void InputState::SetGamepadButtonState(GamepadButton button, bool down) {
    const auto idx = static_cast<std::size_t>(button);
    if (idx < kGamepadButtonCount) {
        m_gamepadCurrent[idx] = down;
    }
}

void InputState::SetGamepadAxis(GamepadAxis axis, float value) {
    const auto idx = static_cast<std::size_t>(axis);
    if (idx < kGamepadAxisCount) {
        m_gamepadAxes[idx] = value;
    }
}

bool InputState::IsKeyDown(KeyCode key) const {
    const auto idx = static_cast<std::size_t>(key);
    return idx < kKeyCount && m_keysCurrent[idx];
}

bool InputState::IsKeyPressed(KeyCode key) const {
    const auto idx = static_cast<std::size_t>(key);
    return idx < kKeyCount && m_keysCurrent[idx] && !m_keysPrevious[idx];
}

bool InputState::IsKeyReleased(KeyCode key) const {
    const auto idx = static_cast<std::size_t>(key);
    return idx < kKeyCount && !m_keysCurrent[idx] && m_keysPrevious[idx];
}

bool InputState::IsMouseDown(MouseButton button) const {
    const auto idx = static_cast<std::size_t>(button);
    return idx < kMouseButtonCount && m_mouseCurrent[idx];
}

bool InputState::IsMousePressed(MouseButton button) const {
    const auto idx = static_cast<std::size_t>(button);
    return idx < kMouseButtonCount && m_mouseCurrent[idx] && !m_mousePrevious[idx];
}

bool InputState::IsMouseReleased(MouseButton button) const {
    const auto idx = static_cast<std::size_t>(button);
    return idx < kMouseButtonCount && !m_mouseCurrent[idx] && m_mousePrevious[idx];
}

bool InputState::IsGamepadButtonDown(GamepadButton button) const {
    const auto idx = static_cast<std::size_t>(button);
    return m_gamepadConnected && idx < kGamepadButtonCount && m_gamepadCurrent[idx];
}

bool InputState::IsGamepadButtonPressed(GamepadButton button) const {
    const auto idx = static_cast<std::size_t>(button);
    return m_gamepadConnected && idx < kGamepadButtonCount && m_gamepadCurrent[idx] &&
           !m_gamepadPrevious[idx];
}

bool InputState::IsGamepadButtonReleased(GamepadButton button) const {
    const auto idx = static_cast<std::size_t>(button);
    return m_gamepadConnected && idx < kGamepadButtonCount && !m_gamepadCurrent[idx] &&
           m_gamepadPrevious[idx];
}

float InputState::GetGamepadAxis(GamepadAxis axis) const {
    const auto idx = static_cast<std::size_t>(axis);
    return (m_gamepadConnected && idx < kGamepadAxisCount) ? m_gamepadAxes[idx] : 0.0f;
}

} // namespace forge::platform
