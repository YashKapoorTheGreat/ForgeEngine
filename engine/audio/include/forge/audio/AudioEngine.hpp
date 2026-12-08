#pragma once

#include "forge/core/Math.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace forge::audio {

enum class AudioBus : std::uint8_t {
    Master = 0,
    Music,
    SFX,
    UI
};

struct AudioSourceComponent {
    std::string filePath;
    AudioBus bus{AudioBus::SFX};
    float volume{1.0f};
    float minDistance{1.0f};
    float maxDistance{25.0f};
    float dopplerFactor{1.0f};
    bool spatial{true};
    bool looping{true};
    bool playing{false};
    std::uint64_t runtimeHandle{0};
    forge::math::Vec3 lastPosition{0.0f};
};

/// @brief Cross-platform 2D/3D spatial audio mixer backed by miniaudio.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    /// @param offlineRender If true, initializes miniaudio without opening OS hardware (for CI signal tests).
    bool Init(bool offlineRender = false);
    void Shutdown();

    [[nodiscard]] bool IsInitialized() const;

    void SetMasterVolume(float volume);
    void SetBusVolume(AudioBus bus, float volume);
    [[nodiscard]] float GetBusVolume(AudioBus bus) const;

    void SetListener(const forge::math::Vec3& position,
                     const forge::math::Vec3& forward,
                     const forge::math::Vec3& up,
                     const forge::math::Vec3& velocity = {0.0f, 0.0f, 0.0f});

    bool PlayOneShot(const std::filesystem::path& path,
                     AudioBus bus = AudioBus::SFX,
                     float volume = 1.0f);

    bool PlayMusic(const std::filesystem::path& path, float volume = 0.6f, bool loop = true);
    void StopMusic();
    [[nodiscard]] bool IsMusicPlaying() const;

    std::uint64_t PlaySpatial(const std::filesystem::path& path,
                              const forge::math::Vec3& position,
                              float volume = 1.0f,
                              float minDist = 1.0f,
                              float maxDist = 25.0f,
                              bool loop = false,
                              float doppler = 1.0f);

    void UpdateSpatialSource(std::uint64_t handle,
                             const forge::math::Vec3& position,
                             const forge::math::Vec3& velocity = {0.0f, 0.0f, 0.0f});
    void StopSource(std::uint64_t handle);

    /// @brief Plays an in-memory mono/stereo float32 PCM buffer through the engine mixer.
    bool PlayPcmBuffer(std::span<const float> monoSamples,
                       std::uint32_t sampleRate = 48000,
                       AudioBus bus = AudioBus::SFX,
                       float volume = 0.5f);

    /// @brief Reads mixed PCM frames when initialized with offlineRender = true.
    bool ReadMixedOutputFrames(std::span<float> interleavedStereoOut, std::uint32_t frameCount);

    /// @brief Generates a clean mono sine/chord WAV file and returns its samples for waveform preview.
    static std::vector<float> GenerateToneSamples(float freqHz,
                                                  float durationSec,
                                                  std::uint32_t sampleRate = 48000,
                                                  float amplitude = 0.4f);
    static std::vector<float> GenerateSynthLoopSamples(float durationSec = 4.0f,
                                                       std::uint32_t sampleRate = 48000);
    static bool SaveWavFile(const std::filesystem::path& path,
                            std::span<const float> monoSamples,
                            std::uint32_t sampleRate = 48000);
    static std::vector<float> LoadWaveformPreview(const std::filesystem::path& path,
                                                  std::size_t targetPoints = 128);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace forge::audio
