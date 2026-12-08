#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace blockforge {

struct BlockAudioAssets {
    std::filesystem::path bgmCalm;
    std::filesystem::path breakBlk;
    std::filesystem::path placeBlk;
    std::filesystem::path step;
    std::filesystem::path craft;
    std::filesystem::path click;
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

inline std::vector<float> SynthBlockTone(float dur, float f0, float f1, float nzMix, float dec) {
    constexpr std::uint32_t kSr = 48000;
    const std::size_t n = static_cast<std::size_t>(dur * static_cast<float>(kSr));
    std::vector<float> out(n, 0.0f);
    std::uint32_t rng = 0x51A7F00Du;
    float p = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n);
        p += 6.2831853f * (f0 + (f1 - f0) * u) / static_cast<float>(kSr);
        rng ^= rng << 13U;
        rng ^= rng >> 17U;
        rng ^= rng << 5U;
        const float nz = (static_cast<float>(rng & 0xFFFFU) / 32768.0f) - 1.0f;
        out[i] = ((1.0f - nzMix) * std::sin(p) + nzMix * nz) * std::exp(-u * dec) * 0.70f;
    }
    return out;
}

inline std::vector<float> SynthCalmBgm() {
    constexpr std::uint32_t kSr = 48000;
    const std::size_t n = 8ULL * kSr;
    std::vector<float> out(n, 0.0f);
    const float notes[8] = {261.63f, 329.63f, 392.0f, 523.25f, 440.0f, 349.23f, 392.0f, 293.66f};
    float p = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSr);
        const std::size_t idx = static_cast<std::size_t>(t) % 8ULL;
        const float frac = std::fmod(t, 1.0f);
        p += 6.2831853f * notes[idx] / static_cast<float>(kSr);
        out[i] = 0.22f * std::sin(p) * std::exp(-frac * 2.4f);
    }
    return out;
}

} // namespace detail

inline BlockAudioAssets GenerateBlockAudioAssets(const std::filesystem::path& dir) {
    BlockAudioAssets a;
    a.bgmCalm = dir / "bf_bgm.wav";
    a.breakBlk = dir / "bf_break.wav";
    a.placeBlk = dir / "bf_place.wav";
    a.step = dir / "bf_step.wav";
    a.craft = dir / "bf_craft.wav";
    a.click = dir / "bf_click.wav";

    if (!std::filesystem::exists(a.bgmCalm)) {
        detail::WriteWav16(a.bgmCalm, detail::SynthCalmBgm());
        detail::WriteWav16(a.breakBlk, detail::SynthBlockTone(0.10f, 180.0f, 75.0f, 0.70f, 5.5f));
        detail::WriteWav16(a.placeBlk, detail::SynthBlockTone(0.08f, 240.0f, 340.0f, 0.35f, 6.0f));
        detail::WriteWav16(a.step, detail::SynthBlockTone(0.05f, 130.0f, 90.0f, 0.75f, 7.0f));
        detail::WriteWav16(a.craft, detail::SynthBlockTone(0.24f, 440.0f, 880.0f, 0.05f, 3.0f));
        detail::WriteWav16(a.click, detail::SynthBlockTone(0.04f, 700.0f, 900.0f, 0.04f, 6.0f));
    }
    return a;
}

} // namespace blockforge
