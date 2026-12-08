#pragma once

#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace forge::gameplay {

/// @brief Versioned JSON save-slot manager.
class SaveSystem {
public:
    static constexpr std::uint32_t kSaveVersion = 1;

    explicit SaveSystem(std::filesystem::path saveDir);

    bool SaveSlot(const std::string& slotName, const nlohmann::json& payload) const;
    [[nodiscard]] std::optional<nlohmann::json> LoadSlot(const std::string& slotName) const;
    [[nodiscard]] bool SlotExists(const std::string& slotName) const;
    bool DeleteSlot(const std::string& slotName) const;

private:
    [[nodiscard]] std::filesystem::path SlotPath(const std::string& slotName) const;
    std::filesystem::path m_saveDir;
};

} // namespace forge::gameplay
