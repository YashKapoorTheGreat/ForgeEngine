#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace forge::platform {

/// @brief Platform-agnostic keyboard key codes.
enum class KeyCode : std::uint16_t {
    Unknown = 0,
    A, B, C, D, E, F, G, H, I, J, K, L, M,
    N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Escape, Space, Enter, Tab, Backspace,
    Left, Right, Up, Down,
    LShift, RShift, LCtrl, RCtrl, LAlt, RAlt,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Count
};

/// @brief Mouse button identifiers.
enum class MouseButton : std::uint8_t {
    Left = 0,
    Middle,
    Right,
    Count
};

/// @brief Standard gamepad face/shoulder/d-pad buttons (SDL3 layout).
enum class GamepadButton : std::uint8_t {
    South = 0,
    East,
    West,
    North,
    LeftShoulder,
    RightShoulder,
    LeftStick,
    RightStick,
    Back,
    Start,
    Guide,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    Count
};

/// @brief Standard analog gamepad axes (sticks in [-1, 1], triggers in [0, 1]).
enum class GamepadAxis : std::uint8_t {
    LeftX = 0,
    LeftY,
    RightX,
    RightY,
    LeftTrigger,
    RightTrigger,
    Count
};

/// @brief Active touch contact state (normalized [0, 1] screen coordinates from SDL3).
struct TouchPoint {
    std::int64_t id{0};
    float x{0.0f};
    float y{0.0f};
    float startX{0.0f};
    float startY{0.0f};
    float prevX{0.0f};
    float prevY{0.0f};
    bool active{false};
};

[[nodiscard]] std::string_view KeyCodeName(KeyCode key);
[[nodiscard]] KeyCode KeyCodeFromName(std::string_view name);
[[nodiscard]] std::string_view GamepadButtonName(GamepadButton btn);

/// @brief Per-frame aggregated input state populated by Window::PollEvents().
class InputState {
public:
    static constexpr std::size_t kKeyCount = static_cast<std::size_t>(KeyCode::Count);
    static constexpr std::size_t kMouseButtonCount = static_cast<std::size_t>(MouseButton::Count);
    static constexpr std::size_t kGamepadButtonCount =
        static_cast<std::size_t>(GamepadButton::Count);
    static constexpr std::size_t kGamepadAxisCount = static_cast<std::size_t>(GamepadAxis::Count);

    void BeginFrame();

    void SetKeyState(KeyCode key, bool down);
    void SetMouseButtonState(MouseButton button, bool down);
    void SetMousePosition(float x, float y);
    void AddRawMouseDelta(float dx, float dy);
    void AddMouseWheel(float deltaX, float deltaY);
    void SetTouchPoint(std::int64_t id, float x, float y, bool active);
    void SetGamepadConnected(bool connected) { m_gamepadConnected = connected; }
    void SetGamepadButtonState(GamepadButton button, bool down);
    void SetGamepadAxis(GamepadAxis axis, float value);
    void RequestQuit() { m_quitRequested = true; }

    [[nodiscard]] bool IsKeyDown(KeyCode key) const;
    [[nodiscard]] bool IsKeyPressed(KeyCode key) const;
    [[nodiscard]] bool IsKeyReleased(KeyCode key) const;
    [[nodiscard]] KeyCode LastPressedKey() const { return m_lastPressedKey; }

    [[nodiscard]] bool IsMouseDown(MouseButton button) const;
    [[nodiscard]] bool IsMousePressed(MouseButton button) const;
    [[nodiscard]] bool IsMouseReleased(MouseButton button) const;

    [[nodiscard]] float MouseX() const { return m_mouseX; }
    [[nodiscard]] float MouseY() const { return m_mouseY; }
    [[nodiscard]] float MouseDeltaX() const { return m_mouseDeltaX; }
    [[nodiscard]] float MouseDeltaY() const { return m_mouseDeltaY; }
    /// @brief Raw unaccelerated OS mouse delta (valid in relative/captured mode and normal mode).
    [[nodiscard]] float RawMouseDeltaX() const { return m_rawMouseDeltaX; }
    [[nodiscard]] float RawMouseDeltaY() const { return m_rawMouseDeltaY; }
    [[nodiscard]] float WheelDeltaX() const { return m_wheelX; }
    [[nodiscard]] float WheelDeltaY() const { return m_wheelY; }

    [[nodiscard]] bool IsGamepadConnected() const { return m_gamepadConnected; }
    [[nodiscard]] bool IsGamepadButtonDown(GamepadButton button) const;
    [[nodiscard]] bool IsGamepadButtonPressed(GamepadButton button) const;
    [[nodiscard]] bool IsGamepadButtonReleased(GamepadButton button) const;
    [[nodiscard]] float GetGamepadAxis(GamepadAxis axis) const;

    [[nodiscard]] const std::vector<TouchPoint>& TouchPoints() const { return m_touches; }
    [[nodiscard]] const std::vector<TouchPoint>& PreviousTouchPoints() const {
        return m_prevTouches;
    }
    [[nodiscard]] bool QuitRequested() const { return m_quitRequested; }

private:
    std::array<bool, kKeyCount> m_keysCurrent{};
    std::array<bool, kKeyCount> m_keysPrevious{};
    std::array<bool, kMouseButtonCount> m_mouseCurrent{};
    std::array<bool, kMouseButtonCount> m_mousePrevious{};
    std::array<bool, kGamepadButtonCount> m_gamepadCurrent{};
    std::array<bool, kGamepadButtonCount> m_gamepadPrevious{};
    std::array<float, kGamepadAxisCount> m_gamepadAxes{};
    KeyCode m_lastPressedKey{KeyCode::Unknown};
    float m_mouseX{0.0f};
    float m_mouseY{0.0f};
    float m_mouseDeltaX{0.0f};
    float m_mouseDeltaY{0.0f};
    float m_rawMouseDeltaX{0.0f};
    float m_rawMouseDeltaY{0.0f};
    float m_wheelX{0.0f};
    float m_wheelY{0.0f};
    bool m_gamepadConnected{false};
    std::vector<TouchPoint> m_touches;
    std::vector<TouchPoint> m_prevTouches;
    bool m_quitRequested{false};
};

} // namespace forge::platform
