#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace hollowveil {

struct HollowAudioAssets {
    std::filesystem::path bgmCavern;
    std::filesystem::path slash;
    std::filesystem::path hitEnemy;
    std::filesystem::path pogo;
    std::filesystem::path dash;
    std::filesystem::path jump;
    std::filesystem::path heal;
    std::filesystem::path damage;
    std::filesystem::path relic;
    std::filesystem::path click;
};

namespace detail {

inline void WriteWav16Mono(const std::filesystem::path& path,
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

inline std::vector<float> SynthToneSweep(float durSec, float f0, float f1, float noiseMix, float decay) {
    constexpr std::uint32_t kSr = 48000;
    const std::size_t n = static_cast<std::size_t>(durSec * static_cast<float>(kSr));
    std::vector<float> out(n, 0.0f);
    std::uint32_t rng = 0x13579BDFu;
    float phase = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n);
        const float freq = f0 + (f1 - f0) * u;
        phase += 6.2831853f * freq / static_cast<float>(kSr);
        rng ^= rng << 13U;
        rng ^= rng >> 17U;
        rng ^= rng << 5U;
        const float nz = (static_cast<float>(rng & 0xFFFFU) / 32768.0f) - 1.0f;
        const float env = std::exp(-u * decay);
        out[i] = ((1.0f - noiseMix) * std::sin(phase) + noiseMix * nz) * env * 0.72f;
    }
    return out;
}

inline std::vector<float> SynthCavernLoop() {
    constexpr std::uint32_t kSr = 48000;
    constexpr float kLoopSec = 8.0f;
    const std::size_t n = static_cast<std::size_t>(kLoopSec * static_cast<float>(kSr));
    std::vector<float> out(n, 0.0f);
    const float arpNotes[16] = {
        220.0f, 261.63f, 329.63f, 392.0f, 329.63f, 261.63f, 220.0f, 196.0f,
        174.61f, 220.0f, 261.63f, 349.23f, 261.63f, 220.0f, 196.0f, 164.81f};
    float pPad = 0.0f;
    float pArp = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSr);
        const std::size_t step = static_cast<std::size_t>(t * 2.0f) % 16ULL;
        const float beatU = std::fmod(t * 2.0f, 1.0f);
        pPad += 6.2831853f * 110.0f / static_cast<float>(kSr);
        pArp += 6.2831853f * arpNotes[step] / static_cast<float>(kSr);
        const float pad = 0.16f * std::sin(pPad) + 0.08f * std::sin(pPad * 1.5f);
        const float harp = 0.24f * std::sin(pArp) * std::exp(-beatU * 3.8f);
        out[i] = pad + harp;
    }
    return out;
}

} // namespace detail

inline HollowAudioAssets GenerateHollowAudioAssets(const std::filesystem::path& dir) {
    HollowAudioAssets a;
    a.bgmCavern = dir / "hv_bgm.wav";
    a.slash = dir / "hv_slash.wav";
    a.hitEnemy = dir / "hv_hit.wav";
    a.pogo = dir / "hv_pogo.wav";
    a.dash = dir / "hv_dash.wav";
    a.jump = dir / "hv_jump.wav";
    a.heal = dir / "hv_heal.wav";
    a.damage = dir / "hv_damage.wav";
    a.relic = dir / "hv_relic.wav";
    a.click = dir / "hv_click.wav";

    if (!std::filesystem::exists(a.bgmCavern)) {
        detail::WriteWav16Mono(a.bgmCavern, detail::SynthCavernLoop());
        detail::WriteWav16Mono(a.slash, detail::SynthToneSweep(0.11f, 520.0f, 190.0f, 0.55f, 4.5f));
        detail::WriteWav16Mono(a.hitEnemy, detail::SynthToneSweep(0.12f, 240.0f, 820.0f, 0.30f, 5.2f));
        detail::WriteWav16Mono(a.pogo, detail::SynthToneSweep(0.16f, 460.0f, 1120.0f, 0.15f, 4.0f));
        detail::WriteWav16Mono(a.dash, detail::SynthToneSweep(0.18f, 320.0f, 110.0f, 0.72f, 3.8f));
        detail::WriteWav16Mono(a.jump, detail::SynthToneSweep(0.11f, 260.0f, 580.0f, 0.08f, 4.5f));
        detail::WriteWav16Mono(a.heal, detail::SynthToneSweep(0.45f, 440.0f, 880.0f, 0.02f, 2.2f));
        detail::WriteWav16Mono(a.damage, detail::SynthToneSweep(0.24f, 180.0f, 70.0f, 0.45f, 3.2f));
        detail::WriteWav16Mono(a.relic, detail::SynthToneSweep(0.65f, 392.0f, 1046.5f, 0.05f, 1.8f));
        detail::WriteWav16Mono(a.click, detail::SynthToneSweep(0.05f, 720.0f, 960.0f, 0.04f, 6.0f));
    }
    return a;
}

} // namespace hollowveil
