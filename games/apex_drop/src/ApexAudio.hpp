#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace apex_drop {

struct ApexAudioAssets {
    std::filesystem::path bgmAction;
    std::filesystem::path sfxRifle;
    std::filesystem::path sfxShotgun;
    std::filesystem::path sfxReload;
    std::filesystem::path sfxHit;
    std::filesystem::path sfxPickup;
    std::filesystem::path sfxClick;
};

namespace detail {

inline void WriteWav16(const std::filesystem::path& path,
                       const std::vector<float>& samples,
                       std::uint32_t sampleRate = 48000) {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) return;

    const std::uint32_t dataBytes = static_cast<std::uint32_t>(samples.size() * 2ULL);
    const std::uint32_t riffSize = 36U + dataBytes;
    const std::uint16_t audioFmt = 1;
    const std::uint16_t channels = 1;
    const std::uint32_t byteRate = sampleRate * 2U;
    const std::uint16_t blockAlign = 2;
    const std::uint16_t bitsPerSample = 16;

    f.write("RIFF", 4);
    f.write(reinterpret_cast<const char*>(&riffSize), 4);
    f.write("WAVEfmt ", 8);
    const std::uint32_t fmtLen = 16;
    f.write(reinterpret_cast<const char*>(&fmtLen), 4);
    f.write(reinterpret_cast<const char*>(&audioFmt), 2);
    f.write(reinterpret_cast<const char*>(&channels), 2);
    f.write(reinterpret_cast<const char*>(&sampleRate), 4);
    f.write(reinterpret_cast<const char*>(&byteRate), 4);
    f.write(reinterpret_cast<const char*>(&blockAlign), 2);
    f.write(reinterpret_cast<const char*>(&bitsPerSample), 2);
    f.write("data", 4);
    f.write(reinterpret_cast<const char*>(&dataBytes), 4);

    for (float s : samples) {
        const float cl = s < -1.0f ? -1.0f : (s > 1.0f ? 1.0f : s);
        const std::int16_t q = static_cast<std::int16_t>(cl * 32767.0f);
        f.write(reinterpret_cast<const char*>(&q), 2);
    }
}

inline std::uint32_t Lcg(std::uint32_t& s) {
    s = s * 1664525U + 1013904223U;
    return s;
}

} // namespace detail

[[nodiscard]] inline ApexAudioAssets GenerateApexAudioAssets(const std::filesystem::path& cacheDir) {
    ApexAudioAssets out;
    out.bgmAction = cacheDir / "apex_bgm.wav";
    out.sfxRifle = cacheDir / "apex_rifle.wav";
    out.sfxShotgun = cacheDir / "apex_shotgun.wav";
    out.sfxReload = cacheDir / "apex_reload.wav";
    out.sfxHit = cacheDir / "apex_hit.wav";
    out.sfxPickup = cacheDir / "apex_pickup.wav";
    out.sfxClick = cacheDir / "apex_click.wav";

    constexpr std::uint32_t kRate = 48000;
    constexpr float kTwoPi = 6.2831853f;

    // Energetic 128 BPM 4-second synth bass + arpeggio loop
    if (!std::filesystem::exists(out.bgmAction)) {
        const std::size_t n = kRate * 4ULL;
        std::vector<float> s(n, 0.0f);
        const float notes[8] = {110.0f, 110.0f, 130.81f, 146.83f, 98.0f, 98.0f, 123.47f, 164.81f};
        for (std::size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const std::size_t step = (i / (kRate / 2ULL)) % 8ULL;
            const float f0 = notes[step];
            const float beat = std::fmod(t * 2.1333f, 1.0f);
            const float env = std::exp(-beat * 3.8f);
            const float bass = std::sin(kTwoPi * f0 * t) * 0.24f + std::sin(kTwoPi * f0 * 0.5f * t) * 0.14f;
            const float arp = std::sin(kTwoPi * f0 * 3.0f * t) * 0.08f * env;
            s[i] = (bass * env + arp) * 0.65f;
        }
        detail::WriteWav16(out.bgmAction, s, kRate);
    }

    auto makeTone = [&](const std::filesystem::path& p, float dur, float fStart, float fEnd,
                        float noiseMix, float amp) {
        if (std::filesystem::exists(p)) return;
        const std::size_t n = static_cast<std::size_t>(dur * static_cast<float>(kRate));
        std::vector<float> s(n, 0.0f);
        std::uint32_t rng = 77123U;
        float phase = 0.0f;
        for (std::size_t i = 0; i < n; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(std::max<std::size_t>(1, n));
            const float freq = fStart + (fEnd - fStart) * u;
            phase += kTwoPi * freq / static_cast<float>(kRate);
            const float nz =
                (static_cast<float>(detail::Lcg(rng) & 0xFFFFU) / 32767.5f - 1.0f) * noiseMix;
            const float env = std::exp(-u * 6.5f);
            s[i] = (std::sin(phase) * (1.0f - noiseMix) + nz) * env * amp;
        }
        detail::WriteWav16(p, s, kRate);
    };

    makeTone(out.sfxRifle, 0.11f, 340.0f, 80.0f, 0.65f, 0.55f);
    makeTone(out.sfxShotgun, 0.18f, 180.0f, 45.0f, 0.78f, 0.72f);
    makeTone(out.sfxReload, 0.16f, 520.0f, 760.0f, 0.15f, 0.40f);
    makeTone(out.sfxHit, 0.08f, 1220.0f, 880.0f, 0.05f, 0.45f);
    makeTone(out.sfxPickup, 0.14f, 620.0f, 1080.0f, 0.0f, 0.42f);
    makeTone(out.sfxClick, 0.05f, 920.0f, 700.0f, 0.0f, 0.35f);
    return out;
}

} // namespace apex_drop
