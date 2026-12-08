#include "ApexAudio.hpp"
#include "apex_drop/ApexData.hpp"
#include "apex_drop/ApexWorld.hpp"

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

enum class ApexScreen : std::uint8_t {
    TitleMenu = 0,
    Arsenal,
    Settings,
    Playing,
    Paused,
    Result
};

std::filesystem::path ResolveFontPath() {
    const char* rel = "assets/fonts/Roboto-Medium.ttf";
    if (std::filesystem::exists(rel)) return rel;
    if (std::filesystem::exists("fonts/Roboto-Medium.ttf")) return "fonts/Roboto-Medium.ttf";
#ifdef FORGE_SOURCE_DIR
    const auto fromSrc = std::filesystem::path(FORGE_SOURCE_DIR) / rel;
    if (std::filesystem::exists(fromSrc)) return fromSrc;
#endif
#ifdef __ANDROID__
    return "fonts/Roboto-Medium.ttf";
#else
    return rel;
#endif
}

std::filesystem::path DefaultSaveDir() {
#ifdef __ANDROID__
    return forge::platform::FileSystem::GetUserDataDir("ForgeEngine", "ApexDrop");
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
            if (pt.id == id && pt.active) return true;
        }
        return false;
    }

    [[nodiscard]] bool CheckHold(const forge::gameplay::UiRect& rect,
                                 const forge::platform::InputState& input) const {
        const auto m = MousePos(input);
        if (input.IsMouseDown(forge::platform::MouseButton::Left) && rect.Contains(m.x, m.y)) {
            return true;
        }
        for (const auto& tp : input.TouchPoints()) {
            if (!tp.active) continue;
            const auto p = TouchPos(tp);
            if (rect.Contains(p.x, p.y)) return true;
        }
        return false;
    }

    [[nodiscard]] bool CheckJustPressed(const forge::gameplay::UiRect& rect,
                                        const forge::platform::InputState& input) const {
        const auto m = MousePos(input);
        if (input.IsMousePressed(forge::platform::MouseButton::Left) && rect.Contains(m.x, m.y)) {
            return true;
        }
        for (const auto& tp : input.TouchPoints()) {
            if (!tp.active || WasTouchActive(tp.id)) continue;
            const auto p = TouchPos(tp);
            if (rect.Contains(p.x, p.y)) return true;
        }
        return false;
    }

    void EndFrame(const forge::platform::InputState& input) { prevTouches = input.TouchPoints(); }
};

float MeasureTextWidth(const forge::assets::FontAtlasData& font, float scale, const std::string& text) {
    float x = 0.0f;
    for (char ch : text) {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (uc < 32U || uc > 127U) continue;
        x += font.asciiGlyphs[static_cast<std::size_t>(uc - 32U)].advance * scale;
    }
    return x;
}

void DrawTextCentered(forge::render::SpriteBatch2D& b,
                      const forge::assets::FontAtlasData& font,
                      forge::rhi::ITexture* tex,
                      float cx,
                      float y,
                      float scale,
                      const forge::math::Vec4& col,
                      const std::string& text) {
    const float w = MeasureTextWidth(font, scale, text);
    b.DrawText(font, tex, cx - w * 0.5f, y, scale, col, text);
}

void DrawPanelCard(forge::render::SpriteBatch2D& b,
                   float x,
                   float y,
                   float w,
                   float h,
                   const forge::math::Vec4& bg = {0.04f, 0.06f, 0.10f, 0.88f},
                   const forge::math::Vec4& border = {1.00f, 0.58f, 0.18f, 0.90f}) {
    b.DrawQuad(x, y, w, h, bg);
    b.DrawRectOutline(x, y, w, h, 2.0f, border);
}

bool DrawUiButton(forge::render::SpriteBatch2D& b,
                  const forge::assets::FontAtlasData& font,
                  forge::rhi::ITexture* fontTex,
                  const forge::platform::InputState& input,
                  const UiInputContext& uiCtx,
                  const forge::gameplay::UiRect& rect,
                  const std::string& label,
                  float textScale = 0.84f,
                  const forge::math::Vec4& fill = {0.12f, 0.15f, 0.22f, 0.94f},
                  const forge::math::Vec4& hoverFill = {0.22f, 0.28f, 0.38f, 0.98f},
                  const forge::math::Vec4& border = {1.00f, 0.58f, 0.18f, 0.92f},
                  const forge::math::Vec4& textCol = {0.97f, 0.98f, 1.0f, 1.0f}) {
    const auto m = uiCtx.MousePos(input);
    bool touchHov = false;
    for (const auto& tp : input.TouchPoints()) {
        if (tp.active) {
            const auto p = uiCtx.TouchPos(tp);
            if (rect.Contains(p.x, p.y)) touchHov = true;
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
    b.DrawText(font, fontTex, x, y - 24.0f, 0.72f, {0.90f, 0.92f, 0.96f, 1.0f},
               label + ": " + std::to_string(static_cast<int>(std::round(value * 100.0f))) + "%");
    const forge::gameplay::UiRect track{x, y, w, h};
    b.DrawQuad(x, y + h * 0.30f, w, h * 0.40f, {0.14f, 0.18f, 0.25f, 1.0f});
    b.DrawQuad(x, y + h * 0.30f, w * std::clamp(value, 0.0f, 1.0f), h * 0.40f,
               {1.0f, 0.56f, 0.16f, 1.0f});
    b.DrawQuad(x + w * std::clamp(value, 0.0f, 1.0f) - 7.0f, y, 14.0f, h,
               {0.97f, 0.98f, 1.0f, 1.0f});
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

void DrawTouchKeyButton(forge::render::SpriteBatch2D& b,
                        const forge::assets::FontAtlasData& font,
                        forge::rhi::ITexture* fontTex,
                        const forge::gameplay::UiRect& rect,
                        const std::string& label,
                        bool active,
                        const forge::math::Vec4& accent) {
    const forge::math::Vec4 bg = active
        ? forge::math::Vec4{accent.r * 0.38f, accent.g * 0.38f, accent.b * 0.38f, 0.85f}
        : forge::math::Vec4{0.05f, 0.08f, 0.12f, 0.62f};
    b.DrawQuad(rect.x, rect.y, rect.w, rect.h, bg);
    b.DrawRectOutline(rect.x, rect.y, rect.w, rect.h, active ? 2.4f : 1.4f, accent);
    const float ts = 0.64f;
    const float ty = rect.y + (rect.h - font.pixelHeight * ts) * 0.5f;
    DrawTextCentered(b, font, fontTex, rect.x + rect.w * 0.5f, ty, ts,
                     {0.96f, 0.98f, 1.0f, 0.96f}, label);
}

void DrawMinimap(forge::render::SpriteBatch2D& b,
                 const apex_drop::ApexWorld& world,
                 float mx,
                 float my,
                 float sz) {
    // Ocean + green island landmass silhouette
    b.DrawQuad(mx, my, sz, sz, {0.06f, 0.24f, 0.42f, 0.88f});
    b.DrawCircle(mx + sz * 0.5f, my + sz * 0.5f, sz * 0.43f, {0.20f, 0.48f, 0.24f, 0.92f}, 24);
    b.DrawRectOutline(mx, my, sz, sz, 2.0f, {0.36f, 0.72f, 0.96f, 0.92f});

    auto worldToMap = [&](float wx, float wz) -> forge::math::Vec2 {
        const float u = (wx + apex_drop::kIslandHalfExtent) / (apex_drop::kIslandHalfExtent * 2.0f);
        const float v = (wz + apex_drop::kIslandHalfExtent) / (apex_drop::kIslandHalfExtent * 2.0f);
        return {mx + std::clamp(u, 0.04f, 0.96f) * sz, my + std::clamp(v, 0.04f, 0.96f) * sz};
    };

    // Compounds on map
    const auto centerPt = worldToMap(0.0f, 0.0f);
    b.DrawQuad(centerPt.x - 4.0f, centerPt.y - 4.0f, 8.0f, 8.0f, {0.72f, 0.76f, 0.80f, 0.90f});

    // Safe Zone ring (broken down into circle segments)
    const auto& storm = world.Storm();
    const auto stormCenter = worldToMap(storm.centerX, storm.centerZ);
    const float stormR =
        (storm.currentRadius / (apex_drop::kIslandHalfExtent * 2.0f)) * sz;
    constexpr int kSegs = 28;
    for (int i = 0; i < kSegs; ++i) {
        const float a0 = static_cast<float>(i) * (6.28318f / static_cast<float>(kSegs));
        const float a1 = static_cast<float>(i + 1) * (6.28318f / static_cast<float>(kSegs));
        const float x0 = stormCenter.x + std::cos(a0) * stormR;
        const float y0 = stormCenter.y + std::sin(a0) * stormR;
        const float x1 = stormCenter.x + std::cos(a1) * stormR;
        const float y1 = stormCenter.y + std::sin(a1) * stormR;
        if (x0 >= mx && x0 <= mx + sz && y0 >= my && y0 <= my + sz) {
            b.DrawQuad(std::min(x0, x1), std::min(y0, y1), std::max(2.0f, std::abs(x1 - x0)),
                       std::max(2.0f, std::abs(y1 - y0)), {0.26f, 0.84f, 1.0f, 0.95f});
        }
    }

    // Active enemies within close radar radius (or bots)
    const auto& actors = world.Actors();
    for (std::size_t i = 1ULL; i < actors.size(); ++i) {
        if (!actors[i].alive) continue;
        const auto ep = worldToMap(actors[i].x, actors[i].z);
        b.DrawQuad(ep.x - 2.0f, ep.y - 2.0f, 4.0f, 4.0f, {1.0f, 0.30f, 0.24f, 0.92f});
    }

    // Player chevron dot + facing pip
    const auto& p = world.Player();
    const auto pp = worldToMap(p.x, p.z);
    b.DrawCircle(pp.x, pp.y, 4.2f, {1.0f, 0.90f, 0.20f, 1.0f}, 10);
    b.DrawQuad(pp.x + std::sin(p.yaw) * 6.0f - 1.5f, pp.y - std::cos(p.yaw) * 6.0f - 1.5f,
               3.0f, 3.0f, {1.0f, 1.0f, 1.0f, 1.0f});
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
        FORGE_LOG_INFO("ApexDrop saved screenshot: {}", outPng.string());
    }
}

} // namespace

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    bool scriptPlay = false;
    std::string screenshotPath;
    std::string menuScreenshotPath;
    std::string arsenalScreenshotPath;
    std::string gliderScreenshotPath;
    std::string sequenceDir;
    std::string profileOutPath;
    std::filesystem::path saveDir = DefaultSaveDir();

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        } else if (arg == "--script-play") {
            scriptPlay = true;
        } else if (arg == "--screenshot" && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (arg == "--menu-screenshot" && i + 1 < argc) {
            menuScreenshotPath = argv[++i];
        } else if (arg == "--arsenal-screenshot" && i + 1 < argc) {
            arsenalScreenshotPath = argv[++i];
        } else if (arg == "--glider-screenshot" && i + 1 < argc) {
            gliderScreenshotPath = argv[++i];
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
    if (!platform.IsValid()) return 1;

    forge::platform::Window window(
        {"Apex Drop — Forge Engine", 1280, 720, true, true, true});
    if (!window.IsValid()) return 1;

    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, &window);
    if (!device) return 1;
    auto swapchain = device->CreateSwapchain(&window);
    auto cmd = device->CreateCommandList();

    forge::render::Renderer renderer;
    if (!renderer.Init(device.get(), swapchain->GetFormat())) return 1;

    auto fontData = forge::assets::LoadFontAtlas(ResolveFontPath(), 26.0f);
    if (!fontData.has_value()) {
        FORGE_LOG_ERROR("Failed to load Roboto-Medium.ttf");
        return 1;
    }
    auto fontTexture = renderer.UploadFontTexture(*fontData);
    const auto& font = *fontData;

    forge::audio::AudioEngine audio;
    if (!audio.Init(false)) audio.Init(true);
    const auto audioAssets = apex_drop::GenerateApexAudioAssets(saveDir / "audio_cache");
    apex_drop::ApexSaveData save = apex_drop::ApexSaveData::LoadFromDir(saveDir);

    auto applyAudioSettings = [&]() {
        audio.SetMasterVolume(save.settings.masterVolume);
        audio.SetBusVolume(forge::audio::AudioBus::Music, save.settings.musicVolume);
        audio.SetBusVolume(forge::audio::AudioBus::SFX, save.settings.sfxVolume);
        audio.SetBusVolume(forge::audio::AudioBus::UI, save.settings.sfxVolume);
    };
    applyAudioSettings();
    audio.PlayMusic(audioAssets.bgmAction, 0.42f, true);

    apex_drop::ApexWorld world;
    world.AttachRenderer(&renderer);
    apex_drop::NetMode chosenNetMode = apex_drop::NetMode::Solo;
    world.StartMatch(save, chosenNetMode, save.lastHostIp, 27015);

    ApexScreen screen = scriptPlay ? ApexScreen::Playing : ApexScreen::TitleMenu;
    UiInputContext uiCtx;
    bool mouseLookDrag = false;
    forge::math::Vec2 prevLookMouse{0.0f};
    bool touchLookActive = false;
    std::int64_t lookFingerId = -1;
    forge::math::Vec2 prevTouchLook{0.0f};
    float smoothFps = 60.0f;
    std::string killFeedBanner;
    float killFeedTimer = 0.0f;
    bool resultRecorded = false;

    struct ProfileRow {
        int frame{0};
        float renderMs{0.0f};
        std::uint32_t draws{0};
        std::uint32_t tris{0};
    };
    std::vector<ProfileRow> profileRows;

    using Clock = std::chrono::steady_clock;
    auto prevTime = Clock::now();
    forge::platform::InputState input;
    forge::render::SpriteBatch2D overlay;
    int frameCount = 0;

    while (maxFrames < 0 || frameCount < maxFrames) {
        window.PollEvents(input);
        if (input.QuitRequested()) break;

        const auto now = Clock::now();
        const float rawDt = std::chrono::duration<float>(now - prevTime).count();
        prevTime = now;
        const float dt = scriptPlay ? (1.0f / 60.0f) : std::clamp(rawDt, 0.0005f, 0.05f);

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

        // Mobile & Touch Pad Geometry
        const forge::gameplay::UiRect padFwd{78.0f, H - 210.0f, 68.0f, 60.0f};
        const forge::gameplay::UiRect padBack{78.0f, H - 82.0f, 68.0f, 60.0f};
        const forge::gameplay::UiRect padLeft{16.0f, H - 146.0f, 60.0f, 60.0f};
        const forge::gameplay::UiRect padRight{148.0f, H - 146.0f, 60.0f, 60.0f};

        const forge::gameplay::UiRect btnFire{W - 116.0f, H - 122.0f, 96.0f, 90.0f};
        const forge::gameplay::UiRect btnJump{W - 220.0f, H - 122.0f, 92.0f, 90.0f};
        const forge::gameplay::UiRect btnReload{W - 116.0f, H - 214.0f, 96.0f, 78.0f};
        const forge::gameplay::UiRect btnMed{W - 220.0f, H - 214.0f, 92.0f, 78.0f};

        apex_drop::ApexInput ain;
        if (screen == ApexScreen::Playing) {
            if (scriptPlay) {
                ain.forward = (frameCount < 145);
                ain.right = (frameCount >= 40 && frameCount < 75);
                ain.sprint = (frameCount >= 90);
                // Glide smoothly down into warehouse plaza, then engage targets
                if (frameCount >= 35 && frameCount < 55) ain.lookYawDelta = 0.012f;
                if (frameCount >= 115 && frameCount < 135) ain.lookYawDelta = -0.010f;
                if (frameCount == 52) ain.gliderTogglePressed = true; // Drop fast to ground
                if (frameCount == 120) ain.lootPressed = true;
                if (frameCount >= 132 && frameCount < 168 && (frameCount % 6 == 0)) {
                    ain.fireHeld = true;
                }
            } else {
                ain.forward = input.IsKeyDown(forge::platform::KeyCode::W) ||
                              uiCtx.CheckHold(padFwd, input);
                ain.backward = input.IsKeyDown(forge::platform::KeyCode::S) ||
                               uiCtx.CheckHold(padBack, input);
                ain.left = input.IsKeyDown(forge::platform::KeyCode::A) ||
                           uiCtx.CheckHold(padLeft, input);
                ain.right = input.IsKeyDown(forge::platform::KeyCode::D) ||
                            uiCtx.CheckHold(padRight, input);
                ain.sprint = input.IsKeyDown(forge::platform::KeyCode::LShift);
                ain.jumpPressed = input.IsKeyPressed(forge::platform::KeyCode::Space) ||
                                  uiCtx.CheckJustPressed(btnJump, input);
                ain.gliderTogglePressed = input.IsKeyPressed(forge::platform::KeyCode::Space) ||
                                          uiCtx.CheckJustPressed(btnJump, input);
                ain.reloadPressed = input.IsKeyPressed(forge::platform::KeyCode::R) ||
                                    uiCtx.CheckJustPressed(btnReload, input);
                ain.medkitPressed = input.IsKeyPressed(forge::platform::KeyCode::H) ||
                                    uiCtx.CheckJustPressed(btnMed, input);
                ain.lootPressed = input.IsKeyPressed(forge::platform::KeyCode::E);

                if (input.IsKeyPressed(forge::platform::KeyCode::Num1)) ain.selectSlot = 0;
                if (input.IsKeyPressed(forge::platform::KeyCode::Num2)) ain.selectSlot = 1;
                if (input.IsKeyPressed(forge::platform::KeyCode::Num3)) ain.selectSlot = 2;
                if (input.IsKeyPressed(forge::platform::KeyCode::Num4)) ain.selectSlot = 3;

                if (input.IsKeyDown(forge::platform::KeyCode::Left)) ain.lookYawDelta += 2.2f * dt;
                if (input.IsKeyDown(forge::platform::KeyCode::Right)) ain.lookYawDelta -= 2.2f * dt;
                if (input.IsKeyDown(forge::platform::KeyCode::Up)) ain.lookPitchDelta += 1.4f * dt;
                if (input.IsKeyDown(forge::platform::KeyCode::Down)) ain.lookPitchDelta -= 1.4f * dt;

                const auto mp = uiCtx.MousePos(input);
                if (input.TouchPoints().empty()) {
                    const bool fireKey = input.IsKeyDown(forge::platform::KeyCode::F);
                    const bool lmbClick = input.IsMouseDown(forge::platform::MouseButton::Left) &&
                                          mp.y > 76.0f && mp.y < H - 80.0f;
                    ain.fireHeld = fireKey || lmbClick;
                    if (input.IsMousePressed(forge::platform::MouseButton::Right)) {
                        mouseLookDrag = true;
                        prevLookMouse = mp;
                    }
                    if (mouseLookDrag && input.IsMouseDown(forge::platform::MouseButton::Right)) {
                        ain.lookYawDelta -= (mp.x - prevLookMouse.x) * 0.005f;
                        ain.lookPitchDelta -= (mp.y - prevLookMouse.y) * 0.004f;
                        prevLookMouse = mp;
                    } else {
                        mouseLookDrag = false;
                    }
                } else {
                    ain.fireHeld = uiCtx.CheckHold(btnFire, input);
                    bool foundLook = false;
                    for (const auto& tp : input.TouchPoints()) {
                        if (!tp.active) continue;
                        const auto p = uiCtx.TouchPos(tp);
                        const bool onBtn = padFwd.Contains(p.x, p.y) || padBack.Contains(p.x, p.y) ||
                                           padLeft.Contains(p.x, p.y) || padRight.Contains(p.x, p.y) ||
                                           btnFire.Contains(p.x, p.y) || btnJump.Contains(p.x, p.y) ||
                                           btnReload.Contains(p.x, p.y) || btnMed.Contains(p.x, p.y);
                        if (!touchLookActive && !onBtn && p.x > W * 0.25f) {
                            touchLookActive = true;
                            lookFingerId = tp.id;
                            prevTouchLook = p;
                            foundLook = true;
                        } else if (touchLookActive && tp.id == lookFingerId) {
                            ain.lookYawDelta -= (p.x - prevTouchLook.x) * 0.005f;
                            ain.lookPitchDelta -= (p.y - prevTouchLook.y) * 0.004f;
                            prevTouchLook = p;
                            foundLook = true;
                        }
                    }
                    if (!foundLook) touchLookActive = false;
                }

                if (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                    input.IsKeyPressed(forge::platform::KeyCode::P)) {
                    screen = ApexScreen::Paused;
                }
            }

            const auto ev = world.Step(dt, ain);
            if (ev.fired) {
                audio.PlayOneShot(ev.weaponFired == apex_drop::WeaponType::Shotgun
                                    ? audioAssets.sfxShotgun
                                    : audioAssets.sfxRifle,
                                forge::audio::AudioBus::SFX, 0.72f);
            }
            if (ev.reloaded) audio.PlayOneShot(audioAssets.sfxReload, forge::audio::AudioBus::SFX, 0.7f);
            if (ev.hitEnemy) audio.PlayOneShot(audioAssets.sfxHit, forge::audio::AudioBus::SFX, 0.8f);
            if (ev.looted || ev.healed) {
                audio.PlayOneShot(audioAssets.sfxPickup, forge::audio::AudioBus::SFX, 0.75f);
            }
            if (!ev.killFeedText.empty()) {
                killFeedBanner = ev.killFeedText;
                killFeedTimer = 4.0f;
            }
            if (world.MatchOver() && !resultRecorded) {
                resultRecorded = true;
                save.matchesPlayed += 1;
                if (world.PlayerWon()) save.wins += 1;
                save.totalKills += world.Player().kills;
                save.bestPlacement = std::min(save.bestPlacement, world.PlacementRank());
                save.SaveToDir(saveDir);
                screen = ApexScreen::Result;
            }
        }

        if (killFeedTimer > 0.0f) killFeedTimer = std::max(0.0f, killFeedTimer - dt);

        overlay.Clear();

        if (screen == ApexScreen::Playing) {
            // Minimap top-left
            DrawMinimap(overlay, world, 18.0f, 18.0f, 148.0f);

            // Alive & Zone bar top-center
            const auto& st = world.Storm();
            DrawPanelCard(overlay, W * 0.5f - 210.0f, 18.0f, 420.0f, 54.0f,
                          {0.04f, 0.06f, 0.10f, 0.82f}, {0.34f, 0.82f, 1.0f, 0.90f});
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, 32.0f, 0.78f,
                             {0.97f, 0.98f, 1.0f, 1.0f},
                             "ALIVE: " + std::to_string(world.AliveCount()) +
                                 "  |  KILLS: " + std::to_string(world.Player().kills) +
                                 "  |  ZONE R: " + std::to_string(static_cast<int>(st.currentRadius)) + "m");

            if (world.InStormWarning()) {
                DrawPanelCard(overlay, W * 0.5f - 140.0f, 78.0f, 280.0f, 32.0f,
                              {0.35f, 0.06f, 0.08f, 0.90f}, {1.0f, 0.30f, 0.25f, 1.0f});
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, 83.0f, 0.66f,
                                 {1.0f, 0.88f, 0.88f, 1.0f}, "! OUTSIDE SAFE ZONE !");
            }

            // FPS + Pause top-right
            const forge::gameplay::UiRect pauseRect{W - 140.0f, 18.0f, 122.0f, 42.0f};
            DrawPanelCard(overlay, W - 260.0f, 18.0f, 108.0f, 42.0f);
            overlay.DrawText(font, fontTexture.get(), W - 246.0f, 28.0f, 0.68f,
                             {0.92f, 0.96f, 1.0f, 1.0f},
                             std::to_string(static_cast<int>(smoothFps)) + " FPS");
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx, pauseRect, "PAUSE [P]",
                             0.66f)) {
                audio.PlayOneShot(audioAssets.sfxClick, forge::audio::AudioBus::UI, 0.7f);
                screen = ApexScreen::Paused;
            }

            if (killFeedTimer > 0.0f && !killFeedBanner.empty()) {
                DrawPanelCard(overlay, W - 360.0f, 72.0f, 342.0f, 34.0f);
                overlay.DrawText(font, fontTexture.get(), W - 348.0f, 79.0f, 0.58f,
                                 {1.0f, 0.84f, 0.30f, 1.0f}, killFeedBanner);
            }

            // Crosshair
            const float cx = W * 0.5f;
            const float cy = H * 0.5f;
            overlay.DrawQuad(cx - 10.0f, cy - 1.5f, 6.0f, 3.0f, {1.0f, 0.95f, 0.85f, 0.92f});
            overlay.DrawQuad(cx + 4.0f, cy - 1.5f, 6.0f, 3.0f, {1.0f, 0.95f, 0.85f, 0.92f});
            overlay.DrawQuad(cx - 1.5f, cy - 10.0f, 3.0f, 6.0f, {1.0f, 0.95f, 0.85f, 0.92f});
            overlay.DrawQuad(cx - 1.5f, cy + 4.0f, 3.0f, 6.0f, {1.0f, 0.95f, 0.85f, 0.92f});

            // Bottom center HP / Shield / Weapon readout
            const auto& pl = world.Player();
            const float bx = W * 0.5f - 190.0f;
            const float by = H - 96.0f;
            DrawPanelCard(overlay, bx, by, 380.0f, 80.0f);

            // Shield bar
            overlay.DrawQuad(bx + 16.0f, by + 12.0f, 220.0f, 10.0f, {0.14f, 0.18f, 0.24f, 1.0f});
            overlay.DrawQuad(bx + 16.0f, by + 12.0f,
                             220.0f * (static_cast<float>(pl.shield) / 50.0f), 10.0f,
                             {0.34f, 0.78f, 1.0f, 1.0f});
            // Health bar
            overlay.DrawQuad(bx + 16.0f, by + 28.0f, 220.0f, 16.0f, {0.14f, 0.18f, 0.24f, 1.0f});
            overlay.DrawQuad(bx + 16.0f, by + 28.0f,
                             220.0f * (static_cast<float>(pl.hp) / 100.0f), 16.0f,
                             {0.26f, 0.90f, 0.44f, 1.0f});
            overlay.DrawText(font, fontTexture.get(), bx + 16.0f, by + 50.0f, 0.62f,
                             {0.94f, 0.96f, 1.0f, 1.0f},
                             "HP: " + std::to_string(pl.hp) + "  ARMOR: " + std::to_string(pl.shield) +
                                 "  MED[H]: " + std::to_string(pl.medkits));

            const auto& wsp = apex_drop::GetWeaponSpec(pl.weapon);
            overlay.DrawText(font, fontTexture.get(), bx + 248.0f, by + 14.0f, 0.68f, wsp.color,
                             wsp.shortTag);
            overlay.DrawText(font, fontTexture.get(), bx + 248.0f, by + 40.0f, 0.74f,
                             {0.98f, 0.98f, 1.0f, 1.0f},
                             pl.reloadTimer > 0.0f
                                 ? "RELOAD..."
                                 : (std::to_string(pl.ammoInMag) + " / " +
                                    std::to_string(pl.reserveAmmo)));

            if (pl.parachuting) {
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, by - 36.0f, 0.74f,
                                 {1.0f, 0.86f, 0.30f, 1.0f},
                                 "GLIDER DEPLOYED - [SPACE] FAST DROP");
            } else if (!world.NearLootLabel().empty()) {
                DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, by - 36.0f, 0.70f,
                                 {0.34f, 0.92f, 1.0f, 1.0f},
                                 "PICKED UP / NEAR: " + world.NearLootLabel());
            }

            // Virtual Mobile Touch Controls
            DrawTouchKeyButton(overlay, font, fontTexture.get(), padFwd, "FWD", ain.forward,
                               {0.44f, 0.84f, 1.0f, 0.90f});
            DrawTouchKeyButton(overlay, font, fontTexture.get(), padBack, "BACK", ain.backward,
                               {0.44f, 0.84f, 1.0f, 0.90f});
            DrawTouchKeyButton(overlay, font, fontTexture.get(), padLeft, "L", ain.left,
                               {0.44f, 0.84f, 1.0f, 0.90f});
            DrawTouchKeyButton(overlay, font, fontTexture.get(), padRight, "R", ain.right,
                               {0.44f, 0.84f, 1.0f, 0.90f});

            DrawTouchKeyButton(overlay, font, fontTexture.get(), btnFire, "FIRE", ain.fireHeld,
                               {1.0f, 0.38f, 0.24f, 0.95f});
            DrawTouchKeyButton(overlay, font, fontTexture.get(), btnJump,
                               pl.parachuting ? "DROP" : "JUMP", ain.jumpPressed,
                               {0.36f, 0.94f, 0.56f, 0.92f});
            DrawTouchKeyButton(overlay, font, fontTexture.get(), btnReload, "RELOAD",
                               ain.reloadPressed, {1.0f, 0.76f, 0.24f, 0.92f});
            DrawTouchKeyButton(overlay, font, fontTexture.get(), btnMed, "MED", ain.medkitPressed,
                               {0.28f, 0.92f, 0.44f, 0.92f});
        } else if (screen == ApexScreen::TitleMenu) {
            const float cw = 440.0f;
            DrawPanelCard(overlay, 42.0f, 38.0f, cw, 644.0f, {0.03f, 0.05f, 0.09f, 0.92f});
            overlay.DrawText(font, fontTexture.get(), 72.0f, 68.0f, 1.48f,
                             {1.00f, 0.58f, 0.16f, 1.0f}, "APEX DROP");
            overlay.DrawText(font, fontTexture.get(), 72.0f, 114.0f, 0.74f,
                             {0.76f, 0.84f, 0.94f, 1.0f},
                             "3D Tropical Battle Royale (16 Combatants)");

            DrawPanelCard(overlay, 72.0f, 162.0f, cw - 60.0f, 92.0f, {0.07f, 0.10f, 0.16f, 0.95f},
                          {0.34f, 0.76f, 0.98f, 0.85f});
            overlay.DrawText(font, fontTexture.get(), 88.0f, 178.0f, 0.72f,
                             {1.0f, 0.84f, 0.28f, 1.0f},
                             "WINS: " + std::to_string(save.wins) +
                                 "  |  KILLS: " + std::to_string(save.totalKills));
            overlay.DrawText(font, fontTexture.get(), 88.0f, 214.0f, 0.64f,
                             {0.74f, 0.92f, 1.0f, 1.0f},
                             "MATCHES: " + std::to_string(save.matchesPlayed) +
                                 "  |  BEST: #" + std::to_string(save.bestPlacement));

            const char* netLabel = (chosenNetMode == apex_drop::NetMode::Solo)
                ? "MODE: SOLO VS 15 AI BOTS"
                : ((chosenNetMode == apex_drop::NetMode::HostLan) ? "MODE: HOST LAN UDP :27015"
                                                                  : "MODE: JOIN LAN 127.0.0.1");
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {72.0f, 276.0f, cw - 60.0f, 50.0f}, netLabel, 0.72f,
                             {0.12f, 0.22f, 0.34f, 0.95f})) {
                audio.PlayOneShot(audioAssets.sfxClick, forge::audio::AudioBus::UI, 0.7f);
                chosenNetMode = static_cast<apex_drop::NetMode>(
                    (static_cast<int>(chosenNetMode) + 1) % 3);
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {72.0f, 344.0f, cw - 60.0f, 64.0f}, "DROP INTO ISLAND", 0.96f,
                             {0.90f, 0.44f, 0.14f, 0.96f}, {1.0f, 0.56f, 0.20f, 0.98f})) {
                audio.PlayOneShot(audioAssets.sfxClick, forge::audio::AudioBus::UI, 0.75f);
                resultRecorded = false;
                world.StartMatch(save, chosenNetMode, save.lastHostIp, 27015);
                screen = ApexScreen::Playing;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {72.0f, 424.0f, cw - 60.0f, 56.0f}, "LOADOUT & ARSENAL", 0.84f)) {
                audio.PlayOneShot(audioAssets.sfxClick, forge::audio::AudioBus::UI, 0.7f);
                screen = ApexScreen::Arsenal;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {72.0f, 496.0f, cw - 60.0f, 56.0f}, "SETTINGS & AUDIO", 0.84f)) {
                audio.PlayOneShot(audioAssets.sfxClick, forge::audio::AudioBus::UI, 0.7f);
                screen = ApexScreen::Settings;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {72.0f, 568.0f, cw - 60.0f, 56.0f}, "QUIT GAME", 0.84f,
                             {0.34f, 0.12f, 0.14f, 0.95f}, {0.50f, 0.16f, 0.20f, 0.98f})) {
                break;
            }
        } else if (screen == ApexScreen::Arsenal) {
            const float mw = 920.0f;
            const float mx = (W - mw) * 0.5f;
            DrawPanelCard(overlay, mx, 64.0f, mw, 590.0f, {0.03f, 0.05f, 0.09f, 0.94f});
            overlay.DrawText(font, fontTexture.get(), mx + 36.0f, 88.0f, 1.18f,
                             {1.0f, 0.98f, 0.96f, 1.0f}, "ISLAND ARSENAL & WEAPON SPECS");

            for (int wi = 0; wi < 4; ++wi) {
                const auto& ws =
                    apex_drop::GetWeaponSpec(static_cast<apex_drop::WeaponType>(wi));
                const float ry = 152.0f + static_cast<float>(wi) * 102.0f;
                DrawPanelCard(overlay, mx + 36.0f, ry, mw - 72.0f, 86.0f,
                              {0.08f, 0.11f, 0.18f, 0.92f}, ws.color);
                overlay.DrawText(font, fontTexture.get(), mx + 56.0f, ry + 14.0f, 0.84f, ws.color,
                                 std::string(ws.name) + " [" + ws.shortTag + "]");
                const std::string detail =
                    "DMG: " + std::to_string(ws.damage * ws.pellets) +
                    "  |  MAG: " + std::to_string(ws.magSize) +
                    "  |  RANGE: " + std::to_string(static_cast<int>(ws.range)) +
                    "m  |  RELOAD: " + std::to_string(ws.reloadSec).substr(0, 4) + "s";
                overlay.DrawText(font, fontTexture.get(), mx + 56.0f, ry + 48.0f, 0.66f,
                                 {0.82f, 0.88f, 0.95f, 1.0f}, detail);
            }

            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 36.0f, 578.0f, 200.0f, 50.0f}, "BACK TO MENU", 0.80f)) {
                screen = ApexScreen::TitleMenu;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + mw - 246.0f, 578.0f, 210.0f, 50.0f}, "DROP INTO ISLAND", 0.82f,
                             {0.90f, 0.44f, 0.14f, 0.96f})) {
                resultRecorded = false;
                world.StartMatch(save, chosenNetMode, save.lastHostIp, 27015);
                screen = ApexScreen::Playing;
            }
        } else if (screen == ApexScreen::Settings) {
            const float mw = 560.0f;
            const float mx = (W - mw) * 0.5f;
            DrawPanelCard(overlay, mx, 110.0f, mw, 480.0f, {0.03f, 0.05f, 0.09f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), mx + 40.0f, 138.0f, 1.15f,
                             {1.0f, 1.0f, 1.0f, 1.0f}, "SETTINGS & AUDIO");

            bool changed = false;
            changed |= DrawUiSlider(overlay, font, fontTexture.get(), input, uiCtx, mx + 50.0f,
                                    218.0f, mw - 100.0f, 28.0f, "MASTER VOLUME",
                                    save.settings.masterVolume);
            changed |= DrawUiSlider(overlay, font, fontTexture.get(), input, uiCtx, mx + 50.0f,
                                    292.0f, mw - 100.0f, 28.0f, "MUSIC VOLUME",
                                    save.settings.musicVolume);
            changed |= DrawUiSlider(overlay, font, fontTexture.get(), input, uiCtx, mx + 50.0f,
                                    366.0f, mw - 100.0f, 28.0f, "SFX VOLUME",
                                    save.settings.sfxVolume);
            if (changed) {
                applyAudioSettings();
                save.SaveToDir(saveDir);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 50.0f, 434.0f, mw - 100.0f, 48.0f},
                             std::string("QUALITY: ") +
                                 (save.settings.lowPowerMode ? "MOBILE LOW-POWER" : "HIGH PBR + SSAO"),
                             0.74f)) {
                save.settings.lowPowerMode = !save.settings.lowPowerMode;
                save.SaveToDir(saveDir);
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + mw - 245.0f, 510.0f, 195.0f, 48.0f}, "DONE", 0.86f,
                             {0.18f, 0.56f, 0.34f, 0.96f})) {
                screen = ApexScreen::TitleMenu;
            }
        } else if (screen == ApexScreen::Paused) {
            const float mw = 420.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 280.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 280.0f);
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 24.0f, 1.25f,
                             {1.0f, 1.0f, 1.0f, 1.0f}, "PAUSED");
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 50.0f, my + 90.0f, mw - 100.0f, 54.0f}, "RESUME", 0.88f,
                             {0.18f, 0.56f, 0.34f, 0.96f})) {
                screen = ApexScreen::Playing;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 50.0f, my + 164.0f, mw - 100.0f, 54.0f}, "MAIN MENU", 0.84f)) {
                screen = ApexScreen::TitleMenu;
            }
        } else if (screen == ApexScreen::Result) {
            const bool won = world.PlayerWon();
            const float mw = 480.0f;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - 340.0f) * 0.5f;
            DrawPanelCard(overlay, mx, my, mw, 340.0f, {0.03f, 0.05f, 0.09f, 0.95f},
                          won ? forge::math::Vec4(1.0f, 0.82f, 0.22f, 1.0f)
                              : forge::math::Vec4(0.96f, 0.34f, 0.28f, 1.0f));
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 28.0f, 1.24f,
                             won ? forge::math::Vec4(1.0f, 0.86f, 0.24f, 1.0f)
                                 : forge::math::Vec4(1.0f, 0.38f, 0.32f, 1.0f),
                             won ? "BOOYAH! VICTORY!" : "ELIMINATED");
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 96.0f, 0.88f,
                             {0.94f, 0.97f, 1.0f, 1.0f},
                             "PLACEMENT: #" + std::to_string(world.PlacementRank()) +
                                 " / 16   |   KILLS: " + std::to_string(world.Player().kills));
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 46.0f, my + 224.0f, 184.0f, 52.0f}, "DROP AGAIN", 0.82f,
                             {0.90f, 0.44f, 0.14f, 0.96f})) {
                resultRecorded = false;
                world.StartMatch(save, chosenNetMode, save.lastHostIp, 27015);
                screen = ApexScreen::Playing;
            }
            if (DrawUiButton(overlay, font, fontTexture.get(), input, uiCtx,
                             {mx + 250.0f, my + 224.0f, 184.0f, 52.0f}, "MAIN MENU", 0.82f)) {
                screen = ApexScreen::TitleMenu;
            }
        }

        const auto cam = world.BuildCamera(W / H);
        const auto settings = world.BuildRenderSettings(save.settings.lowPowerMode);
        forge::render::ParticleRenderBatch pBatch;
        forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position, pBatch);

        if (!menuScreenshotPath.empty() && frameCount == 6 && screen == ApexScreen::TitleMenu) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, pBatch, overlay,
                                menuScreenshotPath);
            if (!arsenalScreenshotPath.empty()) screen = ApexScreen::Arsenal;
        }
        if (!arsenalScreenshotPath.empty() && frameCount == 12 && screen == ApexScreen::Arsenal) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, pBatch, overlay,
                                arsenalScreenshotPath);
        }
        if (!gliderScreenshotPath.empty() && frameCount == 18 && screen == ApexScreen::Playing) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, pBatch, overlay,
                                gliderScreenshotPath);
        }
        if (!sequenceDir.empty() && screen == ApexScreen::Playing && (frameCount % 8 == 0) &&
            frameCount > 0) {
            const int seqIdx = frameCount / 8;
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, pBatch, overlay,
                                std::filesystem::path(sequenceDir) /
                                    ("ad_" + std::to_string(seqIdx) + ".png"));
        }
        if (!screenshotPath.empty() && maxFrames > 0 && frameCount == maxFrames - 1) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(), swapchain->GetHeight(),
                                world.Registry(), cam, settings, pBatch, overlay,
                                screenshotPath);
        }

        const auto renderStart = Clock::now();
        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), world.Registry(), &cam, settings,
                             &pBatch, &overlay);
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
        if (pp.has_parent_path()) std::filesystem::create_directories(pp.parent_path());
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
