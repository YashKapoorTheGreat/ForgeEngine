#pragma once

#include <chrono>

namespace forge::core {

/// @brief High-resolution frame timer.
class FrameTimer {
public:
    using Clock = std::chrono::steady_clock;

    FrameTimer() : m_last(Clock::now()) {}

    /// @brief Returns delta time in seconds since previous Tick().
    float Tick() {
        const auto now = Clock::now();
        const std::chrono::duration<float> dt = now - m_last;
        m_last = now;
        return dt.count();
    }

private:
    Clock::time_point m_last;
};

} // namespace forge::core
