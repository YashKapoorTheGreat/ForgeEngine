#include "DashAudio.hpp"
#include "metro_dash/DashData.hpp"
#include "metro_dash/DashWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/audio/AudioEngine.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Log.hpp"
#include "forge/gameplay/InputMapping.hpp"
#include "forge/gameplay/Particles.hpp"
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
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

enum class DashScreen : std::uint8_t {
    TitleMenu = 0,
    Shop,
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
    return forge::platform::FileSystem::GetUserDataDir("ForgeEngine", "MetroDash");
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
                   const forge::math::Vec4& border = {0.26f, 0.42f, 0.64f, 0.92f}) {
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
                  float textScale = 0.84f,
                  const forge::math::Vec4& fill = {0.13f, 0.18f, 0.28f, 0.95f},
                  const forge::math::Vec4& hoverFill = {0.20f, 0.29f, 0.44f, 0.98f},
                  const forge::math::Vec4& border = {0.36f, 0.50f, 0.72f, 0.95f},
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
               {0.20f, 0.82f, 0.96f, 1.0f});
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

void DrawPowerupMeter(forge::render::SpriteBatch2D& b,
                      const forge::assets::FontAtlasData& font,
                      forge::rhi::ITexture* fontTex,
                      float x,
                      float y,
                      const std::string& name,
                      float frac,
                      const forge::math::Vec4& col) {
    DrawPanelCard(b, x, y, 224.0f, 40.0f, {0.03f, 0.04f, 0.07f, 0.90f}, col);
    const forge::math::Vec4 labelCol = glm::mix(col, forge::math::Vec4(1.0f), 0.72f);
    b.DrawText(font, fontTex, x + 10.0f, y + 6.0f, 0.56f, labelCol, name);
    forge::gameplay::UiToolkit::DrawProgressBar(b, {x + 10.0f, y + 25.0f, 204.0f, 9.0f}, frac,
                                                {0.12f, 0.15f, 0.22f, 1.0f}, col);
}

forge::math::Vec4 LegibleCharacterAccent(const metro_dash::CharacterSpec& spec) {
    const float lum =
        0.2126f * spec.trimColor.r + 0.7152f * spec.trimColor.g + 0.0722f * spec.trimColor.b;
    return (lum < 0.32f) ? spec.jacketColor : spec.trimColor;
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
        FORGE_LOG_INFO("Metro Dash saved screenshot: {}", outPng.string());
    }
}

} // namespace

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    bool scriptRun = false;
    bool scriptJetpack = false;
    int cliChar = -1;
    std::string screenshotPath;
    std::string menuScreenshotPath;
    std::string shopScreenshotPath;
    std::string sequenceDir;
    std::string profileOutPath;
    std::filesystem::path saveDir = DefaultSaveDir();

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        } else if (arg == "--script-run") {
            scriptRun = true;
        } else if (arg == "--script-jetpack") {
            scriptRun = true;
            scriptJetpack = true;
        } else if (arg == "--char" && i + 1 < argc) {
            cliChar = std::clamp(std::atoi(argv[++i]), 0, metro_dash::kNumCharacters - 1);
        } else if (arg == "--screenshot" && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (arg == "--menu-screenshot" && i + 1 < argc) {
            menuScreenshotPath = argv[++i];
        } else if (arg == "--shop-screenshot" && i + 1 < argc) {
            shopScreenshotPath = argv[++i];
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
        {"Metro Dash — Forge Engine", 1280, 720, true, true, true});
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
    const auto audioAssets = metro_dash::GenerateDashAudioAssets(saveDir / "audio_cache");

    metro_dash::DashSaveData save = metro_dash::DashSaveData::LoadFromDir(saveDir);
    if (cliChar >= 0) {
        save.selectedCharacter = cliChar;
    }

    auto applyAudioSettings = [&]() {
        audio.SetMasterVolume(save.settings.masterVolume);
        audio.SetBusVolume(forge::audio::AudioBus::Music, save.settings.musicVolume);
        audio.SetBusVolume(forge::audio::AudioBus::SFX, save.settings.sfxVolume);
        audio.SetBusVolume(forge::audio::AudioBus::UI, save.settings.sfxVolume);
    };
    applyAudioSettings();
    audio.PlayMusic(audioAssets.bgm, 0.42f, true);

    metro_dash::DashWorld world;
    world.AttachRenderer(&renderer);

    DashScreen screen = scriptRun ? DashScreen::Playing : DashScreen::TitleMenu;
    world.StartRun(save, save.selectedCharacter, screen != DashScreen::Playing);
    if (scriptJetpack) {
        world.GrantPowerupForTest(metro_dash::PowerupType::Jetpack, save);
        world.GrantPowerupForTest(metro_dash::PowerupType::Magnet, save);
    }

    forge::gameplay::InputMapper mapper;
    bool touchSwipeConsumed = false;
    bool mouseDragActive = false;
    bool mouseSwipeConsumed = false;
    forge::math::Vec2 mouseDragStart{0.0f};
    bool runRewardsBanked = false;
    bool isNewBest = false;
    float smoothFps = 60.0f;

    struct ProfileRow {
        int frame{0};
        float renderMs{0.0f};
        std::uint32_t draws{0};
        std::uint32_t tris{0};
    };
    std::vector<ProfileRow> profileRows;

    auto startRun = [&](bool attract) {
        world.StartRun(save, save.selectedCharacter, attract);
        runRewardsBanked = false;
        isNewBest = false;
    };

    auto bankRunResults = [&]() {
        if (runRewardsBanked) {
            return;
        }
        runRewardsBanked = true;
        save.coins += world.RunCoins();
        if (world.RunScore() > save.highScore) {
            save.highScore = world.RunScore();
            isNewBest = true;
        }
        save.bestDistance = std::max(save.bestDistance, world.DistanceMeters());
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
        const float dt = scriptRun ? (1.0f / 60.0f) : std::clamp(rawDt, 0.0005f, 0.05f);

        if (window.IsMinimized()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            continue;
        }
        std::uint32_t dw = 0;
        std::uint32_t dh = 0;
        window.GetDrawableSize(dw, dh);
        if (dw > 0 && dh > 0 && (dw != swapchain->GetWidth() || dh != swapchain->GetHeight())) {
            swapchain->Resize(dw, dh);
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

        // Process Touch & Mouse Swipes + Keyboard Input
        mapper.Update(input);
        if (mapper.LastSwipe() == forge::gameplay::SwipeDirection::None &&
            input.TouchPoints().empty()) {
            touchSwipeConsumed = false;
        }

        if (screen == DashScreen::Playing) {
            if (scriptRun) {
                // Automated choreographed demo path: lane switch, jump barrier, board ignite!
                if (frameCount == 32 || frameCount == 135) {
                    world.RequestLaneRight();
                } else if (frameCount == 68 || frameCount == 170) {
                    world.RequestLaneLeft();
                }
                if (frameCount == 52 && !scriptJetpack) {
                    world.RequestJump();
                }
                if (frameCount == 95 && !scriptJetpack && save.hoverboards > 0) {
                    world.RequestActivateHoverboard(save);
                }
            } else {
                if (input.IsKeyPressed(forge::platform::KeyCode::A) ||
                    input.IsKeyPressed(forge::platform::KeyCode::Left)) {
                    world.RequestLaneLeft();
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::D) ||
                    input.IsKeyPressed(forge::platform::KeyCode::Right)) {
                    world.RequestLaneRight();
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::W) ||
                    input.IsKeyPressed(forge::platform::KeyCode::Up) ||
                    input.IsKeyPressed(forge::platform::KeyCode::Space)) {
                    world.RequestJump();
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::S) ||
                    input.IsKeyPressed(forge::platform::KeyCode::Down)) {
                    world.RequestRoll();
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::E) ||
                    input.IsKeyPressed(forge::platform::KeyCode::B) ||
                    input.IsKeyPressed(forge::platform::KeyCode::LShift)) {
                    if (world.RequestActivateHoverboard(save)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.board, forge::audio::AudioBus::SFX, 0.8f);
                    }
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                    input.IsKeyPressed(forge::platform::KeyCode::P)) {
                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
                    screen = DashScreen::Paused;
                }

                // Touch Swipe
                if (!touchSwipeConsumed &&
                    mapper.LastSwipe() != forge::gameplay::SwipeDirection::None) {
                    touchSwipeConsumed = true;
                    switch (mapper.LastSwipe()) {
                    case forge::gameplay::SwipeDirection::Left: world.RequestLaneLeft(); break;
                    case forge::gameplay::SwipeDirection::Right: world.RequestLaneRight(); break;
                    case forge::gameplay::SwipeDirection::Up: world.RequestJump(); break;
                    case forge::gameplay::SwipeDirection::Down: world.RequestRoll(); break;
                    case forge::gameplay::SwipeDirection::None: break;
                    }
                }

                // Mouse Drag Swipe (only when no touch pointer is active to avoid double-triggering on Android)
                const auto dragMouse = g_uiInput.MousePos(input);
                if (input.TouchPoints().empty() &&
                    input.IsMousePressed(forge::platform::MouseButton::Left) &&
                    dragMouse.y > 80.0f && dragMouse.y < H - 100.0f) {
                    mouseDragActive = true;
                    mouseSwipeConsumed = false;
                    mouseDragStart = dragMouse;
                }
                if (mouseDragActive && input.IsMouseDown(forge::platform::MouseButton::Left) &&
                    !mouseSwipeConsumed) {
                    const forge::math::Vec2 d{dragMouse.x - mouseDragStart.x,
                                              dragMouse.y - mouseDragStart.y};
                    if (glm::length(d) > 28.0f) {
                        mouseSwipeConsumed = true;
                        if (std::abs(d.x) > std::abs(d.y)) {
                            if (d.x < 0.0f) world.RequestLaneLeft();
                            else world.RequestLaneRight();
                        } else {
                            if (d.y < 0.0f) world.RequestJump();
                            else world.RequestRoll();
                        }
                    }
                }
                if (!input.IsMouseDown(forge::platform::MouseButton::Left)) {
                    mouseDragActive = false;
                }
            }
        } else if (screen == DashScreen::Paused) {
            if (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                input.IsKeyPressed(forge::platform::KeyCode::P)) {
                screen = DashScreen::Playing;
            }
        } else if (screen != DashScreen::GameOver) {
            if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
                screen = DashScreen::TitleMenu;
            }
        }

        // Simulation Step
        if (screen != DashScreen::Paused) {
            const auto ev = world.Step(dt, save, jobs);
            if (screen == DashScreen::Playing) {
                if (ev.coinPicked) audio.PlayOneShot(audioAssets.coin, forge::audio::AudioBus::SFX, 0.65f);
                if (ev.powerupPicked) audio.PlayOneShot(audioAssets.powerup, forge::audio::AudioBus::SFX, 0.85f);
                if (ev.dashed) audio.PlayOneShot(audioAssets.dash, forge::audio::AudioBus::SFX, 0.65f);
                if (ev.jumped) audio.PlayOneShot(audioAssets.jump, forge::audio::AudioBus::SFX, 0.70f);
                if (ev.rolled) audio.PlayOneShot(audioAssets.roll, forge::audio::AudioBus::SFX, 0.70f);
                if (ev.stumbled) audio.PlayOneShot(audioAssets.stumble, forge::audio::AudioBus::SFX, 0.80f);
                if (ev.boardSaved) audio.PlayOneShot(audioAssets.boardBreak, forge::audio::AudioBus::SFX, 0.90f);
                if (ev.crashed) {
                    audio.PlayOneShot(audioAssets.crash, forge::audio::AudioBus::SFX, 0.90f);
                    bankRunResults();
                    screen = DashScreen::GameOver;
                }
            }
        }

        // Build 2D HUD & Menu Overlay
        overlay.Clear();
        const auto& chars = metro_dash::GetCharacters();
        const auto& curChar = chars[static_cast<std::size_t>(save.selectedCharacter)];

        if (screen == DashScreen::Playing || screen == DashScreen::Paused ||
            screen == DashScreen::GameOver) {
            // Top-Left Score & Coins Panel
            DrawPanelCard(overlay, 22.0f, 18.0f, 290.0f, 114.0f);
            overlay.DrawText(font, fontTexture.get(), 36.0f, 26.0f, 1.02f,
                             {0.96f, 0.98f, 1.0f, 1.0f},
                             "SCORE: " + std::to_string(world.RunScore()));
            overlay.DrawText(font, fontTexture.get(), 36.0f, 60.0f, 0.78f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "COINS: " + std::to_string(world.RunCoins()) + "   |" +
                                 std::to_string(world.ScoreMultiplier()) + "X|");
            overlay.DrawText(font, fontTexture.get(), 36.0f, 90.0f, 0.68f,
                             {0.42f, 0.90f, 1.0f, 1.0f},
                             std::to_string(static_cast<int>(world.DistanceMeters())) + " m  (" +
                                 std::to_string(static_cast<int>(world.SpeedMps())) + " m/s)");

            // Top-Right FPS + Pause
            DrawPanelCard(overlay, W - 260.0f, 18.0f, 120.0f, 44.0f);
            overlay.DrawText(font, fontTexture.get(), W - 246.0f, 28.0f, 0.68f,
                             {0.84f, 0.92f, 1.0f, 1.0f},
                             std::to_string(static_cast<int>(smoothFps)) + " FPS");
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {W - 130.0f, 18.0f, 108.0f, 44.0f}, "PAUSE [P]", 0.72f)) {
                screen = (screen == DashScreen::Playing) ? DashScreen::Paused : DashScreen::Playing;
            }

            // Active Power-Up Meters stacked cleanly on Right
            float pmY = 76.0f;
            if (world.IsJetpackActive()) {
                DrawPowerupMeter(overlay, font, fontTexture.get(), W - 246.0f, pmY, "JETPACK",
                                 world.JetpackFraction(save), {1.0f, 0.62f, 0.14f, 1.0f});
                pmY += 48.0f;
            }
            if (world.MagnetFraction(save) > 0.0f) {
                DrawPowerupMeter(overlay, font, fontTexture.get(), W - 246.0f, pmY, "COIN MAGNET",
                                 world.MagnetFraction(save), {1.0f, 0.34f, 0.32f, 1.0f});
                pmY += 48.0f;
            }
            if (world.SneakersFraction(save) > 0.0f) {
                DrawPowerupMeter(overlay, font, fontTexture.get(), W - 246.0f, pmY, "SUPER SNEAKERS",
                                 world.SneakersFraction(save), {0.32f, 0.95f, 0.48f, 1.0f});
                pmY += 48.0f;
            }
            if (world.MultiplierFraction(save) > 0.0f) {
                DrawPowerupMeter(overlay, font, fontTexture.get(), W - 246.0f, pmY, "2X MULTIPLIER",
                                 world.MultiplierFraction(save), {0.26f, 0.88f, 1.0f, 1.0f});
                pmY += 48.0f;
            }
            if (world.IsBoardActive()) {
                DrawPowerupMeter(overlay, font, fontTexture.get(), W - 246.0f, pmY, "HOVERBOARD SHIELD",
                                 world.BoardFraction(), curChar.boardColor);
            }

            // Floating Banners with drop shadow
            for (std::size_t bi = 0; bi < world.Banners().size(); ++bi) {
                const auto& bn = world.Banners()[bi];
                const float alpha = 1.0f - std::clamp(bn.age / bn.duration, 0.0f, 1.0f);
                forge::math::Vec4 c = bn.color;
                c.a *= alpha;
                const float by = 115.0f + static_cast<float>(bi) * 34.0f - bn.age * 24.0f;
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f + 2.0f, by + 2.0f,
                                 1.05f, {0.02f, 0.03f, 0.06f, 0.88f * alpha}, bn.text);
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, by, 1.05f, c, bn.text);
            }

            // Bottom-Left Hoverboard Button + Bottom Controls Hint
            const std::string boardLabel =
                world.IsBoardActive()
                    ? "BOARD ACTIVE"
                    : ("BOARD [E] (" + std::to_string(save.hoverboards) + ")");
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {24.0f, H - 78.0f, 210.0f, 54.0f}, boardLabel, 0.76f,
                             world.IsBoardActive()
                                 ? forge::math::Vec4(0.14f, 0.54f, 0.68f, 0.96f)
                                 : forge::math::Vec4(0.14f, 0.20f, 0.30f, 0.94f))) {
                if (world.RequestActivateHoverboard(save)) {
                    save.SaveToDir(saveDir);
                    audio.PlayOneShot(audioAssets.board, forge::audio::AudioBus::SFX, 0.8f);
                }
            }

            DrawPanelCard(overlay, W * 0.5f - 235.0f, H - 56.0f, 470.0f, 36.0f,
                          {0.03f, 0.04f, 0.07f, 0.78f});
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, H - 48.0f, 0.58f,
                             {0.80f, 0.86f, 0.96f, 1.0f},
                             "SWIPE / [A][D] Lanes  |  [W/Space] Jump  |  [S] Roll  |  [E] Board");
        }

        if (screen == DashScreen::TitleMenu) {
            DrawPanelCard(overlay, 36.0f, 40.0f, 430.0f, H - 80.0f,
                          {0.04f, 0.05f, 0.09f, 0.92f}, {0.22f, 0.84f, 0.98f, 0.92f});
            overlay.DrawText(font, fontTexture.get(), 66.0f, 70.0f, 1.55f,
                             {0.24f, 0.88f, 1.0f, 1.0f}, "METRO DASH");
            overlay.DrawText(font, fontTexture.get(), 68.0f, 118.0f, 0.68f,
                             {0.78f, 0.84f, 0.94f, 1.0f}, "3D Rail Sprinter & Sky Thruster");

            DrawPanelCard(overlay, 66.0f, 160.0f, 370.0f, 94.0f,
                          {0.08f, 0.11f, 0.17f, 0.96f});
            overlay.DrawText(font, fontTexture.get(), 84.0f, 172.0f, 0.78f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "COINS: " + std::to_string(save.coins) +
                                 "   |   BOARDS: " + std::to_string(save.hoverboards));
            overlay.DrawText(font, fontTexture.get(), 84.0f, 202.0f, 0.66f,
                             {0.94f, 0.96f, 1.0f, 1.0f},
                             "BEST SCORE: " + std::to_string(save.highScore));
            overlay.DrawText(font, fontTexture.get(), 84.0f, 228.0f, 0.60f,
                             LegibleCharacterAccent(curChar), "RUNNER: " + curChar.name);

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 276.0f, 370.0f, 64.0f}, "TAP TO SPRINT", 1.04f,
                             {0.12f, 0.62f, 0.34f, 0.98f}, {0.18f, 0.76f, 0.42f, 1.0f},
                             {0.35f, 0.98f, 0.62f, 1.0f})) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = DashScreen::Playing;
                startRun(false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 356.0f, 370.0f, 54.0f}, "SHOP & RUNNERS", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = DashScreen::Shop;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 424.0f, 370.0f, 54.0f}, "SETTINGS & AUDIO", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = DashScreen::Settings;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {66.0f, 492.0f, 370.0f, 52.0f}, "QUIT GAME", 0.82f,
                             {0.28f, 0.14f, 0.16f, 0.92f}, {0.46f, 0.18f, 0.20f, 1.0f})) {
                input.RequestQuit();
            }
        } else if (screen == DashScreen::Shop) {
            DrawPanelCard(overlay, 32.0f, 26.0f, W - 64.0f, H - 52.0f,
                          {0.04f, 0.05f, 0.09f, 0.92f}, {0.24f, 0.82f, 0.98f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), 58.0f, 44.0f, 1.24f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "RUNNER CREW & POWER-UP SHOP");
            overlay.DrawText(font, fontTexture.get(), W - 360.0f, 50.0f, 0.90f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "COINS: " + std::to_string(save.coins) + "  |  BOARDS: " +
                                 std::to_string(save.hoverboards));

            // 4 Characters on Left
            for (int ci = 0; ci < metro_dash::kNumCharacters; ++ci) {
                const auto uci = static_cast<std::size_t>(ci);
                const auto& ch = chars[uci];
                const bool owned = save.unlockedCharacters[uci];
                const bool sel = (save.selectedCharacter == ci);
                const float by = 108.0f + static_cast<float>(ci) * 102.0f;
                DrawPanelCard(overlay, 58.0f, by, 540.0f, 88.0f,
                              sel ? forge::math::Vec4(0.14f, 0.26f, 0.42f, 0.98f)
                                  : forge::math::Vec4(0.09f, 0.12f, 0.18f, 0.94f),
                              sel ? forge::math::Vec4(0.28f, 0.92f, 1.0f, 1.0f) : ch.jacketColor);
                overlay.DrawQuad(74.0f, by + 18.0f, 14.0f, 52.0f, ch.jacketColor);
                overlay.DrawText(font, fontTexture.get(), 100.0f, by + 14.0f, 0.88f,
                                 LegibleCharacterAccent(ch), ch.name);
                overlay.DrawText(font, fontTexture.get(), 100.0f, by + 48.0f, 0.58f,
                                 {0.80f, 0.86f, 0.94f, 1.0f}, ch.subtitle);
                const std::string tag =
                    sel ? "ACTIVE" : (owned ? "SELECT" : "UNLOCK " + std::to_string(ch.unlockCost));
                if (DrawUiButton(overlay, font, fontTexture.get(), input,
                                 {444.0f, by + 20.0f, 140.0f, 46.0f}, tag, 0.68f,
                                 owned ? forge::math::Vec4(0.18f, 0.36f, 0.52f, 0.96f)
                                       : forge::math::Vec4(0.62f, 0.42f, 0.10f, 0.96f))) {
                    if (save.TryUnlockCharacter(ci)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.upgrade, forge::audio::AudioBus::UI, 0.8f);
                        startRun(true);
                    }
                }
            }

            // 4 Power-up Upgrades + Hoverboard Crate on Right
            const char* pNames[4] = {"COIN MAGNET DURATION", "JETPACK FLIGHT DURATION",
                                     "SUPER SNEAKERS DURATION", "2X MULTIPLIER DURATION"};
            for (int pi = 0; pi < metro_dash::kNumPowerups; ++pi) {
                const auto pt = static_cast<metro_dash::PowerupType>(pi);
                const int lv = save.PowerupLevel(pt);
                const int cost = save.NextUpgradeCost(pt);
                const float uy = 108.0f + static_cast<float>(pi) * 90.0f;
                DrawPanelCard(overlay, 622.0f, uy, W - 680.0f, 78.0f,
                              {0.09f, 0.12f, 0.18f, 0.95f});
                overlay.DrawText(font, fontTexture.get(), 640.0f, uy + 10.0f, 0.72f,
                                 {0.94f, 0.96f, 1.0f, 1.0f}, pNames[pi]);
                for (int pip = 0; pip < metro_dash::kMaxPowerupLevel; ++pip) {
                    overlay.DrawQuad(640.0f + static_cast<float>(pip) * 52.0f, uy + 42.0f, 44.0f,
                                     16.0f,
                                     (pip < lv) ? forge::math::Vec4(0.24f, 0.86f, 0.98f, 1.0f)
                                                : forge::math::Vec4(0.18f, 0.22f, 0.30f, 1.0f));
                }
                const std::string btn = (cost <= 0) ? "MAXED" : ("UP " + std::to_string(cost));
                if (DrawUiButton(overlay, font, fontTexture.get(), input,
                                 {W - 230.0f, uy + 16.0f, 152.0f, 44.0f}, btn, 0.72f,
                                 (cost > 0 && save.coins >= cost)
                                     ? forge::math::Vec4(0.18f, 0.56f, 0.32f, 0.96f)
                                     : forge::math::Vec4(0.20f, 0.22f, 0.28f, 0.92f))) {
                    if (save.TryUpgradePowerup(pt)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.upgrade, forge::audio::AudioBus::UI, 0.8f);
                    }
                }
            }

            // Hoverboard pack purchase
            DrawPanelCard(overlay, 622.0f, 472.0f, W - 680.0f, 70.0f,
                          {0.10f, 0.14f, 0.22f, 0.96f}, curChar.boardColor);
            overlay.DrawText(font, fontTexture.get(), 640.0f, 494.0f, 0.78f, curChar.boardColor,
                             "HOVERBOARD CRASH SHIELD (Owned: " +
                                 std::to_string(save.hoverboards) + ")");
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {W - 250.0f, 484.0f, 172.0f, 46.0f}, "BUY +1 (50)", 0.72f,
                             save.coins >= 50
                                 ? forge::math::Vec4(0.76f, 0.44f, 0.10f, 0.98f)
                                 : forge::math::Vec4(0.20f, 0.22f, 0.28f, 0.92f))) {
                if (save.TryBuyHoverboard(50)) {
                    save.SaveToDir(saveDir);
                    audio.PlayOneShot(audioAssets.upgrade, forge::audio::AudioBus::UI, 0.8f);
                }
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {58.0f, H - 94.0f, 210.0f, 50.0f}, "BACK TO MENU", 0.82f)) {
                screen = DashScreen::TitleMenu;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {W - 280.0f, H - 94.0f, 220.0f, 50.0f}, "SPRINT NOW!", 0.88f,
                             {0.12f, 0.62f, 0.34f, 0.98f})) {
                screen = DashScreen::Playing;
                startRun(false);
            }
        } else if (screen == DashScreen::Settings) {
            const float mw = 560.0f;
            const float mx = (W - mw) * 0.5f;
            DrawPanelCard(overlay, mx, 70.0f, mw, H - 140.0f,
                          {0.04f, 0.05f, 0.09f, 0.94f}, {0.24f, 0.82f, 0.98f, 0.95f});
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
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 55.0f, 485.0f, 210.0f, 46.0f}, "RESET SAVE", 0.76f,
                             {0.34f, 0.14f, 0.16f, 0.92f})) {
                save = metro_dash::DashSaveData{};
                save.SaveToDir(saveDir);
                applyAudioSettings();
                startRun(true);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + mw - 245.0f, 485.0f, 190.0f, 46.0f}, "DONE", 0.85f,
                             {0.18f, 0.50f, 0.30f, 0.96f})) {
                screen = DashScreen::TitleMenu;
            }
        } else if (screen == DashScreen::Paused) {
            const float mw = 420.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 340.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 340.0f);
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 24.0f, 1.25f,
                             {0.98f, 0.98f, 1.0f, 1.0f}, "PAUSED");
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 50.0f, my + 88.0f, mw - 100.0f, 52.0f}, "RESUME", 0.88f,
                             {0.18f, 0.54f, 0.28f, 0.96f})) {
                screen = DashScreen::Playing;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 50.0f, my + 156.0f, mw - 100.0f, 52.0f}, "RESTART RUN", 0.84f)) {
                screen = DashScreen::Playing;
                startRun(false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 50.0f, my + 224.0f, mw - 100.0f, 52.0f}, "MAIN MENU", 0.84f)) {
                screen = DashScreen::TitleMenu;
                startRun(true);
            }
        } else if (screen == DashScreen::GameOver) {
            const float mw = 480.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 370.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 370.0f,
                          {0.04f, 0.05f, 0.09f, 0.95f}, {0.96f, 0.34f, 0.26f, 0.96f});
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 24.0f, 1.32f,
                             {1.0f, 0.38f, 0.30f, 1.0f}, "RUN ENDED!");
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 80.0f, 1.02f,
                             {0.96f, 0.98f, 1.0f, 1.0f},
                             "SCORE: " + std::to_string(world.RunScore()) +
                                 (isNewBest ? "  [HIGH SCORE!]" : ""));
            overlay.DrawText(font, fontTexture.get(), mx + 64.0f, my + 136.0f, 0.82f,
                             {0.42f, 0.90f, 1.0f, 1.0f},
                             "Distance:  " + std::to_string(static_cast<int>(world.DistanceMeters())) +
                                 " m");
            overlay.DrawText(font, fontTexture.get(), mx + 64.0f, my + 172.0f, 0.82f,
                             {1.0f, 0.86f, 0.22f, 1.0f},
                             "Coins Picked: +" + std::to_string(world.RunCoins()) +
                                 "  (Bank: " + std::to_string(save.coins) + ")");

            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 44.0f, my + 266.0f, 126.0f, 54.0f}, "RETRY", 0.86f,
                             {0.12f, 0.62f, 0.34f, 0.98f})) {
                screen = DashScreen::Playing;
                startRun(false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 180.0f, my + 266.0f, 126.0f, 54.0f}, "SHOP", 0.86f)) {
                screen = DashScreen::Shop;
                startRun(true);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input,
                             {mx + 316.0f, my + 266.0f, 120.0f, 54.0f}, "MENU", 0.86f)) {
                screen = DashScreen::TitleMenu;
                startRun(true);
            }
        }

        // Camera, GPU Skeleton Matrices, and Particles
        const auto cam = world.BuildCamera(W / H, screen == DashScreen::TitleMenu);
        const auto settings = world.BuildRenderSettings(save.settings.lowPowerMode);
        renderer.SetBoneMatrices(world.BoneMatrices());

        forge::render::ParticleRenderBatch particleBatch;
        forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position,
                                                          particleBatch);

        // Automated Screenshot Capture Hooks
        if (!menuScreenshotPath.empty() && frameCount == 6 && screen == DashScreen::TitleMenu) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                menuScreenshotPath);
            if (!shopScreenshotPath.empty()) {
                screen = DashScreen::Shop;
            }
        }
        if (!shopScreenshotPath.empty() && frameCount == 12 && screen == DashScreen::Shop) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                shopScreenshotPath);
        }
        if (!sequenceDir.empty() && screen == DashScreen::Playing && (frameCount % 8 == 0) &&
            frameCount > 0) {
            const int seqIdx = frameCount / 8;
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                std::filesystem::path(sequenceDir) /
                                    ("dash_" + std::to_string(seqIdx) + ".png"));
        }
        if (!screenshotPath.empty() && maxFrames > 0 && frameCount == maxFrames - 1) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                screenshotPath);
        }

        const auto renderStart = Clock::now();
        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), world.Registry(), &cam, settings,
                             &particleBatch, &overlay);
        cmd->End();
        device->Submit(cmd.get(), swapchain.get());
        const auto renderEnd = Clock::now();

        const float ms = std::chrono::duration<float, std::milli>(renderEnd - renderStart).count();
        const float curFps = 1000.0f / std::max(0.1f, rawDt * 1000.0f);
        smoothFps += (curFps - smoothFps) * 0.08f;

        if (!profileOutPath.empty()) {
            profileRows.push_back(
                {frameCount, ms, renderer.LastDrawCalls(), renderer.LastTriangles()});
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
        for (const auto& r : profileRows) {
            pf << r.frame << "," << r.renderMs << "," << r.draws << "," << r.tris << "\n";
        }
    }

    world.Shutdown();
    fontTexture.reset();
    renderer.Shutdown();
    audio.Shutdown();
    return 0;
}
