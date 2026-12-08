#pragma once

#include "forge/audio/AudioEngine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace metro_dash {

struct DashAudioAssets {
    std::filesystem::path bgm;
    std::filesystem::path coin;
    std::filesystem::path dash;
    std::filesystem::path jump;
    std::filesystem::path roll;
    std::filesystem::path powerup;
    std::filesystem::path board;
    std::filesystem::path boardBreak;
    std::filesystem::path stumble;
    std::filesystem::path crash;
    std::filesystem::path click;
    std::filesystem::path upgrade;
};

inline DashAudioAssets GenerateDashAudioAssets(const std::filesystem::path& cacheDir) {
    DashAudioAssets out;
    std::filesystem::create_directories(cacheDir);
    constexpr std::uint32_t kRate = 48000;
    constexpr float kTwoPi = 6.28318530718f;

    auto writeWav = [&](const char* name, std::vector<float> samples) -> std::filesystem::path {
        const auto p = cacheDir / name;
        forge::audio::AudioEngine::SaveWavFile(p, samples, kRate);
        return p;
    };

    // Energetic 128 BPM Synthwave BGM (4.0s loop)
    {
        const std::size_t n = kRate * 4U;
        std::vector<float> s(n, 0.0f);
        const float bassSeq[8] = {110.0f, 110.0f, 130.81f, 146.83f, 164.81f, 146.83f, 130.81f, 98.0f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const std::size_t step = static_cast<std::size_t>(t * 4.0f) % 8U;
            const float f = bassSeq[step];
            const float beat = std::fmod(t * 4.0f, 1.0f);
            const float env = std::exp(-beat * 5.0f);
            const float sub = 0.22f * std::sin(kTwoPi * f * t) * (0.35f + 0.65f * env);
            const float lead = 0.10f * std::sin(kTwoPi * f * 3.0f * t) * env;
            const float kick =
                (std::fmod(t * 2.0f, 1.0f) < 0.09f)
                    ? 0.25f * std::sin(kTwoPi * 90.0f * std::exp(-beat * 18.0f) * t)
                    : 0.0f;
            s[i] = sub + lead + kick;
        }
        out.bgm = writeWav("bgm_dash.wav", std::move(s));
    }

    // Coin Ping
    {
        const std::size_t n = kRate / 7U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float freq = (t < 0.045f) ? 1046.5f : 1567.98f;
            s[i] = 0.40f * std::sin(kTwoPi * freq * t) * std::exp(-t * 18.0f);
        }
        out.coin = writeWav("sfx_coin.wav", std::move(s));
    }

    // Lane Dash Swoosh
    {
        const std::size_t n = kRate / 9U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float f = 380.0f - t * 2200.0f;
            s[i] = 0.32f * std::sin(kTwoPi * std::max(80.0f, f) * t) * std::exp(-t * 22.0f);
        }
        out.dash = writeWav("sfx_dash.wav", std::move(s));
    }

    // Jump & Roll
    {
        const std::size_t n = kRate / 6U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float f = 220.0f + t * 2400.0f;
            s[i] = 0.36f * std::sin(kTwoPi * f * t) * std::exp(-t * 14.0f);
        }
        out.jump = writeWav("sfx_jump.wav", std::move(s));
    }
    {
        const std::size_t n = kRate / 8U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float f = 260.0f * std::exp(-t * 10.0f);
            s[i] = 0.34f * std::sin(kTwoPi * f * t) * std::exp(-t * 16.0f);
        }
        out.roll = writeWav("sfx_roll.wav", std::move(s));
    }

    // Power-up Fanfare
    {
        const std::size_t n = kRate / 2U;
        std::vector<float> s(n, 0.0f);
        const float notes[4] = {440.0f, 554.37f, 659.25f, 880.0f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const int idx = std::min(3, static_cast<int>(t * 12.0f));
            s[i] = 0.38f * std::sin(kTwoPi * notes[idx] * t) * std::exp(-t * 5.0f);
        }
        out.powerup = writeWav("sfx_powerup.wav", std::move(s));
    }

    // Hoverboard Activate & Shield Shatter
    {
        const std::size_t n = kRate / 4U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = 0.35f * (std::sin(kTwoPi * (220.0f + t * 900.0f) * t) +
                            0.5f * std::sin(kTwoPi * 440.0f * t)) *
                   std::exp(-t * 9.0f);
        }
        out.board = writeWav("sfx_board.wav", std::move(s));
    }
    {
        const std::size_t n = kRate / 3U;
        std::vector<float> s(n, 0.0f);
        std::uint32_t r = 777123U;
        for (std::size_t i = 0; i < n; ++i) {
            r = r * 1664525U + 1013904223U;
            const float noise = static_cast<float>(static_cast<std::int32_t>(r) >> 16) / 32768.0f;
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = (0.35f * noise + 0.30f * std::sin(kTwoPi * 620.0f * t)) * std::exp(-t * 11.0f);
        }
        out.boardBreak = writeWav("sfx_board_break.wav", std::move(s));
    }

    // Stumble, Crash, Click, Upgrade
    {
        const std::size_t n = kRate / 5U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = 0.40f * std::sin(kTwoPi * (1600.0f + 120.0f * std::sin(40.0f * t)) * t) *
                   std::exp(-t * 12.0f);
        }
        out.stumble = writeWav("sfx_stumble.wav", std::move(s));
    }
    {
        const std::size_t n = kRate / 3U;
        std::vector<float> s(n, 0.0f);
        std::uint32_t r = 412341U;
        for (std::size_t i = 0; i < n; ++i) {
            r = r * 1664525U + 1013904223U;
            const float noise = static_cast<float>(static_cast<std::int32_t>(r) >> 16) / 32768.0f;
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = (0.45f * noise + 0.35f * std::sin(kTwoPi * 85.0f * t)) * std::exp(-t * 9.0f);
        }
        out.crash = writeWav("sfx_crash.wav", std::move(s));
    }
    {
        const std::size_t n = kRate / 18U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = 0.28f * std::sin(kTwoPi * 780.0f * t) * std::exp(-t * 45.0f);
        }
        out.click = writeWav("sfx_click.wav", std::move(s));
    }
    {
        const std::size_t n = kRate / 3U;
        std::vector<float> s(n, 0.0f);
        const float notes[3] = {523.25f, 659.25f, 783.99f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = 0.35f * std::sin(kTwoPi * notes[std::min(2, static_cast<int>(t * 10.0f))] * t) *
                   std::exp(-t * 6.0f);
        }
        out.upgrade = writeWav("sfx_upgrade.wav", std::move(s));
    }

    return out;
}

} // namespace metro_dash
