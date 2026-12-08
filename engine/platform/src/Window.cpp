#include "forge/platform/Window.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cstdio>

namespace forge::platform {

namespace {

KeyCode TranslateScancode(SDL_Scancode scancode) {
    switch (scancode) {
    case SDL_SCANCODE_A: return KeyCode::A;
    case SDL_SCANCODE_B: return KeyCode::B;
    case SDL_SCANCODE_C: return KeyCode::C;
    case SDL_SCANCODE_D: return KeyCode::D;
    case SDL_SCANCODE_E: return KeyCode::E;
    case SDL_SCANCODE_F: return KeyCode::F;
    case SDL_SCANCODE_G: return KeyCode::G;
    case SDL_SCANCODE_H: return KeyCode::H;
    case SDL_SCANCODE_I: return KeyCode::I;
    case SDL_SCANCODE_J: return KeyCode::J;
    case SDL_SCANCODE_K: return KeyCode::K;
    case SDL_SCANCODE_L: return KeyCode::L;
    case SDL_SCANCODE_M: return KeyCode::M;
    case SDL_SCANCODE_N: return KeyCode::N;
    case SDL_SCANCODE_O: return KeyCode::O;
    case SDL_SCANCODE_P: return KeyCode::P;
    case SDL_SCANCODE_Q: return KeyCode::Q;
    case SDL_SCANCODE_R: return KeyCode::R;
    case SDL_SCANCODE_S: return KeyCode::S;
    case SDL_SCANCODE_T: return KeyCode::T;
    case SDL_SCANCODE_U: return KeyCode::U;
    case SDL_SCANCODE_V: return KeyCode::V;
    case SDL_SCANCODE_W: return KeyCode::W;
    case SDL_SCANCODE_X: return KeyCode::X;
    case SDL_SCANCODE_Y: return KeyCode::Y;
    case SDL_SCANCODE_Z: return KeyCode::Z;
    case SDL_SCANCODE_0: return KeyCode::Num0;
    case SDL_SCANCODE_1: return KeyCode::Num1;
    case SDL_SCANCODE_2: return KeyCode::Num2;
    case SDL_SCANCODE_3: return KeyCode::Num3;
    case SDL_SCANCODE_4: return KeyCode::Num4;
    case SDL_SCANCODE_5: return KeyCode::Num5;
    case SDL_SCANCODE_6: return KeyCode::Num6;
    case SDL_SCANCODE_7: return KeyCode::Num7;
    case SDL_SCANCODE_8: return KeyCode::Num8;
    case SDL_SCANCODE_9: return KeyCode::Num9;
    case SDL_SCANCODE_ESCAPE: return KeyCode::Escape;
    case SDL_SCANCODE_SPACE: return KeyCode::Space;
    case SDL_SCANCODE_RETURN: return KeyCode::Enter;
    case SDL_SCANCODE_TAB: return KeyCode::Tab;
    case SDL_SCANCODE_BACKSPACE: return KeyCode::Backspace;
    case SDL_SCANCODE_LEFT: return KeyCode::Left;
    case SDL_SCANCODE_RIGHT: return KeyCode::Right;
    case SDL_SCANCODE_UP: return KeyCode::Up;
    case SDL_SCANCODE_DOWN: return KeyCode::Down;
    case SDL_SCANCODE_LSHIFT: return KeyCode::LShift;
    case SDL_SCANCODE_RSHIFT: return KeyCode::RShift;
    case SDL_SCANCODE_LCTRL: return KeyCode::LCtrl;
    case SDL_SCANCODE_RCTRL: return KeyCode::RCtrl;
    case SDL_SCANCODE_LALT: return KeyCode::LAlt;
    case SDL_SCANCODE_RALT: return KeyCode::RAlt;
    case SDL_SCANCODE_F1: return KeyCode::F1;
    case SDL_SCANCODE_F2: return KeyCode::F2;
    case SDL_SCANCODE_F3: return KeyCode::F3;
    case SDL_SCANCODE_F4: return KeyCode::F4;
    case SDL_SCANCODE_F5: return KeyCode::F5;
    case SDL_SCANCODE_F6: return KeyCode::F6;
    case SDL_SCANCODE_F7: return KeyCode::F7;
    case SDL_SCANCODE_F8: return KeyCode::F8;
    case SDL_SCANCODE_F9: return KeyCode::F9;
    case SDL_SCANCODE_F10: return KeyCode::F10;
    case SDL_SCANCODE_F11: return KeyCode::F11;
    case SDL_SCANCODE_F12: return KeyCode::F12;
    default: return KeyCode::Unknown;
    }
}

MouseButton TranslateMouseButton(Uint8 button) {
    switch (button) {
    case SDL_BUTTON_LEFT: return MouseButton::Left;
    case SDL_BUTTON_MIDDLE: return MouseButton::Middle;
    case SDL_BUTTON_RIGHT: return MouseButton::Right;
    default: return MouseButton::Left;
    }
}

} // namespace

PlatformContext::PlatformContext() {
    m_initialized = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS);
}

PlatformContext::~PlatformContext() {
    if (m_initialized) {
        SDL_Quit();
    }
}

struct Window::Impl {
    SDL_Window* window{nullptr};
    SDL_Gamepad* gamepad{nullptr};
    bool relativeMouse{false};
    RawEventCallback rawEventCallback;

    void RefreshGamepad() {
        if (gamepad != nullptr && SDL_GamepadConnected(gamepad)) {
            return;
        }
        if (gamepad != nullptr) {
            SDL_CloseGamepad(gamepad);
            gamepad = nullptr;
        }
        int count = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
            if (count > 0) {
                gamepad = SDL_OpenGamepad(ids[0]);
            }
            SDL_free(ids);
        }
    }

    ~Impl() {
        if (gamepad != nullptr) {
            SDL_CloseGamepad(gamepad);
            gamepad = nullptr;
        }
        if (window != nullptr) {
            SDL_DestroyWindow(window);
            window = nullptr;
        }
    }
};

Window::Window(const WindowDesc& desc) : m_impl(std::make_unique<Impl>()) {
    SDL_WindowFlags flags = 0;
    if (desc.resizable) {
        flags |= SDL_WINDOW_RESIZABLE;
    }
    if (desc.vulkan) {
        flags |= SDL_WINDOW_VULKAN;
    }
    if (desc.highDpi) {
        flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    }

    m_impl->window = SDL_CreateWindow(desc.title.c_str(),
                                      static_cast<int>(desc.width),
                                      static_cast<int>(desc.height),
                                      flags);
    if (m_impl->window == nullptr) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
    } else {
        m_impl->RefreshGamepad();
    }
}

Window::~Window() = default;
Window::Window(Window&& other) noexcept = default;
Window& Window::operator=(Window&& other) noexcept = default;

bool Window::IsValid() const {
    return m_impl != nullptr && m_impl->window != nullptr;
}

bool Window::PollEvents(InputState& inputState) {
    inputState.BeginFrame();

    SDL_Event ev{};
    while (SDL_PollEvent(&ev)) {
        if (m_impl->rawEventCallback) {
            m_impl->rawEventCallback(&ev);
        }
        switch (ev.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            inputState.RequestQuit();
            break;
        case SDL_EVENT_KEY_DOWN:
            inputState.SetKeyState(TranslateScancode(ev.key.scancode), true);
            break;
        case SDL_EVENT_KEY_UP:
            inputState.SetKeyState(TranslateScancode(ev.key.scancode), false);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            inputState.SetMousePosition(ev.motion.x, ev.motion.y);
            inputState.AddRawMouseDelta(ev.motion.xrel, ev.motion.yrel);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
        case SDL_EVENT_GAMEPAD_REMOVED:
            m_impl->RefreshGamepad();
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            inputState.SetMouseButtonState(TranslateMouseButton(ev.button.button), true);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            inputState.SetMouseButtonState(TranslateMouseButton(ev.button.button), false);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            inputState.AddMouseWheel(ev.wheel.x, ev.wheel.y);
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
            inputState.SetTouchPoint(static_cast<std::int64_t>(ev.tfinger.fingerID),
                                     ev.tfinger.x, ev.tfinger.y, true);
            break;
        case SDL_EVENT_FINGER_UP:
            inputState.SetTouchPoint(static_cast<std::int64_t>(ev.tfinger.fingerID),
                                     ev.tfinger.x, ev.tfinger.y, false);
            break;
        default:
            break;
        }
    }

    // Update active gamepad buttons and normalized axes
    m_impl->RefreshGamepad();
    if (m_impl->gamepad != nullptr && SDL_GamepadConnected(m_impl->gamepad)) {
        inputState.SetGamepadConnected(true);
        struct BtnMap {
            GamepadButton dst;
            SDL_GamepadButton src;
        };
        constexpr BtnMap kBtns[] = {
            {GamepadButton::South, SDL_GAMEPAD_BUTTON_SOUTH},
            {GamepadButton::East, SDL_GAMEPAD_BUTTON_EAST},
            {GamepadButton::West, SDL_GAMEPAD_BUTTON_WEST},
            {GamepadButton::North, SDL_GAMEPAD_BUTTON_NORTH},
            {GamepadButton::LeftShoulder, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
            {GamepadButton::RightShoulder, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
            {GamepadButton::LeftStick, SDL_GAMEPAD_BUTTON_LEFT_STICK},
            {GamepadButton::RightStick, SDL_GAMEPAD_BUTTON_RIGHT_STICK},
            {GamepadButton::Back, SDL_GAMEPAD_BUTTON_BACK},
            {GamepadButton::Start, SDL_GAMEPAD_BUTTON_START},
            {GamepadButton::Guide, SDL_GAMEPAD_BUTTON_GUIDE},
            {GamepadButton::DpadUp, SDL_GAMEPAD_BUTTON_DPAD_UP},
            {GamepadButton::DpadDown, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
            {GamepadButton::DpadLeft, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
            {GamepadButton::DpadRight, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        };
        for (const auto& bm : kBtns) {
            inputState.SetGamepadButtonState(bm.dst, SDL_GetGamepadButton(m_impl->gamepad, bm.src));
        }
        auto normAxis = [](Sint16 v) -> float {
            return std::clamp(static_cast<float>(v) / 32767.0f, -1.0f, 1.0f);
        };
        inputState.SetGamepadAxis(
            GamepadAxis::LeftX,
            normAxis(SDL_GetGamepadAxis(m_impl->gamepad, SDL_GAMEPAD_AXIS_LEFTX)));
        inputState.SetGamepadAxis(
            GamepadAxis::LeftY,
            normAxis(SDL_GetGamepadAxis(m_impl->gamepad, SDL_GAMEPAD_AXIS_LEFTY)));
        inputState.SetGamepadAxis(
            GamepadAxis::RightX,
            normAxis(SDL_GetGamepadAxis(m_impl->gamepad, SDL_GAMEPAD_AXIS_RIGHTX)));
        inputState.SetGamepadAxis(
            GamepadAxis::RightY,
            normAxis(SDL_GetGamepadAxis(m_impl->gamepad, SDL_GAMEPAD_AXIS_RIGHTY)));
        inputState.SetGamepadAxis(
            GamepadAxis::LeftTrigger,
            std::clamp(static_cast<float>(
                           SDL_GetGamepadAxis(m_impl->gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) /
                           32767.0f,
                       0.0f, 1.0f));
        inputState.SetGamepadAxis(
            GamepadAxis::RightTrigger,
            std::clamp(static_cast<float>(
                           SDL_GetGamepadAxis(m_impl->gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) /
                           32767.0f,
                       0.0f, 1.0f));
    } else {
        inputState.SetGamepadConnected(false);
    }

    return !inputState.QuitRequested();
}

void Window::GetSize(std::uint32_t& outWidth, std::uint32_t& outHeight) const {
    int w = 0;
    int h = 0;
    if (IsValid()) {
        SDL_GetWindowSize(m_impl->window, &w, &h);
    }
    outWidth = w > 0 ? static_cast<std::uint32_t>(w) : 0U;
    outHeight = h > 0 ? static_cast<std::uint32_t>(h) : 0U;
}

void Window::GetDrawableSize(std::uint32_t& outWidth, std::uint32_t& outHeight) const {
    int w = 0;
    int h = 0;
    if (IsValid()) {
        SDL_GetWindowSizeInPixels(m_impl->window, &w, &h);
    }
    outWidth = w > 0 ? static_cast<std::uint32_t>(w) : 0U;
    outHeight = h > 0 ? static_cast<std::uint32_t>(h) : 0U;
}

bool Window::IsMinimized() const {
    if (!IsValid()) {
        return true;
    }
    const auto flags = SDL_GetWindowFlags(m_impl->window);
    if ((flags & SDL_WINDOW_MINIMIZED) != 0) {
        return true;
    }
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    GetDrawableSize(w, h);
    return w == 0 || h == 0;
}

bool Window::HasFocus() const {
    if (!IsValid()) {
        return false;
    }
    return (SDL_GetWindowFlags(m_impl->window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

void Window::SetRelativeMouseMode(bool enabled) {
    if (!IsValid()) {
        return;
    }
    if (m_impl->relativeMouse == enabled) {
        return;
    }
    m_impl->relativeMouse = enabled;
    SDL_SetWindowRelativeMouseMode(m_impl->window, enabled);
    if (enabled) {
        // Flush any accumulated jump delta so engaging capture never snaps the camera
        float dummyX = 0.0f;
        float dummyY = 0.0f;
        SDL_GetRelativeMouseState(&dummyX, &dummyY);
    }
}

bool Window::IsRelativeMouseMode() const {
    return IsValid() && m_impl->relativeMouse;
}

std::vector<const char*> Window::GetRequiredVulkanExtensions() const {
    Uint32 count = 0;
    const char* const* exts = SDL_Vulkan_GetInstanceExtensions(&count);
    if (exts == nullptr || count == 0) {
        return {};
    }
    return std::vector<const char*>(exts, exts + count);
}

bool Window::CreateVulkanSurface(VkInstance_T* instance, VkSurfaceKHR_T** outSurface) const {
    if (!IsValid() || instance == nullptr || outSurface == nullptr) {
        return false;
    }
    return SDL_Vulkan_CreateSurface(m_impl->window, instance, nullptr, outSurface);
}

void* Window::GetNativeHandle() const {
    return IsValid() ? static_cast<void*>(m_impl->window) : nullptr;
}

void Window::SetRawEventCallback(RawEventCallback cb) {
    if (m_impl != nullptr) {
        m_impl->rawEventCallback = std::move(cb);
    }
}

} // namespace forge::platform
