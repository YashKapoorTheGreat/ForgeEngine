#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/Log.hpp"
#include "forge/core/Math.hpp"
#include "forge/core/Profiler.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/platform/Input.hpp"
#include "forge/platform/Window.hpp"
#include "forge/render/Renderer.hpp"
#include "forge/rhi/RhiDevice.hpp"

#include <cmath>
#include <cstdlib>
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
        {"Forge Engine — PBR Sphere Grid + IBL + CSM Demo", 1280, 720, true, true, true});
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

    forge::ecs::Registry registry;
    // Camera
    auto camEnt = registry.Create();
    {
        forge::math::Transform t;
        t.position = {0.0f, 3.8f, 9.0f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.35f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(camEnt, t);
        registry.Emplace<forge::assets::CameraComponent>(
            camEnt, forge::assets::CameraComponent{55.0f, 0.1f, 200.0f, true});
    }
    // Directional light
    {
        auto e = registry.Create();
        forge::math::Transform t;
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.45f, -0.78f, -0.42f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(e, t);
        registry.Emplace<forge::assets::LightComponent>(
            e, forge::assets::LightComponent{forge::assets::LightType::Directional,
                                             {1.0f, 0.96f, 0.9f}, 3.6f, 0.0f});
    }
    // Orbiting Point light
    auto pointLightEnt = registry.Create();
    {
        registry.Emplace<forge::math::Transform>(pointLightEnt,
                                                 forge::math::Transform{{3.0f, 2.5f, 3.0f}});
        registry.Emplace<forge::assets::LightComponent>(
            pointLightEnt, forge::assets::LightComponent{forge::assets::LightType::Point,
                                                         {0.35f, 0.78f, 1.0f}, 14.0f, 10.0f});
    }
    // Textured ground plane
    {
        auto e = registry.Create();
        registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, -0.6f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        mr.metallic = 1.0f;
        mr.roughness = 1.0f;
        mr.uvScale = 2.0f;
        mr.castShadow = false;
        registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
    }
    // 5x5 PBR Metallic / Roughness Material Sphere Grid
    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 5; ++col) {
            auto s = registry.Create();
            const float x = (static_cast<float>(col) - 2.0f) * 1.4f;
            const float y = static_cast<float>(row) * 1.25f + 0.1f;
            registry.Emplace<forge::math::Transform>(
                s, forge::math::Transform{{x, y, 0.0f}, {1, 0, 0, 0}, {0.9f, 0.9f, 0.9f}});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "procedural:sphere";
            mr.baseColor = {0.88f, 0.30f, 0.22f, 1.0f};
            mr.metallic = static_cast<float>(row) / 4.0f;
            mr.roughness = std::clamp(static_cast<float>(col) / 4.0f, 0.06f, 1.0f);
            registry.Emplace<forge::assets::MeshRendererComponent>(s, std::move(mr));
        }
    }

    forge::platform::InputState input;
    forge::core::FrameTimer timer;
    float elapsed = 0.0f;
    int frames = 0;

    while (window.PollEvents(input)) {
        if (input.IsKeyPressed(forge::platform::KeyCode::Escape)) {
            break;
        }
        const float dt = timer.Tick();
        elapsed += dt;

        registry.Get<forge::math::Transform>(pointLightEnt).position = {
            std::cos(elapsed * 1.2f) * 4.5f, 2.5f, std::sin(elapsed * 1.2f) * 4.5f};

        cmd->Begin();
        renderer.RenderScene(cmd.get(), swapchain.get(), nullptr, swapchain->GetWidth(),
                             swapchain->GetHeight(), registry);
        cmd->End();
        device->Submit(cmd.get(), swapchain.get());

        ++frames;
        if (maxFrames > 0 && frames >= maxFrames) {
            break;
        }
    }

    device->WaitIdle();
    renderer.Shutdown();
    FORGE_LOG_INFO("Phase 2 PBR Sphere Grid Demo finished cleanly after {} frames", frames);
    forge::core::Log::Shutdown();
    return 0;
}
