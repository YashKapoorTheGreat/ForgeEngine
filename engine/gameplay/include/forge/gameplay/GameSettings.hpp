#pragma once

#include "forge/gameplay/InputMapping.hpp"
#include "forge/platform/Input.hpp"
#include "forge/render/Renderer.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace forge::gameplay {

enum class GraphicsQuality : std::uint8_t {
    Low = 0,
    Medium = 1,
    High = 2
};

/// @brief Shared player-configurable control, camera, graphics, audio, and keybind settings.
struct GameSettings {
    float mouseSensitivity{1.0f};
    float gamepadSensitivity{1.0f};
    float touchSensitivity{1.0f};
    bool invertY{false};
    float fovDegrees{70.0f};
    GraphicsQuality graphicsQuality{GraphicsQuality::High};
    float brightness{1.0f};
    float gamma{2.2f};
    float masterVolume{0.85f};
    float sfxVolume{0.90f};
    float musicVolume{0.70f};
    bool headBobEnabled{true};
    float cameraSmoothing{0.0f};

    std::unordered_map<std::string, forge::platform::KeyCode> keybinds;

    void EnsureDefaultKeybinds(
        std::span<const std::pair<std::string_view, forge::platform::KeyCode>> defaults);
    void ApplyKeybindsTo(InputMapper& mapper) const;
    void SyncKeybindsFrom(const InputMapper& mapper);

    [[nodiscard]] LookConfig BuildLookConfig() const;
    void ApplyToRenderSettings(forge::render::RenderSettings& out,
                               bool isMobileDevice = false) const;

    [[nodiscard]] std::string SerializeJson() const;
    bool DeserializeJson(const std::string& jsonText);
    bool SaveToFile(const std::filesystem::path& path) const;
    bool LoadFromFile(const std::filesystem::path& path);
};

} // namespace forge::gameplay
