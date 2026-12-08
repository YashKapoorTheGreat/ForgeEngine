#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace forge::platform {

/// @brief Cross-platform file I/O and application directory helpers.
class FileSystem {
public:
    [[nodiscard]] static std::filesystem::path GetExecutableDir();
    [[nodiscard]] static std::filesystem::path GetUserDataDir(const std::string& org,
                                                              const std::string& app);

    [[nodiscard]] static bool Exists(const std::filesystem::path& path);
    [[nodiscard]] static std::optional<std::vector<std::uint8_t>> ReadBinaryFile(
        const std::filesystem::path& path);
    [[nodiscard]] static std::optional<std::string> ReadTextFile(
        const std::filesystem::path& path);

    static bool WriteBinaryFile(const std::filesystem::path& path,
                                const std::vector<std::uint8_t>& data);
    static bool WriteTextFile(const std::filesystem::path& path, const std::string& text);
};

} // namespace forge::platform
