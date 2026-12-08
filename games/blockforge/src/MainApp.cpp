#include "BlockAudio.hpp"
#include "blockforge/VoxelData.hpp"
#include "blockforge/VoxelWorld.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/audio/AudioEngine.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Log.hpp"
#include "forge/gameplay/GameCameras.hpp"
#include "forge/gameplay/InputMapping.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/gameplay/UiToolkit.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/platform/Input.hpp"
#include "forge/platform/Window.hpp"

#include <SDL3/SDL_main.h>

#include "forge/render/Renderer.hpp"
#include "forge/rhi/RhiDevice.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

enum class BlockScreen {
    Menu = 0,
    Playing,
    Paused,
    Crafting,
    Settings
};

std::filesystem::path ResolveFontPath() {
    const char* rel = "assets/fonts/Roboto-Medium.ttf";
    if (std::filesystem::exists(rel)) return rel;
    if (std::filesystem::exists("fonts/Roboto-Medium.ttf")) return "fonts/Roboto-Medium.ttf";
#ifdef FORGE_SOURCE_DIR
    const auto absPath = std::filesystem::path(FORGE_SOURCE_DIR) / rel;
    if (std::filesystem::exists(absPath)) return absPath;
#endif
    return "fonts/Roboto-Medium.ttf";
}

std::filesystem::path DefaultSaveDir() {
#ifdef __ANDROID__
    return forge::platform::FileSystem::GetUserDataDir("ForgeEngine", "Blockforge");
#elif defined(FORGE_SOURCE_DIR)
    return std::filesystem::path(FORGE_SOURCE_DIR) / "saves" / "blockforge";
#else
    return std::filesystem::current_path() / "saves" / "blockforge";
#endif
}

std::filesystem::path SlotSaveDir(const std::filesystem::path& baseDir, int slotIdx) {
    if (slotIdx <= 0) {
        return baseDir;
    }
    return baseDir / ("world_" + std::to_string(slotIdx + 1));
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
    forge::rhi::TextureDesc td;
    td.width = w;
    td.height = h;
    td.format = forge::rhi::TextureFormat::RGBA8_UNORM;
    td.usage = forge::rhi::TextureUsage::ColorAttachment | forge::rhi::TextureUsage::TransferSrc;
    auto colorTarget = device->CreateTexture(td);

    forge::rhi::BufferDesc bd;
    bd.size = static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) * 4ULL;
    bd.usage = forge::rhi::BufferUsage::TransferDst;
    bd.cpuVisible = true;
    auto readback = device->CreateBuffer(bd);

    auto cmd = device->CreateCommandList();
    cmd->Begin();
    renderer.RenderScene(cmd.get(), nullptr, colorTarget.get(), w, h, registry, &cam, settings,
                         &particles, &overlay2D);
    cmd->CopyTextureToBuffer(colorTarget.get(), readback.get());
    cmd->End();
    device->Submit(cmd.get(), nullptr);
    device->WaitIdle();

    const auto* mapped = static_cast<const std::uint8_t*>(readback->Map());
    if (mapped != nullptr) {
        std::vector<std::uint8_t> pixels(mapped, mapped + static_cast<std::size_t>(w) * h * 4U);
        readback->Unmap();
        forge::assets::SavePngFile(outPng, w, h, pixels);
        FORGE_LOG_INFO("Blockforge saved screenshot: {}", outPng.string());
    }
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

const char* TimeOfDayLabel(float t) {
    const float sun = std::sin((t - 0.25f) * 6.2831853f);
    if (sun > 0.45f) return "Day";
    if (sun > -0.05f) return (t < 0.35f) ? "Sunrise" : "Sunset";
    return "Night";
}

forge::math::Vec4 NormRectOf(const forge::gameplay::UiRect& r, float W, float H) {
    return {r.x / W, r.y / H, r.w / W, r.h / H};
}

} // namespace

int main(int argc, char** argv) {
    forge::core::Log::Init();

    int maxFrames = -1;
    bool scriptPlay = false;
    std::string screenshotPath;
    std::string menuScreenshotPath;
    std::string craftScreenshotPath;
    std::string tableScreenshotPath;
    std::string settingsScreenshotPath;
    std::string sequenceDir;
    std::string profileOutPath;
    std::filesystem::path saveBaseDir = DefaultSaveDir();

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
        } else if (arg == "--craft-screenshot" && i + 1 < argc) {
            craftScreenshotPath = argv[++i];
        } else if (arg == "--table-screenshot" && i + 1 < argc) {
            tableScreenshotPath = argv[++i];
        } else if (arg == "--settings-screenshot" && i + 1 < argc) {
            settingsScreenshotPath = argv[++i];
        } else if (arg == "--seq-dir" && i + 1 < argc) {
            sequenceDir = argv[++i];
        } else if (arg == "--profile-out" && i + 1 < argc) {
            profileOutPath = argv[++i];
        } else if (arg == "--save-dir" && i + 1 < argc) {
            saveBaseDir = argv[++i];
        }
    }

    forge::platform::WindowDesc winDesc;
    winDesc.title = "BLOCKFORGE — Sandbox Voxel Survival";
    winDesc.width = 1280;
    winDesc.height = 720;
    winDesc.resizable = true;

    forge::platform::Window window(winDesc);
    if (!window.IsValid()) {
        return 1;
    }

    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, &window);
    if (!device) {
        return 1;
    }

    auto swapchain = device->CreateSwapchain(&window);

    forge::render::Renderer renderer;
    if (!renderer.Init(device.get(), swapchain->GetFormat())) {
        return 1;
    }

    auto fontData = forge::assets::LoadFontAtlas(ResolveFontPath(), 26.0f);
    if (!fontData.has_value()) {
        return 1;
    }
    auto fontTexture = renderer.UploadFontTexture(*fontData);
    const auto& font = *fontData;

    forge::core::JobSystem jobs;
    forge::audio::AudioEngine audio;
    if (!audio.Init(false)) audio.Init(true);
    const auto audioAssets = blockforge::GenerateBlockAudioAssets(saveBaseDir / "audio_cache");

    int worldSlot = 0;
    std::filesystem::path activeSaveDir = SlotSaveDir(saveBaseDir, worldSlot);
    blockforge::BlockforgeSaveData save = blockforge::BlockforgeSaveData::LoadFromDir(activeSaveDir);

    forge::gameplay::InputMapper mapper;
    const std::array<std::pair<std::string_view, forge::platform::KeyCode>, 9> kDefaultKeys = {{
        {"MoveForward", forge::platform::KeyCode::W},
        {"MoveBack", forge::platform::KeyCode::S},
        {"MoveLeft", forge::platform::KeyCode::A},
        {"MoveRight", forge::platform::KeyCode::D},
        {"Jump", forge::platform::KeyCode::Space},
        {"Sprint", forge::platform::KeyCode::LShift},
        {"Primary", forge::platform::KeyCode::J},
        {"Secondary", forge::platform::KeyCode::K},
        {"DropItem", forge::platform::KeyCode::Q},
    }};

    auto syncMapperFromSave = [&]() {
        mapper.ClearAction("MoveForward");
        mapper.ClearAction("MoveBack");
        mapper.ClearAction("MoveLeft");
        mapper.ClearAction("MoveRight");
        mapper.ClearAction("Jump");
        mapper.ClearAction("Sprint");
        mapper.ClearAction("Primary");
        mapper.ClearAction("Secondary");
        mapper.ClearAction("DropItem");

        save.controlSettings.EnsureDefaultKeybinds(kDefaultKeys);
        save.controlSettings.ApplyKeybindsTo(mapper);
        mapper.BindMouseAction("Primary", forge::platform::MouseButton::Left);
        mapper.BindMouseAction("Secondary", forge::platform::MouseButton::Right);
        mapper.BindGamepadAction("Jump", forge::platform::GamepadButton::South);
        mapper.BindGamepadAction("Sprint", forge::platform::GamepadButton::LeftShoulder);
        mapper.BindGamepadAction("DropItem", forge::platform::GamepadButton::West);
        mapper.BindTriggerAction("Primary", forge::platform::GamepadAxis::RightTrigger, 0.35f);
        mapper.BindTriggerAction("Secondary", forge::platform::GamepadAxis::LeftTrigger, 0.35f);
    };
    syncMapperFromSave();

    forge::gameplay::LookController lookCtrl;
    lookCtrl.SetAngles(save.yaw, save.pitch, save.controlSettings.BuildLookConfig());
    forge::gameplay::SettingsMenuState settingsUi;
    settingsUi.orderedActions.push_back("DropItem");
    forge::gameplay::UiTheme uiTheme;
    uiTheme.accent = {0.36f, 0.86f, 0.44f, 1.0f};
    uiTheme.accentGreen = {0.42f, 0.92f, 0.50f, 1.0f};

    auto applyAudioSettings = [&]() {
        const float master = save.controlSettings.masterVolume;
        const float music = save.controlSettings.musicVolume;
        const float sfx = save.controlSettings.sfxVolume;
        save.settings.masterVolume = master;
        save.settings.musicVolume = music;
        save.settings.sfxVolume = sfx;
        audio.SetMasterVolume(master);
        audio.SetBusVolume(forge::audio::AudioBus::Music, music);
        audio.SetBusVolume(forge::audio::AudioBus::SFX, sfx);
        audio.SetBusVolume(forge::audio::AudioBus::UI, sfx);
    };
    applyAudioSettings();
    audio.PlayMusic(audioAssets.bgmCalm, 0.42f, true);

    blockforge::VoxelWorld world;
    world.AttachRenderer(&renderer);
    world.StartSession(save, jobs);
    lookCtrl.SetAngles(save.yaw, save.pitch, save.controlSettings.BuildLookConfig());

    auto loadSlotSession = [&](int newSlot) {
        worldSlot = ((newSlot % 3) + 3) % 3;
        activeSaveDir = SlotSaveDir(saveBaseDir, worldSlot);
        save = blockforge::BlockforgeSaveData::LoadFromDir(activeSaveDir);
        syncMapperFromSave();
        applyAudioSettings();
        world.StartSession(save, jobs);
        lookCtrl.SetAngles(save.yaw, save.pitch, save.controlSettings.BuildLookConfig());
    };

    BlockScreen screen = BlockScreen::Menu;
    BlockScreen settingsReturnScreen = BlockScreen::Menu;
    bool craftingTableOpen = false;
    bool recipeBookOpen = true;
    std::array<blockforge::ItemStack, 9> craftGrid{};
    blockforge::ItemStack cursorStack{};
    int recipeBookTab = 0; // 0 = 2x2 recipes, 1 = 3x3 table recipes
    bool prevMouseLocked = false;
    enum class DragOriginKind { None, Slot, Craft };
    struct DragTrack {
        DragOriginKind kind{DragOriginKind::None};
        int idx{0};
        forge::math::Vec2 startPos{0.0f};
        bool moved{false};
    } dragTrack;
    if (scriptPlay && menuScreenshotPath.empty() && craftScreenshotPath.empty() &&
        tableScreenshotPath.empty() && settingsScreenshotPath.empty()) {
        screen = BlockScreen::Playing;
    }

    auto openCraftingScreen = [&](bool useTable) {
        craftingTableOpen = useTable;
        recipeBookTab = useTable ? 1 : 0;
        dragTrack = {};
        screen = BlockScreen::Crafting;
    };
    auto closeCraftingScreen = [&](BlockScreen nextScreen) {
        dragTrack = {};
        save.ReturnGridAndCursorToInventory(craftGrid, craftingTableOpen ? 3 : 2, cursorStack);
        save.SaveToDir(activeSaveDir);
        screen = nextScreen;
    };

#ifdef __ANDROID__
    bool hasTouchActivity = true;
    constexpr bool kIsMobile = true;
#else
    bool hasTouchActivity = false;
    constexpr bool kIsMobile = false;
#endif

    forge::platform::InputState input;
    forge::render::SpriteBatch2D overlay;
    auto cmd = device->CreateCommandList();

    using Clock = std::chrono::steady_clock;
    auto prevTime = Clock::now();
    int frameCount = 0;
    float fpsSmooth = 60.0f;
    bool touchBreakHeld = false;
    bool touchBreakJustPressed = false;
    bool touchPlaceJustPressed = false;
    bool touchJumpJustPressed = false;
    bool touchJumpHeld = false;
    bool touchFlyPressed = false;
    bool touchDropPressed = false;

    struct ProfileRow {
        int frame;
        float fps;
        float updateMs;
        float renderMs;
        std::uint32_t draws;
        std::uint32_t tris;
    };
    std::vector<ProfileRow> profileRows;

    const std::array<const char*, 3> kSlotNames = {
        "World 1: Meadow Sanctuary",
        "World 2: Alpine Frontier",
        "World 3: Emerald Basin",
    };

    while (window.PollEvents(input)) {
        if (input.QuitRequested()) break;
        if (maxFrames > 0 && frameCount >= maxFrames) break;

        if (!input.TouchPoints().empty()) {
            hasTouchActivity = true;
        }

        const auto now = Clock::now();
        const float realDt =
            std::clamp(std::chrono::duration<float>(now - prevTime).count(), 0.001f, 0.05f);
        prevTime = now;
        const float dt = scriptPlay ? (1.0f / 60.0f) : realDt;
        fpsSmooth = fpsSmooth * 0.9f + (1.0f / std::max(realDt, 1e-4f)) * 0.1f;

        std::uint32_t dw = 1280;
        std::uint32_t dh = 720;
        window.GetDrawableSize(dw, dh);
        if (dw > 0 && dh > 0 && (dw != swapchain->GetWidth() || dh != swapchain->GetHeight())) {
            device->WaitIdle();
            swapchain->Resize(dw, dh);
        }

        std::uint32_t winPxW = dw;
        std::uint32_t winPxH = dh;
        window.GetSize(winPxW, winPxH);
        const float W = 1280.0f;
        const float H = 720.0f;
        forge::gameplay::UiInputContext uiCtx;
        uiCtx.winW = static_cast<float>(std::max(1U, winPxW));
        uiCtx.winH = static_cast<float>(std::max(1U, winPxH));
        uiCtx.logicalW = W;
        uiCtx.logicalH = H;

        // Cursor capture / lock policy: locked ONLY during interactive Playing
        const bool wantMouseLock =
            (screen == BlockScreen::Playing) && !scriptPlay && !hasTouchActivity && window.HasFocus();
        const bool allowMouseLookDelta =
            wantMouseLock && prevMouseLocked && window.IsRelativeMouseMode();
        if (window.IsRelativeMouseMode() != wantMouseLock) {
            window.SetRelativeMouseMode(wantMouseLock);
        }
        prevMouseLocked = window.IsRelativeMouseMode();

        // Keyboard shortcuts across screens
        if (screen == BlockScreen::Playing) {
            if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
                screen = BlockScreen::Paused;
            } else if (input.IsKeyPressed(forge::platform::KeyCode::E) ||
                       input.IsKeyPressed(forge::platform::KeyCode::C)) {
                openCraftingScreen(false);
            } else if (input.IsKeyPressed(forge::platform::KeyCode::F5)) {
                const float cycle[4] = {0.26f, 0.34f, 0.485f, 0.76f};
                int best = 0;
                float bestD = 9.0f;
                for (int ci = 0; ci < 4; ++ci) {
                    const float d = std::abs(save.timeOfDay - cycle[ci]);
                    if (d < bestD) {
                        bestD = d;
                        best = ci;
                    }
                }
                save.timeOfDay = cycle[(best + 1) % 4];
            }
        } else if (screen == BlockScreen::Crafting &&
                   (input.IsKeyPressed(forge::platform::KeyCode::Escape) ||
                    input.IsKeyPressed(forge::platform::KeyCode::E) ||
                    input.IsKeyPressed(forge::platform::KeyCode::C))) {
            closeCraftingScreen(BlockScreen::Playing);
        } else if (screen == BlockScreen::Paused &&
                   input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
            screen = BlockScreen::Playing;
        } else if (screen == BlockScreen::Settings &&
                   input.IsKeyPressed(forge::platform::KeyCode::Escape) &&
                   settingsUi.activeRebindAction.empty()) {
            screen = settingsReturnScreen;
        }

        // Scripted screenshot/showcase timeline
        if (scriptPlay) {
            if (!menuScreenshotPath.empty() && frameCount == 0) {
                screen = BlockScreen::Menu;
            }
            if (!craftScreenshotPath.empty() && frameCount == 4) {
                openCraftingScreen(false);
                save.AutoFillRecipeToGrid(2, craftGrid, 2); // 2x2 Planks -> Crafting Table preview
            }
            if (!tableScreenshotPath.empty() && frameCount == 8) {
                save.ReturnGridToInventory(craftGrid, 2);
                openCraftingScreen(true);
                save.AutoFillRecipeToGrid(12, craftGrid, 3); // 3x3 Iron Pickaxe preview
            }
            if (!settingsScreenshotPath.empty() && frameCount == 12) {
                save.ReturnGridToInventory(craftGrid, craftingTableOpen ? 3 : 2);
                screen = BlockScreen::Settings;
            }
            const int playStartFrame = (!settingsScreenshotPath.empty() || !tableScreenshotPath.empty() ||
                                        !craftScreenshotPath.empty() || !menuScreenshotPath.empty())
                                           ? 15
                                           : 0;
            if (frameCount == playStartFrame && screen != BlockScreen::Playing) {
                save.ReturnGridToInventory(craftGrid, craftingTableOpen ? 3 : 2);
                screen = BlockScreen::Playing;
                save.timeOfDay = 0.25f;
                save.yaw = 1.57f; // Facing East (+X) into open starter outpost steps & crafting table
                save.pitch = -0.09f;
                lookCtrl.SetAngles(save.yaw, save.pitch, save.controlSettings.BuildLookConfig());
            }
        }

        // Define HUD rects & mobile touch blocked zones before updating mapper/VirtualTouchController
        const forge::gameplay::UiRect craftBtnRect{W - 306.0f, 16.0f, 136.0f, 38.0f};
        const forge::gameplay::UiRect pauseBtnRect{W - 158.0f, 16.0f, 136.0f, 38.0f};
        const forge::gameplay::UiRect hotbarBarRect{W * 0.5f - 339.0f, H - 72.0f, 678.0f, 60.0f};
        const forge::gameplay::UiRect touchBreakRect{W - 216.0f, H - 188.0f, 92.0f, 64.0f};
        const forge::gameplay::UiRect touchPlaceRect{W - 114.0f, H - 188.0f, 92.0f, 64.0f};
        const forge::gameplay::UiRect touchJumpRect{W - 114.0f, H - 114.0f, 92.0f, 64.0f};
        const forge::gameplay::UiRect touchFlyRect{W - 216.0f, H - 114.0f, 92.0f, 44.0f};
        const forge::gameplay::UiRect touchDropRect{W - 114.0f, H - 252.0f, 92.0f, 48.0f};

        std::vector<forge::math::Vec4> touchBlockedRects;
        if (screen == BlockScreen::Playing) {
            touchBlockedRects.push_back(NormRectOf(craftBtnRect, W, H));
            touchBlockedRects.push_back(NormRectOf(pauseBtnRect, W, H));
            touchBlockedRects.push_back(NormRectOf(hotbarBarRect, W, H));
            if (hasTouchActivity) {
                touchBlockedRects.push_back(NormRectOf(touchBreakRect, W, H));
                touchBlockedRects.push_back(NormRectOf(touchPlaceRect, W, H));
                touchBlockedRects.push_back(NormRectOf(touchJumpRect, W, H));
                touchBlockedRects.push_back(NormRectOf(touchFlyRect, W, H));
                touchBlockedRects.push_back(NormRectOf(touchDropRect, W, H));
            }
        }
        mapper.Update(input, dt, touchBlockedRects);

        const auto updateStart = Clock::now();
        if (screen == BlockScreen::Playing) {
            blockforge::BlockInput bin;
            if (scriptPlay) {
                if (frameCount >= 14 && frameCount < 42) {
                    bin.forward = true; // Walk East (+X) smoothly up OakSlab steps onto deck
                } else if (frameCount >= 42 && frameCount < 58) {
                    bin.lookDeltaX = -0.018f; // Turn cleanly toward north-east snowy trees & torch
                } else if (frameCount >= 58 && frameCount < 70) {
                    bin.breakHeld = true;
                    if (frameCount == 58) bin.breakPressed = true;
                } else if (frameCount == 72) {
                    bin.selectSlot = 2; // Cobble
                    bin.placePressed = true;
                } else if (frameCount >= 74 && frameCount < 88) {
                    bin.lookDeltaX = 0.025f;
                    save.timeOfDay = 0.492f; // Golden sunset glow over hillside & outpost
                } else if (frameCount >= 88 && frameCount < 100) {
                    save.timeOfDay = 0.77f; // Starry moonlit night lit by campfire + torch
                } else if (frameCount >= 100) {
                    save.timeOfDay = 0.25f; // Return to crisp sunlit morning vista for gameplay showcase
                    if (frameCount < 114) bin.lookDeltaX = -0.018f;
                    if (frameCount == 104) {
                        bin.selectSlot = 7; // Toss a Glowstone cube visibly onto the deck
                        bin.dropPressed = true;
                    }
                }
            } else {
                bin.analogMove = mapper.MoveAxis(input, "MoveLeft", "MoveRight",
                                                 "MoveBack", "MoveForward");
                bin.sprint = mapper.IsActionDown("Sprint", input);
                bin.jump = mapper.IsActionDown("Jump", input) || touchJumpHeld;
                bin.jumpPressed = mapper.IsActionPressed("Jump", input) || touchJumpJustPressed;
                bin.descend = input.IsKeyDown(forge::platform::KeyCode::LCtrl) ||
                              input.IsKeyDown(forge::platform::KeyCode::C);
                bin.flyTogglePressed =
                    input.IsKeyPressed(forge::platform::KeyCode::F) || touchFlyPressed;

                bin.breakPressed = mapper.IsActionPressed("Primary", input) || touchBreakJustPressed;
                bin.breakHeld = mapper.IsActionDown("Primary", input) || touchBreakHeld;
                bin.placePressed = mapper.IsActionPressed("Secondary", input) || touchPlaceJustPressed;
                bin.dropPressed =
                    mapper.IsActionPressed("DropItem", input) || touchDropPressed;
                bin.dropStack = input.IsKeyDown(forge::platform::KeyCode::LCtrl);

                if (std::abs(input.WheelDeltaY()) > 0.1f) {
                    bin.scrollDelta = input.WheelDeltaY() > 0.0f ? 1 : -1;
                }
                for (int k = 0; k < blockforge::kHotbarSlots; ++k) {
                    const auto kc = static_cast<forge::platform::KeyCode>(
                        static_cast<int>(forge::platform::KeyCode::Num1) + k);
                    if (input.IsKeyPressed(kc)) bin.selectSlot = k;
                }

                // Look integration via Step 3 shared LookController (zero transition warp jump)
                const auto lookCfg = save.controlSettings.BuildLookConfig();
                lookCtrl.Update(dt, input, mapper.TouchLookDeltaNorm(),
                                mapper.GamepadLookAxis(input), lookCfg, allowMouseLookDelta);
                bin.lookDeltaX = lookCtrl.LastFrameDelta().x;
                bin.lookDeltaY = lookCtrl.LastFrameDelta().y;
            }

            const auto ev = world.Step(dt, bin, save, jobs);
            lookCtrl.SetAngles(save.yaw, save.pitch, save.controlSettings.BuildLookConfig());

            if (ev.openCraftingTable && !scriptPlay) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.8f);
                openCraftingScreen(true);
            }

            if (ev.blockBroken) {
                audio.PlayOneShot(audioAssets.breakBlk, forge::audio::AudioBus::SFX, 0.78f);
                save.SaveToDir(activeSaveDir);
            }
            if (ev.blockPlaced) {
                audio.PlayOneShot(audioAssets.placeBlk, forge::audio::AudioBus::SFX, 0.78f);
                save.SaveToDir(activeSaveDir);
            }
            if (ev.itemDropped) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::SFX, 0.65f);
                save.SaveToDir(activeSaveDir);
            }
            if (ev.itemPickedUp) {
                audio.PlayOneShot(audioAssets.placeBlk, forge::audio::AudioBus::SFX, 0.60f);
                save.SaveToDir(activeSaveDir);
            }
            if (ev.stepped) {
                audio.PlayOneShot(audioAssets.step, forge::audio::AudioBus::SFX, 0.36f);
            }
            if (ev.mobHit) {
                audio.PlayOneShot(audioAssets.breakBlk, forge::audio::AudioBus::SFX, 0.90f);
            }
            if (ev.hurt) {
                audio.PlayOneShot(audioAssets.breakBlk, forge::audio::AudioBus::SFX, 0.95f);
            }
        } else if (screen == BlockScreen::Menu) {
            const auto ev = world.Step(0.0f, {}, save, jobs);
            (void)ev;
        }
        const auto updateEnd = Clock::now();
        const float updateMs =
            std::chrono::duration<float, std::milli>(updateEnd - updateStart).count();

        touchBreakHeld = false;
        touchBreakJustPressed = false;
        touchPlaceJustPressed = false;
        touchJumpJustPressed = false;
        touchJumpHeld = false;
        touchFlyPressed = false;
        touchDropPressed = false;

        // Build 2D HUD & Menus
        overlay.Clear();
        overlay.SetLogicalSize(W, H);

        if (screen == BlockScreen::Playing) {
            // Subtle hurt vignette flash
            if (world.HurtFlashAlpha() > 0.01f) {
                const float a = std::clamp(world.HurtFlashAlpha() * 0.75f, 0.0f, 0.35f);
                overlay.DrawQuad(0.0f, 0.0f, W, 18.0f, {0.85f, 0.10f, 0.10f, a});
                overlay.DrawQuad(0.0f, H - 18.0f, W, 18.0f, {0.85f, 0.10f, 0.10f, a});
                overlay.DrawQuad(0.0f, 0.0f, 18.0f, H, {0.85f, 0.10f, 0.10f, a});
                overlay.DrawQuad(W - 18.0f, 0.0f, 18.0f, H, {0.85f, 0.10f, 0.10f, a});
            }

            // Crisp Crosshair + Hold-to-Break Progress Bar
            const float cx = W * 0.5f;
            const float cy = H * 0.5f;
            overlay.DrawQuad(cx - 10.0f, cy - 1.5f, 20.0f, 3.0f, {0.96f, 0.98f, 1.0f, 0.88f});
            overlay.DrawQuad(cx - 1.5f, cy - 10.0f, 3.0f, 20.0f, {0.96f, 0.98f, 1.0f, 0.88f});
            if (world.MiningProgress() > 0.02f) {
                forge::gameplay::UiToolkit::DrawProgressBar(
                    overlay, {cx - 38.0f, cy + 20.0f, 76.0f, 8.0f}, world.MiningProgress(),
                    {0.08f, 0.10f, 0.14f, 0.80f}, {0.98f, 0.78f, 0.24f, 0.95f});
            } else if (world.CurrentTarget().hit &&
                       world.CurrentTarget().block == blockforge::BlockId::CraftingTable) {
                DrawTextCentered(overlay, font, fontTexture.get(), cx, cy + 24.0f, 0.54f,
                                 {0.98f, 0.88f, 0.36f, 0.96f},
                                 "[RMB / K] Open 3x3 Crafting Table");
            }

            // Top-left World Telemetry Card
            const int px = static_cast<int>(std::floor(save.playerPos.x));
            const int py = static_cast<int>(std::floor(save.playerPos.y));
            const int pz = static_cast<int>(std::floor(save.playerPos.z));
            const auto biome = blockforge::EvaluateBiome(px, pz, save.worldSeed);

            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, {14.0f, 14.0f, 376.0f, 86.0f}, {0.06f, 0.08f, 0.12f, 0.68f},
                {0.34f, 0.80f, 0.44f, 0.82f}, 1.5f);
            overlay.DrawText(font, fontTexture.get(), 26.0f, 22.0f, 0.64f,
                             {0.46f, 0.96f, 0.56f, 1.0f},
                             std::string("BLOCKFORGE | ") +
                                 blockforge::BiomeDisplayName(biome) + " (" +
                                 TimeOfDayLabel(save.timeOfDay) + ")");
            overlay.DrawText(font, fontTexture.get(), 26.0f, 48.0f, 0.54f,
                             {0.90f, 0.94f, 0.98f, 1.0f},
                             "XYZ: " + std::to_string(px) + ", " + std::to_string(py) + ", " +
                                 std::to_string(pz) +
                                 "  |  FPS: " + std::to_string(static_cast<int>(fpsSmooth)));
            overlay.DrawText(font, fontTexture.get(), 26.0f, 70.0f, 0.52f,
                             {0.72f, 0.86f, 0.98f, 1.0f},
                             "Chunks: " + std::to_string(world.VisibleChunkCount()) + "/" +
                                 std::to_string(world.LoadedChunkCount()) +
                                 (world.IsFlying() ? "  [FLY]" : "") +
                                 (world.IsUnderwater() ? "  [SWIM]" : ""));

            // Top-right Action Buttons
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, craftBtnRect, "CRAFT (E)",
                    0.66f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                openCraftingScreen(false);
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, pauseBtnRect, "PAUSE (ESC)",
                    0.64f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = BlockScreen::Paused;
            }

            // Health & Hunger Bars cleanly above Hotbar
            const float slotStep = 74.0f;
            const float hbW = blockforge::kHotbarSlots * slotStep + 12.0f;
            const float hbX = (W - hbW) * 0.5f;
            const float hbY = H - 72.0f;

            forge::gameplay::UiToolkit::DrawProgressBar(
                overlay, {hbX, hbY - 24.0f, hbW * 0.46f, 14.0f}, save.health / 20.0f,
                {0.12f, 0.05f, 0.06f, 0.82f}, {0.92f, 0.24f, 0.28f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), hbX + 8.0f, hbY - 24.0f, 0.48f,
                             {1.0f, 0.96f, 0.96f, 1.0f},
                             "HP " + std::to_string(static_cast<int>(std::ceil(save.health))) +
                                 "/20");

            const float hungX = hbX + hbW * 0.54f;
            forge::gameplay::UiToolkit::DrawProgressBar(
                overlay, {hungX, hbY - 24.0f, hbW * 0.46f, 14.0f}, save.hunger / 20.0f,
                {0.10f, 0.08f, 0.04f, 0.82f}, {0.92f, 0.64f, 0.20f, 0.95f});
            overlay.DrawText(font, fontTexture.get(), hungX + 8.0f, hbY - 24.0f, 0.48f,
                             {1.0f, 0.96f, 0.88f, 1.0f},
                             "FOOD " + std::to_string(static_cast<int>(std::ceil(save.hunger))) +
                                 "/20");

            // 9-slot Hotbar
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, {hbX - 4.0f, hbY - 4.0f, hbW + 8.0f, 66.0f},
                {0.05f, 0.07f, 0.11f, 0.78f}, {0.32f, 0.42f, 0.54f, 0.88f}, 1.5f);

            for (int s = 0; s < blockforge::kHotbarSlots; ++s) {
                const forge::gameplay::UiRect sr{hbX + 6.0f + static_cast<float>(s) * slotStep,
                                                 hbY + 2.0f, 68.0f, 54.0f};
                const bool sel = (s == save.selectedSlot);
                forge::gameplay::UiToolkit::DrawPanelCard(
                    overlay, sr,
                    sel ? forge::math::Vec4{0.20f, 0.30f, 0.24f, 0.94f}
                        : forge::math::Vec4{0.10f, 0.13f, 0.18f, 0.86f},
                    sel ? forge::math::Vec4{0.98f, 0.86f, 0.28f, 1.0f}
                        : forge::math::Vec4{0.28f, 0.34f, 0.44f, 0.8f},
                    sel ? 2.5f : 1.0f);

                if (uiCtx.CheckJustPressed(sr, input)) {
                    save.selectedSlot = s;
                }

                const auto& sl = save.slots[static_cast<std::size_t>(s)];
                if (!sl.Empty()) {
                    const auto& spec = blockforge::GetBlockSpec(sl.id);
                    overlay.DrawQuad(sr.x + 10.0f, sr.y + 7.0f, 20.0f, 20.0f, spec.iconColor);
                    overlay.DrawRectOutline(sr.x + 10.0f, sr.y + 7.0f, 20.0f, 20.0f, 1.0f,
                                            {0.05f, 0.06f, 0.08f, 0.9f});
                    overlay.DrawText(font, fontTexture.get(), sr.x + 36.0f, sr.y + 8.0f, 0.54f,
                                     {0.96f, 0.96f, 0.98f, 1.0f}, std::to_string(sl.count));
                    overlay.DrawText(font, fontTexture.get(), sr.x + 5.0f, sr.y + 33.0f, 0.41f,
                                     {0.82f, 0.88f, 0.96f, 1.0f}, spec.name);
                } else {
                    overlay.DrawText(font, fontTexture.get(), sr.x + 8.0f, sr.y + 33.0f, 0.38f,
                                     {0.42f, 0.48f, 0.56f, 0.75f}, std::to_string(s + 1));
                }
            }

            // Pickaxe tier + durability indicator badge next to hotbar
            static constexpr std::array<const char*, 5> kTierNames = {
                "Bare Hand", "Wood Pick", "Stone Pick", "Iron Pick", "Diamond Pick"};
            const int clampedTier = std::clamp(save.pickaxeTier, 0, 4);
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, {hbX + hbW + 8.0f, hbY - 4.0f, 134.0f, 66.0f},
                {0.05f, 0.07f, 0.11f, 0.80f}, {0.32f, 0.42f, 0.54f, 0.88f}, 1.5f);
            overlay.DrawText(font, fontTexture.get(), hbX + hbW + 18.0f, hbY + 3.0f, 0.52f,
                             {0.62f, 0.92f, 0.98f, 1.0f},
                             kTierNames[static_cast<std::size_t>(clampedTier)]);
            if (clampedTier > 0 && save.toolMaxDurability > 0) {
                const float durFrac = static_cast<float>(save.toolDurability) /
                                      static_cast<float>(save.toolMaxDurability);
                const forge::math::Vec4 barCol =
                    durFrac > 0.45f ? forge::math::Vec4{0.34f, 0.88f, 0.44f, 0.95f}
                                    : forge::math::Vec4{0.96f, 0.62f, 0.22f, 0.95f};
                forge::gameplay::UiToolkit::DrawProgressBar(
                    overlay, {hbX + hbW + 18.0f, hbY + 26.0f, 114.0f, 10.0f}, durFrac,
                    {0.10f, 0.12f, 0.16f, 0.90f}, barCol);
                overlay.DrawText(font, fontTexture.get(), hbX + hbW + 18.0f, hbY + 40.0f, 0.44f,
                                 {0.90f, 0.94f, 0.98f, 1.0f},
                                 std::to_string(save.toolDurability) + "/" +
                                     std::to_string(save.toolMaxDurability) + " dur");
            }

            // Multi-touch controls (rendered when touch detected or Android)
            if (hasTouchActivity) {
                forge::gameplay::UiToolkit::DrawVirtualStickOverlay(
                    overlay, W, H, mapper.VirtualStickVisual(),
                    mapper.TouchConfig().stickRadiusNorm);

                if (uiCtx.CheckHold(touchBreakRect, input)) touchBreakHeld = true;
                if (uiCtx.CheckJustPressed(touchBreakRect, input)) touchBreakJustPressed = true;
                forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, touchBreakRect, "MINE",
                    0.66f, uiTheme);

                if (uiCtx.CheckJustPressed(touchPlaceRect, input)) touchPlaceJustPressed = true;
                forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, touchPlaceRect, "PLACE",
                    0.66f, uiTheme);

                if (uiCtx.CheckHold(touchJumpRect, input)) touchJumpHeld = true;
                if (uiCtx.CheckJustPressed(touchJumpRect, input)) touchJumpJustPressed = true;
                forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, touchJumpRect, "JUMP",
                    0.66f, uiTheme);

                if (forge::gameplay::UiToolkit::DrawTextButton(
                        overlay, font, fontTexture.get(), uiCtx, input, touchFlyRect, "FLY",
                        0.60f, uiTheme)) {
                    touchFlyPressed = true;
                }
                if (forge::gameplay::UiToolkit::DrawTextButton(
                        overlay, font, fontTexture.get(), uiCtx, input, touchDropRect, "DROP",
                        0.58f, uiTheme)) {
                    touchDropPressed = true;
                }
            }
        } else if (screen == BlockScreen::Menu) {
            overlay.DrawQuad(0.0f, 0.0f, 520.0f, H, {0.04f, 0.06f, 0.10f, 0.84f});
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, {38.0f, 38.0f, 452.0f, H - 76.0f}, {0.06f, 0.09f, 0.14f, 0.92f},
                uiTheme.accent, 2.5f);

            overlay.DrawText(font, fontTexture.get(), 66.0f, 62.0f, 1.48f, uiTheme.accent,
                             "BLOCKFORGE");
            overlay.DrawText(font, fontTexture.get(), 68.0f, 108.0f, 0.62f,
                             {0.78f, 0.86f, 0.94f, 1.0f},
                             "Voxel Sandbox | Greedy Mesh + Smooth Light + AO");

            // World Selection & Stats Card
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, {66.0f, 154.0f, 396.0f, 118.0f}, {0.09f, 0.13f, 0.18f, 0.95f},
                {0.34f, 0.44f, 0.56f, 0.9f}, 1.5f);
            overlay.DrawText(font, fontTexture.get(), 82.0f, 168.0f, 0.68f,
                             {0.96f, 0.92f, 0.48f, 1.0f},
                             kSlotNames[static_cast<std::size_t>(worldSlot)]);
            overlay.DrawText(font, fontTexture.get(), 82.0f, 198.0f, 0.56f,
                             {0.84f, 0.90f, 0.96f, 1.0f},
                             "Seed: " + std::to_string(save.worldSeed) + "  |  Pick Tier: " +
                                 std::to_string(save.pickaxeTier));
            overlay.DrawText(font, fontTexture.get(), 82.0f, 224.0f, 0.54f,
                             {0.72f, 0.88f, 0.80f, 1.0f},
                             "Edited Chunks: " + std::to_string(save.editedChunks.size()) +
                                 "  |  Mobs Defeated: " + std::to_string(save.mobsDefeated));

            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {66.0f, 294.0f, 396.0f, 52.0f}, "ENTER WORLD", 0.88f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.75f);
                screen = BlockScreen::Playing;
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {66.0f, 360.0f, 396.0f, 44.0f}, "SWITCH WORLD SLOT", 0.74f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                save.SaveToDir(activeSaveDir);
                loadSlotSession(worldSlot + 1);
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {66.0f, 418.0f, 396.0f, 44.0f}, "NEW RANDOM SEED WORLD", 0.74f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                const std::uint32_t nextSeed =
                    save.worldSeed * 1664525U + 1013904223U + static_cast<std::uint32_t>(frameCount);
                save = blockforge::BlockforgeSaveData{};
                save.worldSeed = nextSeed;
                world.StartSession(save, jobs);
                lookCtrl.SetAngles(save.yaw, save.pitch, save.controlSettings.BuildLookConfig());
                save.SaveToDir(activeSaveDir);
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {66.0f, 476.0f, 396.0f, 44.0f}, "SETTINGS & CONTROLS", 0.74f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                settingsReturnScreen = BlockScreen::Menu;
                screen = BlockScreen::Settings;
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {66.0f, 534.0f, 396.0f, 44.0f}, "SAVE & QUIT", 0.74f, uiTheme)) {
                save.SaveToDir(activeSaveDir);
                break;
            }
        } else if (screen == BlockScreen::Crafting) {
            overlay.DrawQuad(0.0f, 0.0f, W, H, {0.03f, 0.05f, 0.09f, 0.74f});

            const int gridSize = craftingTableOpen ? 3 : 2;
            const auto mpCraft = uiCtx.MousePos(input);
            const bool lmbPressed = input.IsMousePressed(forge::platform::MouseButton::Left);
            const bool lmbDown = input.IsMouseDown(forge::platform::MouseButton::Left);
            const bool rmbJust = input.IsMousePressed(forge::platform::MouseButton::Right);
            const bool shiftHeld = input.IsKeyDown(forge::platform::KeyCode::LShift) ||
                                   input.IsKeyDown(forge::platform::KeyCode::RShift);

            // Center main Minecraft Inventory window unless Recipe Book drawer is open alongside it
            const float invW = 706.0f;
            const float invH = 626.0f;
            const float invX = recipeBookOpen ? 516.0f : (W - invW) * 0.5f;
            const float invY = 46.0f;
            const forge::gameplay::UiRect invPanel{invX, invY, invW, invH};
            const forge::gameplay::UiRect bookPanel{62.0f, invY, 434.0f, invH};

            // Precompute all 36 Minecraft slot rects: [0..8] Hotbar bottom, [9..35] 3x9 Backpack middle
            constexpr float slotSz = 66.0f;
            constexpr float slotGap = 6.0f;
            const float slotsStartX = invX + (invW - (9.0f * slotSz + 8.0f * slotGap)) * 0.5f;
            const float mainGridTopY = invY + 258.0f;
            const float hotbarTopY = mainGridTopY + 3.0f * (slotSz + slotGap) + 18.0f;
            std::array<forge::gameplay::UiRect, blockforge::kTotalInventorySlots> slotRects{};
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 9; ++col) {
                    const int idx = blockforge::kHotbarSlots + row * 9 + col;
                    slotRects[static_cast<std::size_t>(idx)] = {
                        slotsStartX + static_cast<float>(col) * (slotSz + slotGap),
                        mainGridTopY + static_cast<float>(row) * (slotSz + slotGap), slotSz, slotSz};
                }
            }
            for (int col = 0; col < 9; ++col) {
                slotRects[static_cast<std::size_t>(col)] = {
                    slotsStartX + static_cast<float>(col) * (slotSz + slotGap), hotbarTopY, slotSz,
                    slotSz};
            }

            // Precompute 2x2 or 3x3 Crafting grid cell rects & Output result rect
            const float cSz = (gridSize == 3) ? 54.0f : 62.0f;
            const float cGap = 6.0f;
            const float cOrigX = craftingTableOpen ? (invX + 148.0f) : (invX + 344.0f);
            const float cOrigY = craftingTableOpen ? (invY + 62.0f) : (invY + 84.0f);
            std::array<forge::gameplay::UiRect, 9> craftRects{};
            for (int r = 0; r < gridSize; ++r) {
                for (int c = 0; c < gridSize; ++c) {
                    craftRects[static_cast<std::size_t>(r * 3 + c)] = {
                        cOrigX + static_cast<float>(c) * (cSz + cGap),
                        cOrigY + static_cast<float>(r) * (cSz + cGap), cSz, cSz};
                }
            }
            const float arrowX = cOrigX + static_cast<float>(gridSize) * (cSz + cGap) + 14.0f;
            const forge::gameplay::UiRect outRect{arrowX + 44.0f, invY + 114.0f, 74.0f, 74.0f};
            const forge::gameplay::UiRect clearRect{arrowX + 34.0f, invY + 196.0f, 94.0f, 30.0f};
            const forge::gameplay::UiRect bookBtnRect{invX + invW - 284.0f, invY + 14.0f, 126.0f,
                                                     32.0f};
            const forge::gameplay::UiRect resumeBtnRect{invX + invW - 148.0f, invY + 14.0f, 130.0f,
                                                       32.0f};

            // Dual Minecraft Click + Hold-Drag Input Processing
            const bool insideWindow = invPanel.Contains(mpCraft.x, mpCraft.y) ||
                                      (recipeBookOpen && bookPanel.Contains(mpCraft.x, mpCraft.y));

            if (lmbPressed) {
                bool hitTarget = false;
                if (outRect.Contains(mpCraft.x, mpCraft.y)) {
                    if (save.HandleCraftOutputClick(craftGrid, gridSize, cursorStack, shiftHeld)) {
                        save.SaveToDir(activeSaveDir);
                        audio.PlayOneShot(audioAssets.craft, forge::audio::AudioBus::UI, 0.82f);
                    }
                    hitTarget = true;
                }
                for (int r = 0; r < gridSize && !hitTarget; ++r) {
                    for (int c = 0; c < gridSize; ++c) {
                        const int ci = r * 3 + c;
                        if (craftRects[static_cast<std::size_t>(ci)].Contains(mpCraft.x,
                                                                              mpCraft.y)) {
                            const bool wasEmpty = cursorStack.Empty();
                            if (save.HandleCraftCellClick(craftGrid, ci, cursorStack, false)) {
                                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI,
                                                  0.55f);
                                if (wasEmpty && !cursorStack.Empty()) {
                                    dragTrack = {DragOriginKind::Craft, ci, mpCraft, false};
                                }
                            }
                            hitTarget = true;
                            break;
                        }
                    }
                }
                for (int s = 0; s < blockforge::kTotalInventorySlots && !hitTarget; ++s) {
                    if (slotRects[static_cast<std::size_t>(s)].Contains(mpCraft.x, mpCraft.y)) {
                        const bool wasEmpty = cursorStack.Empty();
                        if (save.HandleSlotClick(s, cursorStack, false, shiftHeld)) {
                            save.SaveToDir(activeSaveDir);
                            audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.55f);
                            if (wasEmpty && !cursorStack.Empty() && !shiftHeld) {
                                dragTrack = {DragOriginKind::Slot, s, mpCraft, false};
                            }
                        }
                        hitTarget = true;
                    }
                }
                if (!hitTarget && !insideWindow && !cursorStack.Empty()) {
                    const forge::math::Vec3 fwd = glm::normalize(forge::math::Vec3{
                        std::sin(save.yaw) * std::cos(save.pitch), std::sin(save.pitch),
                        -std::cos(save.yaw) * std::cos(save.pitch)});
                    const forge::math::Vec3 eye =
                        save.playerPos + forge::math::Vec3{0.0f, 1.45f, 0.0f};
                    world.SpawnItemDrop(cursorStack.id, cursorStack.count, eye + fwd * 0.55f,
                                        fwd * 6.5f + forge::math::Vec3{0.0f, 2.1f, 0.0f}, 1.15f);
                    cursorStack.Clear();
                    save.SaveToDir(activeSaveDir);
                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.65f);
                }
            } else if (lmbDown && dragTrack.kind != DragOriginKind::None) {
                if (glm::length(mpCraft - dragTrack.startPos) >= 8.0f) {
                    dragTrack.moved = true;
                }
            } else if (!lmbDown && dragTrack.kind != DragOriginKind::None) {
                if (dragTrack.moved && !cursorStack.Empty()) {
                    bool dropped = false;
                    for (int r = 0; r < gridSize && !dropped; ++r) {
                        for (int c = 0; c < gridSize; ++c) {
                            const int ci = r * 3 + c;
                            if (craftRects[static_cast<std::size_t>(ci)].Contains(mpCraft.x,
                                                                                  mpCraft.y) &&
                                !(dragTrack.kind == DragOriginKind::Craft && dragTrack.idx == ci)) {
                                if (save.HandleCraftCellClick(craftGrid, ci, cursorStack, false)) {
                                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI,
                                                      0.55f);
                                }
                                dropped = true;
                                break;
                            }
                        }
                    }
                    for (int s = 0; s < blockforge::kTotalInventorySlots && !dropped; ++s) {
                        if (slotRects[static_cast<std::size_t>(s)].Contains(mpCraft.x,
                                                                            mpCraft.y) &&
                            !(dragTrack.kind == DragOriginKind::Slot && dragTrack.idx == s)) {
                            if (save.HandleSlotClick(s, cursorStack, false, false)) {
                                save.SaveToDir(activeSaveDir);
                                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI,
                                                  0.55f);
                            }
                            dropped = true;
                        }
                    }
                    if (!dropped && !insideWindow) {
                        const forge::math::Vec3 fwd = glm::normalize(forge::math::Vec3{
                            std::sin(save.yaw) * std::cos(save.pitch), std::sin(save.pitch),
                            -std::cos(save.yaw) * std::cos(save.pitch)});
                        const forge::math::Vec3 eye =
                            save.playerPos + forge::math::Vec3{0.0f, 1.45f, 0.0f};
                        world.SpawnItemDrop(cursorStack.id, cursorStack.count, eye + fwd * 0.55f,
                                            fwd * 6.5f + forge::math::Vec3{0.0f, 2.1f, 0.0f},
                                            1.15f);
                        cursorStack.Clear();
                        save.SaveToDir(activeSaveDir);
                        audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.65f);
                    }
                }
                dragTrack = {};
            }

            if (rmbJust) {
                bool hitRmb = false;
                for (int r = 0; r < gridSize && !hitRmb; ++r) {
                    for (int c = 0; c < gridSize; ++c) {
                        const int ci = r * 3 + c;
                        if (craftRects[static_cast<std::size_t>(ci)].Contains(mpCraft.x,
                                                                              mpCraft.y)) {
                            if (save.HandleCraftCellClick(craftGrid, ci, cursorStack, true)) {
                                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI,
                                                  0.50f);
                            }
                            hitRmb = true;
                            break;
                        }
                    }
                }
                for (int s = 0; s < blockforge::kTotalInventorySlots && !hitRmb; ++s) {
                    if (slotRects[static_cast<std::size_t>(s)].Contains(mpCraft.x, mpCraft.y)) {
                        if (save.HandleSlotClick(s, cursorStack, true, false)) {
                            save.SaveToDir(activeSaveDir);
                            audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.50f);
                        }
                        hitRmb = true;
                    }
                }
                if (!hitRmb && !insideWindow && !cursorStack.Empty()) {
                    const forge::math::Vec3 fwd = glm::normalize(forge::math::Vec3{
                        std::sin(save.yaw) * std::cos(save.pitch), std::sin(save.pitch),
                        -std::cos(save.yaw) * std::cos(save.pitch)});
                    const forge::math::Vec3 eye =
                        save.playerPos + forge::math::Vec3{0.0f, 1.45f, 0.0f};
                    world.SpawnItemDrop(cursorStack.id, 1, eye + fwd * 0.55f,
                                        fwd * 6.5f + forge::math::Vec3{0.0f, 2.1f, 0.0f}, 1.15f);
                    --cursorStack.count;
                    if (cursorStack.count <= 0) cursorStack.Clear();
                    save.SaveToDir(activeSaveDir);
                    audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.60f);
                }
            }

            // Draw Toggleable Left Recipe Book Drawer
            if (recipeBookOpen) {
                forge::gameplay::UiToolkit::DrawPanelCard(
                    overlay, bookPanel, {0.06f, 0.09f, 0.14f, 0.96f},
                    {0.34f, 0.48f, 0.62f, 0.92f}, 2.0f);
                overlay.DrawText(font, fontTexture.get(), bookPanel.x + 18.0f, bookPanel.y + 16.0f,
                                 0.72f, uiTheme.accent, "RECIPE BOOK");
                if (forge::gameplay::UiToolkit::DrawTextButton(
                        overlay, font, fontTexture.get(), uiCtx, input,
                        {bookPanel.x + 18.0f, bookPanel.y + 54.0f, 194.0f, 34.0f}, "2x2 POCKET (8)",
                        0.48f, uiTheme)) {
                    recipeBookTab = 0;
                }
                if (forge::gameplay::UiToolkit::DrawTextButton(
                        overlay, font, fontTexture.get(), uiCtx, input,
                        {bookPanel.x + 222.0f, bookPanel.y + 54.0f, 194.0f, 34.0f},
                        "3x3 TABLE (6)", 0.48f, uiTheme)) {
                    recipeBookTab = 1;
                }

                const auto& recipes = blockforge::GetCraftRecipes();
                int shownIdx = 0;
                for (int r = 0; r < blockforge::kNumRecipes; ++r) {
                    const auto& rec = recipes[static_cast<std::size_t>(r)];
                    const bool matchesTab =
                        (recipeBookTab == 0) ? !rec.requiresTable : rec.requiresTable;
                    if (!matchesTab) continue;

                    const float rx = bookPanel.x + 18.0f;
                    const float ry = bookPanel.y + 100.0f + static_cast<float>(shownIdx) * 62.0f;
                    ++shownIdx;
                    const bool haveMats = save.CanCraft(r);
                    const bool tableBlocked = rec.requiresTable && !craftingTableOpen;
                    const bool ok = haveMats && !tableBlocked;

                    forge::gameplay::UiToolkit::DrawPanelCard(
                        overlay, {rx, ry, 398.0f, 54.0f},
                        ok ? forge::math::Vec4{0.11f, 0.17f, 0.15f, 0.95f}
                           : forge::math::Vec4{0.10f, 0.12f, 0.16f, 0.88f},
                        ok ? forge::math::Vec4{0.38f, 0.84f, 0.44f, 0.95f}
                           : forge::math::Vec4{0.28f, 0.34f, 0.42f, 0.75f},
                        1.0f);

                    const auto previewCol =
                        (rec.outputBlock != blockforge::BlockId::Air)
                            ? blockforge::GetBlockSpec(rec.outputBlock).iconColor
                            : forge::math::Vec4{0.42f, 0.86f, 0.96f, 1.0f};
                    overlay.DrawQuad(rx + 10.0f, ry + 13.0f, 28.0f, 28.0f, previewCol);
                    overlay.DrawText(font, fontTexture.get(), rx + 46.0f, ry + 8.0f, 0.48f,
                                     {0.96f, 0.98f, 1.0f, 1.0f}, rec.title);
                    overlay.DrawText(font, fontTexture.get(), rx + 46.0f, ry + 30.0f, 0.36f,
                                     {0.76f, 0.82f, 0.90f, 1.0f}, rec.summary);

                    const char* btnLabel =
                        tableBlocked ? "3x3 ONLY" : (haveMats ? "FILL" : "NO MATS");
                    if (forge::gameplay::UiToolkit::DrawTextButton(
                            overlay, font, fontTexture.get(), uiCtx, input,
                            {rx + 306.0f, ry + 11.0f, 82.0f, 32.0f}, btnLabel, 0.44f, uiTheme)) {
                        if (ok && save.AutoFillRecipeToGrid(r, craftGrid, gridSize)) {
                            audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI,
                                              0.72f);
                        }
                    }
                }
            }

            // Draw Main Minecraft Inventory Panel
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, invPanel, {0.14f, 0.16f, 0.20f, 0.96f},
                {0.46f, 0.54f, 0.64f, 0.95f}, 2.5f);

            overlay.DrawText(font, fontTexture.get(), invX + 24.0f, invY + 18.0f, 0.86f,
                             uiTheme.accent,
                             craftingTableOpen ? "Crafting Table (3x3)" : "Crafting & Inventory");

            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, bookBtnRect,
                    recipeBookOpen ? "HIDE BOOK" : "RECIPE BOOK", 0.48f, uiTheme)) {
                recipeBookOpen = !recipeBookOpen;
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.6f);
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, resumeBtnRect, "RESUME (ESC)",
                    0.48f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                closeCraftingScreen(BlockScreen::Playing);
            }

            // Helper to draw authentic recessed Minecraft slot with icon + stack number
            blockforge::ItemStack hoveredTipStack{};
            const auto drawMcSlot = [&](const forge::gameplay::UiRect& sr,
                                        const blockforge::ItemStack& st,
                                        bool activeSel,
                                        bool hovered,
                                        const char* hotKeyHint = nullptr) {
                forge::gameplay::UiToolkit::DrawPanelCard(
                    overlay, sr,
                    hovered ? forge::math::Vec4{0.26f, 0.30f, 0.36f, 0.98f}
                            : forge::math::Vec4{0.10f, 0.12f, 0.16f, 0.96f},
                    activeSel ? forge::math::Vec4{0.98f, 0.86f, 0.28f, 1.0f}
                              : (hovered ? forge::math::Vec4{0.82f, 0.90f, 1.0f, 0.95f}
                                         : forge::math::Vec4{0.34f, 0.40f, 0.48f, 0.92f}),
                    activeSel ? 2.5f : 1.5f);
                if (hotKeyHint != nullptr) {
                    overlay.DrawText(font, fontTexture.get(), sr.x + 4.0f, sr.y + 3.0f, 0.34f,
                                     {0.58f, 0.66f, 0.76f, 0.85f}, hotKeyHint);
                }
                if (!st.Empty()) {
                    const auto& sp = blockforge::GetBlockSpec(st.id);
                    const float pad = sr.w * 0.20f;
                    const float box = sr.w - pad * 2.0f;
                    overlay.DrawQuad(sr.x + pad, sr.y + pad, box, box, sp.iconColor);
                    overlay.DrawQuad(sr.x + pad + 2.0f, sr.y + pad + 2.0f, box * 0.42f,
                                     box * 0.42f, {1.0f, 1.0f, 1.0f, 0.20f});
                    overlay.DrawRectOutline(sr.x + pad, sr.y + pad, box, box, 1.2f,
                                            {0.05f, 0.06f, 0.08f, 0.95f});
                    if (st.count > 1) {
                        const std::string cStr = std::to_string(st.count);
                        overlay.DrawText(font, fontTexture.get(),
                                         sr.x + sr.w - (cStr.size() > 1 ? 25.0f : 16.0f),
                                         sr.y + sr.h - 21.0f, 0.54f,
                                         {0.04f, 0.04f, 0.06f, 0.92f}, cStr);
                        overlay.DrawText(font, fontTexture.get(),
                                         sr.x + sr.w - (cStr.size() > 1 ? 26.0f : 17.0f),
                                         sr.y + sr.h - 22.0f, 0.54f,
                                         {0.98f, 0.98f, 1.0f, 1.0f}, cStr);
                    }
                    if (hovered) {
                        hoveredTipStack = st;
                    }
                }
            };

            // Player Preview & Stats Box in 2x2 mode (just like left side of Minecraft inventory!)
            if (!craftingTableOpen) {
                const forge::gameplay::UiRect charCard{invX + 24.0f, invY + 60.0f, 290.0f, 174.0f};
                forge::gameplay::UiToolkit::DrawPanelCard(
                    overlay, charCard, {0.07f, 0.09f, 0.13f, 0.95f},
                    {0.30f, 0.38f, 0.48f, 0.90f}, 1.5f);
                // Stylized voxel player sprite figure inside dark character box
                overlay.DrawQuad(charCard.x + 14.0f, charCard.y + 14.0f, 90.0f, 146.0f,
                                 {0.04f, 0.06f, 0.09f, 0.96f});
                overlay.DrawQuad(charCard.x + 42.0f, charCard.y + 26.0f, 34.0f, 34.0f,
                                 {0.86f, 0.68f, 0.52f, 1.0f}); // Head
                overlay.DrawQuad(charCard.x + 48.0f, charCard.y + 39.0f, 6.0f, 6.0f,
                                 {0.18f, 0.36f, 0.56f, 1.0f}); // Eye L
                overlay.DrawQuad(charCard.x + 64.0f, charCard.y + 39.0f, 6.0f, 6.0f,
                                 {0.18f, 0.36f, 0.56f, 1.0f}); // Eye R
                overlay.DrawQuad(charCard.x + 38.0f, charCard.y + 62.0f, 42.0f, 48.0f,
                                 {0.20f, 0.62f, 0.68f, 1.0f}); // Tunic
                overlay.DrawQuad(charCard.x + 26.0f, charCard.y + 62.0f, 11.0f, 44.0f,
                                 {0.20f, 0.62f, 0.68f, 1.0f}); // Arm L
                overlay.DrawQuad(charCard.x + 81.0f, charCard.y + 62.0f, 11.0f, 44.0f,
                                 {0.20f, 0.62f, 0.68f, 1.0f}); // Arm R
                overlay.DrawQuad(charCard.x + 40.0f, charCard.y + 112.0f, 18.0f, 38.0f,
                                 {0.22f, 0.30f, 0.56f, 1.0f}); // Leg L
                overlay.DrawQuad(charCard.x + 60.0f, charCard.y + 112.0f, 18.0f, 38.0f,
                                 {0.22f, 0.30f, 0.56f, 1.0f}); // Leg R

                static constexpr std::array<const char*, 5> kTierNames = {
                    "Bare Hand", "Wood Pick", "Stone Pick", "Iron Pick", "Diamond Pick"};
                const int cTier = std::clamp(save.pickaxeTier, 0, 4);
                overlay.DrawText(font, fontTexture.get(), charCard.x + 116.0f, charCard.y + 20.0f,
                                 0.54f, {0.96f, 0.98f, 1.0f, 1.0f}, "EXPLORER");
                overlay.DrawText(
                    font, fontTexture.get(), charCard.x + 116.0f, charCard.y + 52.0f, 0.48f,
                    {0.92f, 0.34f, 0.36f, 1.0f},
                    "HP " + std::to_string(static_cast<int>(std::ceil(save.health))) + "/20");
                overlay.DrawText(
                    font, fontTexture.get(), charCard.x + 116.0f, charCard.y + 78.0f, 0.48f,
                    {0.94f, 0.68f, 0.24f, 1.0f},
                    "FOOD " + std::to_string(static_cast<int>(std::ceil(save.hunger))) + "/20");
                overlay.DrawText(font, fontTexture.get(), charCard.x + 116.0f, charCard.y + 110.0f,
                                 0.46f, {0.56f, 0.90f, 0.98f, 1.0f},
                                 kTierNames[static_cast<std::size_t>(cTier)]);
                if (cTier > 0) {
                    overlay.DrawText(font, fontTexture.get(), charCard.x + 116.0f,
                                     charCard.y + 134.0f, 0.42f, {0.80f, 0.86f, 0.94f, 1.0f},
                                     std::to_string(save.toolDurability) + "/" +
                                         std::to_string(save.toolMaxDurability) + " dur");
                }
            }

            // Crafting Grid (`2x2` or `3x3`) + Arrow + Result Slot + Clear button
            overlay.DrawText(font, fontTexture.get(), cOrigX, cOrigY - 22.0f, 0.52f,
                             {0.88f, 0.92f, 0.98f, 1.0f},
                             craftingTableOpen ? "3x3 Grid" : "Crafting");
            for (int r = 0; r < gridSize; ++r) {
                for (int c = 0; c < gridSize; ++c) {
                    const int ci = r * 3 + c;
                    const auto& cellR = craftRects[static_cast<std::size_t>(ci)];
                    const bool hov = cellR.Contains(mpCraft.x, mpCraft.y);
                    drawMcSlot(cellR, craftGrid[static_cast<std::size_t>(ci)], false, hov);
                }
            }

            overlay.DrawText(font, fontTexture.get(), arrowX, invY + 132.0f, 1.15f,
                             {0.88f, 0.92f, 0.96f, 1.0f}, "=>");

            const auto* matchedRec = save.MatchGridRecipe(craftGrid, gridSize);
            const bool outHov = outRect.Contains(mpCraft.x, mpCraft.y);
            blockforge::ItemStack previewOut{};
            if (matchedRec != nullptr) {
                previewOut = {matchedRec->outputBlock != blockforge::BlockId::Air
                                  ? matchedRec->outputBlock
                                  : blockforge::BlockId::DiamondOre,
                              matchedRec->outputCount};
            }
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, outRect,
                (matchedRec != nullptr) ? forge::math::Vec4{0.12f, 0.24f, 0.18f, 0.98f}
                                        : forge::math::Vec4{0.10f, 0.12f, 0.16f, 0.96f},
                (matchedRec != nullptr) ? forge::math::Vec4{0.46f, 0.92f, 0.52f, 1.0f}
                                        : forge::math::Vec4{0.34f, 0.40f, 0.48f, 0.92f},
                outHov ? 2.5f : 2.0f);
            if (matchedRec != nullptr) {
                const forge::math::Vec4 outCol =
                    (matchedRec->outputBlock != blockforge::BlockId::Air)
                        ? blockforge::GetBlockSpec(matchedRec->outputBlock).iconColor
                        : forge::math::Vec4{0.42f, 0.88f, 0.98f, 1.0f};
                overlay.DrawQuad(outRect.x + 15.0f, outRect.y + 15.0f, 44.0f, 44.0f, outCol);
                overlay.DrawRectOutline(outRect.x + 15.0f, outRect.y + 15.0f, 44.0f, 44.0f, 1.2f,
                                        {0.05f, 0.06f, 0.08f, 0.95f});
                if (matchedRec->outputCount > 1) {
                    overlay.DrawText(font, fontTexture.get(), outRect.x + 50.0f,
                                     outRect.y + 50.0f, 0.56f, {0.98f, 0.98f, 1.0f, 1.0f},
                                     std::to_string(matchedRec->outputCount));
                }
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input, clearRect, "CLEAR GRID", 0.40f,
                    uiTheme)) {
                save.ReturnGridToInventory(craftGrid, gridSize);
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.65f);
            }

            // Main 3x9 Inventory Slots (`9..35`)
            overlay.DrawText(font, fontTexture.get(), slotsStartX, mainGridTopY - 22.0f, 0.52f,
                             {0.88f, 0.92f, 0.98f, 1.0f}, "Inventory");
            for (int idx = blockforge::kHotbarSlots; idx < blockforge::kTotalInventorySlots;
                 ++idx) {
                const auto& sr = slotRects[static_cast<std::size_t>(idx)];
                drawMcSlot(sr, save.slots[static_cast<std::size_t>(idx)], false,
                           sr.Contains(mpCraft.x, mpCraft.y));
            }

            // Bottom 1x9 Hotbar Row (`0..8`) matching HUD order
            for (int hs = 0; hs < blockforge::kHotbarSlots; ++hs) {
                const auto& sr = slotRects[static_cast<std::size_t>(hs)];
                const std::string keyNum = std::to_string(hs + 1);
                drawMcSlot(sr, save.slots[static_cast<std::size_t>(hs)], hs == save.selectedSlot,
                           sr.Contains(mpCraft.x, mpCraft.y), keyNum.c_str());
            }

            // Footer controls bar
            overlay.DrawText(
                font, fontTexture.get(), slotsStartX, hotbarTopY + slotSz + 16.0f, 0.42f,
                {0.74f, 0.82f, 0.92f, 1.0f},
                "LMB/Drag: Move/Swap | RMB: Split Half / Place 1 | Shift+LMB: Quick Move | Drop Outside: Toss");

            // Hover Item Tooltip when cursor empty
            if (cursorStack.Empty() && (!hoveredTipStack.Empty() || (outHov && matchedRec != nullptr))) {
                const std::string tipText =
                    (outHov && matchedRec != nullptr)
                        ? matchedRec->title
                        : (blockforge::GetBlockSpec(hoveredTipStack.id).name +
                           " (" + std::to_string(hoveredTipStack.count) + ")");
                const float tw =
                    forge::render::SpriteBatch2D::MeasureTextWidth(font, 0.50f, tipText) + 18.0f;
                const float tx = std::min(W - tw - 12.0f, mpCraft.x + 14.0f);
                const float ty = std::max(8.0f, mpCraft.y - 34.0f);
                forge::gameplay::UiToolkit::DrawPanelCard(
                    overlay, {tx, ty, tw, 28.0f}, {0.07f, 0.04f, 0.12f, 0.96f},
                    {0.44f, 0.24f, 0.78f, 0.98f}, 1.5f);
                overlay.DrawText(font, fontTexture.get(), tx + 9.0f, ty + 5.0f, 0.50f,
                                 {0.98f, 0.98f, 1.0f, 1.0f}, tipText);
            }

            // Floating Held Cursor Stack rendered directly under pointer
            if (!cursorStack.Empty()) {
                const auto& csp = blockforge::GetBlockSpec(cursorStack.id);
                const forge::gameplay::UiRect curRect{mpCraft.x - 24.0f, mpCraft.y - 24.0f, 48.0f,
                                                      48.0f};
                overlay.DrawQuad(curRect.x, curRect.y, curRect.w, curRect.h, csp.iconColor);
                overlay.DrawRectOutline(curRect.x, curRect.y, curRect.w, curRect.h, 2.0f,
                                        !insideWindow ? forge::math::Vec4{0.96f, 0.34f, 0.30f, 1.0f}
                                                      : forge::math::Vec4{0.98f, 0.98f, 1.0f, 1.0f});
                if (cursorStack.count > 1) {
                    const std::string cStr = std::to_string(cursorStack.count);
                    overlay.DrawText(font, fontTexture.get(), curRect.x + 24.0f, curRect.y + 24.0f,
                                     0.56f, {0.98f, 0.98f, 1.0f, 1.0f}, cStr);
                }
                if (!insideWindow) {
                    overlay.DrawText(font, fontTexture.get(), curRect.x - 10.0f, curRect.y + 52.0f,
                                     0.42f, {1.0f, 0.46f, 0.42f, 1.0f}, "CLICK TO TOSS");
                }
            }
        } else if (screen == BlockScreen::Settings) {
            overlay.DrawQuad(0.0f, 0.0f, W, H, {0.03f, 0.05f, 0.09f, 0.78f});
            const auto res = forge::gameplay::UiToolkit::DrawSettingsMenu(
                overlay, font, fontTexture.get(), uiCtx, input, save.controlSettings, settingsUi,
                uiTheme);

            // World-specific extra controls seated neatly in bottom modal gap
            int vdIdx = std::clamp(save.settings.viewDistance - 2, 0, 3);
            const char* vdNames[4] = {"2 Chunks (5x5)", "3 Chunks (7x7)", "4 Chunks (9x9)",
                                      "5 Chunks (11x11)"};
            if (forge::gameplay::UiToolkit::DrawStepper(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {104.0f, 464.0f, 320.0f, 38.0f}, "View Dist", vdNames[vdIdx], vdIdx, 4,
                    uiTheme)) {
                save.settings.viewDistance = vdIdx + 2;
                world.SetViewRadius(save.settings.viewDistance, save, jobs);
                save.SaveToDir(activeSaveDir);
            }

            const float cycleTimes[4] = {0.26f, 0.34f, 0.485f, 0.76f};
            const char* cycleLabels[4] = {"Morning", "High Noon", "Sunset", "Starry Night"};
            int todIdx = 0;
            float bestD = 9.0f;
            for (int ci = 0; ci < 4; ++ci) {
                const float d = std::abs(save.timeOfDay - cycleTimes[ci]);
                if (d < bestD) {
                    bestD = d;
                    todIdx = ci;
                }
            }
            if (forge::gameplay::UiToolkit::DrawStepper(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {462.0f, 464.0f, 320.0f, 38.0f}, "Sky Time", cycleLabels[todIdx], todIdx, 4,
                    uiTheme)) {
                save.timeOfDay = cycleTimes[todIdx];
            }

            if (res.resetPressed) {
                syncMapperFromSave();
                save.settings.viewDistance = 3;
                world.SetViewRadius(3, save, jobs);
            }
            if (res.changed) {
                syncMapperFromSave();
                applyAudioSettings();
                save.SaveToDir(activeSaveDir);
            }
            if (res.backPressed) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = settingsReturnScreen;
            }
        } else if (screen == BlockScreen::Paused) {
            overlay.DrawQuad(0.0f, 0.0f, W, H, {0.03f, 0.05f, 0.09f, 0.72f});
            const float mx = W * 0.5f - 210.0f;
            const float my = H * 0.5f - 175.0f;
            forge::gameplay::UiToolkit::DrawPanelCard(
                overlay, {mx, my, 420.0f, 350.0f}, {0.06f, 0.09f, 0.14f, 0.94f},
                uiTheme.accent, 2.5f);
            DrawTextCentered(overlay, font, fontTexture.get(), W * 0.5f, my + 24.0f, 1.15f,
                             {0.96f, 0.98f, 1.0f, 1.0f}, "PAUSED");

            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {mx + 42.0f, my + 84.0f, 336.0f, 48.0f}, "RESUME GAME", 0.80f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                screen = BlockScreen::Playing;
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {mx + 42.0f, my + 148.0f, 336.0f, 44.0f}, "CRAFTING (E)", 0.74f, uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                openCraftingScreen(false);
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {mx + 42.0f, my + 208.0f, 336.0f, 44.0f}, "SETTINGS & KEYBINDS", 0.74f,
                    uiTheme)) {
                audio.PlayOneShot(audioAssets.click, forge::audio::AudioBus::UI, 0.7f);
                settingsReturnScreen = BlockScreen::Paused;
                screen = BlockScreen::Settings;
            }
            if (forge::gameplay::UiToolkit::DrawTextButton(
                    overlay, font, fontTexture.get(), uiCtx, input,
                    {mx + 42.0f, my + 268.0f, 336.0f, 44.0f}, "SAVE & MAIN MENU", 0.74f,
                    uiTheme)) {
                save.SaveToDir(activeSaveDir);
                screen = BlockScreen::Menu;
            }
        }

        const float aspect =
            static_cast<float>(swapchain->GetWidth()) /
            static_cast<float>(std::max(1U, swapchain->GetHeight()));
        const auto cam = world.BuildCamera(save, aspect);
        const auto settings = world.BuildRenderSettings(save, kIsMobile, save.timeOfDay);
        const auto& pBatch = world.ParticleBatch();

        // Deterministic screenshot triggers
        if (!menuScreenshotPath.empty() && frameCount == 3 && screen == BlockScreen::Menu) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings, pBatch,
                                overlay, menuScreenshotPath);
        }
        if (!craftScreenshotPath.empty() && frameCount == 6 && screen == BlockScreen::Crafting &&
            !craftingTableOpen) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings, pBatch,
                                overlay, craftScreenshotPath);
        }
        if (!tableScreenshotPath.empty() && frameCount == 10 && screen == BlockScreen::Crafting &&
            craftingTableOpen) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings, pBatch,
                                overlay, tableScreenshotPath);
        }
        if (!settingsScreenshotPath.empty() && frameCount == 13 &&
            screen == BlockScreen::Settings) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings, pBatch,
                                overlay, settingsScreenshotPath);
        }
        if (!sequenceDir.empty() && screen == BlockScreen::Playing && (frameCount >= 18) &&
            ((frameCount - 18) % 10 == 0)) {
            const int seqIdx = (frameCount - 18) / 10;
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings, pBatch,
                                overlay,
                                std::filesystem::path(sequenceDir) /
                                    ("bf_" + std::to_string(seqIdx) + ".png"));
        }
        if (!screenshotPath.empty() && maxFrames > 0 && frameCount == maxFrames - 1) {
            CaptureOffscreenPng(device.get(), renderer, swapchain->GetWidth(),
                                swapchain->GetHeight(), world.Registry(), cam, settings, pBatch,
                                overlay, screenshotPath);
        }

        const auto renderStart = Clock::now();
        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), world.Registry(), &cam, settings, &pBatch,
                             &overlay);
        cmd->End();
        device->Submit(cmd.get(), swapchain.get());
        const auto renderEnd = Clock::now();
        const float renderMs =
            std::chrono::duration<float, std::milli>(renderEnd - renderStart).count();

        if (!profileOutPath.empty()) {
            profileRows.push_back(ProfileRow{frameCount, fpsSmooth, updateMs, renderMs,
                                             renderer.LastDrawCalls(), renderer.LastTriangles()});
        }
        ++frameCount;
    }

    if (!profileOutPath.empty() && !profileRows.empty()) {
        std::filesystem::path pp(profileOutPath);
        if (pp.has_parent_path()) std::filesystem::create_directories(pp.parent_path());
        std::ofstream pf(pp);
        pf << "frame,fps,update_ms,render_ms,draw_calls,triangles\n";
        for (const auto& r : profileRows) {
            pf << r.frame << ',' << r.fps << ',' << r.updateMs << ',' << r.renderMs << ','
               << r.draws << ',' << r.tris << '\n';
        }
    }

    save.SaveToDir(activeSaveDir);
    device->WaitIdle();
    window.SetRelativeMouseMode(false);
    world.Shutdown();
    fontTexture.reset();
    renderer.Shutdown();
    audio.Shutdown();
    cmd.reset();
    swapchain.reset();
    device.reset();
    forge::core::Log::Shutdown();
    return 0;
}
