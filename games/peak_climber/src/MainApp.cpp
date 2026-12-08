#include "AudioSynth.hpp"
#include "peak_climber/GameData.hpp"
#include "peak_climber/GameWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/audio/AudioEngine.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Log.hpp"
#include "forge/gameplay/UiToolkit.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/platform/Input.hpp"
#include "forge/platform/Window.hpp"
#ifdef __ANDROID__
#include <SDL3/SDL_main.h>
#endif
#include "forge/render/Renderer.hpp"
#include "forge/rhi/RhiDevice.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

enum class ScreenState : std::uint8_t {
    TitleMenu = 0,
    Garage,
    StageSelect,
    Settings,
    Playing,
    Paused,
    GameOver
};

std::filesystem::path ResolveFontPath() {
    const char* rel = "assets/fonts/Roboto-Medium.ttf";
    if (std::filesystem::exists(rel)) {
        return rel;
    }
    if (std::filesystem::exists("fonts/Roboto-Medium.ttf")) {
        return "fonts/Roboto-Medium.ttf";
    }
#ifdef FORGE_SOURCE_DIR
    const auto fromSrc = std::filesystem::path(FORGE_SOURCE_DIR) / rel;
    if (std::filesystem::exists(fromSrc)) {
        return fromSrc;
    }
#endif
#ifdef __ANDROID__
    return "fonts/Roboto-Medium.ttf";
#else
    return rel;
#endif
}

std::filesystem::path DefaultSaveDir() {
#ifdef __ANDROID__
    return forge::platform::FileSystem::GetUserDataDir("ForgeEngine", "PeakClimber");
#elif defined(FORGE_SOURCE_DIR)
    return std::filesystem::path(FORGE_SOURCE_DIR) / "saves";
#else
    return std::filesystem::current_path() / "saves";
#endif
}

struct UiInputContext {
    float winW{1280.0f};
    float winH{720.0f};
    float logicalW{1280.0f};
    float logicalH{720.0f};
    std::vector<forge::platform::TouchPoint> prevTouches;

    [[nodiscard]] forge::math::Vec2 MousePos(const forge::platform::InputState& input) const {
        return {input.MouseX() * (logicalW / std::max(1.0f, winW)),
                input.MouseY() * (logicalH / std::max(1.0f, winH))};
    }

    [[nodiscard]] forge::math::Vec2 TouchPos(const forge::platform::TouchPoint& tp) const {
        if (tp.x >= 0.0f && tp.x <= 1.0f && tp.y >= 0.0f && tp.y <= 1.0f) {
            return {tp.x * logicalW, tp.y * logicalH};
        }
        return {tp.x * (logicalW / std::max(1.0f, winW)),
                tp.y * (logicalH / std::max(1.0f, winH))};
    }

    [[nodiscard]] bool WasTouchActive(std::int64_t id) const {
        for (const auto& pt : prevTouches) {
            if (pt.id == id && pt.active) {
                return true;
            }
        }
        return false;
    }

    void EndFrame(const forge::platform::InputState& input) {
        prevTouches = input.TouchPoints();
    }
};

UiInputContext g_uiInput;

bool CheckUiHold(const forge::gameplay::UiRect& rect, const forge::platform::InputState& input) {
    const auto m = g_uiInput.MousePos(input);
    if (rect.Contains(m.x, m.y) &&
        input.IsMouseDown(forge::platform::MouseButton::Left)) {
        return true;
    }
    for (const auto& tp : input.TouchPoints()) {
        if (tp.active) {
            const auto p = g_uiInput.TouchPos(tp);
            if (rect.Contains(p.x, p.y)) {
                return true;
            }
        }
    }
    return false;
}

void DrawPanelCard(forge::render::SpriteBatch2D& b,
                   float x,
                   float y,
                   float w,
                   float h,
                   const forge::math::Vec4& bg = {0.035f, 0.045f, 0.075f, 0.91f},
                   const forge::math::Vec4& border = {0.28f, 0.38f, 0.54f, 0.92f}) {
    b.DrawQuad(x, y, w, h, bg);
    b.DrawRectOutline(x, y, w, h, 2.0f, border);
}

void DrawTextCentered(forge::render::SpriteBatch2D& b,
                      const forge::assets::FontAtlasData& font,
                      forge::rhi::ITexture* fontTex,
                      float cx,
                      float topY,
                      float scale,
                      const forge::math::Vec4& col,
                      const std::string& text) {
    const float tw = forge::render::SpriteBatch2D::MeasureTextWidth(font, scale, text);
    b.DrawText(font, fontTex, cx - tw * 0.5f, topY, scale, col, text);
}

bool DrawUiButton(forge::render::SpriteBatch2D& b,
                  const forge::assets::FontAtlasData& font,
                  forge::rhi::ITexture* fontTex,
                  const forge::platform::InputState& input,
                  const forge::gameplay::UiRect& rect,
                  const std::string& label,
                  float textScale = 0.85f,
                  const forge::math::Vec4& fill = {0.14f, 0.19f, 0.28f, 0.94f},
                  const forge::math::Vec4& hoverFill = {0.22f, 0.30f, 0.44f, 0.98f},
                  const forge::math::Vec4& border = {0.36f, 0.48f, 0.66f, 0.95f},
                  const forge::math::Vec4& textCol = {0.96f, 0.97f, 0.99f, 1.0f}) {
    const auto mouse = g_uiInput.MousePos(input);
    bool touchHovered = false;
    bool touchPressed = false;
    for (const auto& tp : input.TouchPoints()) {
        if (!tp.active) {
            continue;
        }
        const auto p = g_uiInput.TouchPos(tp);
        if (rect.Contains(p.x, p.y)) {
            touchHovered = true;
            if (!g_uiInput.WasTouchActive(tp.id)) {
                touchPressed = true;
            }
        }
    }
    const bool hovered = rect.Contains(mouse.x, mouse.y) || touchHovered;
    b.DrawQuad(rect.x, rect.y, rect.w, rect.h, hovered ? hoverFill : fill);
    b.DrawRectOutline(rect.x, rect.y, rect.w, rect.h, hovered ? 2.5f : 1.5f, border);
    const float textTop = rect.y + (rect.h - font.pixelHeight * textScale) * 0.5f;
    DrawTextCentered(b, font, fontTex, rect.x + rect.w * 0.5f, textTop, textScale, textCol, label);
    const bool mousePressed =
        rect.Contains(mouse.x, mouse.y) && input.IsMousePressed(forge::platform::MouseButton::Left);
    return (input.TouchPoints().empty() && mousePressed) || touchPressed;
}

bool DrawUiSlider(forge::render::SpriteBatch2D& b,
                  const forge::assets::FontAtlasData& font,
                  forge::rhi::ITexture* fontTex,
                  const forge::platform::InputState& input,
                  float x,
                  float y,
                  float w,
                  float h,
                  const std::string& label,
                  float& value) {
    b.DrawText(font, fontTex, x, y - 24.0f, 0.72f, {0.88f, 0.90f, 0.94f, 1.0f},
               label + ": " + std::to_string(static_cast<int>(std::round(value * 100.0f))) + "%");
    const forge::gameplay::UiRect track{x, y, w, h};
    b.DrawQuad(x, y + h * 0.30f, w, h * 0.40f, {0.14f, 0.18f, 0.25f, 1.0f});
    b.DrawQuad(x, y + h * 0.30f, w * std::clamp(value, 0.0f, 1.0f), h * 0.40f,
               {0.96f, 0.62f, 0.14f, 1.0f});
    b.DrawQuad(x + w * std::clamp(value, 0.0f, 1.0f) - 7.0f, y, 14.0f, h,
               {0.96f, 0.97f, 0.99f, 1.0f});

    if (CheckUiHold(track, input)) {
        float px = g_uiInput.MousePos(input).x;
        for (const auto& tp : input.TouchPoints()) {
            if (tp.active) {
                const auto p = g_uiInput.TouchPos(tp);
                if (track.Contains(p.x, p.y)) {
                    px = p.x;
                    break;
                }
            }
        }
        const float nv = std::clamp((px - x) / std::max(1.0f, w), 0.0f, 1.0f);
        if (std::abs(nv - value) > 0.002f) {
            value = nv;
            return true;
        }
    }
    return false;
}

void DrawGaugeDial(forge::render::SpriteBatch2D& b,
                   const forge::assets::FontAtlasData& font,
                   forge::rhi::ITexture* fontTex,
                   float cx,
                   float cy,
                   float radius,
                   float normValue,
                   const forge::math::Vec4& arcColor,
                   const forge::math::Vec4& needleColor,
                   const std::string& caption,
                   const std::string& readout,
                   bool redlineEnd = false) {
    b.DrawCircle(cx, cy, radius, {0.06f, 0.08f, 0.12f, 0.90f}, 28);
    b.DrawRing(cx, cy, radius - 4.0f, radius, 0.0f, 6.283185f, {0.30f, 0.38f, 0.50f, 0.95f}, 28);

    // 240-deg arc from 150 deg to 390 deg (in screen Y-down coords: +Y is down, so bottom-left to bottom-right via top)
    constexpr float kStartRad = 2.356194f;  // 135 deg (bottom-left)
    constexpr float kSweepRad = 4.712388f;  // 270 deg clockwise through top to bottom-right
    const float clamped = std::clamp(normValue, 0.0f, 1.0f);

    b.DrawRing(cx, cy, radius - 10.0f, radius - 5.0f, kStartRad, kStartRad + kSweepRad,
               {0.16f, 0.20f, 0.28f, 0.85f}, 24);
    if (redlineEnd) {
        b.DrawRing(cx, cy, radius - 10.0f, radius - 5.0f, kStartRad + kSweepRad * 0.78f,
                   kStartRad + kSweepRad, {0.85f, 0.18f, 0.16f, 0.85f}, 8);
    }
    if (clamped > 0.01f) {
        b.DrawRing(cx, cy, radius - 10.0f, radius - 5.0f, kStartRad,
                   kStartRad + kSweepRad * clamped, arcColor, 20);
    }

    const float needleAngle = kStartRad + kSweepRad * clamped;
    const float nx = cx + std::cos(needleAngle) * (radius - 14.0f);
    const float ny = cy + std::sin(needleAngle) * (radius - 14.0f);
    DrawTextCentered(b, font, fontTex, cx, cy - radius * 0.36f, 0.50f, {0.72f, 0.78f, 0.86f, 1.0f},
                     caption);
    DrawTextCentered(b, font, fontTex, cx, cy + radius * 0.32f, 0.66f, {0.98f, 0.98f, 1.0f, 1.0f},
                     readout);
    b.DrawLine(cx, cy, nx, ny, 3.2f, needleColor);
    b.DrawCircle(cx, cy, 5.5f, {0.92f, 0.94f, 0.98f, 1.0f}, 12);
}

void CaptureOffscreenPng(forge::rhi::IGpuDevice* device,
                       forge::render::Renderer& renderer,
                       std::uint32_t w,
                       std::uint32_t h,
                       const forge::ecs::Registry& registry,
                       const forge::render::RenderCamera& cam,
                       const forge::render::RenderSettings& settings,
                       const forge::render::ParticleRenderBatch& particles,
                       const forge::render::SpriteBatch2D& overlay2D,
                       const std::filesystem::path& outPng) {
    if (outPng.has_parent_path()) {
        std::filesystem::create_directories(outPng.parent_path());
    }
    auto colorTarget = device->CreateTexture(
        {w, h, 1, forge::rhi::TextureFormat::RGBA8_UNORM,
         forge::rhi::TextureUsage::ColorAttachment | forge::rhi::TextureUsage::TransferSrc |
             forge::rhi::TextureUsage::Sampled,
         false, true});
    auto readback = device->CreateBuffer(
        {static_cast<std::uint64_t>(w) * h * 4ULL, forge::rhi::BufferUsage::TransferDst, true});

    auto cmd = device->CreateCommandList();
    cmd->Begin();
    renderer.RenderScene(cmd.get(), nullptr, colorTarget.get(), w, h, registry, &cam, settings,
                         &particles, &overlay2D);
    cmd->CopyTextureToBuffer(colorTarget.get(), readback.get());
    cmd->End();
    device->Submit(cmd.get(), nullptr);

    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(w) * h * 4ULL);
    const auto* mapped = static_cast<const std::uint8_t*>(readback->Map());
    if (mapped != nullptr) {
        std::memcpy(pixels.data(), mapped, pixels.size());
        readback->Unmap();
        forge::assets::SavePngFile(outPng, w, h, pixels);
        FORGE_LOG_INFO("Peak Climber saved screenshot: {}", outPng.string());
    }
}

} // namespace

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    bool scriptDrive = false;
    int cliStage = -1;
    int cliVehicle = -1;
    std::string screenshotPath;
    std::string menuScreenshotPath;
    std::string garageScreenshotPath;
    std::string sequenceDir;
    std::string profileOutPath;
    std::filesystem::path saveDir = DefaultSaveDir();

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        } else if (arg == "--script-drive") {
            scriptDrive = true;
        } else if (arg == "--stage" && i + 1 < argc) {
            cliStage = std::clamp(std::atoi(argv[++i]), 0, peak_climber::kNumStages - 1);
        } else if (arg == "--vehicle" && i + 1 < argc) {
            cliVehicle = std::clamp(std::atoi(argv[++i]), 0, peak_climber::kNumVehicles - 1);
        } else if (arg == "--screenshot" && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (arg == "--menu-screenshot" && i + 1 < argc) {
            menuScreenshotPath = argv[++i];
        } else if (arg == "--garage-screenshot" && i + 1 < argc) {
            garageScreenshotPath = argv[++i];
        } else if (arg == "--seq-dir" && i + 1 < argc) {
            sequenceDir = argv[++i];
        } else if (arg == "--profile-out" && i + 1 < argc) {
            profileOutPath = argv[++i];
        } else if (arg == "--save-dir" && i + 1 < argc) {
            saveDir = argv[++i];
        }
    }

    forge::core::Log::Init();
    forge::platform::PlatformContext platform;
    if (!platform.IsValid()) {
        return 1;
    }

    forge::platform::Window window(
        {"Peak Climber — Forge Engine", 1280, 720, true, true, true});
    if (!window.IsValid()) {
        return 1;
    }

    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, &window);
    if (!device) {
        return 1;
    }
    auto swapchain = device->CreateSwapchain(&window);
    auto cmd = device->CreateCommandList();

    forge::render::Renderer renderer;
    if (!renderer.Init(device.get(), swapchain->GetFormat())) {
        return 1;
    }

    auto fontData = forge::assets::LoadFontAtlas(ResolveFontPath(), 26.0f);
    if (!fontData.has_value()) {
        FORGE_LOG_ERROR("Failed to load Roboto-Medium.ttf");
        return 1;
    }
    auto fontTexture = renderer.UploadFontTexture(*fontData);
    const auto& font = *fontData;

    forge::core::JobSystem jobs;
    forge::audio::AudioEngine audio;
    if (!audio.Init(false)) {
        audio.Init(true);
    }

    const auto audioCacheDir = saveDir / "audio_cache";
    const auto audioAssets = peak_climber::GenerateGameAudioAssets(audioCacheDir);

    peak_climber::GameSaveData save = peak_climber::GameSaveData::LoadFromDir(saveDir);
    if (cliStage >= 0) {
        save.selectedStage = cliStage;
    }
    if (cliVehicle >= 0) {
        save.selectedVehicle = cliVehicle;
    }

    auto applyAudioSettings = [&]() {
        audio.SetMasterVolume(save.settings.masterVolume);
        audio.SetBusVolume(forge::audio::AudioBus::Music, save.settings.musicVolume);
        audio.SetBusVolume(forge::audio::AudioBus::SFX, save.settings.sfxVolume);
        audio.SetBusVolume(forge::audio::AudioBus::UI, save.settings.sfxVolume);
    };
    applyAudioSettings();

    auto startStageMusic = [&](int stgIdx) {
        audio.PlayMusic(stgIdx == 3 ? audioAssets.bgmSpace : audioAssets.bgmHills, 0.45f, true);
    };
    startStageMusic(save.selectedStage);

    peak_climber::GameWorld world;
    world.AttachRenderer(&renderer);

    ScreenState screen = scriptDrive ? ScreenState::Playing : ScreenState::TitleMenu;
    world.StartRun(save, save.selectedStage, save.selectedVehicle, screen != ScreenState::Playing);

    bool runRewardsBanked = false;
    bool isNewRecord = false;
    float flashTimer = 0.0f;
    float engineAudioAccum = 0.0f;
    float physAccum = 0.0f;
    constexpr float kFixedDt = 1.0f / 120.0f;
    float smoothFps = 60.0f;
    float lastFrameMs = 16.6f;

    struct FrameProfileRow {
        int frame{0};
        float frameMs{0.0f};
        std::uint32_t draws{0};
        std::uint32_t tris{0};
    };
    std::vector<FrameProfileRow> profileRows;

    auto startNewRun = [&](bool attract) {
        world.StartRun(save, save.selectedStage, save.selectedVehicle, attract);
        runRewardsBanked = false;
        isNewRecord = false;
        physAccum = 0.0f;
        startStageMusic(save.selectedStage);
    };

    auto finishRunBankCoins = [&]() {
        if (runRewardsBanked) {
            return;
        }
        runRewardsBanked = true;
        const int totalEarned =
            world.RunCoinsCollected() + world.RunTrickBonus() + world.RunMilestoneBonus();
        save.coins += totalEarned;
        const auto selStageIdx = static_cast<std::size_t>(save.selectedStage);
        if (world.DistanceMeters() > save.bestDistances[selStageIdx]) {
            save.bestDistances[selStageIdx] = world.DistanceMeters();
            isNewRecord = true;
        }
        save.SaveToDir(saveDir);
    };

    using Clock = std::chrono::steady_clock;
    auto prevTime = Clock::now();
    forge::platform::InputState input;
    forge::render::SpriteBatch2D overlay;
    int frameCount = 0;

    while (maxFrames < 0 || frameCount < maxFrames) {
        window.PollEvents(input);
        if (input.QuitRequested()) {
            break;
        }

        const auto now = Clock::now();
        const float rawDt = std::chrono::duration<float>(now - prevTime).count();
        prevTime = now;
        const float frameDt =
            scriptDrive ? (1.0f / 60.0f) : std::clamp(rawDt, 0.0005f, 0.05f);
        flashTimer += frameDt;

        if (window.IsMinimized()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }
        std::uint32_t drawableW = 0;
        std::uint32_t drawableH = 0;
        window.GetDrawableSize(drawableW, drawableH);
        if (drawableW > 0 && drawableH > 0 &&
            (drawableW != swapchain->GetWidth() || drawableH != swapchain->GetHeight())) {
            swapchain->Resize(drawableW, drawableH);
        }

        const float swapW = static_cast<float>(std::max<std::uint32_t>(1, swapchain->GetWidth()));
        const float swapH = static_cast<float>(std::max<std::uint32_t>(1, swapchain->GetHeight()));
        std::uint32_t winW = 0;
        std::uint32_t winH = 0;
        window.GetSize(winW, winH);
        const float H = 720.0f;
        const float W = H * (swapW / swapH);
        g_uiInput.winW = static_cast<float>(std::max<std::uint32_t>(1, winW));
        g_uiInput.winH = static_cast<float>(std::max<std::uint32_t>(1, winH));
        g_uiInput.logicalW = W;
        g_uiInput.logicalH = H;
        overlay.SetLogicalSize(W, H);

        // Determine driving controls
        bool pedalGas = false;
        bool pedalBrake = false;
        const forge::gameplay::UiRect brakeRect{26.0f, H - 148.0f, 152.0f, 118.0f};
        const forge::gameplay::UiRect gasRect{W - 178.0f, H - 148.0f, 152.0f, 118.0f};

        if (screen == ScreenState::Playing) {
            if (scriptDrive) {
                // Automated driving input that climbs hills + pulses brake briefly on big crests
                pedalGas = true;
                if (world.ChassisAngleDeg() > 42.0f) {
                    pedalGas = false;
                    pedalBrake = true;
                }
            } else {
                pedalGas = input.IsKeyDown(forge::platform::KeyCode::D) ||
                           input.IsKeyDown(forge::platform::KeyCode::Right) ||
                           input.IsKeyDown(forge::platform::KeyCode::W) ||
                           CheckUiHold(gasRect, input);
                pedalBrake = input.IsKeyDown(forge::platform::KeyCode::A) ||
                             input.IsKeyDown(forge::platform::KeyCode::Left) ||
                             input.IsKeyDown(forge::platform::KeyCode::S) ||
                             CheckUiHold(brakeRect, input);

                if (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                    input.IsKeyPressed(forge::platform::KeyCode::P)) {
                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
                    screen = ScreenState::Paused;
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::R)) {
                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
                    startNewRun(false);
                }
            }
        } else if (screen == ScreenState::Paused) {
            if (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                input.IsKeyPressed(forge::platform::KeyCode::P)) {
                screen = ScreenState::Playing;
            }
        } else if (screen != ScreenState::Playing &&
                   screen != ScreenState::GameOver) {
            if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
                screen = ScreenState::TitleMenu;
            }
        }

        // Fixed timestep Box2D physics simulation
        if (screen == ScreenState::Playing || screen == ScreenState::TitleMenu ||
            screen == ScreenState::Garage || screen == ScreenState::StageSelect ||
            screen == ScreenState::Settings || screen == ScreenState::GameOver) {
            physAccum += frameDt;
            int substeps = 0;
            while (physAccum >= kFixedDt && substeps < 8) {
                const auto ev = world.StepFixed(kFixedDt, pedalGas, pedalBrake);
                if (screen == ScreenState::Playing) {
                    if (ev.coinPicked) {
                        audio.PlayOneShot(audioAssets.coin, forge::audio::AudioBus::SFX, 0.70f);
                    }
                    if (ev.fuelPicked) {
                        audio.PlayOneShot(audioAssets.fuel, forge::audio::AudioBus::SFX, 0.85f);
                    }
                    if (ev.trickAwarded || ev.milestoneReached) {
                        audio.PlayOneShot(audioAssets.trick, forge::audio::AudioBus::SFX, 0.80f);
                    }
                    if (ev.landedHard) {
                        audio.PlayOneShot(audioAssets.land, forge::audio::AudioBus::SFX, 0.65f);
                    }
                    if (ev.crashed || ev.outOfFuel) {
                        if (ev.crashed) {
                            audio.PlayOneShot(audioAssets.crash, forge::audio::AudioBus::SFX, 0.85f);
                        }
                        finishRunBankCoins();
                        screen = ScreenState::GameOver;
                    }
                }
                physAccum -= kFixedDt;
                ++substeps;
            }
            const float physAlpha = scriptDrive ? 1.0f : std::clamp(physAccum / kFixedDt, 0.0f, 1.0f);
            const auto framing = (screen == ScreenState::TitleMenu)
                                     ? peak_climber::CameraFraming::MenuRight
                                     : (screen == ScreenState::Garage
                                            ? peak_climber::CameraFraming::GarageCenter
                                            : peak_climber::CameraFraming::Driving);
            world.UpdateVisuals(frameDt, jobs, framing, physAlpha);
        }

        // Engine pulse audio feedback while driving
        if (screen == ScreenState::Playing && !world.IsGameOver()) {
            const float interval = 0.14f - world.NormalizedRpm() * 0.085f;
            engineAudioAccum += frameDt;
            if (engineAudioAccum >= interval) {
                engineAudioAccum = 0.0f;
                const auto& buf = world.NormalizedRpm() > 0.55f ? audioAssets.enginePulseHigh
                                                                : audioAssets.enginePulseLow;
                audio.PlayPcmBuffer(buf, 48000, forge::audio::AudioBus::SFX,
                                    0.12f + world.NormalizedRpm() * 0.14f);
            }
        }

        // Build 2D HUD & Menu Overlay
        overlay.Clear();
        const auto& stages = peak_climber::GetStages();
        const auto& vehicles = peak_climber::GetVehicles();
        const auto& curStage = stages[static_cast<std::size_t>(save.selectedStage)];
        const auto& curVeh = vehicles[static_cast<std::size_t>(save.selectedVehicle)];

        if (screen == ScreenState::Playing || screen == ScreenState::Paused ||
            screen == ScreenState::GameOver) {
            // Top-Left HUD Card
            DrawPanelCard(overlay, 22.0f, 18.0f, 300.0f, 122.0f);
            const int totalBankPreview =
                save.coins + (runRewardsBanked ? 0
                                               : (world.RunCoinsCollected() + world.RunTrickBonus() +
                                                  world.RunMilestoneBonus()));
            overlay.DrawText(font, fontTexture.get(), 36.0f, 26.0f, 0.85f,
                             {1.0f, 0.85f, 0.22f, 1.0f},
                             "COINS: " + std::to_string(totalBankPreview));

            const int distM = static_cast<int>(world.DistanceMeters());
            const int bestM =
                static_cast<int>(std::max(save.bestDistances[static_cast<std::size_t>(save.selectedStage)], world.DistanceMeters()));
            overlay.DrawText(font, fontTexture.get(), 36.0f, 54.0f, 0.72f,
                             {0.92f, 0.95f, 1.0f, 1.0f},
                             "DIST: " + std::to_string(distM) + " m   (BEST " +
                                 std::to_string(bestM) + " m)");

            // Fuel Progress Bar
            const float fuelFrac = world.FuelFraction();
            const bool lowFuelBlink = fuelFrac < 0.25f && (std::sin(flashTimer * 10.0f) > 0.0f);
            const forge::math::Vec4 fuelCol =
                lowFuelBlink
                    ? forge::math::Vec4(1.0f, 0.22f, 0.20f, 1.0f)
                    : (fuelFrac < 0.35f ? forge::math::Vec4(0.98f, 0.65f, 0.15f, 1.0f)
                                        : forge::math::Vec4(0.24f, 0.88f, 0.42f, 1.0f));
            overlay.DrawText(font, fontTexture.get(), 36.0f, 82.0f, 0.66f,
                             lowFuelBlink ? forge::math::Vec4(1.0f, 0.3f, 0.25f, 1.0f)
                                          : forge::math::Vec4(0.82f, 0.88f, 0.95f, 1.0f),
                             fuelFrac < 0.22f ? "FUEL LOW!" : "FUEL");
            forge::gameplay::UiToolkit::DrawProgressBar(
                overlay, {36.0f, 106.0f, 268.0f, 18.0f}, fuelFrac,
                {0.12f, 0.14f, 0.20f, 1.0f}, fuelCol);
            overlay.DrawRectOutline(36.0f, 106.0f, 268.0f, 18.0f, 1.5f,
                                    {0.35f, 0.42f, 0.56f, 0.9f});

            // Top-Right Stage Badge + Stats + Pause Button
            DrawPanelCard(overlay, W - 360.0f, 18.0f, 224.0f, 44.0f);
            overlay.DrawText(font, fontTexture.get(), W - 346.0f, 28.0f, 0.64f,
                             {0.84f, 0.90f, 0.98f, 1.0f},
                             curStage.name + " | " + std::to_string(static_cast<int>(smoothFps)) +
                                 " FPS");

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {W - 126.0f, 18.0f, 104.0f, 44.0f}, "PAUSE [P]", 0.72f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
                screen = (screen == ScreenState::Playing) ? ScreenState::Paused : ScreenState::Playing;
            }

            // Floating Trick / Coin Popups with crisp drop shadow for readability against bright sky
            for (std::size_t pi = 0; pi < world.Popups().size(); ++pi) {
                const auto& pop = world.Popups()[pi];
                const float alpha = 1.0f - std::clamp(pop.age / pop.lifetime, 0.0f, 1.0f);
                forge::math::Vec4 c = pop.color;
                c.a *= alpha;
                const float py = 92.0f + static_cast<float>(pi) * 32.0f - pop.age * 26.0f;
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f + 2.0f, py + 2.0f,
                                 0.96f, {0.03f, 0.04f, 0.07f, 0.85f * alpha}, pop.text);
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, py, 0.96f, c, pop.text);
            }

            // Bottom Analog RPM & Speedometer Dials
            const int kmhInt = static_cast<int>(std::round(world.SpeedKmh()));
            const int rpmInt = static_cast<int>(std::round(world.NormalizedRpm() * 8000.0f));
            DrawGaugeDial(overlay, font, fontTexture.get(), W * 0.5f - 82.0f, H - 76.0f, 54.0f,
                          world.NormalizedRpm(), {0.98f, 0.64f, 0.16f, 1.0f},
                          {1.0f, 0.30f, 0.20f, 1.0f}, "RPM", std::to_string(rpmInt), true);
            DrawGaugeDial(overlay, font, fontTexture.get(), W * 0.5f + 82.0f, H - 76.0f, 54.0f,
                          std::clamp(world.SpeedKmh() / 110.0f, 0.0f, 1.0f),
                          {0.20f, 0.84f, 0.98f, 1.0f}, {0.95f, 0.98f, 1.0f, 1.0f}, "KM/H",
                          std::to_string(kmhInt), false);

            // Interactive Gas & Brake Pedals
            DrawPanelCard(overlay, brakeRect.x, brakeRect.y, brakeRect.w, brakeRect.h,
                          pedalBrake ? forge::math::Vec4(0.65f, 0.16f, 0.16f, 0.95f)
                                     : forge::math::Vec4(0.14f, 0.15f, 0.20f, 0.86f),
                          pedalBrake ? forge::math::Vec4(1.0f, 0.36f, 0.32f, 1.0f)
                                     : forge::math::Vec4(0.45f, 0.32f, 0.34f, 0.9f));
            DrawTextCentered(overlay, font, fontTexture.get(), brakeRect.x + brakeRect.w * 0.5f,
                             brakeRect.y + 34.0f, 0.92f, {1.0f, 0.92f, 0.92f, 1.0f}, "BRAKE");
            DrawTextCentered(overlay, font, fontTexture.get(), brakeRect.x + brakeRect.w * 0.5f,
                             brakeRect.y + 72.0f, 0.62f, {0.78f, 0.78f, 0.84f, 1.0f}, "[A / <-]");

            DrawPanelCard(overlay, gasRect.x, gasRect.y, gasRect.w, gasRect.h,
                          pedalGas ? forge::math::Vec4(0.16f, 0.54f, 0.24f, 0.95f)
                                   : forge::math::Vec4(0.12f, 0.17f, 0.18f, 0.86f),
                          pedalGas ? forge::math::Vec4(0.35f, 0.98f, 0.48f, 1.0f)
                                   : forge::math::Vec4(0.32f, 0.52f, 0.40f, 0.9f));
            DrawTextCentered(overlay, font, fontTexture.get(), gasRect.x + gasRect.w * 0.5f,
                             gasRect.y + 34.0f, 0.92f, {0.94f, 1.0f, 0.94f, 1.0f}, "GAS");
            DrawTextCentered(overlay, font, fontTexture.get(), gasRect.x + gasRect.w * 0.5f,
                             gasRect.y + 72.0f, 0.62f, {0.78f, 0.86f, 0.82f, 1.0f}, "[D / ->]");
        }

        if (screen == ScreenState::TitleMenu) {
            DrawPanelCard(overlay, 36.0f, 40.0f, 430.0f, H - 80.0f,
                          {0.06f, 0.08f, 0.13f, 0.90f}, {0.96f, 0.66f, 0.18f, 0.90f});
            overlay.DrawText(font, fontTexture.get(), 66.0f, 70.0f, 1.55f,
                             {0.98f, 0.82f, 0.24f, 1.0f}, "PEAK CLIMBER");
            overlay.DrawText(font, fontTexture.get(), 68.0f, 118.0f, 0.68f,
                             {0.76f, 0.82f, 0.92f, 1.0f}, "Forge Engine 2.5D Physics Hill Racer");

            DrawPanelCard(overlay, 66.0f, 160.0f, 370.0f, 74.0f,
                          {0.10f, 0.13f, 0.19f, 0.95f}, {0.32f, 0.40f, 0.54f, 0.90f});
            overlay.DrawText(font, fontTexture.get(), 84.0f, 172.0f, 0.78f,
                             {1.0f, 0.86f, 0.24f, 1.0f},
                             "BANKED COINS: " + std::to_string(save.coins));
            overlay.DrawText(font, fontTexture.get(), 84.0f, 202.0f, 0.64f,
                             {0.82f, 0.88f, 0.96f, 1.0f},
                             curVeh.name + " @ " + curStage.name);

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 256.0f, 370.0f, 64.0f}, "DRIVE NOW", 1.05f,
                             {0.86f, 0.48f, 0.10f, 0.96f}, {0.98f, 0.60f, 0.14f, 1.0f},
                             {1.0f, 0.86f, 0.36f, 1.0f})) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = ScreenState::Playing;
                startNewRun(false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 336.0f, 370.0f, 54.0f}, "GARAGE & UPGRADES", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = ScreenState::Garage;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 404.0f, 370.0f, 54.0f}, "STAGES & RECORDS", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = ScreenState::StageSelect;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 472.0f, 370.0f, 54.0f}, "SETTINGS & AUDIO", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = ScreenState::Settings;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 540.0f, 370.0f, 50.0f}, "QUIT GAME", 0.82f,
                             {0.28f, 0.14f, 0.16f, 0.90f}, {0.46f, 0.18f, 0.20f, 0.98f})) {
                input.RequestQuit();
            }
        } else if (screen == ScreenState::Garage) {
            // Top Header Strip (keeps center viewport visible so you see the selected 3D car live!)
            DrawPanelCard(overlay, 28.0f, 22.0f, W - 56.0f, 64.0f,
                          {0.06f, 0.08f, 0.13f, 0.92f}, {0.36f, 0.56f, 0.88f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), 48.0f, 36.0f, 1.18f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "GARAGE & VEHICLE UPGRADES");
            overlay.DrawText(font, fontTexture.get(), W - 260.0f, 40.0f, 0.95f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "COINS: " + std::to_string(save.coins));

            // 4 Vehicle Tabs on Left Side Column
            DrawPanelCard(overlay, 28.0f, 98.0f, 400.0f, 444.0f,
                          {0.06f, 0.08f, 0.12f, 0.84f}, {0.26f, 0.36f, 0.52f, 0.90f});
            for (int vi = 0; vi < peak_climber::kNumVehicles; ++vi) {
                const auto uvi = static_cast<std::size_t>(vi);
                const auto& v = vehicles[uvi];
                const bool owned = save.unlockedVehicles[uvi];
                const bool sel = (save.selectedVehicle == vi);
                const float by = 112.0f + static_cast<float>(vi) * 106.0f;
                const std::string tag =
                    sel ? "ACTIVE" : (owned ? "SELECT" : "UNLOCK " + std::to_string(v.unlockCost));
                const forge::math::Vec4 cardFill =
                    sel ? forge::math::Vec4(0.16f, 0.28f, 0.44f, 0.96f)
                        : forge::math::Vec4(0.10f, 0.13f, 0.19f, 0.92f);
                DrawPanelCard(overlay, 42.0f, by, 372.0f, 94.0f, cardFill,
                              sel ? forge::math::Vec4(0.96f, 0.72f, 0.22f, 1.0f)
                                  : forge::math::Vec4(0.28f, 0.36f, 0.48f, 0.90f));
                overlay.DrawText(font, fontTexture.get(), 56.0f, by + 12.0f, 0.84f, v.paintColor,
                                 v.name);
                overlay.DrawText(font, fontTexture.get(), 56.0f, by + 46.0f, 0.52f,
                                 {0.78f, 0.84f, 0.92f, 1.0f}, v.subtitle);
                if (DrawUiButton(overlay, font, fontTexture.get(), input,
                                 {286.0f, by + 10.0f, 114.0f, 36.0f}, tag, 0.64f,
                                 owned ? forge::math::Vec4(0.18f, 0.34f, 0.50f, 0.95f)
                                       : forge::math::Vec4(0.62f, 0.42f, 0.10f, 0.95f))) {
                    if (save.TryUnlockVehicle(vi)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.upgrade, forge::audio::AudioBus::UI, 0.75f);
                        startNewRun(true);
                    }
                }
            }

            // Center Live 3D Showcase Frame (transparent center reveals active car driving in 3D!)
            overlay.DrawRectOutline(440.0f, 98.0f, W - 880.0f, 444.0f, 2.0f,
                                    {0.36f, 0.56f, 0.88f, 0.70f});
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, 112.0f, 0.78f,
                             {0.05f, 0.08f, 0.12f, 0.95f},
                             "LIVE 3D PREVIEW: " + curVeh.name);

            // 4 Upgrade Rows on Right Side Column
            const char* catNames[4] = {"ENGINE", "SUSPENSION", "TIRES", "FUEL TANK"};
            DrawPanelCard(overlay, W - 428.0f, 98.0f, 400.0f, 444.0f,
                          {0.06f, 0.08f, 0.12f, 0.84f}, {0.26f, 0.36f, 0.52f, 0.90f});
            for (int ci = 0; ci < peak_climber::kNumUpgradeCategories; ++ci) {
                const auto cat = static_cast<peak_climber::UpgradeCategory>(ci);
                const int lv = save.UpgradeLevel(save.selectedVehicle, cat);
                const int cost = save.NextUpgradeCost(save.selectedVehicle, cat);
                const float ux = W - 414.0f;
                const float uy = 112.0f + static_cast<float>(ci) * 106.0f;

                DrawPanelCard(overlay, ux, uy, 372.0f, 94.0f, {0.10f, 0.13f, 0.19f, 0.94f});
                overlay.DrawText(font, fontTexture.get(), ux + 14.0f, uy + 12.0f, 0.76f,
                                 {0.94f, 0.96f, 1.0f, 1.0f},
                                 std::string(catNames[ci]) + "  LV " + std::to_string(lv));

                for (int p = 0; p < peak_climber::kMaxUpgradeLevel; ++p) {
                    const forge::math::Vec4 pipCol =
                        (p < lv) ? forge::math::Vec4(0.98f, 0.72f, 0.16f, 1.0f)
                                 : forge::math::Vec4(0.18f, 0.22f, 0.30f, 1.0f);
                    overlay.DrawQuad(ux + 14.0f + static_cast<float>(p) * 38.0f, uy + 52.0f, 32.0f,
                                     18.0f, pipCol);
                }

                const std::string btnText =
                    (cost <= 0) ? "MAX" : ("UP " + std::to_string(cost));
                if (DrawUiButton(overlay, font, fontTexture.get(), input,
                                 {ux + 228.0f, uy + 28.0f, 130.0f, 44.0f}, btnText, 0.70f,
                                 (cost > 0 && save.coins >= cost)
                                     ? forge::math::Vec4(0.20f, 0.56f, 0.26f, 0.96f)
                                     : forge::math::Vec4(0.20f, 0.22f, 0.28f, 0.92f))) {
                    if (save.TryUpgrade(save.selectedVehicle, cat)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.upgrade, forge::audio::AudioBus::UI, 0.8f);
                        startNewRun(true);
                    }
                }
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {28.0f, H - 78.0f, 220.0f, 52.0f}, "BACK TO MENU", 0.84f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
                screen = ScreenState::TitleMenu;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {W - 268.0f, H - 78.0f, 240.0f, 52.0f}, "DRIVE SELECTED!", 0.88f,
                             {0.86f, 0.48f, 0.10f, 0.96f}, {0.98f, 0.60f, 0.14f, 1.0f})) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = ScreenState::Playing;
                startNewRun(false);
            }
        } else if (screen == ScreenState::StageSelect) {
            DrawPanelCard(overlay, 36.0f, 36.0f, W - 72.0f, H - 72.0f,
                          {0.06f, 0.08f, 0.12f, 0.92f}, {0.26f, 0.78f, 0.52f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), 66.0f, 56.0f, 1.30f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "SELECT STAGE");
            overlay.DrawText(font, fontTexture.get(), W - 310.0f, 64.0f, 0.92f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "COINS: " + std::to_string(save.coins));

            const float cardW = (W - 180.0f) * 0.5f;
            for (int si = 0; si < peak_climber::kNumStages; ++si) {
                const auto usi = static_cast<std::size_t>(si);
                const auto& st = stages[usi];
                const int col = si % 2;
                const int row = si / 2;
                const float cx = 66.0f + static_cast<float>(col) * (cardW + 48.0f);
                const float cy = 128.0f + static_cast<float>(row) * 215.0f;
                const bool owned = save.unlockedStages[usi];
                const bool sel = (save.selectedStage == si);

                DrawPanelCard(overlay, cx, cy, cardW, 190.0f,
                              sel ? forge::math::Vec4(0.14f, 0.25f, 0.34f, 0.96f)
                                  : forge::math::Vec4(0.10f, 0.13f, 0.19f, 0.94f),
                              sel ? forge::math::Vec4(0.32f, 0.95f, 0.58f, 1.0f)
                                  : st.surfaceColor);
                overlay.DrawQuad(cx + 16.0f, cy + 16.0f, cardW - 32.0f, 12.0f, st.surfaceColor);
                overlay.DrawText(font, fontTexture.get(), cx + 20.0f, cy + 40.0f, 1.00f,
                                 {0.96f, 0.98f, 1.0f, 1.0f}, st.name);
                overlay.DrawText(font, fontTexture.get(), cx + 20.0f, cy + 78.0f, 0.64f,
                                 {0.78f, 0.84f, 0.92f, 1.0f}, st.subtitle);
                overlay.DrawText(font, fontTexture.get(), cx + 20.0f, cy + 110.0f, 0.72f,
                                 {1.0f, 0.86f, 0.26f, 1.0f},
                                 "BEST RECORD: " +
                                     std::to_string(static_cast<int>(save.bestDistances[usi])) +
                                     " m");

                const std::string btn =
                    sel ? "SELECTED" : (owned ? "SELECT STAGE" : "UNLOCK " + std::to_string(st.unlockCost));
                if (DrawUiButton(overlay, font, fontTexture.get(), input,
                                 {cx + cardW - 196.0f, cy + 128.0f, 176.0f, 44.0f}, btn, 0.72f,
                                 owned ? forge::math::Vec4(0.20f, 0.44f, 0.32f, 0.96f)
                                       : forge::math::Vec4(0.62f, 0.42f, 0.10f, 0.95f))) {
                    if (save.TryUnlockStage(si)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.upgrade, forge::audio::AudioBus::UI, 0.75f);
                        startNewRun(true);
                    }
                }
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, H - 108.0f, 210.0f, 50.0f}, "BACK TO MENU", 0.82f)) {
                screen = ScreenState::TitleMenu;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {W - 296.0f, H - 108.0f, 230.0f, 50.0f}, "RACE STAGE!", 0.88f,
                             {0.86f, 0.48f, 0.10f, 0.96f}, {0.98f, 0.60f, 0.14f, 1.0f})) {
                screen = ScreenState::Playing;
                startNewRun(false);
            }
        } else if (screen == ScreenState::Settings) {
            const float mw = 560.0f;
            const float mx = (W - mw) * 0.5f;
            DrawPanelCard(overlay, mx, 70.0f, mw, H - 140.0f,
                          {0.06f, 0.08f, 0.13f, 0.94f}, {0.42f, 0.58f, 0.84f, 0.95f});
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, 96.0f, 1.25f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "SETTINGS & AUDIO");

            bool dirty = false;
            dirty |= DrawUiSlider(overlay, font, fontTexture.get(), input, mx + 55.0f, 185.0f,
                                  mw - 110.0f, 28.0f, "Master Volume", save.settings.masterVolume);
            dirty |= DrawUiSlider(overlay, font, fontTexture.get(), input, mx + 55.0f, 265.0f,
                                  mw - 110.0f, 28.0f, "Music Volume", save.settings.musicVolume);
            dirty |= DrawUiSlider(overlay, font, fontTexture.get(), input, mx + 55.0f, 345.0f,
                                  mw - 110.0f, 28.0f, "SFX Volume", save.settings.sfxVolume);

            if (dirty) {
                applyAudioSettings();
                save.SaveToDir(saveDir);
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 55.0f, 415.0f, mw - 110.0f, 48.0f},
                             std::string("Graphics Tier: ") +
                                 (save.settings.lowPowerMode ? "MOBILE 60FPS BUDGET" : "HIGH PBR + SSAO + BLOOM"),
                             0.74f)) {
                save.settings.lowPowerMode = !save.settings.lowPowerMode;
                save.SaveToDir(saveDir);
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 55.0f, 485.0f, 210.0f, 46.0f}, "RESET SAVE", 0.76f,
                             {0.34f, 0.14f, 0.16f, 0.92f}, {0.52f, 0.18f, 0.20f, 1.0f})) {
                save = peak_climber::GameSaveData{};
                save.SaveToDir(saveDir);
                applyAudioSettings();
                startNewRun(true);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + mw - 245.0f, 485.0f, 190.0f, 46.0f}, "DONE", 0.85f,
                             {0.20f, 0.48f, 0.30f, 0.96f})) {
                screen = ScreenState::TitleMenu;
            }
        } else if (screen == ScreenState::Paused) {
            const float mw = 420.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 360.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 360.0f,
                          {0.06f, 0.08f, 0.13f, 0.94f}, {0.96f, 0.66f, 0.20f, 0.95f});
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 24.0f, 1.25f,
                             {0.98f, 0.98f, 1.0f, 1.0f}, "PAUSED");

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 50.0f, my + 90.0f, mw - 100.0f, 52.0f}, "RESUME", 0.88f,
                             {0.20f, 0.54f, 0.28f, 0.95f})) {
                screen = ScreenState::Playing;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 50.0f, my + 158.0f, mw - 100.0f, 52.0f}, "RESTART STAGE [R]",
                             0.84f)) {
                screen = ScreenState::Playing;
                startNewRun(false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 50.0f, my + 226.0f, mw - 100.0f, 52.0f}, "MAIN MENU", 0.84f)) {
                screen = ScreenState::TitleMenu;
                startNewRun(true);
            }
        } else if (screen == ScreenState::GameOver) {
            const float mw = 500.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 420.0f) * 0.5f;
            const bool neck = (world.CrashReason() == peak_climber::GameOverReason::NeckFlip);
            DrawPanelCard(overlay, mx, my, mw, 420.0f,
                          {0.06f, 0.08f, 0.13f, 0.94f},
                          neck ? forge::math::Vec4(0.95f, 0.28f, 0.22f, 0.95f)
                               : forge::math::Vec4(0.95f, 0.72f, 0.20f, 0.95f));

            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 26.0f, 1.32f,
                             neck ? forge::math::Vec4(1.0f, 0.36f, 0.30f, 1.0f)
                                  : forge::math::Vec4(1.0f, 0.80f, 0.24f, 1.0f),
                             neck ? "DRIVER DOWN! (NECK FLIP)" : "OUT OF FUEL!");

            const int finalDist = static_cast<int>(world.DistanceMeters());
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 84.0f, 0.98f,
                             {0.96f, 0.98f, 1.0f, 1.0f},
                             "DISTANCE: " + std::to_string(finalDist) + " m" +
                                 (isNewRecord ? "  [NEW RECORD!]" : ""));

            overlay.DrawText(font, fontTexture.get(), mx + 64.0f, my + 144.0f, 0.82f,
                             {0.90f, 0.92f, 0.96f, 1.0f},
                             "Coins Picked:      +" + std::to_string(world.RunCoinsCollected()));
            overlay.DrawText(font, fontTexture.get(), mx + 64.0f, my + 178.0f, 0.82f,
                             {0.55f, 0.95f, 0.48f, 1.0f},
                             "Trick Bonus:       +" + std::to_string(world.RunTrickBonus()));
            overlay.DrawText(font, fontTexture.get(), mx + 64.0f, my + 212.0f, 0.82f,
                             {0.35f, 0.90f, 1.0f, 1.0f},
                             "Milestone Bonus:   +" + std::to_string(world.RunMilestoneBonus()));

            const int totalRun =
                world.RunCoinsCollected() + world.RunTrickBonus() + world.RunMilestoneBonus();
            overlay.DrawText(font, fontTexture.get(), mx + 64.0f, my + 252.0f, 0.94f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "TOTAL BANKED: +" + std::to_string(totalRun) +
                                 "  (Bank: " + std::to_string(save.coins) + ")");

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 46.0f, my + 324.0f, 128.0f, 54.0f}, "RETRY", 0.86f,
                             {0.86f, 0.48f, 0.10f, 0.96f})) {
                screen = ScreenState::Playing;
                startNewRun(false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 186.0f, my + 324.0f, 132.0f, 54.0f}, "GARAGE", 0.84f)) {
                screen = ScreenState::Garage;
                startNewRun(true);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 330.0f, my + 324.0f, 124.0f, 54.0f}, "MENU", 0.84f)) {
                screen = ScreenState::TitleMenu;
                startNewRun(true);
            }
        }

        // Build Particle Render Batch & Camera
        const auto cam = world.BuildCamera(W / H);
        const auto settings = world.BuildRenderSettings(save.settings.lowPowerMode);
        forge::render::ParticleRenderBatch particleBatch;
        forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position, particleBatch);

        // Automated Screenshot Capture Hooks
        if (!menuScreenshotPath.empty() && frameCount == 6 && screen == ScreenState::TitleMenu) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                menuScreenshotPath);
            if (screen != ScreenState::Garage && !garageScreenshotPath.empty()) {
                screen = ScreenState::Garage;
            }
        }
        if (!garageScreenshotPath.empty() && frameCount == 12 && screen == ScreenState::Garage) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                garageScreenshotPath);
        }
        if (!sequenceDir.empty() && screen == ScreenState::Playing && (frameCount % 12 == 0) &&
            frameCount > 0) {
            const int seqIdx = frameCount / 12;
            const auto p = std::filesystem::path(sequenceDir) /
                           ("drive_" + std::to_string(seqIdx) + ".png");
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings,
                                particleBatch, overlay, p);
        }
        if (!screenshotPath.empty() && maxFrames > 0 && frameCount == maxFrames - 1) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                screenshotPath);
        }

        // Render Live Frame to Swapchain
        const auto renderStart = Clock::now();
        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), world.Registry(), &cam, settings,
                             &particleBatch, &overlay);
        cmd->End();
        device->Submit(cmd.get(), swapchain.get());
        const auto renderEnd = Clock::now();

        lastFrameMs =
            std::chrono::duration<float, std::milli>(renderEnd - renderStart).count();
        const float curFps = 1000.0f / std::max(0.1f, rawDt * 1000.0f);
        smoothFps += (curFps - smoothFps) * 0.08f;

        if (!profileOutPath.empty()) {
            profileRows.push_back(
                {frameCount, lastFrameMs, renderer.LastDrawCalls(), renderer.LastTriangles()});
        }

        g_uiInput.EndFrame(input);
        ++frameCount;
    }

    if (!profileOutPath.empty() && !profileRows.empty()) {
        std::filesystem::path pp(profileOutPath);
        if (pp.has_parent_path()) {
            std::filesystem::create_directories(pp.parent_path());
        }
        std::ofstream pf(pp);
        pf << "frame,render_ms,draw_calls,triangles\n";
        for (const auto& row : profileRows) {
            pf << row.frame << "," << row.frameMs << "," << row.draws << "," << row.tris << "\n";
        }
    }

    world.Shutdown();
    fontTexture.reset();
    renderer.Shutdown();
    audio.Shutdown();
    return 0;
}
