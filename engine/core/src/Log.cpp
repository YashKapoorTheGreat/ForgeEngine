#include "forge/core/Log.hpp"

#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#ifdef __ANDROID__
#include <spdlog/sinks/android_sink.h>
#endif

#include <deque>
#include <mutex>

namespace forge::core {

namespace {

class RingBufferSink final : public spdlog::sinks::base_sink<std::mutex> {
public:
    static constexpr std::size_t kMaxEntries = 512;

    std::vector<LogEntry> Snapshot() {
        std::scoped_lock lock(mutex_);
        return {m_entries.begin(), m_entries.end()};
    }

    void Clear() {
        std::scoped_lock lock(mutex_);
        m_entries.clear();
    }

protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        spdlog::memory_buf_t formatted;
        formatter_->format(msg, formatted);
        LogLevel lvl = LogLevel::Info;
        switch (msg.level) {
        case spdlog::level::trace: lvl = LogLevel::Trace; break;
        case spdlog::level::debug: lvl = LogLevel::Debug; break;
        case spdlog::level::info: lvl = LogLevel::Info; break;
        case spdlog::level::warn: lvl = LogLevel::Warn; break;
        case spdlog::level::err: lvl = LogLevel::Error; break;
        case spdlog::level::critical: lvl = LogLevel::Critical; break;
        default: break;
        }
        m_entries.push_back({lvl, fmt::to_string(formatted)});
        if (m_entries.size() > kMaxEntries) {
            m_entries.pop_front();
        }
    }

    void flush_() override {}

private:
    std::deque<LogEntry> m_entries;
};

std::shared_ptr<spdlog::logger> g_logger;
std::shared_ptr<RingBufferSink> g_ringSink;

} // namespace

void Log::Init(const std::filesystem::path& logFilePath) {
    if (g_logger != nullptr) {
        return;
    }

    std::vector<spdlog::sink_ptr> sinks;
#ifdef __ANDROID__
    auto androidSink = std::make_shared<spdlog::sinks::android_sink_mt>("ForgeEngine");
    androidSink->set_pattern("[%l] %v");
    sinks.push_back(androidSink);
#else
    auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    consoleSink->set_pattern("[%T] [%^%l%$] %v");
    sinks.push_back(consoleSink);
#endif

    g_ringSink = std::make_shared<RingBufferSink>();
    g_ringSink->set_pattern("[%T] [%l] %v");
    sinks.push_back(g_ringSink);

    if (!logFilePath.empty()) {
        std::error_code ec;
        if (logFilePath.has_parent_path()) {
            std::filesystem::create_directories(logFilePath.parent_path(), ec);
        }
        auto fileSink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            logFilePath.string(), 1024 * 1024 * 5, 3);
        fileSink->set_pattern("[%Y-%m-%d %T.%e] [%l] %v");
        sinks.push_back(fileSink);
    }

    g_logger = std::make_shared<spdlog::logger>("FORGE", sinks.begin(), sinks.end());
    spdlog::register_logger(g_logger);
    g_logger->set_level(spdlog::level::trace);
    g_logger->flush_on(spdlog::level::warn);
}

void Log::Shutdown() {
    if (g_logger != nullptr) {
        g_logger->flush();
        spdlog::drop("FORGE");
        g_logger.reset();
        g_ringSink.reset();
    }
}

std::shared_ptr<spdlog::logger>& Log::GetLogger() {
    if (g_logger == nullptr) {
        Init();
    }
    return g_logger;
}

std::vector<LogEntry> Log::GetBufferedEntries() {
    if (g_ringSink == nullptr) {
        return {};
    }
    return g_ringSink->Snapshot();
}

void Log::ClearBufferedEntries() {
    if (g_ringSink != nullptr) {
        g_ringSink->Clear();
    }
}

} // namespace forge::core
