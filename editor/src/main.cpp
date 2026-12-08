#include "EditorCore.hpp"
#include "EditorTheme.hpp"
#include "ImGuiRhiRenderer.hpp"
#include "ShowcaseScene.hpp"
#include "ViewportCamera.hpp"

#include "forge/assets/AssetImporters.hpp"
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

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <ImGuizmo.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

struct PieStateSnapshot {
    std::string sceneJson;
    std::unordered_map<std::string, forge::physics::RigidBody3DComponent> rigidBodies;
    std::unordered_map<std::string, forge::physics::BoxCollider3DComponent> boxColliders;
    std::unordered_map<std::string, forge::physics::SphereCollider3DComponent> sphereColliders;
    std::unordered_map<std::string, forge::physics::CharacterController3DComponent> charControllers;
    std::unordered_map<std::string, forge::gameplay::ParticleEmitterComponent> particles;
    std::unordered_map<std::string, forge::audio::AudioSourceComponent> audioSources;
    std::unordered_map<std::string, forge::gameplay::SkinnedAnimatorComponent> animators;
};

PieStateSnapshot CapturePieSnapshot(const forge::ecs::Registry& reg) {
    PieStateSnapshot snap;
    snap.sceneJson = forge::assets::SceneSerializer::SerializeToJson(reg);
    for (auto e : reg.Raw().view<entt::entity>()) {
        if (!reg.Has<forge::assets::TagComponent>(e)) {
            continue;
        }
        const std::string& name = reg.Get<forge::assets::TagComponent>(e).name;
        if (reg.Has<forge::physics::RigidBody3DComponent>(e)) {
            snap.rigidBodies[name] = reg.Get<forge::physics::RigidBody3DComponent>(e);
        }
        if (reg.Has<forge::physics::BoxCollider3DComponent>(e)) {
            snap.boxColliders[name] = reg.Get<forge::physics::BoxCollider3DComponent>(e);
        }
        if (reg.Has<forge::physics::SphereCollider3DComponent>(e)) {
            snap.sphereColliders[name] = reg.Get<forge::physics::SphereCollider3DComponent>(e);
        }
        if (reg.Has<forge::physics::CharacterController3DComponent>(e)) {
            snap.charControllers[name] = reg.Get<forge::physics::CharacterController3DComponent>(e);
        }
        if (reg.Has<forge::gameplay::ParticleEmitterComponent>(e)) {
            snap.particles[name] = reg.Get<forge::gameplay::ParticleEmitterComponent>(e);
        }
        if (reg.Has<forge::audio::AudioSourceComponent>(e)) {
            snap.audioSources[name] = reg.Get<forge::audio::AudioSourceComponent>(e);
        }
        if (reg.Has<forge::gameplay::SkinnedAnimatorComponent>(e)) {
            snap.animators[name] = reg.Get<forge::gameplay::SkinnedAnimatorComponent>(e);
        }
    }
    return snap;
}

void RestorePieSnapshot(const PieStateSnapshot& snap, forge::ecs::Registry& reg) {
    forge::assets::SceneSerializer::DeserializeFromJson(snap.sceneJson, reg);
    for (auto e : reg.Raw().view<entt::entity>()) {
        if (!reg.Has<forge::assets::TagComponent>(e)) {
            continue;
        }
        const std::string& name = reg.Get<forge::assets::TagComponent>(e).name;
        if (auto it = snap.rigidBodies.find(name); it != snap.rigidBodies.end()) {
            reg.Emplace<forge::physics::RigidBody3DComponent>(e, it->second);
        }
        if (auto it = snap.boxColliders.find(name); it != snap.boxColliders.end()) {
            reg.Emplace<forge::physics::BoxCollider3DComponent>(e, it->second);
        }
        if (auto it = snap.sphereColliders.find(name); it != snap.sphereColliders.end()) {
            reg.Emplace<forge::physics::SphereCollider3DComponent>(e, it->second);
        }
        if (auto it = snap.charControllers.find(name); it != snap.charControllers.end()) {
            reg.Emplace<forge::physics::CharacterController3DComponent>(e, it->second);
        }
        if (auto it = snap.particles.find(name); it != snap.particles.end()) {
            reg.Emplace<forge::gameplay::ParticleEmitterComponent>(e, it->second);
        }
        if (auto it = snap.audioSources.find(name); it != snap.audioSources.end()) {
            reg.Emplace<forge::audio::AudioSourceComponent>(e, it->second);
        }
        if (auto it = snap.animators.find(name); it != snap.animators.end()) {
            reg.Emplace<forge::gameplay::SkinnedAnimatorComponent>(e, it->second);
        }
    }
}

forge::ecs::Entity DuplicateEntity(forge::ecs::Registry& reg, forge::ecs::Entity src) {
    if (!reg.Valid(src)) {
        return forge::ecs::kNullEntity;
    }
    auto dst = reg.Create();
    if (reg.Has<forge::assets::TagComponent>(src)) {
        auto tag = reg.Get<forge::assets::TagComponent>(src);
        tag.name += "_Copy";
        reg.Emplace<forge::assets::TagComponent>(dst, std::move(tag));
    }
    if (reg.Has<forge::math::Transform>(src)) {
        auto tr = reg.Get<forge::math::Transform>(src);
        tr.position.x += 1.0f;
        reg.Emplace<forge::math::Transform>(dst, tr);
    }
    if (reg.Has<forge::assets::MeshRendererComponent>(src)) {
        reg.Emplace<forge::assets::MeshRendererComponent>(
            dst, reg.Get<forge::assets::MeshRendererComponent>(src));
    }
    if (reg.Has<forge::assets::LightComponent>(src)) {
        reg.Emplace<forge::assets::LightComponent>(dst, reg.Get<forge::assets::LightComponent>(src));
    }
    if (reg.Has<forge::assets::CameraComponent>(src)) {
        auto cam = reg.Get<forge::assets::CameraComponent>(src);
        cam.primary = false;
        reg.Emplace<forge::assets::CameraComponent>(dst, cam);
    }
    if (reg.Has<forge::gameplay::ParticleEmitterComponent>(src)) {
        reg.Emplace<forge::gameplay::ParticleEmitterComponent>(
            dst, reg.Get<forge::gameplay::ParticleEmitterComponent>(src));
    }
    if (reg.Has<forge::physics::RigidBody3DComponent>(src)) {
        auto rb = reg.Get<forge::physics::RigidBody3DComponent>(src);
        rb.runtimeBodyId = 0xFFFFFFFFu;
        reg.Emplace<forge::physics::RigidBody3DComponent>(dst, rb);
    }
    if (reg.Has<forge::physics::BoxCollider3DComponent>(src)) {
        reg.Emplace<forge::physics::BoxCollider3DComponent>(
            dst, reg.Get<forge::physics::BoxCollider3DComponent>(src));
    }
    if (reg.Has<forge::physics::SphereCollider3DComponent>(src)) {
        reg.Emplace<forge::physics::SphereCollider3DComponent>(
            dst, reg.Get<forge::physics::SphereCollider3DComponent>(src));
    }
    return dst;
}

void DeleteEntityRecursive(forge::ecs::Registry& reg, forge::ecs::Entity entity) {
    if (!reg.Valid(entity)) {
        return;
    }
    if (reg.Has<forge::assets::HierarchyComponent>(entity)) {
        const auto children = reg.Get<forge::assets::HierarchyComponent>(entity).children;
        for (auto child : children) {
            DeleteEntityRecursive(reg, child);
        }
        const auto parent = reg.Get<forge::assets::HierarchyComponent>(entity).parent;
        if (parent != forge::ecs::kNullEntity && reg.Valid(parent) &&
            reg.Has<forge::assets::HierarchyComponent>(parent)) {
            std::erase(reg.Get<forge::assets::HierarchyComponent>(parent).children, entity);
        }
    }
    reg.Destroy(entity);
}

std::filesystem::path FindAssetRoot() {
    if (std::filesystem::exists("editor/assets")) {
        return "editor/assets";
    }
    if (std::filesystem::exists("../../editor/assets")) {
        return "../../editor/assets";
    }
    const auto exeDir = forge::platform::FileSystem::GetExecutableDir();
    if (std::filesystem::exists(exeDir / "editor/assets")) {
        return exeDir / "editor/assets";
    }
    return "editor/assets";
}

void DrawHierarchyNode(forge::ecs::Registry& reg,
                       forge::ecs::Entity entity,
                       forge::ecs::Entity& selected,
                       forge::ecs::Entity& renamingEntity,
                       char* renameBuf,
                       std::size_t renameBufSize,
                       forge::editor::UndoStack& undoStack,
                       std::vector<forge::ecs::Entity>& pendingDelete) {
    if (!reg.Valid(entity)) {
        return;
    }
    const bool hasChildren = reg.Has<forge::assets::HierarchyComponent>(entity) &&
                             !reg.Get<forge::assets::HierarchyComponent>(entity).children.empty();

    ImGuiTreeNodeFlags flags =
        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
        (selected == entity ? ImGuiTreeNodeFlags_Selected : 0) |
        (!hasChildren ? ImGuiTreeNodeFlags_Leaf : 0);

    const std::string name = reg.Has<forge::assets::TagComponent>(entity)
                                 ? reg.Get<forge::assets::TagComponent>(entity).name
                                 : "Entity";
    const std::string nodeId = name + "##ent_" + std::to_string(entt::to_integral(entity));

    bool opened = false;
    if (renamingEntity == entity) {
        if (ImGui::InputText("##rename", renameBuf, renameBufSize,
                             ImGuiInputTextFlags_EnterReturnsTrue)) {
            if (reg.Has<forge::assets::TagComponent>(entity)) {
                reg.Get<forge::assets::TagComponent>(entity).name = renameBuf;
            }
            renamingEntity = forge::ecs::kNullEntity;
        }
    } else {
        opened = ImGui::TreeNodeEx(nodeId.c_str(), flags);
        if (ImGui::IsItemClicked()) {
            selected = entity;
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            renamingEntity = entity;
            std::snprintf(renameBuf, renameBufSize, "%s", name.c_str());
        }

        if (ImGui::BeginDragDropSource()) {
            const std::uint32_t rawId = static_cast<std::uint32_t>(entt::to_integral(entity));
            ImGui::SetDragDropPayload("FORGE_ENTITY", &rawId, sizeof(rawId));
            ImGui::Text("Move %s", name.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FORGE_ENTITY")) {
                const auto childRaw = *static_cast<const std::uint32_t*>(payload->Data);
                const auto childEnt = static_cast<forge::ecs::Entity>(childRaw);
                if (childEnt != entity && reg.Valid(childEnt)) {
                    const auto oldParent = reg.Has<forge::assets::HierarchyComponent>(childEnt)
                                               ? reg.Get<forge::assets::HierarchyComponent>(childEnt).parent
                                               : forge::ecs::kNullEntity;
                    undoStack.Execute(std::make_unique<forge::editor::LambdaCommand>(
                        "Reparent",
                        [&reg, childEnt, entity]() {
                            forge::assets::SetEntityParent(reg, childEnt, entity);
                        },
                        [&reg, childEnt, oldParent]() {
                            forge::assets::SetEntityParent(reg, childEnt, oldParent);
                        }));
                }
            }
            ImGui::EndDragDropTarget();
        }

        if (ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem("Duplicate")) {
                selected = DuplicateEntity(reg, entity);
            }
            if (ImGui::MenuItem("Rename")) {
                renamingEntity = entity;
                std::snprintf(renameBuf, renameBufSize, "%s", name.c_str());
            }
            if (ImGui::MenuItem("Unparent to Root")) {
                forge::assets::SetEntityParent(reg, entity, forge::ecs::kNullEntity);
            }
            if (ImGui::MenuItem("Delete")) {
                pendingDelete.push_back(entity);
            }
            ImGui::EndPopup();
        }
    }

    if (opened) {
        if (hasChildren) {
            const auto childrenCopy = reg.Get<forge::assets::HierarchyComponent>(entity).children;
            for (auto child : childrenCopy) {
                DrawHierarchyNode(reg, child, selected, renamingEntity, renameBuf, renameBufSize,
                                  undoStack, pendingDelete);
            }
        }
        ImGui::TreePop();
    }
}

void SaveTextureToPng(forge::rhi::IGpuDevice* device,
                      forge::rhi::ITexture* tex,
                      const std::filesystem::path& path) {
    if (device == nullptr || tex == nullptr) {
        return;
    }
    const std::uint32_t w = tex->GetWidth();
    const std::uint32_t h = tex->GetHeight();
    auto readback = device->CreateBuffer(
        {static_cast<std::uint64_t>(w) * h * 4ULL, forge::rhi::BufferUsage::TransferDst, true});
    auto cmd = device->CreateCommandList();
    cmd->Begin();
    cmd->CopyTextureToBuffer(tex, readback.get());
    cmd->End();
    device->Submit(cmd.get(), nullptr);

    const auto* px = static_cast<const std::uint8_t*>(readback->Map());
    if (px != nullptr) {
        std::vector<std::uint8_t> rgba(px, px + static_cast<std::size_t>(w) * h * 4ULL);
        if (tex->GetFormat() == forge::rhi::TextureFormat::BGRA8_SRGB) {
            for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
                std::swap(rgba[i], rgba[i + 2]);
            }
        }
        forge::assets::SavePngFile(path, w, h, rgba);
        readback->Unmap();
        FORGE_LOG_INFO("Saved screenshot to {}", path.string());
    }
}

} // namespace

int main(int argc, char* argv[]) {
    int maxFrames = -1;
    std::filesystem::path screenshotUiPath;
    std::filesystem::path screenshotVpPath;
    bool scriptDemo = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            maxFrames = std::atoi(argv[++i]);
        } else if (arg == "--screenshot-ui" && i + 1 < argc) {
            screenshotUiPath = argv[++i];
        } else if (arg == "--screenshot-vp" && i + 1 < argc) {
            screenshotVpPath = argv[++i];
        } else if (arg == "--script-demo") {
            scriptDemo = true;
        }
    }

    const auto assetRoot = FindAssetRoot();
    forge::core::Log::Init();
    FORGE_LOG_INFO("Forge Editor starting (assets: {})", assetRoot.string());

    forge::platform::PlatformContext platform;
    if (!platform.IsValid()) {
        return 1;
    }

    forge::platform::Window window({"Forge Engine Editor — v0.2.0", 1440, 900, true, true, true});
    if (!window.IsValid()) {
        return 1;
    }

    auto device = forge::rhi::CreateGpuDevice(forge::rhi::BackendType::Vulkan, &window);
    if (!device) {
        return 1;
    }
    auto swapchain = device->CreateSwapchain(&window);
    auto cmd = device->CreateCommandList();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    const std::string iniPath = (assetRoot / "editor_layout.ini").string();
    io.IniFilename = iniPath.c_str();

    ImFont* uiFont = nullptr;
    ImFont* monoFont = nullptr;
    forge::editor::LoadForgeEditorFonts(assetRoot, uiFont, monoFont);
    forge::editor::ApplyForgeDarkTheme();

    ImGui_ImplSDL3_InitForOther(static_cast<SDL_Window*>(window.GetNativeHandle()));
    window.SetRawEventCallback([](const void* ev) {
        ImGui_ImplSDL3_ProcessEvent(static_cast<const SDL_Event*>(ev));
    });

    forge::editor::ImGuiRhiRenderer imguiRhi;
    if (!imguiRhi.Init(device.get(), swapchain->GetFormat())) {
        FORGE_LOG_CRITICAL("ImGuiRhiRenderer Init failed");
        return 1;
    }

    forge::render::Renderer sceneRenderer;
    sceneRenderer.Init(device.get(), forge::rhi::TextureFormat::RGBA8_UNORM);
    sceneRenderer.SetDebugOverlayCapable(true);

    std::uint32_t vpWidth = 960;
    std::uint32_t vpHeight = 540;
    auto makeViewportTex = [&](std::uint32_t w, std::uint32_t h) {
        return device->CreateTexture(
            {w, h, 1, forge::rhi::TextureFormat::RGBA8_UNORM,
             forge::rhi::TextureUsage::ColorAttachment | forge::rhi::TextureUsage::Sampled |
                 forge::rhi::TextureUsage::TransferSrc,
             false, true});
    };
    auto viewportTex = makeViewportTex(vpWidth, vpHeight);

    std::unique_ptr<forge::rhi::ITexture> uiCaptureTex;
    if (!screenshotUiPath.empty()) {
        uiCaptureTex = device->CreateTexture(
            {swapchain->GetWidth(), swapchain->GetHeight(), 1, swapchain->GetFormat(),
             forge::rhi::TextureUsage::ColorAttachment | forge::rhi::TextureUsage::Sampled |
                 forge::rhi::TextureUsage::TransferSrc,
             false, true});
    }

    forge::core::JobSystem jobs;
    forge::physics::PhysicsWorld3D physics3d;
    physics3d.Init({0.0f, -9.81f, 0.0f});

    forge::audio::AudioEngine audio;
    const bool audioReady = audio.Init(false);
    if (!audioReady) {
        FORGE_LOG_WARN("Live audio device unavailable; falling back to offline audio mixer");
        audio.Init(true);
    }

    forge::ecs::Registry registry;
    forge::editor::ShowcaseHandles showcase;
    forge::editor::PopulateShowcaseScene(registry, sceneRenderer, assetRoot, showcase);

    std::vector<float> beaconWavePreview =
        forge::audio::AudioEngine::LoadWaveformPreview(showcase.pingWavPath, 96);
    std::vector<float> musicWavePreview =
        forge::audio::AudioEngine::LoadWaveformPreview(showcase.musicWavPath, 96);

    forge::editor::ViewportCamera vpCamera;
    forge::render::RenderSettings renderSettings;
    forge::render::ParticleRenderBatch particleBatch;

    forge::ecs::Entity selectedEntity = showcase.heroEntity;
    forge::ecs::Entity renamingEntity = forge::ecs::kNullEntity;
    char renameBuf[128]{};

    ImGuizmo::OPERATION gizmoOp = ImGuizmo::TRANSLATE;
    ImGuizmo::MODE gizmoMode = ImGuizmo::WORLD;
    bool useSnap = false;
    float snapValues[3] = {0.25f, 15.0f, 0.1f};
    bool wasGizmoUsing = false;
    forge::math::Transform gizmoStartTransform;

    forge::editor::UndoStack undoStack;
    forge::editor::TilemapData tilemap(12, 8, 24.0f);
    forge::editor::ProfilerHistory profiler;

    enum class PlayState { Edit = 0, Playing, Paused };
    PlayState playState = PlayState::Edit;
    PieStateSnapshot pieSnapshot;
    float simElapsed = 0.0f;
    float physicsAccum = 0.0f;

    std::filesystem::path browserDir = assetRoot;
    int selectedTileId = 1;
    int exportTargetIdx = 0;
    std::string exportStatus;
    bool dockInitialized = false;
    bool showGridStats = true;
    int consoleFilter = 0;

    auto startPie = [&]() {
        if (playState == PlayState::Edit) {
            pieSnapshot = CapturePieSnapshot(registry);
            physics3d.Reset(registry, {0.0f, -9.81f, 0.0f});
            simElapsed = 0.0f;
            if (audio.IsInitialized()) {
                audio.PlayMusic(showcase.musicWavPath, 0.45f, true);
                for (auto [ent, tr, src] :
                     registry.View<forge::math::Transform, forge::audio::AudioSourceComponent>()
                         .each()) {
                    src.runtimeHandle = audio.PlaySpatial(src.filePath, tr.position, src.volume,
                                                          src.minDistance, src.maxDistance,
                                                          src.looping, src.dopplerFactor);
                    src.playing = true;
                    src.lastPosition = tr.position;
                }
            }
        }
        playState = PlayState::Playing;
    };

    auto stopPie = [&]() {
        if (playState != PlayState::Edit) {
            audio.StopMusic();
            for (auto [ent, src] : registry.View<forge::audio::AudioSourceComponent>().each()) {
                audio.StopSource(src.runtimeHandle);
                src.runtimeHandle = 0;
                src.playing = false;
            }
            RestorePieSnapshot(pieSnapshot, registry);
            physics3d.Reset(registry, {0.0f, -9.81f, 0.0f});
            selectedEntity = forge::ecs::kNullEntity;
            for (auto e : registry.Raw().view<forge::assets::TagComponent>()) {
                if (registry.Get<forge::assets::TagComponent>(e).name == "ForgeVisor_glTF") {
                    selectedEntity = e;
                    break;
                }
            }
            playState = PlayState::Edit;
        }
    };

    forge::platform::InputState input;
    forge::core::FrameTimer timer;
    int frames = 0;
    ImVec2 vpScreenMin{0.0f, 0.0f};
    ImVec2 vpScreenSize{960.0f, 540.0f};
    bool vpHovered = false;

    while (window.PollEvents(input)) {
        const float rawDt = timer.Tick();
        const float dt = std::min(rawDt, 0.05f);
        profiler.PushFrameMs(rawDt * 1000.0f);

        // Scripted inspection mode: drives orbit camera, gizmo mode, PIE, and particles
        if (scriptDemo) {
            if (frames == 2) {
                vpCamera.OrbitDelta(25.0f, -5.0f);
                vpCamera.Snap();
            } else if (frames == 4) {
                startPie();
            } else if (frames > 4 && frames < 20) {
                vpCamera.OrbitDelta(3.0f, 0.0f);
            }
        }

        // Viewport Camera Navigation (Fly RMB+WASD, Orbit Alt+LMB, Pan MMB, Focus F)
        if (vpHovered && !ImGuizmo::IsUsing()) {
            const bool altDown =
                input.IsKeyDown(forge::platform::KeyCode::LAlt) ||
                input.IsKeyDown(forge::platform::KeyCode::RAlt);
            const bool rmbDown = input.IsMouseDown(forge::platform::MouseButton::Right);
            const bool mmbDown = input.IsMouseDown(forge::platform::MouseButton::Middle);
            const bool lmbDown = input.IsMouseDown(forge::platform::MouseButton::Left);

            if (rmbDown) {
                vpCamera.OrbitDelta(input.MouseDeltaX(), input.MouseDeltaY());
                float fwd = 0.0f;
                float right = 0.0f;
                float up = 0.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::W)) fwd += 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::S)) fwd -= 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::D)) right += 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::A)) right -= 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::E)) up += 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::Q)) up -= 1.0f;
                vpCamera.FlyMove(fwd, right, up, dt);
                if (std::abs(input.WheelDeltaY()) > 0.01f) {
                    vpCamera.flySpeed =
                        std::clamp(vpCamera.flySpeed + input.WheelDeltaY() * 1.5f, 1.0f, 40.0f);
                }
            } else if (altDown && lmbDown) {
                vpCamera.OrbitDelta(input.MouseDeltaX(), input.MouseDeltaY());
            } else if (mmbDown) {
                vpCamera.PanDelta(input.MouseDeltaX(), input.MouseDeltaY());
            } else if (std::abs(input.WheelDeltaY()) > 0.01f) {
                vpCamera.ZoomDelta(input.WheelDeltaY());
            }

            if (!rmbDown) {
                if (input.IsKeyPressed(forge::platform::KeyCode::W)) gizmoOp = ImGuizmo::TRANSLATE;
                if (input.IsKeyPressed(forge::platform::KeyCode::E)) gizmoOp = ImGuizmo::ROTATE;
                if (input.IsKeyPressed(forge::platform::KeyCode::R)) gizmoOp = ImGuizmo::SCALE;
                if (input.IsKeyPressed(forge::platform::KeyCode::X)) {
                    gizmoMode =
                        (gizmoMode == ImGuizmo::WORLD) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
                }
                if (input.IsKeyPressed(forge::platform::KeyCode::F) &&
                    registry.Valid(selectedEntity)) {
                    const forge::math::Mat4 wm =
                        forge::assets::ComputeWorldMatrix(registry, selectedEntity);
                    vpCamera.FocusOn(forge::math::Vec3(wm[3]), 1.6f);
                }
            }

            // Viewport GPU ID Click Picking
            if (input.IsMousePressed(forge::platform::MouseButton::Left) && !altDown &&
                !ImGuizmo::IsOver()) {
                const float relX = input.MouseX() - vpScreenMin.x;
                const float relY = input.MouseY() - vpScreenMin.y;
                if (relX >= 0.0f && relY >= 0.0f && relX < vpScreenSize.x &&
                    relY < vpScreenSize.y) {
                    const std::uint32_t px = static_cast<std::uint32_t>(
                        relX * (static_cast<float>(vpWidth) / std::max(1.0f, vpScreenSize.x)));
                    const std::uint32_t py = static_cast<std::uint32_t>(
                        relY * (static_cast<float>(vpHeight) / std::max(1.0f, vpScreenSize.y)));
                    const std::uint32_t pickedId = sceneRenderer.PickEntityAtPixel(px, py);
                    if (pickedId > 0) {
                        const auto candidate = static_cast<forge::ecs::Entity>(pickedId - 1U);
                        if (registry.Valid(candidate)) {
                            selectedEntity = candidate;
                        }
                    } else {
                        selectedEntity = forge::ecs::kNullEntity;
                    }
                }
            }
        }

        // Ctrl+Z / Ctrl+Y / Ctrl+D shortcuts
        const bool ctrlDown = input.IsKeyDown(forge::platform::KeyCode::LCtrl) ||
                              input.IsKeyDown(forge::platform::KeyCode::RCtrl);
        if (ctrlDown && input.IsKeyPressed(forge::platform::KeyCode::Z)) {
            undoStack.Undo();
        }
        if (ctrlDown && input.IsKeyPressed(forge::platform::KeyCode::Y)) {
            undoStack.Redo();
        }
        if (ctrlDown && input.IsKeyPressed(forge::platform::KeyCode::D) &&
            registry.Valid(selectedEntity)) {
            selectedEntity = DuplicateEntity(registry, selectedEntity);
        }

        vpCamera.Update(dt);

        // Simulation step: particles & animation preview in Edit or Play; Physics + Audio in Play
        if (playState == PlayState::Playing) {
            simElapsed += dt;
            physicsAccum += dt;
            constexpr float kFixedDt = 1.0f / 60.0f;

            // Character controller input (Arrow keys / IJKL + Space)
            for (auto [ent, cc] :
                 registry.View<forge::physics::CharacterController3DComponent>().each()) {
                forge::math::Vec3 move{0.0f};
                if (input.IsKeyDown(forge::platform::KeyCode::Up) ||
                    input.IsKeyDown(forge::platform::KeyCode::I))
                    move.z -= 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::Down) ||
                    input.IsKeyDown(forge::platform::KeyCode::K))
                    move.z += 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::Left) ||
                    input.IsKeyDown(forge::platform::KeyCode::J))
                    move.x -= 1.0f;
                if (input.IsKeyDown(forge::platform::KeyCode::Right) ||
                    input.IsKeyDown(forge::platform::KeyCode::L))
                    move.x += 1.0f;
                cc.moveInput = glm::length(move) > 0.01f ? glm::normalize(move) : move;
                if (input.IsKeyPressed(forge::platform::KeyCode::Space)) {
                    cc.jumpRequested = true;
                }
            }

            while (physicsAccum >= kFixedDt) {
                physics3d.Step(kFixedDt, registry);
                physicsAccum -= kFixedDt;
            }

            // Orbit 3D audio beacon & hero visor
            for (auto e : registry.Raw().view<forge::assets::TagComponent>()) {
                const auto& tag = registry.Get<forge::assets::TagComponent>(e).name;
                if (tag == "ForgeVisor_glTF" && registry.Has<forge::math::Transform>(e)) {
                    registry.Get<forge::math::Transform>(e).rotation =
                        glm::angleAxis(simElapsed * 0.7f, forge::math::Vec3(0.0f, 1.0f, 0.0f));
                } else if (tag == "AudioBeacon_3D" && registry.Has<forge::math::Transform>(e)) {
                    auto& tr = registry.Get<forge::math::Transform>(e);
                    tr.position = {std::cos(simElapsed * 1.4f) * 3.8f, 1.5f,
                                   std::sin(simElapsed * 1.4f) * 3.8f};
                }
            }

            // Update audio listener & spatial sources with Doppler velocity
            const auto camData = vpCamera.ToRenderCamera(vpWidth, vpHeight);
            const forge::math::Vec3 camFwd =
                glm::normalize(vpCamera.currentTarget - vpCamera.currentPosition);
            audio.SetListener(camData.position, camFwd, {0.0f, 1.0f, 0.0f});
            for (auto [ent, tr, src] :
                 registry.View<forge::math::Transform, forge::audio::AudioSourceComponent>()
                     .each()) {
                if (src.playing && src.runtimeHandle != 0) {
                    const forge::math::Vec3 vel = (tr.position - src.lastPosition) / std::max(dt, 0.001f);
                    audio.UpdateSpatialSource(src.runtimeHandle, tr.position, vel);
                    src.lastPosition = tr.position;
                }
            }
        }

        if (playState != PlayState::Paused) {
            forge::gameplay::ParticleSystem::Update(dt, registry, &jobs);
            forge::gameplay::AnimationSystem::Update(dt, registry);
        }

        // Upload skinned character bone palette if present
        for (auto [ent, anim] :
             registry.View<forge::gameplay::SkinnedAnimatorComponent>().each()) {
            if (!anim.boneMatrices.empty()) {
                sceneRenderer.SetBoneMatrices(anim.boneMatrices);
                break;
            }
        }

        forge::gameplay::ParticleSystem::BuildRenderBatch(registry, vpCamera.currentPosition,
                                                          particleBatch);

        // Start ImGui Frame
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();

        const ImGuiID dockId = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
        if (!dockInitialized) {
            forge::editor::BuildDefaultEditorDockLayout(dockId);
            dockInitialized = true;
        }

        // Main Menu Bar
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("New Showcase Scene")) {
                    stopPie();
                    forge::editor::PopulateShowcaseScene(registry, sceneRenderer, assetRoot,
                                                         showcase);
                    selectedEntity = showcase.heroEntity;
                    undoStack.Clear();
                }
                if (ImGui::MenuItem("Save Scene")) {
                    forge::assets::SceneSerializer::SaveToFile(
                        assetRoot / "scenes" / "showcase.fscene.json", registry);
                    FORGE_LOG_INFO("Saved showcase.fscene.json");
                }
                if (ImGui::MenuItem("Load Scene")) {
                    stopPie();
                    forge::assets::SceneSerializer::LoadFromFile(
                        assetRoot / "scenes" / "showcase.fscene.json", registry);
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Edit")) {
                if (ImGui::MenuItem("Undo", "Ctrl+Z", false, undoStack.CanUndo())) {
                    undoStack.Undo();
                }
                if (ImGui::MenuItem("Redo", "Ctrl+Y", false, undoStack.CanRedo())) {
                    undoStack.Redo();
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("View")) {
                ImGui::Checkbox("Stats Overlay", &showGridStats);
                ImGui::Checkbox("Shadows", &renderSettings.enableShadows);
                ImGui::Checkbox("SSAO", &renderSettings.enableSsao);
                ImGui::Checkbox("Bloom", &renderSettings.enableBloom);
                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (playState == PlayState::Edit) {
                if (ImGui::Button("  Play  ")) {
                    startPie();
                }
            } else {
                if (ImGui::Button(playState == PlayState::Playing ? " Pause " : " Resume ")) {
                    playState =
                        (playState == PlayState::Playing) ? PlayState::Paused : PlayState::Playing;
                }
                ImGui::SameLine();
                if (ImGui::Button("  Stop  ")) {
                    stopPie();
                }
            }
            ImGui::EndMainMenuBar();
        }

        // 1. Scene Hierarchy Panel
        ImGui::Begin("Scene Hierarchy");
        if (ImGui::Button("+ Add")) {
            ImGui::OpenPopup("AddEntityPopup");
        }
        ImGui::SameLine();
        if (ImGui::Button("Duplicate") && registry.Valid(selectedEntity)) {
            selectedEntity = DuplicateEntity(registry, selectedEntity);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete") && registry.Valid(selectedEntity)) {
            DeleteEntityRecursive(registry, selectedEntity);
            selectedEntity = forge::ecs::kNullEntity;
        }

        if (ImGui::BeginPopup("AddEntityPopup")) {
            auto spawnMesh = [&](const char* name, const char* mesh, const char* mat) {
                auto e = registry.Create();
                registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{name});
                registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, 1.0f, 0.0f}});
                forge::assets::MeshRendererComponent mr;
                mr.meshPath = mesh;
                mr.materialPreset = mat;
                registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
                selectedEntity = e;
            };
            if (ImGui::MenuItem("PBR Cube")) spawnMesh("Cube", "procedural:cube", "metal_plate");
            if (ImGui::MenuItem("PBR Sphere")) spawnMesh("Sphere", "procedural:sphere", "default");
            if (ImGui::MenuItem("Physics Crate")) {
                spawnMesh("PhysicsCrate", "procedural:cube", "metal_plate");
                registry.Emplace<forge::physics::RigidBody3DComponent>(selectedEntity);
                registry.Emplace<forge::physics::BoxCollider3DComponent>(selectedEntity);
            }
            if (ImGui::MenuItem("Point Light")) {
                auto e = registry.Create();
                registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"PointLight"});
                registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, 2.5f, 0.0f}});
                registry.Emplace<forge::assets::LightComponent>(
                    e, forge::assets::LightComponent{forge::assets::LightType::Point, {1, 0.8f, 0.5f}, 10.0f, 10.0f});
                selectedEntity = e;
            }
            if (ImGui::MenuItem("Particle Emitter")) {
                auto e = registry.Create();
                registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"Particles"});
                registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, 0.5f, 0.0f}});
                forge::gameplay::ParticleEmitterComponent pem;
                forge::gameplay::ParticleSystem::ApplyPreset(pem, forge::gameplay::ParticlePreset::Magic);
                registry.Emplace<forge::gameplay::ParticleEmitterComponent>(e, std::move(pem));
                selectedEntity = e;
            }
            ImGui::EndPopup();
        }
        ImGui::Separator();

        std::vector<forge::ecs::Entity> pendingDelete;
        for (auto e : registry.Raw().view<entt::entity>()) {
            const bool isRoot = !registry.Has<forge::assets::HierarchyComponent>(e) ||
                                registry.Get<forge::assets::HierarchyComponent>(e).parent ==
                                    forge::ecs::kNullEntity;
            if (isRoot) {
                DrawHierarchyNode(registry, e, selectedEntity, renamingEntity, renameBuf,
                                  sizeof(renameBuf), undoStack, pendingDelete);
            }
        }
        for (auto d : pendingDelete) {
            DeleteEntityRecursive(registry, d);
            if (selectedEntity == d) {
                selectedEntity = forge::ecs::kNullEntity;
            }
        }

        // Drop zone at bottom of Hierarchy to unparent to root
        ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, 24.0f));
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FORGE_ENTITY")) {
                const auto childEnt =
                    static_cast<forge::ecs::Entity>(*static_cast<const std::uint32_t*>(payload->Data));
                forge::assets::SetEntityParent(registry, childEnt, forge::ecs::kNullEntity);
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::End();

        // 2. Inspector Panel
        ImGui::Begin("Inspector");
        if (registry.Valid(selectedEntity)) {
            if (registry.Has<forge::assets::TagComponent>(selectedEntity)) {
                auto& tag = registry.Get<forge::assets::TagComponent>(selectedEntity);
                char buf[128]{};
                std::snprintf(buf, sizeof(buf), "%s", tag.name.c_str());
                if (ImGui::InputText("Name", buf, sizeof(buf))) {
                    tag.name = buf;
                }
            }

            if (registry.Has<forge::math::Transform>(selectedEntity) &&
                ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& tr = registry.Get<forge::math::Transform>(selectedEntity);
                ImGui::DragFloat3("Position", &tr.position.x, 0.05f);
                forge::math::Vec3 eulerDeg = glm::degrees(glm::eulerAngles(tr.rotation));
                if (ImGui::DragFloat3("Rotation", &eulerDeg.x, 0.5f)) {
                    tr.rotation = glm::quat(glm::radians(eulerDeg));
                }
                ImGui::DragFloat3("Scale", &tr.scale.x, 0.05f, 0.01f, 50.0f);
            }

            if (registry.Has<forge::assets::MeshRendererComponent>(selectedEntity) &&
                ImGui::CollapsingHeader("Mesh & PBR Material", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& mr = registry.Get<forge::assets::MeshRendererComponent>(selectedEntity);
                const char* presets[] = {"default", "grid", "metal_plate", "glTF / custom"};
                int pIdx = mr.materialPreset == "grid"
                               ? 1
                               : (mr.materialPreset == "metal_plate"
                                      ? 2
                                      : (mr.materialPreset == "default" || mr.materialPreset.empty() ? 0 : 3));
                if (ImGui::Combo("Material Preset", &pIdx, presets, 4) && pIdx < 3) {
                    mr.materialPreset = presets[pIdx];
                }
                ImGui::ColorEdit4("Base Color", &mr.baseColor.x);
                ImGui::ColorEdit3("Emissive", &mr.emissiveColor.x);
                ImGui::SliderFloat("Metallic", &mr.metallic, 0.0f, 1.0f);
                ImGui::SliderFloat("Roughness", &mr.roughness, 0.04f, 1.0f);
                ImGui::SliderFloat("AO Strength", &mr.aoStrength, 0.0f, 1.0f);
                ImGui::DragFloat("UV Scale", &mr.uvScale, 0.05f, 0.1f, 16.0f);
                ImGui::Checkbox("Cast Shadow", &mr.castShadow);
            }

            if (registry.Has<forge::assets::LightComponent>(selectedEntity) &&
                ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& l = registry.Get<forge::assets::LightComponent>(selectedEntity);
                const char* ltypes[] = {"Directional", "Point", "Spot"};
                int lt = static_cast<int>(l.type);
                if (ImGui::Combo("Type", &lt, ltypes, 3)) {
                    l.type = static_cast<forge::assets::LightType>(lt);
                }
                ImGui::ColorEdit3("Light Color", &l.color.x);
                ImGui::DragFloat("Intensity", &l.intensity, 0.1f, 0.0f, 100.0f);
                ImGui::DragFloat("Range", &l.range, 0.2f, 0.5f, 100.0f);
                if (l.type == forge::assets::LightType::Spot) {
                    ImGui::SliderFloat("Inner Cone", &l.innerConeDeg, 1.0f, 60.0f);
                    ImGui::SliderFloat("Outer Cone", &l.outerConeDeg, l.innerConeDeg, 85.0f);
                }
            }

            if (registry.Has<forge::gameplay::ParticleEmitterComponent>(selectedEntity) &&
                ImGui::CollapsingHeader("Particle System (100k+)", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& em = registry.Get<forge::gameplay::ParticleEmitterComponent>(selectedEntity);
                ImGui::Text("Active Particles: %zu", em.particles.size());
                if (ImGui::Button("Fire")) forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Fire);
                ImGui::SameLine();
                if (ImGui::Button("Smoke")) forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Smoke);
                ImGui::SameLine();
                if (ImGui::Button("Sparks")) forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Sparks);
                if (ImGui::Button("Explosion")) forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Explosion);
                ImGui::SameLine();
                if (ImGui::Button("Rain")) forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Rain);
                ImGui::SameLine();
                if (ImGui::Button("Magic")) forge::gameplay::ParticleSystem::ApplyPreset(em, forge::gameplay::ParticlePreset::Magic);

                ImGui::Checkbox("Emitting", &em.emitting);
                ImGui::DragFloat("Rate / Sec", &em.ratePerSec, 5.0f, 0.0f, 80000.0f);
                ImGui::DragFloat("Start Size", &em.startSize, 0.02f, 0.02f, 5.0f);
                ImGui::DragFloat3("Gravity", &em.gravity.x, 0.1f);
                ImGui::SliderFloat("Turbulence", &em.turbulenceStrength, 0.0f, 8.0f);
                ImGui::Checkbox("Ground Collision", &em.collideWithGround);
                ImGui::Checkbox("Trails", &em.enableTrails);
                ImGui::Checkbox("Sub-Emitter Burst", &em.subEmitterOnDeath);

                if (em.sizeCurve.size() >= 2) {
                    std::vector<float> curveVals(24);
                    for (int i = 0; i < 24; ++i) {
                        const float t = static_cast<float>(i) / 23.0f;
                        curveVals[static_cast<std::size_t>(i)] =
                            em.sizeCurve.front().value * (1.0f - t) + em.sizeCurve.back().value * t;
                    }
                    ImGui::PlotLines("Size Curve", curveVals.data(), 24, 0, nullptr, 0.0f, 2.5f,
                                     ImVec2(0, 40));
                    ImGui::SliderFloat("Size Start", &em.sizeCurve.front().value, 0.0f, 3.0f);
                    ImGui::SliderFloat("Size End", &em.sizeCurve.back().value, 0.0f, 3.0f);
                }
                if (!em.colorGradient.empty()) {
                    ImGui::ColorEdit4("Gradient Start", &em.colorGradient.front().color.x);
                    ImGui::ColorEdit4("Gradient End", &em.colorGradient.back().color.x);
                }
            }

            if (registry.Has<forge::audio::AudioSourceComponent>(selectedEntity) &&
                ImGui::CollapsingHeader("Audio Source", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& src = registry.Get<forge::audio::AudioSourceComponent>(selectedEntity);
                ImGui::Text("File: %s", std::filesystem::path(src.filePath).filename().string().c_str());
                if (!beaconWavePreview.empty()) {
                    ImGui::PlotHistogram("Waveform", beaconWavePreview.data(),
                                         static_cast<int>(beaconWavePreview.size()), 0, nullptr,
                                         0.0f, 1.0f, ImVec2(0, 48));
                }
                if (ImGui::Button("Play Sound")) {
                    audio.PlayOneShot(src.filePath, src.bus, src.volume);
                }
                ImGui::SliderFloat("Volume", &src.volume, 0.0f, 1.5f);
                ImGui::Checkbox("3D Spatial", &src.spatial);
                ImGui::DragFloat("Min Distance", &src.minDistance, 0.1f, 0.1f, 20.0f);
                ImGui::DragFloat("Max Distance", &src.maxDistance, 0.5f, 1.0f, 100.0f);
                ImGui::SliderFloat("Doppler", &src.dopplerFactor, 0.0f, 3.0f);
            }

            if (registry.Has<forge::gameplay::SkinnedAnimatorComponent>(selectedEntity) &&
                ImGui::CollapsingHeader("Skinned Animator", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& anim = registry.Get<forge::gameplay::SkinnedAnimatorComponent>(selectedEntity);
                ImGui::Checkbox("Playing", &anim.playing);
                ImGui::SliderFloat("Speed", &anim.speed, 0.0f, 3.0f);
                ImGui::Text("Joints: %zu | Clips: %zu", anim.joints.size(), anim.clips.size());
            }

            ImGui::Separator();
            if (ImGui::Button("Save As Prefab")) {
                const auto pPath = assetRoot / "prefabs" / "entity.fprefab.json";
                forge::editor::PrefabSerializer::SaveEntityPrefab(pPath, registry, selectedEntity);
                FORGE_LOG_INFO("Saved prefab to {}", pPath.string());
            }
        } else {
            ImGui::TextDisabled("Click an object in Viewport or Hierarchy to inspect.");
        }
        ImGui::End();

        // 3. Asset Browser Panel (directory nav + drag/drop)
        ImGui::Begin("Asset Browser");
        if (ImGui::Button("Up") && browserDir.has_parent_path()) {
            browserDir = browserDir.parent_path();
        }
        ImGui::SameLine();
        ImGui::Text("Path: %s", browserDir.string().c_str());
        ImGui::Separator();

        if (std::filesystem::exists(browserDir)) {
            int col = 0;
            for (const auto& entry : std::filesystem::directory_iterator(browserDir)) {
                const std::string fname = entry.path().filename().string();
                const bool isDir = entry.is_directory();
                if (col > 0 && col % 5 != 0) {
                    ImGui::SameLine();
                }
                ImGui::PushID(fname.c_str());
                const std::string label = (isDir ? "[DIR] " : "") + fname;
                if (ImGui::Button(label.c_str(), ImVec2(150.0f, 48.0f))) {
                    if (isDir) {
                        browserDir = entry.path();
                    } else if (fname.ends_with(".fprefab.json")) {
                        selectedEntity =
                            forge::editor::PrefabSerializer::InstantiatePrefab(entry.path(), registry);
                    } else if (fname.ends_with(".fscene.json")) {
                        forge::assets::SceneSerializer::LoadFromFile(entry.path(), registry);
                    }
                }
                if (!isDir && ImGui::BeginDragDropSource()) {
                    const std::string full = entry.path().string();
                    ImGui::SetDragDropPayload("FORGE_ASSET_PATH", full.c_str(), full.size() + 1);
                    ImGui::Text("Spawn %s", fname.c_str());
                    ImGui::EndDragDropSource();
                }
                ImGui::PopID();
                ++col;
            }
        }
        ImGui::End();

        // 4. Console Panel (color-coded spdlog sink)
        ImGui::Begin("Console");
        if (ImGui::Button("Clear")) {
            forge::core::Log::ClearBufferedEntries();
        }
        ImGui::SameLine();
        const char* lvlFilters[] = {"All", "Warn+", "Errors"};
        ImGui::SetNextItemWidth(90.0f);
        ImGui::Combo("Filter", &consoleFilter, lvlFilters, 3);
        ImGui::Separator();

        ImGui::BeginChild("ConsoleScroll");
        if (monoFont != nullptr) {
            ImGui::PushFont(monoFont);
        }
        for (const auto& entry : forge::core::Log::GetBufferedEntries()) {
            if (consoleFilter == 1 && entry.level < forge::core::LogLevel::Warn) continue;
            if (consoleFilter == 2 && entry.level < forge::core::LogLevel::Error) continue;
            ImVec4 col{0.85f, 0.88f, 0.92f, 1.0f};
            if (entry.level == forge::core::LogLevel::Warn) col = {1.0f, 0.8f, 0.25f, 1.0f};
            if (entry.level >= forge::core::LogLevel::Error) col = {1.0f, 0.35f, 0.35f, 1.0f};
            ImGui::TextColored(col, "%s", entry.message.c_str());
        }
        if (monoFont != nullptr) {
            ImGui::PopFont();
        }
        ImGui::EndChild();
        ImGui::End();

        // 5. Audio Mixer Panel
        ImGui::Begin("Audio Mixer");
        float masterV = audio.GetBusVolume(forge::audio::AudioBus::Master);
        float musicV = audio.GetBusVolume(forge::audio::AudioBus::Music);
        float sfxV = audio.GetBusVolume(forge::audio::AudioBus::SFX);
        float uiV = audio.GetBusVolume(forge::audio::AudioBus::UI);
        if (ImGui::SliderFloat("Master Bus", &masterV, 0.0f, 1.5f)) audio.SetMasterVolume(masterV);
        if (ImGui::SliderFloat("Music Bus", &musicV, 0.0f, 1.5f)) audio.SetBusVolume(forge::audio::AudioBus::Music, musicV);
        if (ImGui::SliderFloat("SFX Bus", &sfxV, 0.0f, 1.5f)) audio.SetBusVolume(forge::audio::AudioBus::SFX, sfxV);
        if (ImGui::SliderFloat("UI Bus", &uiV, 0.0f, 1.5f)) audio.SetBusVolume(forge::audio::AudioBus::UI, uiV);

        if (!musicWavePreview.empty()) {
            ImGui::PlotHistogram("Ambient Music", musicWavePreview.data(),
                                 static_cast<int>(musicWavePreview.size()), 0, nullptr, 0.0f, 1.0f,
                                 ImVec2(0, 44));
        }
        if (ImGui::Button(audio.IsMusicPlaying() ? "Stop Music" : "Play Music")) {
            if (audio.IsMusicPlaying()) {
                audio.StopMusic();
            } else {
                audio.PlayMusic(showcase.musicWavPath, 0.5f, true);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Play 440Hz Tone")) {
            const auto tone = forge::audio::AudioEngine::GenerateToneSamples(440.0f, 0.35f, 48000, 0.5f);
            audio.PlayPcmBuffer(tone, 48000, forge::audio::AudioBus::UI, 0.6f);
        }
        ImGui::End();

        // 6. Tilemap Editor
        ImGui::Begin("Tilemap Editor");
        ImGui::SliderInt("Brush ID", &selectedTileId, 0, 4);
        for (std::uint32_t y = 0; y < tilemap.height; ++y) {
            for (std::uint32_t x = 0; x < tilemap.width; ++x) {
                if (x > 0) ImGui::SameLine();
                const int id = tilemap.GetTile(x, y);
                const std::string btnId =
                    std::to_string(id) + "##tm_" + std::to_string(x) + "_" + std::to_string(y);
                if (ImGui::Button(btnId.c_str(), ImVec2(22, 22))) {
                    const int prev = id;
                    const int next = selectedTileId;
                    undoStack.Execute(std::make_unique<forge::editor::LambdaCommand>(
                        "PaintTile",
                        [&tilemap, x, y, next]() { tilemap.SetTile(x, y, next); },
                        [&tilemap, x, y, prev]() { tilemap.SetTile(x, y, prev); }));
                }
            }
        }
        ImGui::End();

        // 7. Profiler & Export Panel
        ImGui::Begin("Profiler & Export");
        ImGui::Text("Avg Frame: %.2f ms (%.1f FPS)", profiler.AverageMs(), profiler.AverageFps());
        ImGui::PlotLines("Frame ms", profiler.Samples().data(),
                         static_cast<int>(forge::editor::ProfilerHistory::kHistorySize), 0, nullptr,
                         0.0f, 33.3f, ImVec2(0, 50));
        ImGui::SliderFloat("Exposure", &renderSettings.exposure, 0.2f, 3.0f);
        ImGui::SliderFloat("Bloom", &renderSettings.bloomIntensity, 0.0f, 1.5f);
        ImGui::SliderFloat("SSAO", &renderSettings.ssaoStrength, 0.0f, 1.0f);
        const char* targets[] = {"Windows", "Linux", "macOS", "Android APK"};
        ImGui::Combo("Export Target", &exportTargetIdx, targets, 4);
        if (ImGui::Button("Export Build")) {
            auto res = forge::editor::TargetExporter::ExportProject(
                "ForgeShowcase", "build/exported_game",
                static_cast<forge::editor::ExportTarget>(exportTargetIdx), registry);
            exportStatus = res.message;
        }
        if (!exportStatus.empty()) {
            ImGui::TextUnformatted(exportStatus.c_str());
        }
        ImGui::End();

        // 8. 3D Interactive Viewport + Gizmos + Drag-Drop + Stats Overlay
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Viewport");

        // Top Gizmo Toolbar inside Viewport
        ImGui::SetCursorPos(ImVec2(8, 28));
        if (ImGui::SmallButton(gizmoOp == ImGuizmo::TRANSLATE ? "[Move (W)]" : "Move (W)")) gizmoOp = ImGuizmo::TRANSLATE;
        ImGui::SameLine();
        if (ImGui::SmallButton(gizmoOp == ImGuizmo::ROTATE ? "[Rotate (E)]" : "Rotate (E)")) gizmoOp = ImGuizmo::ROTATE;
        ImGui::SameLine();
        if (ImGui::SmallButton(gizmoOp == ImGuizmo::SCALE ? "[Scale (R)]" : "Scale (R)")) gizmoOp = ImGuizmo::SCALE;
        ImGui::SameLine();
        if (ImGui::SmallButton(gizmoMode == ImGuizmo::WORLD ? "World (X)" : "Local (X)")) {
            gizmoMode = (gizmoMode == ImGuizmo::WORLD) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
        }
        ImGui::SameLine();
        ImGui::Checkbox("Snap", &useSnap);
        ImGui::SameLine();
        {
            const char* dbgNames[] = {"Shaded", "Wireframe", "Chunk Borders", "UVs",
                                      "Normals", "Light", "AO Only", "Atlas Tiles",
                                      "Depth", "Bounding Boxes"};
            int dbgIdx = static_cast<int>(renderSettings.debugView);
            ImGui::SetNextItemWidth(130.0f);
            if (ImGui::Combo("##DebugView", &dbgIdx, dbgNames, 10)) {
                renderSettings.debugView = static_cast<forge::render::DebugViewMode>(dbgIdx);
            }
        }
        ImGui::SameLine();
        ImGui::Checkbox("Wire", &renderSettings.debugWireframe);
        ImGui::SameLine();
        ImGui::Checkbox("Chunks", &renderSettings.debugChunkBorders);
        ImGui::SameLine();
        ImGui::Checkbox("Bounds", &renderSettings.debugBoundingBoxes);

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const std::uint32_t newW = static_cast<std::uint32_t>(std::max(64.0f, avail.x));
        const std::uint32_t newH = static_cast<std::uint32_t>(std::max(64.0f, avail.y));
        if (newW != vpWidth || newH != vpHeight) {
            device->WaitIdle();
            vpWidth = newW;
            vpHeight = newH;
            viewportTex = makeViewportTex(vpWidth, vpHeight);
        }

        vpScreenMin = ImGui::GetCursorScreenPos();
        vpScreenSize = ImVec2(static_cast<float>(vpWidth), static_cast<float>(vpHeight));
        ImGui::Image(reinterpret_cast<ImTextureID>(viewportTex.get()), vpScreenSize);
        vpHovered = ImGui::IsItemHovered();

        // Accept Asset Drag-Drop into Viewport
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FORGE_ASSET_PATH")) {
                const std::string pathStr(static_cast<const char*>(payload->Data));
                if (pathStr.ends_with(".fprefab.json")) {
                    selectedEntity = forge::editor::PrefabSerializer::InstantiatePrefab(pathStr, registry);
                } else if (pathStr.ends_with(".gltf") || pathStr.ends_with(".glb")) {
                    auto e = registry.Create();
                    registry.Emplace<forge::assets::TagComponent>(
                        e, forge::assets::TagComponent{std::filesystem::path(pathStr).stem().string()});
                    registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0, 1.0f, 0}});
                    forge::assets::MeshRendererComponent mr;
                    mr.meshPath = pathStr;
                    mr.materialPreset = pathStr;
                    registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
                    selectedEntity = e;
                }
            }
            ImGui::EndDragDropTarget();
        }

        // ImGuizmo Manipulation on Selected Entity
        const auto renderCam = vpCamera.ToRenderCamera(vpWidth, vpHeight);
        if (registry.Valid(selectedEntity) &&
            registry.Has<forge::math::Transform>(selectedEntity)) {
            ImGuizmo::SetOrthographic(false);
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(vpScreenMin.x, vpScreenMin.y, vpScreenSize.x, vpScreenSize.y);

            // ImGuizmo expects standard OpenGL-style projection (+Y up)
            forge::math::Mat4 gizmoProj = renderCam.proj;
            gizmoProj[1][1] *= -1.0f;

            forge::math::Mat4 worldMat = forge::assets::ComputeWorldMatrix(registry, selectedEntity);
            const float* snapPtr =
                useSnap ? &snapValues[gizmoOp == ImGuizmo::ROTATE ? 1 : (gizmoOp == ImGuizmo::SCALE ? 2 : 0)]
                        : nullptr;

            const bool manipulated = ImGuizmo::Manipulate(
                glm::value_ptr(renderCam.view), glm::value_ptr(gizmoProj), gizmoOp, gizmoMode,
                glm::value_ptr(worldMat), nullptr, snapPtr);

            const bool usingNow = ImGuizmo::IsUsing();
            if (usingNow && !wasGizmoUsing) {
                gizmoStartTransform = registry.Get<forge::math::Transform>(selectedEntity);
            }
            if (manipulated) {
                forge::math::Mat4 localMat = worldMat;
                if (registry.Has<forge::assets::HierarchyComponent>(selectedEntity)) {
                    const auto parent =
                        registry.Get<forge::assets::HierarchyComponent>(selectedEntity).parent;
                    if (parent != forge::ecs::kNullEntity && registry.Valid(parent)) {
                        localMat =
                            glm::inverse(forge::assets::ComputeWorldMatrix(registry, parent)) * worldMat;
                    }
                }
                registry.Get<forge::math::Transform>(selectedEntity) =
                    forge::math::Transform::FromMatrix(localMat);
            }
            if (!usingNow && wasGizmoUsing) {
                const auto afterTr = registry.Get<forge::math::Transform>(selectedEntity);
                const auto beforeTr = gizmoStartTransform;
                const auto ent = selectedEntity;
                undoStack.Execute(std::make_unique<forge::editor::LambdaCommand>(
                    "TransformGizmo",
                    [&registry, ent, afterTr]() {
                        if (registry.Valid(ent)) registry.Get<forge::math::Transform>(ent) = afterTr;
                    },
                    [&registry, ent, beforeTr]() {
                        if (registry.Valid(ent)) registry.Get<forge::math::Transform>(ent) = beforeTr;
                    }));
            }
            wasGizmoUsing = usingNow;
        }

        // Translucent Stats Overlay inside Viewport
        if (showGridStats) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 boxMin(vpScreenMin.x + 12.0f, vpScreenMin.y + 12.0f);
            const ImVec2 boxMax(boxMin.x + 265.0f, boxMin.y + 88.0f);
            dl->AddRectFilled(boxMin, boxMax, IM_COL32(15, 17, 22, 195), 6.0f);
            dl->AddRect(boxMin, boxMax, IM_COL32(230, 130, 35, 160), 6.0f);
            char statsText[256]{};
            const std::size_t totalParticles =
                particleBatch.alphaInstances.size() + particleBatch.additiveInstances.size();
            std::snprintf(statsText, sizeof(statsText),
                          "FPS: %.1f (%.2f ms)\nDraws: %u | Tris: %u\nParticles: %zu\nRMB+WASD Fly | Alt+LMB Orbit | F Focus",
                          profiler.AverageFps(), profiler.AverageMs(),
                          sceneRenderer.LastDrawCalls(), sceneRenderer.LastTriangles(),
                          totalParticles);
            dl->AddText(ImVec2(boxMin.x + 10.0f, boxMin.y + 8.0f), IM_COL32(238, 240, 245, 255),
                        statsText);
        }

        ImGui::End();
        ImGui::PopStyleVar();

        ImGui::Render();

        renderSettings.selectedEntityId =
            registry.Valid(selectedEntity)
                ? (static_cast<std::uint32_t>(entt::to_integral(selectedEntity)) + 1U)
                : 0U;

        cmd->Begin();
        sceneRenderer.RenderScene(cmd.get(), nullptr, viewportTex.get(), vpWidth, vpHeight,
                                  registry, &renderCam, renderSettings, &particleBatch, nullptr);
        if (uiCaptureTex != nullptr && frames == 8) {
            imguiRhi.RenderDrawData(ImGui::GetDrawData(), cmd.get(), nullptr, uiCaptureTex.get());
        } else {
            imguiRhi.RenderDrawData(ImGui::GetDrawData(), cmd.get(), swapchain.get());
        }
        cmd->End();
        device->Submit(cmd.get(), (uiCaptureTex != nullptr && frames == 8) ? nullptr : swapchain.get());

        if (frames == 8) {
            if (!screenshotVpPath.empty()) {
                SaveTextureToPng(device.get(), viewportTex.get(), screenshotVpPath);
            }
            if (uiCaptureTex != nullptr && !screenshotUiPath.empty()) {
                SaveTextureToPng(device.get(), uiCaptureTex.get(), screenshotUiPath);
            }
        }

        ++frames;
        if (maxFrames > 0 && frames >= maxFrames) {
            break;
        }
    }

    stopPie();
    device->WaitIdle();
    uiCaptureTex.reset();
    viewportTex.reset();
    sceneRenderer.Shutdown();
    imguiRhi.Shutdown();
    audio.Shutdown();
    physics3d.Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    FORGE_LOG_INFO("Forge Editor closed cleanly after {} frames", frames);
    forge::core::Log::Shutdown();
    return 0;
}
