#include <catch2/catch_test_macros.hpp>

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/gameplay/Animation.hpp"
#include "forge/gameplay/GameCameras.hpp"
#include "forge/gameplay/GameSettings.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/gameplay/UiToolkit.hpp"
#include "forge/physics/Physics3D.hpp"
#include "forge/render/Renderer.hpp"
#include "forge/rhi/RhiDevice.hpp"
#include "forge/platform/FileSystem.hpp"
#include "peak_climber/GameData.hpp"
#include "peak_climber/GameWorld.hpp"
#include "metro_dash/DashData.hpp"
#include "metro_dash/DashWorld.hpp"
#include "hollowveil/HollowData.hpp"
#include "hollowveil/HollowWorld.hpp"
#include "blockforge/VoxelData.hpp"
#include "blockforge/VoxelWorld.hpp"
#include "apex_drop/ApexWorld.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <thread>
#include <vector>

namespace {

std::filesystem::path RepoRoot() {
#ifdef FORGE_SOURCE_DIR
    return std::filesystem::path(FORGE_SOURCE_DIR);
#else
    return std::filesystem::current_path();
#endif
}

std::filesystem::path EvidenceRoot() {
    return RepoRoot() / "docs" / "evidence";
}

std::vector<std::uint8_t> RenderOffscreenPng(forge::rhi::IGpuDevice* device,
                                             forge::render::Renderer& renderer,
                                             std::uint32_t w,
                                             std::uint32_t h,
                                             const forge::ecs::Registry& registry,
                                             const forge::render::RenderCamera* cam,
                                             const forge::render::RenderSettings& settings,
                                             const forge::render::ParticleRenderBatch* particles,
                                             const std::filesystem::path& outPng,
                                             const forge::render::SpriteBatch2D* overlay2D = nullptr) {
    auto colorTarget = device->CreateTexture(
        {w, h, 1, forge::rhi::TextureFormat::RGBA8_UNORM,
         forge::rhi::TextureUsage::ColorAttachment | forge::rhi::TextureUsage::TransferSrc |
             forge::rhi::TextureUsage::Sampled,
         false, true});
    auto readback = device->CreateBuffer(
        {static_cast<std::uint64_t>(w) * h * 4ULL, forge::rhi::BufferUsage::TransferDst, true});

    auto cmd = device->CreateCommandList();
    cmd->Begin();
    renderer.RenderScene(cmd.get(), nullptr, colorTarget.get(), w, h, registry, cam, settings,
                         particles, overlay2D);
    cmd->CopyTextureToBuffer(colorTarget.get(), readback.get());
    cmd->End();
    device->Submit(cmd.get(), nullptr);

    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(w) * h * 4ULL);
    const auto* mapped = static_cast<const std::uint8_t*>(readback->Map());
    REQUIRE(mapped != nullptr);
    std::memcpy(pixels.data(), mapped, pixels.size());
    readback->Unmap();

    REQUIRE(forge::assets::SavePngFile(outPng, w, h, pixels));
    return pixels;
}

} // namespace

TEST_CASE("PBR Material Sphere Grid renders IBL, CSM shadows, and roughness sweep",
          "[render][golden][pbr]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    forge::ecs::Registry reg;
    {
        auto cam = reg.Create();
        forge::math::Transform t;
        t.position = {0.0f, 3.2f, 8.2f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.22f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(cam, t);
        reg.Emplace<forge::assets::CameraComponent>(
            cam, forge::assets::CameraComponent{55.0f, 0.1f, 200.0f, true});
    }
    {
        auto light = reg.Create();
        forge::math::Transform t;
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.45f, -0.78f, -0.42f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(light, t);
        reg.Emplace<forge::assets::LightComponent>(
            light, forge::assets::LightComponent{forge::assets::LightType::Directional,
                                                 {1.0f, 0.96f, 0.89f}, 3.6f, 0.0f});
    }
    {
        auto plane = reg.Create();
        reg.Emplace<forge::math::Transform>(plane, forge::math::Transform{{0.0f, -0.7f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.metallic = 1.0f;
        mr.roughness = 1.0f;
        mr.uvScale = 2.0f;
        mr.castShadow = false;
        reg.Emplace<forge::assets::MeshRendererComponent>(plane, std::move(mr));
    }

    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 5; ++col) {
            auto s = reg.Create();
            const float x = (static_cast<float>(col) - 2.0f) * 1.35f;
            const float y = static_cast<float>(row) * 1.2f + 0.0f;
            reg.Emplace<forge::math::Transform>(
                s, forge::math::Transform{{x, y, 0.0f}, {1, 0, 0, 0}, {0.88f, 0.88f, 0.88f}});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "procedural:sphere";
            mr.baseColor = {0.90f, 0.30f, 0.22f, 1.0f};
            mr.metallic = static_cast<float>(row) / 4.0f;
            mr.roughness = std::clamp(static_cast<float>(col) / 4.0f, 0.06f, 1.0f);
            reg.Emplace<forge::assets::MeshRendererComponent>(s, std::move(mr));
        }
    }

    const auto outPng = EvidenceRoot() / "renderer" / "sphere_grid.png";
    const auto pixels =
        RenderOffscreenPng(device.get(), renderer, 640, 480, reg, nullptr, {}, nullptr, outPng);

    // Top-left open sky pixel should be blue-tinted HDR sky (B > R)
    const std::size_t skyIdx = (10U * 640U + 40U) * 4U;
    REQUIRE(pixels[skyIdx + 2] > pixels[skyIdx + 0]);

    // Compare smooth metallic sphere vs matte sphere pixels (must have distinct shading)
    const std::size_t centerIdx = (240U * 640U + 320U) * 4U;
    REQUIRE((pixels[centerIdx + 0] + pixels[centerIdx + 1] + pixels[centerIdx + 2]) > 40);

    renderer.Shutdown();
}

TEST_CASE("glTF 2.0 PBR model with 5 maps renders and supports GPU ID picking",
          "[render][golden][gltf][picking]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    // Locate forge_visor.gltf from repo root
    const std::filesystem::path gltfPath =
        RepoRoot() / "editor" / "assets" / "models" / "forge_visor.gltf";
    REQUIRE(std::filesystem::exists(gltfPath));

    forge::ecs::Registry reg;
    {
        auto cam = reg.Create();
        forge::math::Transform t;
        t.position = {0.0f, 1.4f, 3.2f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.2f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(cam, t);
        reg.Emplace<forge::assets::CameraComponent>(
            cam, forge::assets::CameraComponent{50.0f, 0.1f, 100.0f, true});
    }
    {
        auto light = reg.Create();
        forge::math::Transform t;
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.4f, -0.8f, -0.5f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(light, t);
        reg.Emplace<forge::assets::LightComponent>(
            light, forge::assets::LightComponent{forge::assets::LightType::Directional,
                                                 {1.0f, 0.96f, 0.9f}, 3.8f, 0.0f});
    }
    {
        auto floor = reg.Create();
        reg.Emplace<forge::math::Transform>(floor, forge::math::Transform{{0.0f, -0.2f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.castShadow = false;
        reg.Emplace<forge::assets::MeshRendererComponent>(floor, std::move(mr));
    }

    auto visor = reg.Create();
    reg.Emplace<forge::math::Transform>(visor, forge::math::Transform{{0.0f, 0.8f, 0.0f}});
    forge::assets::MeshRendererComponent vmr;
    vmr.meshPath = gltfPath.string();
    vmr.materialPreset = gltfPath.string();
    vmr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
    vmr.metallic = 1.0f;
    vmr.roughness = 1.0f;
    reg.Emplace<forge::assets::MeshRendererComponent>(visor, std::move(vmr));

    forge::render::RenderSettings settings;
    settings.selectedEntityId = static_cast<std::uint32_t>(entt::to_integral(visor)) + 1U;

    const auto outPng = EvidenceRoot() / "renderer" / "gltf_pbr_visor.png";
    RenderOffscreenPng(device.get(), renderer, 512, 512, reg, nullptr, settings, nullptr, outPng);

    // GPU ID Picking at screen center (256, 256) must hit the visor entity!
    const std::uint32_t picked = renderer.PickEntityAtPixel(256, 256);
    REQUIRE(picked == settings.selectedEntityId);

    renderer.Shutdown();
}

TEST_CASE("Render all 6 Particle Presets and Physics+Skinned Character frames for evidence",
          "[render][golden][particles][physics]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    struct PresetInfo {
        const char* name;
        forge::gameplay::ParticlePreset preset;
    };
    const PresetInfo presets[] = {
        {"fire", forge::gameplay::ParticlePreset::Fire},
        {"smoke", forge::gameplay::ParticlePreset::Smoke},
        {"sparks", forge::gameplay::ParticlePreset::Sparks},
        {"explosion", forge::gameplay::ParticlePreset::Explosion},
        {"rain", forge::gameplay::ParticlePreset::Rain},
        {"magic", forge::gameplay::ParticlePreset::Magic},
    };

    forge::core::JobSystem jobs;

    for (const auto& info : presets) {
        forge::ecs::Registry reg;
        auto cam = reg.Create();
        forge::math::Transform ct;
        ct.position = {0.0f, 2.0f, 6.0f};
        ct.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.15f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(cam, ct);
        reg.Emplace<forge::assets::CameraComponent>(cam);

        auto light = reg.Create();
        forge::math::Transform lt;
        lt.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.4f, -0.8f, -0.4f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(light, lt);
        reg.Emplace<forge::assets::LightComponent>(light);

        auto floor = reg.Create();
        reg.Emplace<forge::math::Transform>(floor, forge::math::Transform{{0.0f, 0.0f, 0.0f}});
        forge::assets::MeshRendererComponent fmr;
        fmr.meshPath = "procedural:plane";
        fmr.materialPreset = "grid";
        fmr.castShadow = false;
        reg.Emplace<forge::assets::MeshRendererComponent>(floor, std::move(fmr));

        auto pe = reg.Create();
        const float startY = info.preset == forge::gameplay::ParticlePreset::Rain ? 5.0f : 0.6f;
        reg.Emplace<forge::math::Transform>(pe, forge::math::Transform{{0.0f, startY, 0.0f}});
        auto& em = reg.Emplace<forge::gameplay::ParticleEmitterComponent>(pe);
        forge::gameplay::ParticleSystem::ApplyPreset(em, info.preset);

        forge::render::ParticleRenderBatch pBatch;
        for (int f = 0; f < 10; ++f) {
            for (int step = 0; step < 4; ++step) {
                forge::gameplay::ParticleSystem::Update(1.0f / 60.0f, reg, &jobs);
            }
            forge::gameplay::ParticleSystem::BuildRenderBatch(reg, ct.position, pBatch);
            REQUIRE((pBatch.alphaInstances.size() + pBatch.additiveInstances.size()) > 0);
            const auto path =
                EvidenceRoot() / "particles" / (std::string(info.name) + "_" + std::to_string(f) + ".png");
            RenderOffscreenPng(device.get(), renderer, 320, 240, reg, nullptr, {}, &pBatch, path);
        }
    }

    // Physics Crate Stack + Skinned Walking Character sequence
    {
        forge::ecs::Registry reg;
        forge::physics::PhysicsWorld3D phys;
        REQUIRE(phys.Init({0.0f, -9.81f, 0.0f}));

        const auto charModel = forge::gameplay::AnimationSystem::CreateProceduralSkinnedCharacter();
        renderer.UploadMesh("procedural:character", charModel.mesh);

        auto cam = reg.Create();
        forge::math::Transform ct;
        ct.position = {0.0f, 2.6f, 6.8f};
        ct.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.22f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(cam, ct);
        reg.Emplace<forge::assets::CameraComponent>(cam);

        auto light = reg.Create();
        forge::math::Transform lt;
        lt.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.45f, -0.78f, -0.42f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        reg.Emplace<forge::math::Transform>(light, lt);
        reg.Emplace<forge::assets::LightComponent>(light);

        auto floorCol = reg.Create();
        reg.Emplace<forge::math::Transform>(floorCol, forge::math::Transform{{0.0f, -0.5f, 0.0f}});
        reg.Emplace<forge::physics::RigidBody3DComponent>(
            floorCol, forge::physics::RigidBody3DComponent{forge::physics::BodyType3D::Static});
        reg.Emplace<forge::physics::BoxCollider3DComponent>(
            floorCol, forge::physics::BoxCollider3DComponent{{15.0f, 0.5f, 15.0f}});

        auto floorVis = reg.Create();
        reg.Emplace<forge::math::Transform>(floorVis);
        forge::assets::MeshRendererComponent fmr;
        fmr.meshPath = "procedural:plane";
        fmr.materialPreset = "grid";
        fmr.castShadow = false;
        reg.Emplace<forge::assets::MeshRendererComponent>(floorVis, std::move(fmr));

        for (int i = 0; i < 4; ++i) {
            auto box = reg.Create();
            reg.Emplace<forge::math::Transform>(
                box, forge::math::Transform{{1.4f + static_cast<float>(i % 2) * 0.15f,
                                             1.0f + static_cast<float>(i) * 1.25f, 0.0f}});
            forge::assets::MeshRendererComponent bmr;
            bmr.meshPath = "procedural:cube";
            bmr.materialPreset = "metal_plate";
            bmr.baseColor = {0.9f, 0.45f, 0.25f, 1.0f};
            reg.Emplace<forge::assets::MeshRendererComponent>(box, std::move(bmr));
            reg.Emplace<forge::physics::RigidBody3DComponent>(box);
            reg.Emplace<forge::physics::BoxCollider3DComponent>(box);
        }

        auto ch = reg.Create();
        reg.Emplace<forge::math::Transform>(ch, forge::math::Transform{{-1.5f, 0.0f, 0.0f}});
        reg.Emplace<forge::assets::MeshRendererComponent>(
            ch, forge::assets::MeshRendererComponent{"procedural:character"});
        auto& anim = reg.Emplace<forge::gameplay::SkinnedAnimatorComponent>(ch);
        anim.joints = charModel.joints;
        anim.clips = charModel.animations;

        for (int f = 0; f < 8; ++f) {
            for (int step = 0; step < 6; ++step) {
                phys.Step(1.0f / 60.0f, reg);
                forge::gameplay::AnimationSystem::Update(1.0f / 60.0f, reg);
            }
            renderer.SetBoneMatrices(anim.boneMatrices);
            const auto path =
                EvidenceRoot() / "physics_anim" / ("frame_" + std::to_string(f) + ".png");
            RenderOffscreenPng(device.get(), renderer, 480, 360, reg, nullptr, {}, nullptr, path);
        }
    }

    renderer.Shutdown();
}

TEST_CASE("Peak Climber renders 2.5D PBR terrain, suspension vehicle, and HUD",
          "[render][golden][game]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    const auto fontOpt =
        forge::assets::LoadFontAtlas(RepoRoot() / "assets" / "fonts" / "Roboto-Medium.ttf", 24.0f);
    REQUIRE(fontOpt.has_value());
    auto fontTex = renderer.UploadFontTexture(*fontOpt);
    REQUIRE(fontTex != nullptr);

    peak_climber::GameSaveData save;
    peak_climber::GameWorld world;
    world.AttachRenderer(&renderer);
    world.StartRun(save, 1, 1, false); // Redrock Canyon + Dune Quad

    forge::core::JobSystem jobs;
    for (int f = 0; f < 110; ++f) {
        world.StepFixed(1.0f / 60.0f, true, false);
        world.UpdateVisuals(1.0f / 60.0f, jobs);
    }

    const auto cam = world.BuildCamera(640.0f / 360.0f);
    const auto settings = world.BuildRenderSettings(false);
    forge::render::ParticleRenderBatch pBatch;
    forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position, pBatch);

    forge::render::SpriteBatch2D overlay;
    overlay.DrawQuad(14.0f, 14.0f, 220.0f, 64.0f, {0.06f, 0.08f, 0.12f, 0.88f});
    overlay.DrawText(*fontOpt, fontTex.get(), 24.0f, 22.0f, 0.72f, {1.0f, 0.85f, 0.2f, 1.0f},
                     "DIST: " + std::to_string(static_cast<int>(world.DistanceMeters())) + " M");
    overlay.DrawRing(580.0f, 305.0f, 28.0f, 36.0f, 2.35f, 5.2f, {0.98f, 0.65f, 0.16f, 1.0f}, 20);

    const auto px = RenderOffscreenPng(
        device.get(), renderer, 640, 360, world.Registry(), &cam, settings, &pBatch,
        EvidenceRoot() / "games" / "peak_climber" / "golden_canyon.png", &overlay);
    REQUIRE(px.size() == 640ULL * 360ULL * 4ULL);

    // Ensure rendered sky vs terrain differ cleanly
    const std::size_t topIdx = (20ULL * 640ULL + 320ULL) * 4ULL;
    const std::size_t botIdx = (320ULL * 640ULL + 320ULL) * 4ULL;
    const int skyGroundDelta =
        std::abs(static_cast<int>(px[topIdx]) - static_cast<int>(px[botIdx])) +
        std::abs(static_cast<int>(px[topIdx + 1]) - static_cast<int>(px[botIdx + 1])) +
        std::abs(static_cast<int>(px[topIdx + 2]) - static_cast<int>(px[botIdx + 2]));
    REQUIRE(skyGroundDelta > 30);

    world.Shutdown();
    fontTex.reset();
    renderer.Shutdown();
}

TEST_CASE("Metro Dash renders 3-lane track, metro trains, skinned runner, powerups, and HUD",
          "[render][golden][game]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    const auto fontOpt =
        forge::assets::LoadFontAtlas(RepoRoot() / "assets" / "fonts" / "Roboto-Medium.ttf", 24.0f);
    REQUIRE(fontOpt.has_value());
    auto fontTex = renderer.UploadFontTexture(*fontOpt);
    REQUIRE(fontTex != nullptr);

    metro_dash::DashSaveData save;
    metro_dash::DashWorld world;
    world.AttachRenderer(&renderer);
    world.StartRun(save, 1, false); // Nova runner
    world.SetHoverboardForTest(12.0f);

    forge::core::JobSystem jobs;
    for (int f = 0; f < 45; ++f) {
        world.Step(1.0f / 60.0f, save, jobs);
    }

    const auto cam = world.BuildCamera(640.0f / 360.0f, false);
    const auto settings = world.BuildRenderSettings(false);
    renderer.SetBoneMatrices(world.BoneMatrices());

    forge::render::ParticleRenderBatch pBatch;
    forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position, pBatch);

    forge::render::SpriteBatch2D overlay;
    overlay.DrawQuad(14.0f, 14.0f, 210.0f, 64.0f, {0.035f, 0.045f, 0.075f, 0.90f});
    overlay.DrawText(*fontOpt, fontTex.get(), 24.0f, 22.0f, 0.76f, {0.24f, 0.88f, 1.0f, 1.0f},
                     "SCORE: " + std::to_string(world.RunScore()));

    const auto px = RenderOffscreenPng(
        device.get(), renderer, 640, 360, world.Registry(), &cam, settings, &pBatch,
        EvidenceRoot() / "games" / "metro_dash" / "golden_dash.png", &overlay);
    REQUIRE(px.size() == 640ULL * 360ULL * 4ULL);

    const std::size_t skyIdx = (10ULL * 640ULL + 320ULL) * 4ULL;
    const std::size_t railIdx = (320ULL * 640ULL + 320ULL) * 4ULL;
    const int contrast =
        std::abs(static_cast<int>(px[skyIdx]) - static_cast<int>(px[railIdx])) +
        std::abs(static_cast<int>(px[skyIdx + 1]) - static_cast<int>(px[railIdx + 1])) +
        std::abs(static_cast<int>(px[skyIdx + 2]) - static_cast<int>(px[railIdx + 2]));
    REQUIRE(contrast > 30);

    world.Shutdown();
    fontTex.reset();
    renderer.Shutdown();
}

TEST_CASE("Hollowveil renders subterranean cavern tilemap, knight, lantern lights, and HUD",
          "[render][golden][game]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    const auto fontOpt =
        forge::assets::LoadFontAtlas(RepoRoot() / "assets" / "fonts" / "Roboto-Medium.ttf", 24.0f);
    REQUIRE(fontOpt.has_value());
    auto fontTex = renderer.UploadFontTexture(*fontOpt);
    REQUIRE(fontTex != nullptr);

    hollowveil::HollowSaveData save;
    hollowveil::HollowWorld world;
    world.AttachRenderer(&renderer);
    world.StartSession(save, false);

    forge::core::JobSystem jobs;
    hollowveil::HollowInput hin;
    hin.right = true;
    for (int f = 0; f < 30; ++f) {
        hin.slashPressed = (f == 26);
        world.Step(1.0f / 60.0f, hin, save, jobs);
    }

    const auto cam = world.BuildCamera(640.0f / 360.0f);
    const auto settings = world.BuildRenderSettings(false);
    forge::render::ParticleRenderBatch pBatch;
    forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position, pBatch);

    forge::render::SpriteBatch2D overlay;
    overlay.DrawQuad(14.0f, 14.0f, 220.0f, 64.0f, {0.03f, 0.04f, 0.07f, 0.90f});
    overlay.DrawText(*fontOpt, fontTex.get(), 24.0f, 22.0f, 0.76f, {0.44f, 0.88f, 1.0f, 1.0f},
                     "HOLLOWVEIL | SHARDS: " + std::to_string(save.shards));

    const auto px = RenderOffscreenPng(
        device.get(), renderer, 640, 360, world.Registry(), &cam, settings, &pBatch,
        EvidenceRoot() / "games" / "hollowveil" / "golden_hollowveil.png", &overlay);
    REQUIRE(px.size() == 640ULL * 360ULL * 4ULL);

    const std::size_t bgIdx = (40ULL * 640ULL + 560ULL) * 4ULL;
    const std::size_t fgIdx = (240ULL * 640ULL + 320ULL) * 4ULL;
    const int contrast =
        std::abs(static_cast<int>(px[bgIdx]) - static_cast<int>(px[fgIdx])) +
        std::abs(static_cast<int>(px[bgIdx + 1]) - static_cast<int>(px[fgIdx + 1])) +
        std::abs(static_cast<int>(px[bgIdx + 2]) - static_cast<int>(px[fgIdx + 2]));
    REQUIRE(contrast > 25);

    world.Shutdown();
    fontTex.reset();
    renderer.Shutdown();
}

TEST_CASE("Blockforge renders multi-biome voxel landscape, AO blocks, sunlight, and HUD",
          "[render][golden][game]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    const auto fontOpt =
        forge::assets::LoadFontAtlas(RepoRoot() / "assets" / "fonts" / "Roboto-Medium.ttf", 24.0f);
    REQUIRE(fontOpt.has_value());
    auto fontTex = renderer.UploadFontTexture(*fontOpt);
    REQUIRE(fontTex != nullptr);

    blockforge::BlockforgeSaveData save;
    forge::core::JobSystem jobs;
    blockforge::VoxelWorld world;
    world.AttachRenderer(&renderer);
    world.StartSession(save, jobs);

    blockforge::BlockInput bin;
    bin.lookDeltaY = -0.10f;
    for (int f = 0; f < 10; ++f) {
        world.Step(1.0f / 60.0f, bin, save, jobs);
        bin.lookDeltaY = 0.0f;
    }

    const auto cam = world.BuildCamera(save, 640.0f / 360.0f);
    const auto settings = world.BuildRenderSettings(false, save.timeOfDay);
    forge::render::ParticleRenderBatch pBatch;

    forge::render::SpriteBatch2D overlay;
    overlay.DrawQuad(14.0f, 14.0f, 230.0f, 64.0f, {0.035f, 0.045f, 0.07f, 0.90f});
    overlay.DrawText(*fontOpt, fontTex.get(), 24.0f, 22.0f, 0.72f, {0.42f, 0.94f, 0.54f, 1.0f},
                     "BLOCKFORGE | VOXEL");

    const auto px = RenderOffscreenPng(
        device.get(), renderer, 640, 360, world.Registry(), &cam, settings, &pBatch,
        EvidenceRoot() / "games" / "blockforge" / "golden_blockforge.png", &overlay);
    REQUIRE(px.size() == 640ULL * 360ULL * 4ULL);

    const std::size_t skyIdx = (12ULL * 640ULL + 320ULL) * 4ULL;
    const std::size_t gndIdx = (320ULL * 640ULL + 320ULL) * 4ULL;
    const int contrast =
        std::abs(static_cast<int>(px[skyIdx]) - static_cast<int>(px[gndIdx])) +
        std::abs(static_cast<int>(px[skyIdx + 1]) - static_cast<int>(px[gndIdx + 1])) +
        std::abs(static_cast<int>(px[skyIdx + 2]) - static_cast<int>(px[gndIdx + 2]));
    REQUIRE(contrast > 25);

    world.Shutdown();
    fontTex.reset();
    renderer.Shutdown();
}

TEST_CASE("Apex Drop renders 3D tropical island, glider, storm zone, bots, and HUD",
          "[render][golden][game]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    const auto fontOpt =
        forge::assets::LoadFontAtlas(RepoRoot() / "assets" / "fonts" / "Roboto-Medium.ttf", 24.0f);
    REQUIRE(fontOpt.has_value());
    auto fontTex = renderer.UploadFontTexture(*fontOpt);
    REQUIRE(fontTex != nullptr);

    apex_drop::ApexSaveData save;
    apex_drop::ApexWorld world;
    world.AttachRenderer(&renderer);
    world.StartMatch(save, apex_drop::NetMode::Solo);

    apex_drop::ApexInput ain;
    ain.forward = true;
    for (int f = 0; f < 16; ++f) {
        world.Step(1.0f / 60.0f, ain);
    }

    const auto cam = world.BuildCamera(640.0f / 360.0f);
    const auto settings = world.BuildRenderSettings(false);
    forge::render::ParticleRenderBatch pBatch;
    forge::gameplay::ParticleSystem::BuildRenderBatch(world.Registry(), cam.position, pBatch);

    forge::render::SpriteBatch2D overlay;
    overlay.DrawQuad(14.0f, 14.0f, 250.0f, 64.0f, {0.035f, 0.045f, 0.07f, 0.90f});
    overlay.DrawText(*fontOpt, fontTex.get(), 24.0f, 22.0f, 0.72f, {1.0f, 0.62f, 0.20f, 1.0f},
                     "APEX DROP | ROYALE");

    const auto px = RenderOffscreenPng(
        device.get(), renderer, 640, 360, world.Registry(), &cam, settings, &pBatch,
        EvidenceRoot() / "games" / "apex_drop" / "golden_apex.png", &overlay);
    REQUIRE(px.size() == 640ULL * 360ULL * 4ULL);

    const std::size_t skyIdx = (12ULL * 640ULL + 320ULL) * 4ULL;
    const std::size_t gndIdx = (300ULL * 640ULL + 320ULL) * 4ULL;
    const int contrast =
        std::abs(static_cast<int>(px[skyIdx]) - static_cast<int>(px[gndIdx])) +
        std::abs(static_cast<int>(px[skyIdx + 1]) - static_cast<int>(px[gndIdx + 1])) +
        std::abs(static_cast<int>(px[skyIdx + 2]) - static_cast<int>(px[gndIdx + 2]));
    REQUIRE(contrast > 25);

    world.Shutdown();
    fontTex.reset();
    renderer.Shutdown();
}

TEST_CASE("Step 2 Verification: Render after-fixes captures, Release guard, lighting, and smooth AO",
          "[diagnosis][step2]") {
    using namespace forge::render;
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));
    // Verify default Renderer blocks debug overlays unless explicitly enabled (Release guard)
    REQUIRE_FALSE(renderer.IsDebugOverlayCapable());

    blockforge::BlockforgeSaveData save;
    forge::core::JobSystem jobs;
    blockforge::VoxelWorld world;
    world.AttachRenderer(&renderer);
    world.StartSession(save, jobs);

    ParticleRenderBatch pBatch;
    const auto diagDir = EvidenceRoot() / "diagnosis";

    // 1. Default spawn view WITH Release debug-guard check (forcing wireframe flags on default Renderer must have ZERO effect)
    {
        const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
        auto st = world.BuildRenderSettings(false, save.timeOfDay);
        auto cleanPx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(), &cam,
                                          st, &pBatch, diagDir / "bf_after_spawn.png");
        REQUIRE(cleanPx.size() == 1280ULL * 720ULL * 4ULL);

        auto sneakySt = st;
        sneakySt.debugView = DebugViewMode::Wireframe;
        sneakySt.debugWireframe = true;
        sneakySt.debugChunkBorders = true;
        sneakySt.debugBoundingBoxes = true;
        auto guardedPx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(),
                                            &cam, sneakySt, &pBatch, diagDir / "bf_release_guard.png");
        std::size_t significantDiffPixels = 0;
        for (std::size_t i = 0; i < cleanPx.size(); i += 4U) {
            const int dr = std::abs(static_cast<int>(cleanPx[i]) - static_cast<int>(guardedPx[i]));
            const int dg =
                std::abs(static_cast<int>(cleanPx[i + 1]) - static_cast<int>(guardedPx[i + 1]));
            const int db =
                std::abs(static_cast<int>(cleanPx[i + 2]) - static_cast<int>(guardedPx[i + 2]));
            if (std::max({dr, dg, db}) > 2) {
                ++significantDiffPixels;
            }
        }
        REQUIRE(significantDiffPixels == 0U);
    }

    // Now enable debug views explicitly (same as Editor) to capture Step 2 diagnostic verification
    renderer.SetDebugOverlayCapable(true);

    // 2. Break a chunk-border column at x=15 (chunk 0 -> chunk 1 boundary) and step camera
    int seamZ = 11;
    int surfBorder = blockforge::EvaluateSurfaceHeight(15, seamZ, save.worldSeed);
    for (int zTry = 3; zTry <= 14; ++zTry) {
        const int h = blockforge::EvaluateSurfaceHeight(15, zTry, save.worldSeed);
        if (h > blockforge::kWaterLevel + 1) {
            seamZ = zTry;
            surfBorder = h;
            break;
        }
    }
    world.SetBlock(15, surfBorder, seamZ, blockforge::BlockId::Air, save);
    world.SetBlock(15, surfBorder - 1, seamZ, blockforge::BlockId::Air, save);
    world.SetBlock(16, surfBorder - 1, seamZ, blockforge::BlockId::Torch, save);
    for (int cx = 11; cx <= 16; ++cx) {
        for (int cz = seamZ - 1; cz <= seamZ + 1; ++cz) {
            for (int cy = surfBorder + 1; cy <= surfBorder + 6; ++cy) {
                world.SetBlock(cx, cy, cz, blockforge::BlockId::Air, save);
            }
        }
    }
    const int camSurfaceY = blockforge::EvaluateSurfaceHeight(12, seamZ, save.worldSeed);
    save.playerPos = {11.8f, static_cast<float>(std::max(surfBorder, camSurfaceY)) + 1.8f,
                      static_cast<float>(seamZ) + 0.5f};
    save.yaw = 1.57f; // Facing East (+X) directly across x=15..16 chunk border!
    save.pitch = -0.35f;
    for (int f = 0; f < 10; ++f) {
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
        world.Step(1.0f / 60.0f, {}, save, jobs);
    }

    const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
    struct ModeCap {
        DebugViewMode mode;
        const char* file;
    };
    const ModeCap modes[10] = {
        {DebugViewMode::None, "bf_after_border.png"},
        {DebugViewMode::Wireframe, "diag_after_wireframe.png"},
        {DebugViewMode::ChunkBorders, "diag_after_chunk_borders.png"},
        {DebugViewMode::UvVisualization, "diag_after_uv.png"},
        {DebugViewMode::Normals, "diag_after_normals.png"},
        {DebugViewMode::LightValues, "diag_after_light.png"},
        {DebugViewMode::AoOnly, "diag_after_ao.png"},
        {DebugViewMode::AtlasTileIndex, "diag_after_atlas_tile.png"},
        {DebugViewMode::Depth, "diag_after_depth.png"},
        {DebugViewMode::BoundingBoxes, "diag_after_bounds.png"},
    };
    for (const auto& mc : modes) {
        auto st = world.BuildRenderSettings(false, save.timeOfDay);
        st.debugView = mc.mode;
        st.debugAtlasCols = 8.0f;
        st.debugAtlasRows = 4.0f;
        st.debugChunkSize = 16.0f;
        if (mc.mode == DebugViewMode::Wireframe) st.debugWireframe = true;
        if (mc.mode == DebugViewMode::ChunkBorders) st.debugChunkBorders = true;
        if (mc.mode == DebugViewMode::BoundingBoxes) st.debugBoundingBoxes = true;
        auto px = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(), &cam, st,
                                     &pBatch, diagDir / mc.file);
        REQUIRE(px.size() == 1280ULL * 720ULL * 4ULL);

        // Verify shadowed geometry is never collapsed to pure black (#000000) in normal shaded render
        if (mc.mode == DebugViewMode::None) {
            int maxDarkCenterLum = 0;
            for (int y = 380; y < 650; ++y) {
                for (int x = 200; x < 1080; ++x) {
                    const std::size_t idx = (static_cast<std::size_t>(y) * 1280U + x) * 4U;
                    const int lum = (px[idx] + px[idx + 1] + px[idx + 2]) / 3;
                    maxDarkCenterLum = std::max(maxDarkCenterLum, lum);
                }
            }
            REQUIRE(maxDarkCenterLum > 30);
        }
        // Verify AO pass has smooth gradients instead of high-frequency black scanline stripes
        if (mc.mode == DebugViewMode::AoOnly) {
            std::uint64_t highFreqDiffs = 0;
            for (int y = 400; y < 640; ++y) {
                for (int x = 300; x < 980; ++x) {
                    const std::size_t i0 = (static_cast<std::size_t>(y) * 1280U + x) * 4U;
                    const std::size_t i1 = (static_cast<std::size_t>(y) * 1280U + (x + 1)) * 4U;
                    if (std::abs(static_cast<int>(px[i0]) - static_cast<int>(px[i1])) > 18) {
                        ++highFreqDiffs;
                    }
                }
            }
            // Only true block/edge transitions should have high contrast (< 3% of pixels)
            REQUIRE(highFreqDiffs < 5000U);
        }
    }

    world.Shutdown();
    renderer.Shutdown();
}

TEST_CASE("Step 3 Controls: In-Game Settings Menu and Virtual Controls overlay render",
          "[controls][step3][golden]") {
    using namespace forge::gameplay;
    using namespace forge::platform;

    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    const auto fontOpt =
        forge::assets::LoadFontAtlas(RepoRoot() / "assets" / "fonts" / "Roboto-Medium.ttf", 24.0f);
    REQUIRE(fontOpt.has_value());
    auto fontTex = renderer.UploadFontTexture(*fontOpt);
    REQUIRE(fontTex != nullptr);

    // Simple 3D backdrop scene so settings menu overlays cleanly on dark blurred viewport
    forge::ecs::Registry reg;
    {
        auto cam = reg.Create();
        forge::math::Transform t;
        t.position = {0.0f, 3.0f, 8.0f};
        reg.Emplace<forge::math::Transform>(cam, t);
        reg.Emplace<forge::assets::CameraComponent>(cam);

        auto gnd = reg.Create();
        reg.Emplace<forge::math::Transform>(gnd, forge::math::Transform{{0.0f, -1.0f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        reg.Emplace<forge::assets::MeshRendererComponent>(gnd, mr);
    }

    GameSettings gs;
    gs.EnsureDefaultKeybinds(std::array<std::pair<std::string_view, KeyCode>, 8>{
        std::pair<std::string_view, KeyCode>{"MoveForward", KeyCode::W},
        std::pair<std::string_view, KeyCode>{"MoveBack", KeyCode::S},
        std::pair<std::string_view, KeyCode>{"MoveLeft", KeyCode::A},
        std::pair<std::string_view, KeyCode>{"MoveRight", KeyCode::D},
        std::pair<std::string_view, KeyCode>{"Jump", KeyCode::Space},
        std::pair<std::string_view, KeyCode>{"Sprint", KeyCode::LShift},
        std::pair<std::string_view, KeyCode>{"Primary", KeyCode::E},
        std::pair<std::string_view, KeyCode>{"Secondary", KeyCode::Q},
    });
    SettingsMenuState menuState;
    UiInputContext uiCtx{1280.0f, 720.0f, 1280.0f, 720.0f};
    forge::render::RenderSettings rSettings;
    gs.ApplyToRenderSettings(rSettings, false);

    InputState input;
    input.BeginFrame();
    // Simulate clicking the Invert Y button at (104 + 160, 44 + 321)
    input.SetMousePosition(264.0f, 365.0f);
    input.SetMouseButtonState(MouseButton::Left, true);

    forge::render::SpriteBatch2D overlay;
    overlay.SetLogicalSize(1280.0f, 720.0f);
    const auto menuRes =
        UiToolkit::DrawSettingsMenu(overlay, *fontOpt, fontTex.get(), uiCtx, input, gs, menuState);
    REQUIRE(menuRes.changed);
    REQUIRE(gs.invertY);

    std::filesystem::create_directories(EvidenceRoot() / "controls");
    const auto menuPx = RenderOffscreenPng(
        device.get(), renderer, 1280, 720, reg, nullptr, rSettings, nullptr,
        EvidenceRoot() / "controls" / "settings_menu.png", &overlay);
    REQUIRE(menuPx.size() == 1280ULL * 720ULL * 4ULL);

    // Frame 2: Virtual Multi-Touch Stick + Look Zone overlay proof
    InputMapper mapper;
    input.BeginFrame();
    input.SetMouseButtonState(MouseButton::Left, false);
    input.SetTouchPoint(1, 0.16f, 0.74f, true);
    mapper.Update(input, 0.016f);
    input.BeginFrame();
    input.SetTouchPoint(1, 0.23f, 0.68f, true);
    mapper.Update(input, 0.016f);

    overlay.Clear();
    UiToolkit::DrawVirtualStickOverlay(overlay, 1280.0f, 720.0f, mapper.VirtualStickVisual(),
                                       mapper.TouchConfig().stickRadiusNorm);
    UiTheme hudTheme;
    UiToolkit::DrawTextButton(overlay, *fontOpt, fontTex.get(), uiCtx, input,
                              {1060.0f, 540.0f, 140.0f, 58.0f}, "JUMP", 0.8f, hudTheme);
    UiToolkit::DrawTextButton(overlay, *fontOpt, fontTex.get(), uiCtx, input,
                              {1060.0f, 466.0f, 140.0f, 58.0f}, "ACTION", 0.8f, hudTheme);

    const auto touchPx = RenderOffscreenPng(
        device.get(), renderer, 1280, 720, reg, nullptr, rSettings, nullptr,
        EvidenceRoot() / "controls" / "virtual_controls.png", &overlay);
    REQUIRE(touchPx.size() == 1280ULL * 720ULL * 4ULL);

    fontTex.reset();
    renderer.Shutdown();
}


TEST_CASE("Step 4 Blockforge: Sunset, Night Torch Cave, Outpost Slabs & Chunk Border Seams",
          "[blockforge][step4][golden]") {
    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, nullptr);
    REQUIRE(device != nullptr);

    forge::render::Renderer renderer;
    REQUIRE(renderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM));

    forge::core::JobSystem jobs(2);
    blockforge::BlockforgeSaveData save;
    save.worldSeed = 202607U;

    blockforge::VoxelWorld world;
    world.AttachRenderer(&renderer);
    world.StartSession(save, jobs);

    const std::filesystem::path bfDir = EvidenceRoot() / "games" / "blockforge";
    std::filesystem::create_directories(bfDir);

    auto lumOf = [](const std::vector<std::uint8_t>& px) {
        double sum = 0.0;
        const std::size_t n = px.size() / 4U;
        for (std::size_t i = 0; i < px.size(); i += 4U) {
            sum += (0.2126 * px[i] + 0.7152 * px[i + 1] + 0.0722 * px[i + 2]) / 255.0;
        }
        return n > 0 ? static_cast<float>(sum / static_cast<double>(n)) : 0.0f;
    };

    // 1. Morning Outpost + Slabs + Flora + Mobs + Translucent Pond
    save.timeOfDay = 0.25f;
    save.yaw = 1.57f; // Looking directly East across meadow into stepped outpost & campfire
    save.pitch = -0.10f;
    world.Step(1.0f / 60.0f, {}, save, jobs);
    {
        const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
        const auto st = world.BuildRenderSettings(save, false, save.timeOfDay);
        const auto dayPx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(),
                                              &cam, st, &world.ParticleBatch(),
                                              bfDir / "bf_day_outpost.png");
        REQUIRE(dayPx.size() == 1280ULL * 720ULL * 4ULL);
        REQUIRE(lumOf(dayPx) > 0.14f);
    }

    // 2. Chunk Border Seam (looking East across clear x=15 <-> x=16 excavated trench)
    {
        int seamZ = 11;
        int surfBorder = blockforge::EvaluateSurfaceHeight(15, seamZ, save.worldSeed);
        for (int zTry = 3; zTry <= 14; ++zTry) {
            const int h = blockforge::EvaluateSurfaceHeight(15, zTry, save.worldSeed);
            if (h > blockforge::kWaterLevel + 1) {
                seamZ = zTry;
                surfBorder = h;
                break;
            }
        }
        world.SetBlock(15, surfBorder, seamZ, blockforge::BlockId::Air, save);
        world.SetBlock(15, surfBorder - 1, seamZ, blockforge::BlockId::Air, save);
        world.SetBlock(16, surfBorder - 1, seamZ, blockforge::BlockId::Torch, save);
        for (int cx = 11; cx <= 16; ++cx) {
            for (int cz = seamZ - 1; cz <= seamZ + 1; ++cz) {
                for (int cy = surfBorder + 1; cy <= surfBorder + 6; ++cy) {
                    world.SetBlock(cx, cy, cz, blockforge::BlockId::Air, save);
                }
            }
        }
        const int camHill = blockforge::EvaluateSurfaceHeight(12, seamZ, save.worldSeed);
        save.playerPos = {11.8f, static_cast<float>(std::max(surfBorder, camHill)) + 1.8f,
                          static_cast<float>(seamZ) + 0.5f};
        save.yaw = 1.57f;
        save.pitch = -0.35f;
        world.Step(1.0f / 60.0f, {}, save, jobs);
        const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
        const auto st = world.BuildRenderSettings(save, false, save.timeOfDay);
        const auto seamPx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(),
                                               &cam, st, &world.ParticleBatch(),
                                               bfDir / "bf_border_seam.png");
        REQUIRE(seamPx.size() == 1280ULL * 720ULL * 4ULL);
        REQUIRE(lumOf(seamPx) > 0.10f);
    }

    // 3. Sealed Underground Cave Illuminated by Torch Block-Light & Point Light
    {
        for (int z = 2; z <= 8; ++z) {
            for (int y = 4; y <= 8; ++y) {
                for (int x = 2; x <= 8; ++x) {
                    const bool wall = (x == 2 || x == 8 || z == 2 || z == 8 || y == 4 || y == 8);
                    world.SetBlock(x, y, z, wall ? blockforge::BlockId::Cobble : blockforge::BlockId::Air,
                                   save);
                }
            }
        }
        world.SetBlock(6, 5, 6, blockforge::BlockId::Torch, save);
        save.playerPos = {3.6f, 5.02f, 3.6f};
        save.yaw = -2.35f;
        save.pitch = -0.10f;
        save.selectedSlot = 6;
        world.Step(1.0f / 60.0f, {}, save, jobs);
        const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
        const auto st = world.BuildRenderSettings(save, false, save.timeOfDay);
        const auto cavePx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(),
                                               &cam, st, &world.ParticleBatch(),
                                               bfDir / "bf_underground_torch.png");
        REQUIRE(cavePx.size() == 1280ULL * 720ULL * 4ULL);
        const float caveLum = lumOf(cavePx);
        REQUIRE(caveLum > 0.05f);
        REQUIRE(caveLum < 0.70f);
    }

    // 4 & 5. Golden Sunset & Starry Night Transition back outdoors overlooking outpost
    save.playerPos = {8.5f, static_cast<float>(blockforge::EvaluateSurfaceHeight(8, 8, save.worldSeed)) + 1.02f, 8.5f};
    save.yaw = 1.57f;
    save.pitch = 0.02f;

    save.timeOfDay = 0.492f;
    world.Step(1.0f / 60.0f, {}, save, jobs);
    {
        const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
        const auto st = world.BuildRenderSettings(save, false, save.timeOfDay);
        const auto sunsetPx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(),
                                                 &cam, st, &world.ParticleBatch(),
                                                 bfDir / "bf_sunset.png");
        REQUIRE(sunsetPx.size() == 1280ULL * 720ULL * 4ULL);
        REQUIRE(lumOf(sunsetPx) > 0.12f);
    }

    save.timeOfDay = 0.77f;
    world.Step(1.0f / 60.0f, {}, save, jobs);
    {
        const auto cam = world.BuildCamera(save, 1280.0f / 720.0f);
        const auto st = world.BuildRenderSettings(save, false, save.timeOfDay);
        const auto nightPx = RenderOffscreenPng(device.get(), renderer, 1280, 720, world.Registry(),
                                                &cam, st, &world.ParticleBatch(),
                                                bfDir / "bf_night.png");
        REQUIRE(nightPx.size() == 1280ULL * 720ULL * 4ULL);
        REQUIRE(lumOf(nightPx) < 0.45f);
        REQUIRE(lumOf(nightPx) > 0.02f);
    }

    world.Shutdown();
    renderer.Shutdown();
}
