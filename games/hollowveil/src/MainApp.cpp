#include "HollowAudio.hpp"
#include "hollowveil/HollowData.hpp"
#include "hollowveil/HollowWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/audio/AudioEngine.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Log.hpp"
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

enum class HollowScreen : std::uint8_t {
    TitleMenu = 0,
    Charms,
    Settings,
    Playing,
    Paused,
    GameOver,
    Victory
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
    return forge::platform::FileSystem::GetUserDataDir("ForgeEngine", "Hollowveil");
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

    [[nodiscard]] bool CheckHold(const forge::gameplay::UiRect& rect,
                                 const forge::platform::InputState& input) const {
        const auto m = MousePos(input);
        if (input.TouchPoints().empty() && rect.Contains(m.x, m.y) &&
            input.IsMouseDown(forge::platform::MouseButton::Left)) {
            return true;
        }
        for (const auto& tp : input.TouchPoints()) {
            if (tp.active) {
                const auto p = TouchPos(tp);
                if (rect.Contains(p.x, p.y)) {
                    return true;
                }
            }
        }
        return false;
    }

    [[nodiscard]] bool CheckJustPressed(const forge::gameplay::UiRect& rect,
                                        const forge::platform::InputState& input) const {
        const auto m = MousePos(input);
        if (input.TouchPoints().empty() && rect.Contains(m.x, m.y) &&
            input.IsMousePressed(forge::platform::MouseButton::Left)) {
            return true;
        }
        for (const auto& tp : input.TouchPoints()) {
            if (tp.active && !WasTouchActive(tp.id)) {
                const auto p = TouchPos(tp);
                if (rect.Contains(p.x, p.y)) {
                    return true;
                }
            }
        }
        return false;
    }

    void EndFrame(const forge::platform::InputState& input) { prevTouches = input.TouchPoints(); }
};

void DrawPanelCard(forge::render::SpriteBatch2D& b,
                   float x,
                   float y,
                   float w,
                   float h,
                   const forge::math::Vec4& bg = {0.03f, 0.045f, 0.075f, 0.92f},
                   const forge::math::Vec4& border = {0.30f, 0.56f, 0.78f, 0.94f}) {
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
                  const UiInputContext& uiCtx,
                  const forge::gameplay::UiRect& rect,
                  const std::string& label,
                  float textScale = 0.84f,
                  const forge::math::Vec4& fill = {0.10f, 0.14f, 0.24f, 0.95f},
                  const forge::math::Vec4& hoverFill = {0.18f, 0.25f, 0.40f, 0.98f},
                  const forge::math::Vec4& border = {0.36f, 0.58f, 0.82f, 0.95f},
                  const forge::math::Vec4& textCol = {0.96f, 0.97f, 0.99f, 1.0f}) {
    const auto m = uiCtx.MousePos(input);
    bool touchHov = false;
    for (const auto& tp : input.TouchPoints()) {
        if (tp.active) {
            const auto p = uiCtx.TouchPos(tp);
            if (rect.Contains(p.x, p.y)) {
                touchHov = true;
            }
        }
    }
    const bool hovered = rect.Contains(m.x, m.y) || touchHov;
    b.DrawQuad(rect.x, rect.y, rect.w, rect.h, hovered ? hoverFill : fill);
    b.DrawRectOutline(rect.x, rect.y, rect.w, rect.h, hovered ? 2.5f : 1.5f, border);
    const float textTop = rect.y + (rect.h - font.pixelHeight * textScale) * 0.5f;
    DrawTextCentered(b, font, fontTex, rect.x + rect.w * 0.5f, textTop, textScale, textCol, label);
    return uiCtx.CheckJustPressed(rect, input);
}

bool DrawUiSlider(forge::render::SpriteBatch2D& b,
                  const forge::assets::FontAtlasData& font,
                  forge::rhi::ITexture* fontTex,
                  const forge::platform::InputState& input,
                  const UiInputContext& uiCtx,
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
               {0.34f, 0.88f, 1.0f, 1.0f});
    b.DrawQuad(x + w * std::clamp(value, 0.0f, 1.0f) - 7.0f, y, 14.0f, h,
               {0.96f, 0.97f, 0.99f, 1.0f});
    if (uiCtx.CheckHold(track, input)) {
        float px = uiCtx.MousePos(input).x;
        for (const auto& tp : input.TouchPoints()) {
            if (tp.active) {
                const auto p = uiCtx.TouchPos(tp);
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
        FORGE_LOG_INFO("Hollowveil saved screenshot: {}", outPng.string());
    }
}

} // namespace

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    bool scriptPlay = false;
    bool scriptBoss = false;
    std::string screenshotPath;
    std::string menuScreenshotPath;
    std::string charmsScreenshotPath;
    std::string sequenceDir;
    std::string profileOutPath;
    std::filesystem::path saveDir = DefaultSaveDir();

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        } else if (arg == "--script-play") {
            scriptPlay = true;
        } else if (arg == "--script-boss") {
            scriptPlay = true;
            scriptBoss = true;
        } else if (arg == "--screenshot" && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (arg == "--menu-screenshot" && i + 1 < argc) {
            menuScreenshotPath = argv[++i];
        } else if (arg == "--charms-screenshot" && i + 1 < argc) {
            charmsScreenshotPath = argv[++i];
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
        {"Hollowveil — Forge Engine", 1280, 720, true, true, true});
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
    const auto audioAssets = hollowveil::GenerateHollowAudioAssets(saveDir / "audio_cache");
    hollowveil::HollowSaveData save = hollowveil::HollowSaveData::LoadFromDir(saveDir);

    auto applyAudioSettings = [&]() {
        audio.SetMasterVolume(save.settings.masterVolume);
        audio.SetBusVolume(forge::audio::AudioBus::Music, save.settings.musicVolume);
        audio.SetBusVolume(forge::audio::AudioBus::SFX, save.settings.sfxVolume);
        audio.SetBusVolume(forge::audio::AudioBus::UI, save.settings.sfxVolume);
    };
    applyAudioSettings();
    audio.PlayMusic(audioAssets.bgmCavern, 0.45f, true);

    hollowveil::HollowWorld world;
    world.AttachRenderer(&renderer);

    HollowScreen screen = scriptPlay ? HollowScreen::Playing : HollowScreen::TitleMenu;
    world.StartSession(save, screen != HollowScreen::Playing);
    if (scriptBoss) {
        world.TeleportForTest(118.0f, 8.2f);
    }

    struct ProfileRow {
        int frame{0};
        float renderMs{0.0f};
        std::uint32_t draws{0};
        std::uint32_t tris{0};
    };
    std::vector<ProfileRow> profileRows;

    UiInputContext uiCtx;
    float smoothFps = 60.0f;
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
        const float dt = scriptPlay ? (1.0f / 60.0f) : std::clamp(rawDt, 0.0005f, 0.04f);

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
        uiCtx.winW = static_cast<float>(std::max<std::uint32_t>(1, winW));
        uiCtx.winH = static_cast<float>(std::max<std::uint32_t>(1, winH));
        uiCtx.logicalW = W;
        uiCtx.logicalH = H;
        overlay.SetLogicalSize(W, H);

        // Mobile Touch Virtual Pad Rectangles
        const forge::gameplay::UiRect padLeft{24.0f, H - 118.0f, 92.0f, 86.0f};
        const forge::gameplay::UiRect padRight{128.0f, H - 118.0f, 92.0f, 86.0f};
        const forge::gameplay::UiRect btnSlash{W - 220.0f, H - 118.0f, 92.0f, 86.0f};
        const forge::gameplay::UiRect btnJump{W - 116.0f, H - 118.0f, 92.0f, 86.0f};
        const forge::gameplay::UiRect btnDash{W - 220.0f, H - 214.0f, 92.0f, 82.0f};
        const forge::gameplay::UiRect btnHeal{W - 116.0f, H - 214.0f, 92.0f, 82.0f};
        const forge::gameplay::UiRect btnBench{W * 0.5f - 85.0f, H - 108.0f, 170.0f, 44.0f};

        hollowveil::HollowInput hIn;
        if (screen == HollowScreen::Playing) {
            if (scriptPlay) {
                if (scriptBoss) {
                    hIn.right = (frameCount < 45 || (frameCount >= 90 && frameCount < 130));
                    hIn.left = (frameCount >= 45 && frameCount < 90);
                    hIn.slashPressed = ((frameCount % 22) == 8);
                    if (frameCount == 55) hIn.dashPressed = true;
                    if (frameCount == 30 || frameCount == 100) {
                        hIn.jumpPressed = true;
                        hIn.jumpHeld = true;
                    }
                } else {
                    hIn.right = true;
                    if (frameCount == 25 || frameCount == 60 || frameCount == 95) {
                        hIn.jumpPressed = true;
                        hIn.jumpHeld = true;
                    }
                    if (frameCount > 25 && frameCount < 40) hIn.jumpHeld = true;
                    if (frameCount == 70 || frameCount == 145) hIn.dashPressed = true;
                    if (frameCount == 52 || frameCount == 88 || frameCount == 130) hIn.slashPressed = true;
                }
            } else {
                hIn.left = input.IsKeyDown(forge::platform::KeyCode::A) ||
                            input.IsKeyDown(forge::platform::KeyCode::Left) ||
                            uiCtx.CheckHold(padLeft, input);
                hIn.right = input.IsKeyDown(forge::platform::KeyCode::D) ||
                             input.IsKeyDown(forge::platform::KeyCode::Right) ||
                             uiCtx.CheckHold(padRight, input);
                hIn.up = input.IsKeyDown(forge::platform::KeyCode::W) ||
                         input.IsKeyDown(forge::platform::KeyCode::Up);
                hIn.down = input.IsKeyDown(forge::platform::KeyCode::S) ||
                           input.IsKeyDown(forge::platform::KeyCode::Down);
                hIn.jumpHeld = input.IsKeyDown(forge::platform::KeyCode::Space) ||
                               input.IsKeyDown(forge::platform::KeyCode::K) ||
                               input.IsKeyDown(forge::platform::KeyCode::W) ||
                               input.IsKeyDown(forge::platform::KeyCode::Up) ||
                               uiCtx.CheckHold(btnJump, input);
                hIn.jumpPressed = input.IsKeyPressed(forge::platform::KeyCode::Space) ||
                                  input.IsKeyPressed(forge::platform::KeyCode::K) ||
                                  input.IsKeyPressed(forge::platform::KeyCode::W) ||
                                  input.IsKeyPressed(forge::platform::KeyCode::Up) ||
                                  uiCtx.CheckJustPressed(btnJump, input);
                hIn.dashPressed = input.IsKeyPressed(forge::platform::KeyCode::LShift) ||
                                  input.IsKeyPressed(forge::platform::KeyCode::L) ||
                                  uiCtx.CheckJustPressed(btnDash, input);
                hIn.slashPressed = input.IsKeyPressed(forge::platform::KeyCode::J) ||
                                   (input.TouchPoints().empty() &&
                                    uiCtx.MousePos(input).y > 80.0f &&
                                    input.IsMousePressed(forge::platform::MouseButton::Left)) ||
                                   uiCtx.CheckJustPressed(btnSlash, input);
                hIn.healPressed = input.IsKeyPressed(forge::platform::KeyCode::H) ||
                                  input.IsKeyPressed(forge::platform::KeyCode::U) ||
                                  uiCtx.CheckJustPressed(btnHeal, input);
                hIn.interactPressed = input.IsKeyPressed(forge::platform::KeyCode::E) ||
                                      (world.NearBench() && uiCtx.CheckJustPressed(btnBench, input));

                if (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                    input.IsKeyPressed(forge::platform::KeyCode::P)) {
                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
                    screen = HollowScreen::Paused;
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::C)) {
                    screen = HollowScreen::Charms;
                }
            }
        } else if (screen == HollowScreen::Paused &&
                   (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                    input.IsKeyPressed(forge::platform::KeyCode::P))) {
            screen = HollowScreen::Playing;
        }

        if (screen == HollowScreen::Playing || screen == HollowScreen::TitleMenu ||
            screen == HollowScreen::Charms || screen == HollowScreen::Settings) {
            const auto ev = world.Step(dt, hIn, save, jobs);
            if (screen == HollowScreen::Playing) {
                if (ev.jumped || ev.doubleJumped)
                    audio.PlayOneShot(audioAssets.jump, forge::audio::AudioBus::SFX, 0.55f);
                if (ev.dashed) audio.PlayOneShot(audioAssets.dash, forge::audio::AudioBus::SFX, 0.72f);
                if (ev.slashed) audio.PlayOneShot(audioAssets.slash, forge::audio::AudioBus::SFX, 0.60f);
                if (ev.hitEnemy) audio.PlayOneShot(audioAssets.hitEnemy, forge::audio::AudioBus::SFX, 0.85f);
                if (ev.pogoBounced) audio.PlayOneShot(audioAssets.pogo, forge::audio::AudioBus::SFX, 0.85f);
                if (ev.healed) audio.PlayOneShot(audioAssets.heal, forge::audio::AudioBus::SFX, 0.85f);
                if (ev.playerDamaged)
                    audio.PlayOneShot(audioAssets.damage, forge::audio::AudioBus::SFX, 0.90f);
                if (ev.relicUnlocked || ev.restedBench) {
                    audio.PlayOneShot(audioAssets.relic, forge::audio::AudioBus::SFX, 0.90f);
                    save.SaveToDir(saveDir);
                }
                if (ev.bossDefeated) {
                    audio.PlayOneShot(audioAssets.relic, forge::audio::AudioBus::SFX, 0.95f);
                    save.SaveToDir(saveDir);
                    screen = HollowScreen::Victory;
                } else if (world.IsGameOver()) {
                    save.SaveToDir(saveDir);
                    screen = HollowScreen::GameOver;
                }
            }
        }

        // Render HUD & Menus
        overlay.Clear();
        const auto& zones = hollowveil::GetZones();
        const auto& charms = hollowveil::GetCharms();
        const int curZ = world.CurrentZone();
        const auto& zInfo = zones[static_cast<std::size_t>(curZ)];

        if (screen == HollowScreen::Playing || screen == HollowScreen::Paused ||
            screen == HollowScreen::GameOver || screen == HollowScreen::Victory) {
            // Top-Left Vessel Orb, Mask Health Gems & Shards
            DrawPanelCard(overlay, 20.0f, 18.0f, 320.0f, 102.0f,
                          {0.03f, 0.04f, 0.07f, 0.88f}, zInfo.accentColor);
            // Soul Orb Gauge
            overlay.DrawCircle(62.0f, 68.0f, 32.0f, {0.10f, 0.14f, 0.22f, 0.96f}, 24);
            const float soulFrac = static_cast<float>(world.Soul()) / 100.0f;
            if (soulFrac > 0.02f) {
                overlay.DrawCircle(62.0f, 68.0f, 26.0f * soulFrac + 4.0f,
                                   {0.44f, 0.90f, 1.0f, 0.95f}, 24);
            }
            overlay.DrawRing(62.0f, 68.0f, 30.0f, 33.0f, 0.0f, 6.283185f,
                             {0.78f, 0.88f, 1.0f, 0.95f}, 24);
            DrawTextCentered(overlay, font, fontTexture.get(), 62.0f, 56.0f, 0.62f,
                             {0.08f, 0.12f, 0.18f, 1.0f}, std::to_string(world.Soul()));

            // Mask HP Slots
            for (int mi = 0; mi < world.MaxMasks(); ++mi) {
                const float mx = 110.0f + static_cast<float>(mi) * 38.0f;
                const bool full = (mi < world.Masks());
                overlay.DrawQuad(mx, 32.0f, 28.0f, 32.0f,
                                 full ? forge::math::Vec4(0.95f, 0.96f, 1.0f, 1.0f)
                                      : forge::math::Vec4(0.18f, 0.20f, 0.28f, 0.85f));
                overlay.DrawRectOutline(mx, 32.0f, 28.0f, 32.0f, 1.5f,
                                        full ? forge::math::Vec4(0.45f, 0.85f, 1.0f, 1.0f)
                                             : forge::math::Vec4(0.35f, 0.40f, 0.50f, 0.7f));
            }
            overlay.DrawText(font, fontTexture.get(), 110.0f, 76.0f, 0.72f,
                             {1.0f, 0.86f, 0.28f, 1.0f},
                             "SHARDS: " + std::to_string(save.shards));

            // Top-Center Zone Name + Boss Health Bar
            DrawPanelCard(overlay, W * 0.5f - 170.0f, 18.0f, 340.0f, 44.0f,
                          {0.03f, 0.04f, 0.07f, 0.84f}, zInfo.accentColor);
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, 26.0f, 0.76f,
                             zInfo.accentColor, zInfo.name);

            if (world.BossActive()) {
                DrawPanelCard(overlay, W * 0.5f - 230.0f, 72.0f, 460.0f, 42.0f,
                              {0.05f, 0.03f, 0.05f, 0.92f}, {0.96f, 0.30f, 0.24f, 0.96f});
                overlay.DrawText(font, fontTexture.get(), W * 0.5f - 216.0f, 77.0f, 0.58f,
                                 {1.0f, 0.78f, 0.74f, 1.0f}, "WARDEN OF HOLLOWVEIL");
                forge::gameplay::UiToolkit::DrawProgressBar(
                    overlay, {W * 0.5f - 216.0f, 96.0f, 432.0f, 10.0f}, world.BossHpFraction(),
                    {0.18f, 0.08f, 0.10f, 1.0f}, {0.96f, 0.24f, 0.22f, 1.0f});
            }

            // Top-Right Minimap Room Radar + FPS + Pause
            DrawPanelCard(overlay, W - 266.0f, 18.0f, 130.0f, 44.0f);
            for (int zi = 0; zi < hollowveil::kNumZones; ++zi) {
                const auto uzi = static_cast<std::size_t>(zi);
                const float rx = W - 256.0f + static_cast<float>(zi) * 28.0f;
                const bool vis = world.VisitedZones()[uzi];
                const bool here = (zi == curZ);
                overlay.DrawQuad(rx, 26.0f, 24.0f, 16.0f,
                                 here ? zones[uzi].accentColor
                                      : (vis ? forge::math::Vec4(0.28f, 0.36f, 0.48f, 0.9f)
                                             : forge::math::Vec4(0.10f, 0.12f, 0.16f, 0.8f)));
                overlay.DrawRectOutline(rx, 26.0f, 24.0f, 16.0f, 1.0f, {0.6f, 0.7f, 0.85f, 0.7f});
            }
            overlay.DrawText(font, fontTexture.get(), W - 256.0f, 44.0f, 0.46f,
                             {0.82f, 0.88f, 0.96f, 1.0f},
                             std::to_string(static_cast<int>(smoothFps)) + " FPS");

            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {W - 126.0f, 18.0f, 106.0f, 44.0f}, "PAUSE [P]", 0.70f)) {
                screen = (screen == HollowScreen::Playing) ? HollowScreen::Paused
                                                           : HollowScreen::Playing;
            }

            // Relics status badges under top-left card
            std::string relicLine = "DASH: ON";
            if (save.unlockedWallJump) relicLine += " | WALL: ON";
            if (save.unlockedDoubleJump) relicLine += " | WINGS: ON";
            overlay.DrawText(font, fontTexture.get(), 24.0f, 128.0f, 0.54f,
                             {0.68f, 0.88f, 0.98f, 1.0f}, relicLine);

            // Floating zone/relic banners
            for (std::size_t bi = 0; bi < world.Banners().size(); ++bi) {
                const auto& bn = world.Banners()[bi];
                const float a = 1.0f - std::clamp(bn.age / bn.duration, 0.0f, 1.0f);
                forge::math::Vec4 c = bn.color;
                c.a *= a;
                const float by = 132.0f + static_cast<float>(bi) * 34.0f - bn.age * 20.0f;
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f + 2.0f, by + 2.0f, 1.0f,
                                 {0.02f, 0.03f, 0.06f, 0.9f * a}, bn.text);
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, by, 1.0f, c, bn.text);
            }

            if (world.NearBench()) {
                DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx, btnBench,
                             "REST BENCH [E]", 0.68f, {0.22f, 0.36f, 0.24f, 0.92f});
            }

            // Touch / Quick-Reference Action Controls along Bottom Corners
            auto drawTouchPad = [&](const forge::gameplay::UiRect& r, const std::string& lbl,
                                    bool active, const forge::math::Vec4& col) {
                DrawPanelCard(overlay, r.x, r.y, r.w, r.h,
                              active ? forge::math::Vec4(col.r * 0.45f, col.g * 0.45f, col.b * 0.45f, 0.92f)
                                     : forge::math::Vec4(0.06f, 0.08f, 0.13f, 0.70f),
                              active ? forge::math::Vec4(1.0f) : col);
                DrawTextCentered(overlay, font, fontTexture.get(), r.x + r.w * 0.5f,
                                 r.y + r.h * 0.34f, 0.68f, {0.95f, 0.97f, 1.0f, 1.0f}, lbl);
            };
            drawTouchPad(padLeft, "< LEFT", hIn.left, {0.42f, 0.72f, 0.98f, 0.85f});
            drawTouchPad(padRight, "RIGHT >", hIn.right, {0.42f, 0.72f, 0.98f, 0.85f});
            drawTouchPad(btnSlash, "SLASH", hIn.slashPressed, {0.42f, 0.92f, 1.0f, 0.9f});
            drawTouchPad(btnJump, "JUMP", hIn.jumpHeld, {0.45f, 0.95f, 0.65f, 0.9f});
            drawTouchPad(btnDash, "DASH", world.IsDashing(), {0.72f, 0.64f, 1.0f, 0.85f});
            drawTouchPad(btnHeal, "HEAL", world.Soul() >= 33, {0.95f, 0.84f, 0.36f, 0.85f});
        }

        if (screen == HollowScreen::TitleMenu) {
            DrawPanelCard(overlay, 36.0f, 40.0f, 430.0f, H - 80.0f,
                          {0.03f, 0.04f, 0.07f, 0.92f}, {0.42f, 0.86f, 1.0f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), 66.0f, 70.0f, 1.55f,
                             {0.44f, 0.88f, 1.0f, 1.0f}, "HOLLOWVEIL");
            overlay.DrawText(font, fontTexture.get(), 68.0f, 118.0f, 0.68f,
                             {0.78f, 0.84f, 0.94f, 1.0f}, "2.5D Metroidvania Cavern Odyssey");

            DrawPanelCard(overlay, 66.0f, 160.0f, 370.0f, 88.0f,
                          {0.07f, 0.10f, 0.16f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), 84.0f, 174.0f, 0.76f,
                             {1.0f, 0.86f, 0.28f, 1.0f},
                             "PALE SHARDS: " + std::to_string(save.shards));
            overlay.DrawText(font, fontTexture.get(), 84.0f, 206.0f, 0.62f,
                             {0.82f, 0.92f, 0.98f, 1.0f},
                             std::string("WARDEN STATUS: ") +
                                 (save.bossDefeated ? "VANQUISHED" : "ACTIVE IN SANCTUM"));

            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {66.0f, 272.0f, 370.0f, 64.0f}, "ENTER CAVERN", 1.02f,
                             {0.14f, 0.44f, 0.68f, 0.98f}, {0.20f, 0.56f, 0.82f, 1.0f})) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = HollowScreen::Playing;
                world.StartSession(save, false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {66.0f, 352.0f, 370.0f, 54.0f}, "CHARMS & RELICS", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = HollowScreen::Charms;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {66.0f, 420.0f, 370.0f, 54.0f}, "SETTINGS & AUDIO", 0.88f)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = HollowScreen::Settings;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {66.0f, 488.0f, 370.0f, 52.0f}, "QUIT GAME", 0.82f,
                             {0.28f, 0.14f, 0.16f, 0.92f})) {
                input.RequestQuit();
            }
        } else if (screen == HollowScreen::Charms) {
            DrawPanelCard(overlay, 42.0f, 32.0f, W - 84.0f, H - 64.0f,
                          {0.03f, 0.04f, 0.08f, 0.94f}, {0.42f, 0.88f, 1.0f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), 68.0f, 50.0f, 1.24f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "CHARM ALTAR & RELICS");
            overlay.DrawText(font, fontTexture.get(), W - 300.0f, 56.0f, 0.90f,
                             {1.0f, 0.86f, 0.28f, 1.0f},
                             "SHARDS: " + std::to_string(save.shards));

            for (int ci = 0; ci < hollowveil::kNumCharms; ++ci) {
                const auto uci = static_cast<std::size_t>(ci);
                const auto& ch = charms[uci];
                const bool unlocked = save.unlockedCharms[uci];
                const bool eq = save.equippedCharms[uci];
                const float cy = 118.0f + static_cast<float>(ci) * 108.0f;
                DrawPanelCard(overlay, 68.0f, cy, W - 136.0f, 92.0f,
                              eq ? forge::math::Vec4(0.12f, 0.24f, 0.38f, 0.96f)
                                 : forge::math::Vec4(0.08f, 0.11f, 0.17f, 0.94f),
                              eq ? ch.iconColor : forge::math::Vec4(0.28f, 0.34f, 0.45f, 0.9f));
                overlay.DrawCircle(110.0f, cy + 46.0f, 22.0f, ch.iconColor, 20);
                overlay.DrawText(font, fontTexture.get(), 150.0f, cy + 16.0f, 0.88f,
                                 ch.iconColor, ch.name);
                overlay.DrawText(font, fontTexture.get(), 150.0f, cy + 50.0f, 0.62f,
                                 {0.82f, 0.88f, 0.95f, 1.0f}, ch.description);
                const std::string btn =
                    unlocked ? (eq ? "EQUIPPED" : "EQUIP") : ("FORGE " + std::to_string(ch.cost));
                if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                                 {W - 246.0f, cy + 22.0f, 154.0f, 48.0f}, btn, 0.72f,
                                 eq ? forge::math::Vec4(0.18f, 0.54f, 0.34f, 0.96f)
                                    : forge::math::Vec4(0.20f, 0.26f, 0.40f, 0.95f))) {
                    if (save.TryUnlockOrToggleCharm(ci)) {
                        save.SaveToDir(saveDir);
                        audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.75f);
                    }
                }
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {68.0f, H - 88.0f, 220.0f, 50.0f}, "BACK TO MENU", 0.84f)) {
                screen = HollowScreen::TitleMenu;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {W - 288.0f, H - 88.0f, 220.0f, 50.0f}, "ENTER CAVERN", 0.86f,
                             {0.14f, 0.48f, 0.72f, 0.96f})) {
                screen = HollowScreen::Playing;
                world.StartSession(save, false);
            }
        } else if (screen == HollowScreen::Settings) {
            const float mw = 560.0f;
            const float mx = (W - mw) * 0.5f;
            DrawPanelCard(overlay, mx, 64.0f, mw, 530.0f);
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, 84.0f, 1.24f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "SETTINGS & AUDIO");
            bool dirty = false;
            dirty |= DrawUiSlider(overlay, font, fontTexture.get(), input, uiCtx, mx + 55.0f,
                                  185.0f, mw - 110.0f, 28.0f, "Master Volume", save.settings.masterVolume);
            dirty |= DrawUiSlider(overlay, font, fontTexture.get(), input, uiCtx, mx + 55.0f,
                                  265.0f, mw - 110.0f, 28.0f, "Music Volume", save.settings.musicVolume);
            dirty |= DrawUiSlider(overlay, font, fontTexture.get(), input, uiCtx, mx + 55.0f,
                                  345.0f, mw - 110.0f, 28.0f, "SFX Volume", save.settings.sfxVolume);
            if (dirty) {
                applyAudioSettings();
                save.SaveToDir(saveDir);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 55.0f, 415.0f, mw - 110.0f, 48.0f},
                             std::string("Graphics: ") +
                                 (save.settings.lowPowerMode ? "MOBILE 60FPS BUDGET"
                                                             : "HIGH PBR + BLOOM"),
                             0.74f)) {
                save.settings.lowPowerMode = !save.settings.lowPowerMode;
                save.SaveToDir(saveDir);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + mw - 245.0f, 495.0f, 190.0f, 48.0f}, "DONE", 0.86f,
                             {0.18f, 0.52f, 0.34f, 0.96f})) {
                screen = HollowScreen::TitleMenu;
            }
        } else if (screen == HollowScreen::Paused) {
            const float mw = 420.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 340.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 340.0f);
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 24.0f, 1.25f,
                             {0.98f, 0.98f, 1.0f, 1.0f}, "PAUSED");
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 50.0f, my + 88.0f, mw - 100.0f, 52.0f}, "RESUME", 0.88f,
                             {0.18f, 0.52f, 0.34f, 0.96f})) {
                screen = HollowScreen::Playing;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 50.0f, my + 156.0f, mw - 100.0f, 52.0f}, "CHARMS ALTAR",
                             0.84f)) {
                screen = HollowScreen::Charms;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 50.0f, my + 224.0f, mw - 100.0f, 52.0f}, "MAIN MENU", 0.84f)) {
                screen = HollowScreen::TitleMenu;
                world.StartSession(save, true);
            }
        } else if (screen == HollowScreen::GameOver || screen == HollowScreen::Victory) {
            const bool won = (screen == HollowScreen::Victory);
            const float mw = 480.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 340.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 340.0f, {0.03f, 0.04f, 0.08f, 0.95f},
                          won ? forge::math::Vec4(1.0f, 0.86f, 0.24f, 1.0f)
                              : forge::math::Vec4(0.96f, 0.30f, 0.24f, 1.0f));
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 26.0f, 1.26f,
                             won ? forge::math::Vec4(1.0f, 0.86f, 0.28f, 1.0f)
                                 : forge::math::Vec4(1.0f, 0.38f, 0.32f, 1.0f),
                             won ? "SANCTUM CONQUERED!" : "SHADE FALLEN");
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 92.0f, 0.84f,
                             {0.92f, 0.96f, 1.0f, 1.0f},
                             "Shards Banked: " + std::to_string(save.shards));
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 128.0f, 0.72f,
                             {0.72f, 0.88f, 0.96f, 1.0f},
                             "Time: " + std::to_string(static_cast<int>(world.RunTimeSeconds())) + " s");
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 56.0f, my + 230.0f, 174.0f, 52.0f}, "AWAKEN AT BENCH",
                             0.76f, {0.14f, 0.48f, 0.72f, 0.96f})) {
                screen = HollowScreen::Playing;
                world.StartSession(save, false);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 250.0f, my + 230.0f, 174.0f, 52.0f}, "MAIN MENU", 0.78f)) {
                screen = HollowScreen::TitleMenu;
                world.StartSession(save, true);
            }
        }

        const auto cam = world.BuildCamera(W / H);
        const auto settings = world.BuildRenderSettings(save.settings.lowPowerMode);
        forge::render::ParticleRenderBatch particleBatch;
        forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position,
                                                          particleBatch);

        if (!menuScreenshotPath.empty() && frameCount == 6 && screen == HollowScreen::TitleMenu) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                menuScreenshotPath);
            if (!charmsScreenshotPath.empty()) {
                screen = HollowScreen::Charms;
            }
        }
        if (!charmsScreenshotPath.empty() && frameCount == 12 && screen == HollowScreen::Charms) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                charmsScreenshotPath);
        }
        if (!sequenceDir.empty() && screen == HollowScreen::Playing && (frameCount % 8 == 0) &&
            frameCount > 0) {
            const int seqIdx = frameCount / 8;
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, particleBatch, overlay,
                                std::filesystem::path(sequenceDir) /
                                    ("hv_" + std::to_string(seqIdx) + ".png"));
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

        uiCtx.EndFrame(input);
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
