#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <spdlog/fmt/ostr.h>
#include <spdlog/spdlog.h>
#include <string>
#include <vector>

namespace forge::core {

enum class LogLevel : std::uint8_t {
    Trace = 0,
    Debug,
    Info,
    Warn,
    Error,
    Critical
};

struct LogEntry {
    LogLevel level{LogLevel::Info};
    std::string message;
};

/// @brief Engine logging manager backed by spdlog (console + rotating file + editor ring buffer).
class Log {
public:
    static void Init(const std::filesystem::path& logFilePath = {});
    static void Shutdown();

    [[nodiscard]] static std::shared_ptr<spdlog::logger>& GetLogger();
    [[nodiscard]] static std::vector<LogEntry> GetBufferedEntries();
    static void ClearBufferedEntries();
};

} // namespace forge::core

#define FORGE_LOG_TRACE(...) ::forge::core::Log::GetLogger()->trace(__VA_ARGS__)
#define FORGE_LOG_DEBUG(...) ::forge::core::Log::GetLogger()->debug(__VA_ARGS__)
#define FORGE_LOG_INFO(...) ::forge::core::Log::GetLogger()->info(__VA_ARGS__)
#define FORGE_LOG_WARN(...) ::forge::core::Log::GetLogger()->warn(__VA_ARGS__)
#define FORGE_LOG_ERROR(...) ::forge::core::Log::GetLogger()->error(__VA_ARGS__)
#define FORGE_LOG_CRITICAL(...) ::forge::core::Log::GetLogger()->critical(__VA_ARGS__)
