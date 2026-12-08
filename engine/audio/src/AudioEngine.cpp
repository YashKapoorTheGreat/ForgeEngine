#include "forge/audio/AudioEngine.hpp"

#include "forge/core/Log.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <unordered_map>

namespace forge::audio {

namespace {

struct ActiveSound {
    ma_sound sound{};
    std::unique_ptr<ma_audio_buffer> pcmBuffer;
    std::vector<float> pcmStorage;
    bool initialized{false};
};

} // namespace

struct AudioEngine::Impl {
    ma_engine engine{};
    ma_sound_group musicGroup{};
    ma_sound_group sfxGroup{};
    ma_sound_group uiGroup{};
    bool initialized{false};
    bool offline{false};
    std::array<float, 4> busVolumes{1.0f, 0.7f, 1.0f, 1.0f};

    std::unique_ptr<ActiveSound> musicSound;
    std::uint64_t nextHandle{1};
    std::unordered_map<std::uint64_t, std::unique_ptr<ActiveSound>> activeSounds;
    std::vector<std::unique_ptr<ActiveSound>> oneShots;

    ma_sound_group* GroupForBus(AudioBus bus) {
        switch (bus) {
        case AudioBus::Music: return &musicGroup;
        case AudioBus::SFX: return &sfxGroup;
        case AudioBus::UI: return &uiGroup;
        default: return nullptr;
        }
    }

    void PruneFinishedOneShots() {
        std::erase_if(oneShots, [](const std::unique_ptr<ActiveSound>& s) {
            if (!s || !s->initialized) {
                return true;
            }
            if (ma_sound_at_end(&s->sound)) {
                ma_sound_uninit(&s->sound);
                if (s->pcmBuffer) {
                    ma_audio_buffer_uninit(s->pcmBuffer.get());
                }
                s->initialized = false;
                return true;
            }
            return false;
        });
    }
};

AudioEngine::AudioEngine() : m_impl(std::make_unique<Impl>()) {}
AudioEngine::~AudioEngine() { Shutdown(); }

bool AudioEngine::Init(bool offlineRender) {
    Shutdown();
    ma_engine_config cfg = ma_engine_config_init();
    cfg.channels = 2;
    cfg.sampleRate = 48000;
    if (offlineRender) {
        cfg.noDevice = MA_TRUE;
    }

    if (ma_engine_init(&cfg, &m_impl->engine) != MA_SUCCESS) {
        FORGE_LOG_WARN("AudioEngine: failed to initialize miniaudio engine (offline={})",
                       offlineRender);
        return false;
    }

    ma_sound_group_init(&m_impl->engine, 0, nullptr, &m_impl->musicGroup);
    ma_sound_group_init(&m_impl->engine, 0, nullptr, &m_impl->sfxGroup);
    ma_sound_group_init(&m_impl->engine, 0, nullptr, &m_impl->uiGroup);

    ma_sound_group_set_volume(&m_impl->musicGroup, m_impl->busVolumes[1]);
    ma_sound_group_set_volume(&m_impl->sfxGroup, m_impl->busVolumes[2]);
    ma_sound_group_set_volume(&m_impl->uiGroup, m_impl->busVolumes[3]);

    m_impl->initialized = true;
    m_impl->offline = offlineRender;
    FORGE_LOG_INFO("AudioEngine initialized ({} mode, 48kHz stereo)",
                   offlineRender ? "offline" : "live device");
    return true;
}

void AudioEngine::Shutdown() {
    if (m_impl == nullptr || !m_impl->initialized) {
        return;
    }

    StopMusic();
    for (auto& [id, s] : m_impl->activeSounds) {
        if (s && s->initialized) {
            ma_sound_uninit(&s->sound);
            if (s->pcmBuffer) {
                ma_audio_buffer_uninit(s->pcmBuffer.get());
            }
        }
    }
    m_impl->activeSounds.clear();

    for (auto& s : m_impl->oneShots) {
        if (s && s->initialized) {
            ma_sound_uninit(&s->sound);
            if (s->pcmBuffer) {
                ma_audio_buffer_uninit(s->pcmBuffer.get());
            }
        }
    }
    m_impl->oneShots.clear();

    ma_sound_group_uninit(&m_impl->musicGroup);
    ma_sound_group_uninit(&m_impl->sfxGroup);
    ma_sound_group_uninit(&m_impl->uiGroup);
    ma_engine_uninit(&m_impl->engine);
    m_impl->initialized = false;
}

bool AudioEngine::IsInitialized() const {
    return m_impl != nullptr && m_impl->initialized;
}

void AudioEngine::SetMasterVolume(float volume) {
    SetBusVolume(AudioBus::Master, volume);
}

void AudioEngine::SetBusVolume(AudioBus bus, float volume) {
    const float clamped = std::clamp(volume, 0.0f, 2.0f);
    m_impl->busVolumes[static_cast<std::size_t>(bus)] = clamped;
    if (!m_impl->initialized) {
        return;
    }
    if (bus == AudioBus::Master) {
        ma_engine_set_volume(&m_impl->engine, clamped);
    } else if (auto* grp = m_impl->GroupForBus(bus)) {
        ma_sound_group_set_volume(grp, clamped);
    }
}

float AudioEngine::GetBusVolume(AudioBus bus) const {
    return m_impl->busVolumes[static_cast<std::size_t>(bus)];
}

void AudioEngine::SetListener(const forge::math::Vec3& position,
                              const forge::math::Vec3& forward,
                              const forge::math::Vec3& up,
                              const forge::math::Vec3& velocity) {
    if (!m_impl->initialized) {
        return;
    }
    ma_engine_listener_set_position(&m_impl->engine, 0, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&m_impl->engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&m_impl->engine, 0, up.x, up.y, up.z);
    ma_engine_listener_set_velocity(&m_impl->engine, 0, velocity.x, velocity.y, velocity.z);
}

bool AudioEngine::PlayOneShot(const std::filesystem::path& path, AudioBus bus, float volume) {
    if (!m_impl->initialized) {
        return false;
    }
    m_impl->PruneFinishedOneShots();
    auto s = std::make_unique<ActiveSound>();
    const std::string pathStr = path.string();
    if (ma_sound_init_from_file(&m_impl->engine, pathStr.c_str(), MA_SOUND_FLAG_DECODE,
                                m_impl->GroupForBus(bus), nullptr, &s->sound) != MA_SUCCESS) {
        return false;
    }
    s->initialized = true;
    ma_sound_set_spatialization_enabled(&s->sound, MA_FALSE);
    ma_sound_set_volume(&s->sound, volume);
    ma_sound_start(&s->sound);
    m_impl->oneShots.push_back(std::move(s));
    return true;
}

bool AudioEngine::PlayMusic(const std::filesystem::path& path, float volume, bool loop) {
    if (!m_impl->initialized) {
        return false;
    }
    StopMusic();
    auto s = std::make_unique<ActiveSound>();
    const std::string pathStr = path.string();
    if (ma_sound_init_from_file(&m_impl->engine, pathStr.c_str(), MA_SOUND_FLAG_STREAM,
                                &m_impl->musicGroup, nullptr, &s->sound) != MA_SUCCESS) {
        return false;
    }
    s->initialized = true;
    ma_sound_set_spatialization_enabled(&s->sound, MA_FALSE);
    ma_sound_set_looping(&s->sound, loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_volume(&s->sound, volume);
    ma_sound_start(&s->sound);
    m_impl->musicSound = std::move(s);
    return true;
}

void AudioEngine::StopMusic() {
    if (m_impl != nullptr && m_impl->musicSound && m_impl->musicSound->initialized) {
        ma_sound_stop(&m_impl->musicSound->sound);
        ma_sound_uninit(&m_impl->musicSound->sound);
        m_impl->musicSound->initialized = false;
    }
    if (m_impl != nullptr) {
        m_impl->musicSound.reset();
    }
}

bool AudioEngine::IsMusicPlaying() const {
    return m_impl != nullptr && m_impl->musicSound && m_impl->musicSound->initialized &&
           ma_sound_is_playing(&m_impl->musicSound->sound) == MA_TRUE;
}

std::uint64_t AudioEngine::PlaySpatial(const std::filesystem::path& path,
                                       const forge::math::Vec3& position,
                                       float volume,
                                       float minDist,
                                       float maxDist,
                                       bool loop,
                                       float doppler) {
    if (!m_impl->initialized) {
        return 0;
    }
    auto s = std::make_unique<ActiveSound>();
    const std::string pathStr = path.string();
    if (ma_sound_init_from_file(&m_impl->engine, pathStr.c_str(), MA_SOUND_FLAG_DECODE,
                                &m_impl->sfxGroup, nullptr, &s->sound) != MA_SUCCESS) {
        return 0;
    }
    s->initialized = true;
    ma_sound_set_spatialization_enabled(&s->sound, MA_TRUE);
    ma_sound_set_attenuation_model(&s->sound, ma_attenuation_model_inverse);
    ma_sound_set_min_distance(&s->sound, minDist);
    ma_sound_set_max_distance(&s->sound, maxDist);
    ma_sound_set_doppler_factor(&s->sound, doppler);
    ma_sound_set_position(&s->sound, position.x, position.y, position.z);
    ma_sound_set_volume(&s->sound, volume);
    ma_sound_set_looping(&s->sound, loop ? MA_TRUE : MA_FALSE);
    ma_sound_start(&s->sound);

    const std::uint64_t id = m_impl->nextHandle++;
    m_impl->activeSounds[id] = std::move(s);
    return id;
}

void AudioEngine::UpdateSpatialSource(std::uint64_t handle,
                                      const forge::math::Vec3& position,
                                      const forge::math::Vec3& velocity) {
    if (!m_impl->initialized || handle == 0) {
        return;
    }
    const auto it = m_impl->activeSounds.find(handle);
    if (it != m_impl->activeSounds.end() && it->second && it->second->initialized) {
        ma_sound_set_position(&it->second->sound, position.x, position.y, position.z);
        ma_sound_set_velocity(&it->second->sound, velocity.x, velocity.y, velocity.z);
    }
}

void AudioEngine::StopSource(std::uint64_t handle) {
    if (!m_impl->initialized || handle == 0) {
        return;
    }
    const auto it = m_impl->activeSounds.find(handle);
    if (it != m_impl->activeSounds.end()) {
        if (it->second && it->second->initialized) {
            ma_sound_stop(&it->second->sound);
            ma_sound_uninit(&it->second->sound);
        }
        m_impl->activeSounds.erase(it);
    }
}

bool AudioEngine::PlayPcmBuffer(std::span<const float> monoSamples,
                                std::uint32_t sampleRate,
                                AudioBus bus,
                                float volume) {
    if (!m_impl->initialized || monoSamples.empty()) {
        return false;
    }
    m_impl->PruneFinishedOneShots();
    auto s = std::make_unique<ActiveSound>();
    s->pcmStorage.assign(monoSamples.begin(), monoSamples.end());
    s->pcmBuffer = std::make_unique<ma_audio_buffer>();

    ma_audio_buffer_config bufCfg = ma_audio_buffer_config_init(
        ma_format_f32, 1, s->pcmStorage.size(), s->pcmStorage.data(), nullptr);
    bufCfg.sampleRate = sampleRate;
    if (ma_audio_buffer_init(&bufCfg, s->pcmBuffer.get()) != MA_SUCCESS) {
        return false;
    }

    if (ma_sound_init_from_data_source(&m_impl->engine, s->pcmBuffer.get(), 0,
                                       m_impl->GroupForBus(bus), &s->sound) != MA_SUCCESS) {
        ma_audio_buffer_uninit(s->pcmBuffer.get());
        return false;
    }
    s->initialized = true;
    ma_sound_set_spatialization_enabled(&s->sound, MA_FALSE);
    ma_sound_set_volume(&s->sound, volume);
    ma_sound_start(&s->sound);
    m_impl->oneShots.push_back(std::move(s));
    return true;
}

bool AudioEngine::ReadMixedOutputFrames(std::span<float> interleavedStereoOut,
                                        std::uint32_t frameCount) {
    if (!m_impl->initialized || !m_impl->offline ||
        interleavedStereoOut.size() < static_cast<std::size_t>(frameCount) * 2U) {
        return false;
    }
    return ma_engine_read_pcm_frames(&m_impl->engine, interleavedStereoOut.data(), frameCount,
                                     nullptr) == MA_SUCCESS;
}

std::vector<float> AudioEngine::GenerateToneSamples(float freqHz,
                                                    float durationSec,
                                                    std::uint32_t sampleRate,
                                                    float amplitude) {
    const std::size_t count = static_cast<std::size_t>(durationSec * static_cast<float>(sampleRate));
    std::vector<float> samples(count);
    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float env = std::min(1.0f, t * 20.0f) * std::min(1.0f, (durationSec - t) * 20.0f);
        samples[i] = std::sin(2.0f * forge::math::kPi * freqHz * t) * amplitude * env;
    }
    return samples;
}

std::vector<float> AudioEngine::GenerateSynthLoopSamples(float durationSec,
                                                         std::uint32_t sampleRate) {
    const std::size_t count = static_cast<std::size_t>(durationSec * static_cast<float>(sampleRate));
    std::vector<float> samples(count);
    constexpr float kChord[4] = {220.0f, 277.18f, 329.63f, 440.0f}; // A major ambient pad
    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float pad = 0.0f;
        for (int n = 0; n < 4; ++n) {
            pad += std::sin(2.0f * forge::math::kPi * kChord[n] * t) * 0.08f;
        }
        // Gentle arpeggio pulse at 2 Hz
        const float beat = std::fmod(t * 2.0f, 1.0f);
        const float arpEnv = std::exp(-beat * 5.0f);
        const int step = static_cast<int>(t * 2.0f) % 4;
        const float arp = std::sin(2.0f * forge::math::kPi * (kChord[step] * 2.0f) * t) * 0.14f * arpEnv;
        samples[i] = std::clamp(pad + arp, -0.95f, 0.95f);
    }
    return samples;
}

bool AudioEngine::SaveWavFile(const std::filesystem::path& path,
                              std::span<const float> monoSamples,
                              std::uint32_t sampleRate) {
    if (path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    const std::uint32_t dataBytes = static_cast<std::uint32_t>(monoSamples.size() * sizeof(std::int16_t));
    const std::uint32_t riffSize = 36U + dataBytes;
    const std::uint16_t audioFmt = 1; // PCM 16-bit
    const std::uint16_t channels = 1;
    const std::uint32_t byteRate = sampleRate * channels * sizeof(std::int16_t);
    const std::uint16_t blockAlign = channels * sizeof(std::int16_t);
    const std::uint16_t bitsPerSample = 16;
    const std::uint32_t fmtChunkSize = 16;

    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riffSize), 4);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    out.write(reinterpret_cast<const char*>(&fmtChunkSize), 4);
    out.write(reinterpret_cast<const char*>(&audioFmt), 2);
    out.write(reinterpret_cast<const char*>(&channels), 2);
    out.write(reinterpret_cast<const char*>(&sampleRate), 4);
    out.write(reinterpret_cast<const char*>(&byteRate), 4);
    out.write(reinterpret_cast<const char*>(&blockAlign), 2);
    out.write(reinterpret_cast<const char*>(&bitsPerSample), 2);
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&dataBytes), 4);

    for (float s : monoSamples) {
        const float c = std::clamp(s, -1.0f, 1.0f);
        const auto pcm = static_cast<std::int16_t>(c * 32767.0f);
        out.write(reinterpret_cast<const char*>(&pcm), sizeof(pcm));
    }
    return out.good();
}

std::vector<float> AudioEngine::LoadWaveformPreview(const std::filesystem::path& path,
                                                    std::size_t targetPoints) {
    ma_decoder decoder{};
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, 48000);
    if (ma_decoder_init_file(path.string().c_str(), &cfg, &decoder) != MA_SUCCESS) {
        return {};
    }
    ma_uint64 totalFrames = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, &totalFrames);
    if (totalFrames == 0) {
        ma_decoder_uninit(&decoder);
        return {};
    }
    std::vector<float> raw(static_cast<std::size_t>(std::min<ma_uint64>(totalFrames, 480000ULL)));
    ma_uint64 framesRead = 0;
    ma_decoder_read_pcm_frames(&decoder, raw.data(), raw.size(), &framesRead);
    ma_decoder_uninit(&decoder);

    if (framesRead == 0 || targetPoints == 0) {
        return {};
    }
    std::vector<float> preview(targetPoints, 0.0f);
    const std::size_t stride = std::max<std::size_t>(1, static_cast<std::size_t>(framesRead) / targetPoints);
    for (std::size_t i = 0; i < targetPoints; ++i) {
        float peak = 0.0f;
        const std::size_t start = i * stride;
        const std::size_t end = std::min<std::size_t>(start + stride, static_cast<std::size_t>(framesRead));
        for (std::size_t s = start; s < end; ++s) {
            peak = std::max(peak, std::abs(raw[s]));
        }
        preview[i] = peak;
    }
    return preview;
}

} // namespace forge::audio
