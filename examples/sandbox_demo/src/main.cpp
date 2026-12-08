#include "forge/assets/SceneSerializer.hpp"
#include "forge/audio/AudioEngine.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/JobSystem.hpp"
#include "forge/core/Log.hpp"
#include "forge/core/Profiler.hpp"
#include "forge/gameplay/Animation.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/physics/Physics3D.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/platform/Input.hpp"
#include "forge/platform/Window.hpp"
#include "forge/render/Renderer.hpp"
#include "forge/rhi/RhiDevice.hpp"
#include "forge/scripting/ScriptHost.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        }
    }

    forge::core::Log::Init();
    forge::platform::PlatformContext platform;
    if (!platform.IsValid()) {
        return 1;
    }

    forge::platform::Window window(
        {"Forge Engine — Physics + Audio + Particles + Skinned Char Sandbox", 1280, 720, true, true, true});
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
    renderer.Init(device.get(), swapchain->GetFormat());

    forge::core::JobSystem jobs;
    forge::physics::PhysicsWorld3D physics3d;
    physics3d.Init({0.0f, -9.81f, 0.0f});

    forge::audio::AudioEngine audio;
    if (!audio.Init(false)) {
        audio.Init(true);
    }

    const auto tmpAudioDir = std::filesystem::temp_directory_path() / "forge_sandbox_audio";
    const auto musicPath = tmpAudioDir / "sandbox_music.wav";
    const auto pingPath = tmpAudioDir / "sandbox_ping.wav";
    forge::audio::AudioEngine::SaveWavFile(
        musicPath, forge::audio::AudioEngine::GenerateSynthLoopSamples(4.0f, 48000), 48000);
    forge::audio::AudioEngine::SaveWavFile(
        pingPath, forge::audio::AudioEngine::GenerateToneSamples(523.25f, 0.5f, 48000, 0.55f),
        48000);

    audio.PlayMusic(musicPath, 0.4f, true);
    const std::uint64_t spatialHandle =
        audio.PlaySpatial(pingPath, {3.0f, 1.5f, 0.0f}, 0.85f, 1.0f, 20.0f, true, 1.0f);

    forge::scripting::LuaScriptEngine lua;
    lua.ExecuteString("forge_log('Phase 3 Sandbox Lua + Audio + Physics + Particles Active')");

    forge::ecs::Registry registry;
    const auto charModel = forge::gameplay::AnimationSystem::CreateProceduralSkinnedCharacter();
    renderer.UploadMesh("procedural:character", charModel.mesh);

    {
        auto cam = registry.Create();
        forge::math::Transform t;
        t.position = {0.0f, 3.2f, 8.5f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.3f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(cam, t);
        registry.Emplace<forge::assets::CameraComponent>(
            cam, forge::assets::CameraComponent{55.0f, 0.1f, 200.0f, true});
    }
    {
        auto light = registry.Create();
        forge::math::Transform t;
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.45f, -0.78f, -0.42f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(light, t);
        registry.Emplace<forge::assets::LightComponent>(
            light, forge::assets::LightComponent{forge::assets::LightType::Directional,
                                                 {1.0f, 0.96f, 0.9f}, 3.5f, 0.0f});
    }
    {
        auto floor = registry.Create();
        registry.Emplace<forge::math::Transform>(floor, forge::math::Transform{{0.0f, -0.5f, 0.0f}});
        registry.Emplace<forge::physics::RigidBody3DComponent>(
            floor, forge::physics::RigidBody3DComponent{forge::physics::BodyType3D::Static});
        registry.Emplace<forge::physics::BoxCollider3DComponent>(
            floor, forge::physics::BoxCollider3DComponent{{15.0f, 0.5f, 15.0f}});

        auto floorVis = registry.Create();
        registry.Emplace<forge::math::Transform>(floorVis);
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.metallic = 1.0f;
        mr.roughness = 1.0f;
        mr.uvScale = 2.0f;
        mr.castShadow = false;
        registry.Emplace<forge::assets::MeshRendererComponent>(floorVis, std::move(mr));
    }
    for (int i = 0; i < 4; ++i) {
        auto box = registry.Create();
        registry.Emplace<forge::math::Transform>(
            box, forge::math::Transform{{2.0f + static_cast<float>(i % 2) * 0.2f,
                                         1.0f + static_cast<float>(i) * 1.1f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:cube";
        mr.materialPreset = "metal_plate";
        mr.baseColor = {0.9f, 0.5f, 0.25f, 1.0f};
        registry.Emplace<forge::assets::MeshRendererComponent>(box, std::move(mr));
        registry.Emplace<forge::physics::RigidBody3DComponent>(box);
        registry.Emplace<forge::physics::BoxCollider3DComponent>(box);
    }
    {
        auto ch = registry.Create();
        registry.Emplace<forge::math::Transform>(ch, forge::math::Transform{{-1.5f, 0.0f, 0.5f}});
        registry.Emplace<forge::assets::MeshRendererComponent>(
            ch, forge::assets::MeshRendererComponent{"procedural:character"});
        forge::gameplay::SkinnedAnimatorComponent anim;
        anim.joints = charModel.joints;
        anim.clips = charModel.animations;
        registry.Emplace<forge::gameplay::SkinnedAnimatorComponent>(ch, std::move(anim));
    }
    {
        auto pe = registry.Create();
        registry.Emplace<forge::math::Transform>(pe, forge::math::Transform{{-3.0f, 0.2f, 0.0f}});
        forge::gameplay::ParticleEmitterComponent em;
        forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Fire);
        registry.Emplace<forge::gameplay::ParticleEmitterComponent>(pe, std::move(em));
    }

    forge::render::ParticleRenderBatch pBatch;
    forge::platform::InputState input;
    forge::core::FrameTimer timer;
    float accum = 0.0f;
    float elapsed = 0.0f;
    int frames = 0;

    while (window.PollEvents(input)) {
        if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
            break;
        }
        const float dt = std::min(timer.Tick(), 0.05f);
        elapsed += dt;
        accum += dt;
        constexpr float kFixedDt = 1.0f / 60.0f;
        while (accum >= kFixedDt) {
            physics3d.Step(kFixedDt, registry);
            accum -= kFixedDt;
        }
        forge::gameplay::ParticleSystem::Update(dt, registry, &jobs);
        forge::gameplay::AnimationSystem::Update(dt, registry);

        for (auto [ent, anim] :
             registry.View<forge::gameplay::SkinnedAnimatorComponent>().each()) {
            if (!anim.boneMatrices.empty()) {
                renderer.SetBoneMatrices(anim.boneMatrices);
            }
        }

        const forge::math::Vec3 beaconPos{std::cos(elapsed * 1.5f) * 4.0f, 1.5f,
                                          std::sin(elapsed * 1.5f) * 4.0f};
        audio.SetListener({0.0f, 3.2f, 8.5f}, {0.0f, -0.3f, -1.0f}, {0.0f, 1.0f, 0.0f});
        audio.UpdateSpatialSource(spatialHandle, beaconPos);

        forge::gameplay::ParticleSystem::BuildRenderBatch(registry, {0.0f, 3.2f, 8.5f}, pBatch);

        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), registry, nullptr, {}, &pBatch, nullptr);
        cmd->End();
        device->Submit(cmd.get(), swapchain.get());

        ++frames;
        if (maxFrames > 0 && frames >= maxFrames) {
            break;
        }
    }

    device->WaitIdle();
    renderer.Shutdown();
    audio.Shutdown();
    physics3d.Shutdown();
    FORGE_LOG_INFO("Phase 3 Sandbox Demo finished cleanly after {} frames", frames);
    forge::core::Log::Shutdown();
    return 0;
}
