#pragma once

#include "forge/audio/AudioEngine.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace peak_climber {

struct GameAudioAssets {
    std::filesystem::path bgmHills;
    std::filesystem::path bgmSpace;
    std::filesystem::path coin;
    std::filesystem::path fuel;
    std::filesystem::path trick;
    std::filesystem::path land;
    std::filesystem::path crash;
    std::filesystem::path click;
    std::filesystem::path upgrade;
    std::vector<float> enginePulseLow;
    std::vector<float> enginePulseHigh;
};

inline GameAudioAssets GenerateGameAudioAssets(const std::filesystem::path& cacheDir) {
    GameAudioAssets out;
    std::filesystem::create_directories(cacheDir);
    constexpr std::uint32_t kRate = 48000;
    constexpr float kTwoPi = 6.28318530718f;

    auto writeWav = [&](const char* name, std::vector<float> samples) -> std::filesystem::path {
        const auto p = cacheDir / name;
        forge::audio::AudioEngine::SaveWavFile(p, samples, kRate);
        return p;
    };

    // 1. Upbeat Hills BGM (4.0s seamless loop)
    {
        const std::size_t n = kRate * 4U;
        std::vector<float> s(n, 0.0f);
        const float chordRoots[4] = {130.81f, 164.81f, 196.00f, 146.83f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const std::size_t bar = std::min<std::size_t>(3, static_cast<std::size_t>(t));
            const float f0 = chordRoots[bar];
            const float beat = std::fmod(t * 2.0f, 1.0f);
            const float env = std::exp(-beat * 3.5f);
            const float bass = 0.20f * std::sin(kTwoPi * f0 * t) * (0.4f + 0.6f * env);
            const float lead = 0.12f * std::sin(kTwoPi * (f0 * 2.0f) * t +
                                                0.4f * std::sin(kTwoPi * 4.0f * t)) * env;
            const float arp = 0.07f * std::sin(kTwoPi * (f0 * 3.0f) * t) *
                              (std::fmod(t * 4.0f, 1.0f) < 0.5f ? 1.0f : 0.3f);
            s[i] = bass + lead + arp;
        }
        out.bgmHills = writeWav("bgm_hills.wav", std::move(s));
    }

    // 2. Cosmic / Moon BGM (4.0s loop)
    {
        const std::size_t n = kRate * 4U;
        std::vector<float> s(n, 0.0f);
        const float notes[4] = {110.0f, 146.83f, 164.81f, 130.81f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const std::size_t bar = std::min<std::size_t>(3, static_cast<std::size_t>(t));
            const float pad = 0.18f * std::sin(kTwoPi * notes[bar] * t) +
                              0.10f * std::sin(kTwoPi * (notes[bar] * 1.5f) * t);
            const float shimmer = 0.06f * std::sin(kTwoPi * (notes[bar] * 4.0f) * t) *
                                  (0.5f + 0.5f * std::sin(kTwoPi * 0.5f * t));
            s[i] = pad + shimmer;
        }
        out.bgmSpace = writeWav("bgm_space.wav", std::move(s));
    }

    // 3. Coin Chime (bright two-step B5 -> E6)
    {
        const std::size_t n = kRate / 6U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float freq = (t < 0.055f) ? 987.77f : 1318.51f;
            const float env = std::exp(-t * 16.0f);
            s[i] = 0.42f * std::sin(kTwoPi * freq * t) * env;
        }
        out.coin = writeWav("sfx_coin.wav", std::move(s));
    }

    // 4. Fuel Canister Refill (rising arpeggio)
    {
        const std::size_t n = kRate / 3U;
        std::vector<float> s(n, 0.0f);
        const float freqs[3] = {440.0f, 554.37f, 659.25f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const int step = std::min(2, static_cast<int>(t * 10.0f));
            const float env = std::exp(-t * 6.5f);
            s[i] = 0.42f * std::sin(kTwoPi * freqs[step] * t) * env;
        }
        out.fuel = writeWav("sfx_fuel.wav", std::move(s));
    }

    // 5. Trick / Flip Fanfare
    {
        const std::size_t n = kRate / 2U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float env = std::exp(-t * 5.0f);
            s[i] = (0.22f * std::sin(kTwoPi * 523.25f * t) +
                    0.20f * std::sin(kTwoPi * 659.25f * t) +
                    0.18f * std::sin(kTwoPi * 783.99f * t)) * env;
        }
        out.trick = writeWav("sfx_trick.wav", std::move(s));
    }

    // 6. Landing Thud
    {
        const std::size_t n = kRate / 8U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float f = 140.0f * std::exp(-t * 14.0f) + 45.0f;
            const float env = std::exp(-t * 22.0f);
            s[i] = 0.55f * std::sin(kTwoPi * f * t) * env;
        }
        out.land = writeWav("sfx_land.wav", std::move(s));
    }

    // 7. Crash Impact
    {
        const std::size_t n = kRate / 3U;
        std::vector<float> s(n, 0.0f);
        std::uint32_t rng = 918273645U;
        for (std::size_t i = 0; i < n; ++i) {
            rng = rng * 1664525U + 1013904223U;
            const float noise = static_cast<float>(static_cast<std::int32_t>(rng) >> 16) / 32768.0f;
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float thump = std::sin(kTwoPi * 95.0f * t * std::exp(-t * 4.0f));
            s[i] = (0.45f * noise + 0.35f * thump) * std::exp(-t * 9.0f);
        }
        out.crash = writeWav("sfx_crash.wav", std::move(s));
    }

    // 8. UI Click & Upgrade Chime
    {
        const std::size_t n = kRate / 18U;
        std::vector<float> s(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            s[i] = 0.30f * std::sin(kTwoPi * 740.0f * t) * std::exp(-t * 45.0f);
        }
        out.click = writeWav("sfx_click.wav", std::move(s));
    }
    {
        const std::size_t n = kRate / 3U;
        std::vector<float> s(n, 0.0f);
        const float f[4] = {392.0f, 493.88f, 587.33f, 783.99f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const int idx = std::min(3, static_cast<int>(t * 14.0f));
            s[i] = 0.35f * std::sin(kTwoPi * f[idx] * t) * std::exp(-t * 5.0f);
        }
        out.upgrade = writeWav("sfx_upgrade.wav", std::move(s));
    }

    // 9. Engine Chug PCM Pulses (Idle & High RPM)
    auto makePulse = [&](float baseHz) {
        const std::size_t n = kRate / 12U;
        std::vector<float> p(n, 0.0f);
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float env = std::sin(3.14159265f * static_cast<float>(i) / static_cast<float>(n));
            p[i] = (0.55f * std::sin(kTwoPi * baseHz * t) +
                    0.25f * std::sin(kTwoPi * baseHz * 2.0f * t)) * env;
        }
        return p;
    };
    out.enginePulseLow = makePulse(58.0f);
    out.enginePulseHigh = makePulse(108.0f);

    return out;
}

} // namespace peak_climber
