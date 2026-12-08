#include "forge/gameplay/GameSettings.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace forge::gameplay {

void GameSettings::EnsureDefaultKeybinds(
    std::span<const std::pair<std::string_view, forge::platform::KeyCode>> defaults) {
    for (const auto& [act, key] : defaults) {
        const std::string k(act);
        if (keybinds.find(k) == keybinds.end()) {
            keybinds[k] = key;
        }
    }
}

void GameSettings::ApplyKeybindsTo(InputMapper& mapper) const {
    for (const auto& [act, key] : keybinds) {
        if (key != forge::platform::KeyCode::Unknown) {
            mapper.RebindPrimaryKey(act, key);
        }
    }
}

void GameSettings::SyncKeybindsFrom(const InputMapper& mapper) {
    for (const auto& [act, binding] : mapper.Bindings()) {
        if (!binding.keys.empty()) {
            keybinds[act] = binding.keys[0];
        }
    }
}

LookConfig GameSettings::BuildLookConfig() const {
    LookConfig cfg;
    cfg.sensitivity = 0.0024f * std::clamp(mouseSensitivity, 0.1f, 3.5f);
    cfg.gamepadLookRadPerSec = 2.6f * std::clamp(gamepadSensitivity, 0.1f, 3.5f);
    cfg.touchLookSensitivity = 2.6f * std::clamp(touchSensitivity, 0.1f, 3.5f);
    cfg.invertY = invertY;
    cfg.smoothing = std::clamp(cameraSmoothing, 0.0f, 1.0f) * 18.0f;
    return cfg;
}

void GameSettings::ApplyToRenderSettings(forge::render::RenderSettings& out,
                                         bool isMobileDevice) const {
    out.cameraFovDeg = std::clamp(fovDegrees, 40.0f, 110.0f);
    out.brightness = std::clamp(brightness, 0.5f, 1.6f);
    out.gamma = std::clamp(gamma, 1.4f, 2.8f);

    switch (graphicsQuality) {
    case GraphicsQuality::Low:
        out.enableMsaa = false;
        out.enableFxaa = true;
        out.enableSsao = false;
        out.enableBloom = false;
        out.enableShadows = false;
        break;
    case GraphicsQuality::Medium:
        out.enableMsaa = false;
        out.enableFxaa = true;
        out.enableSsao = false;
        out.enableBloom = true;
        out.enableShadows = true;
        break;
    case GraphicsQuality::High:
    default:
        out.enableMsaa = !isMobileDevice;
        out.enableFxaa = true;
        out.enableSsao = !isMobileDevice;
        out.enableBloom = true;
        out.enableShadows = true;
        break;
    }
}

std::string GameSettings::SerializeJson() const {
    nlohmann::json j;
    j["mouseSensitivity"] = mouseSensitivity;
    j["gamepadSensitivity"] = gamepadSensitivity;
    j["touchSensitivity"] = touchSensitivity;
    j["invertY"] = invertY;
    j["fovDegrees"] = fovDegrees;
    j["graphicsQuality"] = static_cast<int>(graphicsQuality);
    j["brightness"] = brightness;
    j["gamma"] = gamma;
    j["masterVolume"] = masterVolume;
    j["sfxVolume"] = sfxVolume;
    j["musicVolume"] = musicVolume;
    j["headBobEnabled"] = headBobEnabled;
    j["cameraSmoothing"] = cameraSmoothing;

    nlohmann::json kb = nlohmann::json::object();
    for (const auto& [act, k] : keybinds) {
        kb[act] = std::string(forge::platform::KeyCodeName(k));
    }
    j["keybinds"] = kb;
    return j.dump(2);
}

bool GameSettings::DeserializeJson(const std::string& jsonText) {
    try {
        const auto j = nlohmann::json::parse(jsonText);
        if (j.contains("mouseSensitivity")) {
            mouseSensitivity = std::clamp(j["mouseSensitivity"].get<float>(), 0.1f, 3.5f);
        }
        if (j.contains("gamepadSensitivity")) {
            gamepadSensitivity = std::clamp(j["gamepadSensitivity"].get<float>(), 0.1f, 3.5f);
        }
        if (j.contains("touchSensitivity")) {
            touchSensitivity = std::clamp(j["touchSensitivity"].get<float>(), 0.1f, 3.5f);
        }
        if (j.contains("invertY")) invertY = j["invertY"].get<bool>();
        if (j.contains("fovDegrees")) {
            fovDegrees = std::clamp(j["fovDegrees"].get<float>(), 40.0f, 110.0f);
        }
        if (j.contains("graphicsQuality")) {
            const int q = std::clamp(j["graphicsQuality"].get<int>(), 0, 2);
            graphicsQuality = static_cast<GraphicsQuality>(q);
        }
        if (j.contains("brightness")) {
            brightness = std::clamp(j["brightness"].get<float>(), 0.5f, 1.6f);
        }
        if (j.contains("gamma")) {
            gamma = std::clamp(j["gamma"].get<float>(), 1.4f, 2.8f);
        }
        if (j.contains("masterVolume")) {
            masterVolume = std::clamp(j["masterVolume"].get<float>(), 0.0f, 1.0f);
        }
        if (j.contains("sfxVolume")) {
            sfxVolume = std::clamp(j["sfxVolume"].get<float>(), 0.0f, 1.0f);
        }
        if (j.contains("musicVolume")) {
            musicVolume = std::clamp(j["musicVolume"].get<float>(), 0.0f, 1.0f);
        }
        if (j.contains("headBobEnabled")) headBobEnabled = j["headBobEnabled"].get<bool>();
        if (j.contains("cameraSmoothing")) {
            cameraSmoothing = std::clamp(j["cameraSmoothing"].get<float>(), 0.0f, 1.0f);
        }
        if (j.contains("keybinds") && j["keybinds"].is_object()) {
            for (const auto& [act, val] : j["keybinds"].items()) {
                if (val.is_string()) {
                    const auto k = forge::platform::KeyCodeFromName(val.get<std::string>());
                    if (k != forge::platform::KeyCode::Unknown) {
                        keybinds[act] = k;
                    }
                }
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool GameSettings::SaveToFile(const std::filesystem::path& path) const {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        return false;
    }
    const std::string data = SerializeJson();
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return out.good();
}

bool GameSettings::LoadFromFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return DeserializeJson(ss.str());
}

} // namespace forge::gameplay
