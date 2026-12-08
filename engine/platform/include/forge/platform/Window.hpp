#pragma once

#include "forge/platform/Input.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct VkInstance_T;
struct VkSurfaceKHR_T;

namespace forge::platform {

/// @brief RAII guard for platform subsystem initialization and shutdown.
class PlatformContext {
public:
    PlatformContext();
    ~PlatformContext();

    PlatformContext(const PlatformContext&) = delete;
    PlatformContext& operator=(const PlatformContext&) = delete;
    PlatformContext(PlatformContext&&) = delete;
    PlatformContext& operator=(PlatformContext&&) = delete;

    [[nodiscard]] bool IsValid() const { return m_initialized; }

private:
    bool m_initialized{false};
};

/// @brief Window creation parameters.
struct WindowDesc {
    std::string title{"Forge Engine"};
    std::uint32_t width{1280};
    std::uint32_t height{720};
    bool resizable{true};
    bool vulkan{true};
    bool highDpi{true};
};

/// @brief Cross-platform application window (Win32, X11/Wayland, Cocoa, Android).
class Window {
public:
    explicit Window(const WindowDesc& desc);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&& other) noexcept;
    Window& operator=(Window&& other) noexcept;

    [[nodiscard]] bool IsValid() const;

    /// @brief Polls OS events and updates @p inputState. Returns false if quit was requested.
    bool PollEvents(InputState& inputState);

    void GetSize(std::uint32_t& outWidth, std::uint32_t& outHeight) const;
    void GetDrawableSize(std::uint32_t& outWidth, std::uint32_t& outHeight) const;
    [[nodiscard]] bool IsMinimized() const;
    [[nodiscard]] bool HasFocus() const;

    /// @brief Captures and locks cursor in relative raw-delta mode for gameplay mouse look.
    void SetRelativeMouseMode(bool enabled);
    [[nodiscard]] bool IsRelativeMouseMode() const;

    /// @brief Returns required Vulkan instance extensions for this window's surface.
    [[nodiscard]] std::vector<const char*> GetRequiredVulkanExtensions() const;

    /// @brief Creates a VkSurfaceKHR for the given VkInstance.
    bool CreateVulkanSurface(VkInstance_T* instance, VkSurfaceKHR_T** outSurface) const;

    /// @brief Returns opaque underlying window handle (for ImGui/RHI integration).
    [[nodiscard]] void* GetNativeHandle() const;

    using RawEventCallback = std::function<void(const void* sdlEvent)>;
    void SetRawEventCallback(RawEventCallback cb);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace forge::platform
