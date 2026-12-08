#include "forge/gameplay/SaveSystem.hpp"

#include "forge/platform/FileSystem.hpp"

namespace forge::gameplay {

SaveSystem::SaveSystem(std::filesystem::path saveDir) : m_saveDir(std::move(saveDir)) {}

std::filesystem::path SaveSystem::SlotPath(const std::string& slotName) const {
    return m_saveDir / (slotName + ".sav.json");
}

bool SaveSystem::SaveSlot(const std::string& slotName, const nlohmann::json& payload) const {
    nlohmann::json wrapper;
    wrapper["version"] = kSaveVersion;
    wrapper["payload"] = payload;
    return forge::platform::FileSystem::WriteTextFile(SlotPath(slotName), wrapper.dump(2));
}

std::optional<nlohmann::json> SaveSystem::LoadSlot(const std::string& slotName) const {
    auto text = forge::platform::FileSystem::ReadTextFile(SlotPath(slotName));
    if (!text.has_value()) {
        return std::nullopt;
    }
    auto wrapper = nlohmann::json::parse(*text, nullptr, false);
    if (wrapper.is_discarded() || !wrapper.contains("version") || !wrapper.contains("payload")) {
        return std::nullopt;
    }
    if (wrapper["version"].get<std::uint32_t>() != kSaveVersion) {
        return std::nullopt;
    }
    return wrapper["payload"];
}

bool SaveSystem::SlotExists(const std::string& slotName) const {
    return forge::platform::FileSystem::Exists(SlotPath(slotName));
}

bool SaveSystem::DeleteSlot(const std::string& slotName) const {
    std::error_code ec;
    return std::filesystem::remove(SlotPath(slotName), ec);
}

} // namespace forge::gameplay
