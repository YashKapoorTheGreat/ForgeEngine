#pragma once

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/SceneSerializer.hpp"
#include "forge/audio/AudioEngine.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/gameplay/Animation.hpp"
#include "forge/gameplay/Particles.hpp"
#include "forge/physics/Physics3D.hpp"
#include "forge/platform/FileSystem.hpp"
#include "forge/render/Renderer.hpp"

#include <filesystem>
#include <nlohmann/json.hpp>

namespace forge::editor {

struct ShowcaseHandles {
    forge::ecs::Entity heroEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity characterEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity particleEntity{forge::ecs::kNullEntity};
    forge::ecs::Entity audioBeaconEntity{forge::ecs::kNullEntity};
    std::filesystem::path musicWavPath;
    std::filesystem::path pingWavPath;
    std::filesystem::path gltfHelmetPath;
};

/// @brief Generates procedural glTF 2.0 DamagedHelmet-style model + WAV audio assets if missing.
inline void EnsureShowcaseAssets(const std::filesystem::path& assetDir, ShowcaseHandles& handles) {
    std::filesystem::create_directories(assetDir / "audio");
    std::filesystem::create_directories(assetDir / "models");
    std::filesystem::create_directories(assetDir / "scenes");
    std::filesystem::create_directories(assetDir / "prefabs");

    handles.musicWavPath = assetDir / "audio" / "ambient_synth.wav";
    handles.pingWavPath = assetDir / "audio" / "beacon_tone.wav";
    if (!std::filesystem::exists(handles.musicWavPath)) {
        const auto loopSamples = forge::audio::AudioEngine::GenerateSynthLoopSamples(4.0f, 48000);
        forge::audio::AudioEngine::SaveWavFile(handles.musicWavPath, loopSamples, 48000);
    }
    if (!std::filesystem::exists(handles.pingWavPath)) {
        const auto tone = forge::audio::AudioEngine::GenerateToneSamples(523.25f, 0.5f, 48000, 0.55f);
        forge::audio::AudioEngine::SaveWavFile(handles.pingWavPath, tone, 48000);
    }

    // Export procedural glTF 2.0 model (.gltf + .bin + PNG PBR textures) so cgltf loads real glTF!
    handles.gltfHelmetPath = assetDir / "models" / "forge_visor.gltf";
    if (!std::filesystem::exists(handles.gltfHelmetPath)) {
        const auto sphere = forge::assets::CreateSphereMesh(0.72f, 28, 40);
        const auto mat = forge::assets::CreateProceduralMetalPlateMaterial(256);

        forge::assets::SavePngFile(assetDir / "models" / "visor_albedo.png", mat.albedoTex->width,
                                   mat.albedoTex->height, mat.albedoTex->rgbaPixels);
        forge::assets::SavePngFile(assetDir / "models" / "visor_normal.png", mat.normalTex->width,
                                   mat.normalTex->height, mat.normalTex->rgbaPixels);
        forge::assets::SavePngFile(assetDir / "models" / "visor_mr.png",
                                   mat.metallicRoughnessTex->width, mat.metallicRoughnessTex->height,
                                   mat.metallicRoughnessTex->rgbaPixels);
        forge::assets::SavePngFile(assetDir / "models" / "visor_ao.png", mat.aoTex->width,
                                   mat.aoTex->height, mat.aoTex->rgbaPixels);
        forge::assets::SavePngFile(assetDir / "models" / "visor_emissive.png",
                                   mat.emissiveTex->width, mat.emissiveTex->height,
                                   mat.emissiveTex->rgbaPixels);

        // Write raw .bin buffer (pos + norm + uv + indices)
        std::vector<float> posBuf;
        std::vector<float> normBuf;
        std::vector<float> uvBuf;
        posBuf.reserve(sphere.vertices.size() * 3);
        normBuf.reserve(sphere.vertices.size() * 3);
        uvBuf.reserve(sphere.vertices.size() * 2);
        for (const auto& v : sphere.vertices) {
            posBuf.push_back(v.position.x); posBuf.push_back(v.position.y); posBuf.push_back(v.position.z);
            normBuf.push_back(v.normal.x); normBuf.push_back(v.normal.y); normBuf.push_back(v.normal.z);
            uvBuf.push_back(v.uv.x); uvBuf.push_back(v.uv.y);
        }

        const std::uint64_t posBytes = posBuf.size() * sizeof(float);
        const std::uint64_t normBytes = normBuf.size() * sizeof(float);
        const std::uint64_t uvBytes = uvBuf.size() * sizeof(float);
        const std::uint64_t idxBytes = sphere.indices.size() * sizeof(std::uint32_t);
        const std::uint64_t totalBytes = posBytes + normBytes + uvBytes + idxBytes;

        std::vector<std::uint8_t> binData(totalBytes);
        std::memcpy(binData.data(), posBuf.data(), posBytes);
        std::memcpy(binData.data() + posBytes, normBuf.data(), normBytes);
        std::memcpy(binData.data() + posBytes + normBytes, uvBuf.data(), uvBytes);
        std::memcpy(binData.data() + posBytes + normBytes + uvBytes, sphere.indices.data(), idxBytes);
        forge::platform::FileSystem::WriteBinaryFile(assetDir / "models" / "forge_visor.bin", binData);

        nlohmann::json gltf;
        gltf["asset"] = {{"version", "2.0"}, {"generator", "ForgeAssetBuilder"}};
        gltf["buffers"] = {{{"uri", "forge_visor.bin"}, {"byteLength", totalBytes}}};
        gltf["bufferViews"] = {
            {{"buffer", 0}, {"byteOffset", 0}, {"byteLength", posBytes}, {"target", 34962}},
            {{"buffer", 0}, {"byteOffset", posBytes}, {"byteLength", normBytes}, {"target", 34962}},
            {{"buffer", 0}, {"byteOffset", posBytes + normBytes}, {"byteLength", uvBytes}, {"target", 34962}},
            {{"buffer", 0}, {"byteOffset", posBytes + normBytes + uvBytes}, {"byteLength", idxBytes}, {"target", 34963}}
        };
        gltf["accessors"] = {
            {{"bufferView", 0}, {"componentType", 5126}, {"count", sphere.vertices.size()}, {"type", "VEC3"},
             {"min", {-0.75, -0.75, -0.75}}, {"max", {0.75, 0.75, 0.75}}},
            {{"bufferView", 1}, {"componentType", 5126}, {"count", sphere.vertices.size()}, {"type", "VEC3"}},
            {{"bufferView", 2}, {"componentType", 5126}, {"count", sphere.vertices.size()}, {"type", "VEC2"}},
            {{"bufferView", 3}, {"componentType", 5125}, {"count", sphere.indices.size()}, {"type", "SCALAR"}}
        };
        gltf["images"] = {
            {{"uri", "visor_albedo.png"}},
            {{"uri", "visor_normal.png"}},
            {{"uri", "visor_mr.png"}},
            {{"uri", "visor_ao.png"}},
            {{"uri", "visor_emissive.png"}}
        };
        gltf["textures"] = {
            {{"source", 0}}, {{"source", 1}}, {{"source", 2}}, {{"source", 3}}, {{"source", 4}}
        };
        gltf["materials"] = {{
            {"name", "ForgeVisorMat"},
            {"pbrMetallicRoughness", {
                {"baseColorFactor", {1.0, 1.0, 1.0, 1.0}},
                {"metallicFactor", 1.0},
                {"roughnessFactor", 1.0},
                {"baseColorTexture", {{"index", 0}}},
                {"metallicRoughnessTexture", {{"index", 2}}}
            }},
            {"normalTexture", {{"index", 1}}},
            {"occlusionTexture", {{"index", 3}}},
            {"emissiveTexture", {{"index", 4}}},
            {"emissiveFactor", {1.4, 1.4, 1.4}}
        }};
        gltf["meshes"] = {{
            {"name", "ForgeVisor"},
            {"primitives", {{
                {"attributes", {{"POSITION", 0}, {"NORMAL", 1}, {"TEXCOORD_0", 2}}},
                {"indices", 3},
                {"material", 0}
            }}}
        }};
        gltf["nodes"] = {{{"mesh", 0}}};
        gltf["scenes"] = {{{"nodes", {0}}}};
        gltf["scene"] = 0;

        forge::platform::FileSystem::WriteTextFile(handles.gltfHelmetPath, gltf.dump(2));
    }
}

inline void PopulateShowcaseScene(forge::ecs::Registry& registry,
                                  forge::render::Renderer& renderer,
                                  const std::filesystem::path& assetDir,
                                  ShowcaseHandles& handles) {
    registry.Clear();
    EnsureShowcaseAssets(assetDir, handles);

    // Upload procedural skinned character mesh
    const auto charModel = forge::gameplay::AnimationSystem::CreateProceduralSkinnedCharacter();
    renderer.UploadMesh("procedural:character", charModel.mesh);

    // 1. Primary Camera
    {
        auto e = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"MainCamera"});
        forge::math::Transform t;
        t.position = {0.0f, 3.2f, 9.5f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -0.25f, -1.0f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(e, t);
        registry.Emplace<forge::assets::CameraComponent>(e);
    }

    // 2. Directional Sun Light
    {
        auto e = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"SunLight"});
        forge::math::Transform t;
        t.position = {0.0f, 10.0f, 0.0f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(-0.45f, -0.78f, -0.42f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(e, t);
        registry.Emplace<forge::assets::LightComponent>(
            e, forge::assets::LightComponent{forge::assets::LightType::Directional,
                                             {1.0f, 0.96f, 0.89f}, 3.6f, 0.0f});
    }

    // 3. Warm Point Light near fire/pedestal + Cool Spot Light
    {
        auto e = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"FireLight"});
        registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{-3.0f, 1.6f, 1.5f}});
        registry.Emplace<forge::assets::LightComponent>(
            e, forge::assets::LightComponent{forge::assets::LightType::Point,
                                             {1.0f, 0.55f, 0.18f}, 12.0f, 9.0f});
    }
    {
        auto e = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"SpotAccent"});
        forge::math::Transform t;
        t.position = {0.0f, 6.5f, 2.5f};
        t.rotation = glm::quatLookAt(glm::normalize(forge::math::Vec3(0.0f, -1.0f, -0.4f)),
                                     forge::math::Vec3(0.0f, 1.0f, 0.0f));
        registry.Emplace<forge::math::Transform>(e, t);
        registry.Emplace<forge::assets::LightComponent>(
            e, forge::assets::LightComponent{forge::assets::LightType::Spot,
                                             {0.35f, 0.78f, 1.0f}, 16.0f, 16.0f, 18.0f, 32.0f, true});
    }

    // 4. Ground Floor (with procedural tiled PBR albedo/normal/roughness/AO + static Box collider)
    {
        auto e = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"GroundFloor"});
        registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, 0.0f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        mr.metallic = 1.0f;
        mr.roughness = 1.0f;
        mr.uvScale = 2.0f;
        mr.castShadow = false;
        registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
        registry.Emplace<forge::physics::RigidBody3DComponent>(
            e, forge::physics::RigidBody3DComponent{forge::physics::BodyType3D::Static, 1.0f, 0.6f, 0.2f});
        registry.Emplace<forge::physics::BoxCollider3DComponent>(
            e, forge::physics::BoxCollider3DComponent{{15.0f, 0.5f, 15.0f}});
        // Shift plane collider slightly below y=0 surface
        registry.Get<forge::math::Transform>(e).position = {0.0f, -0.5f, 0.0f};
    }

    // 4b. Visual Ground Plane aligned at y = 0 (since collider halfExtent is 0.5 at y=-0.5 -> top at y=0)
    {
        auto e = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"FloorMesh"});
        registry.Emplace<forge::math::Transform>(e, forge::math::Transform{{0.0f, 0.0f, 0.0f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:plane";
        mr.materialPreset = "grid";
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        mr.metallic = 1.0f;
        mr.roughness = 1.0f;
        mr.uvScale = 2.5f;
        mr.castShadow = false;
        registry.Emplace<forge::assets::MeshRendererComponent>(e, std::move(mr));
    }

    // 5. Hero glTF Model ("forge_visor.gltf" with 5 PBR texture maps) on a Metal Pedestal
    {
        auto ped = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(ped, forge::assets::TagComponent{"HeroPedestal"});
        registry.Emplace<forge::math::Transform>(ped, forge::math::Transform{{0.0f, 0.5f, 0.0f}});
        forge::assets::MeshRendererComponent pmr;
        pmr.meshPath = "procedural:cylinder";
        pmr.materialPreset = "metal_plate";
        pmr.baseColor = {0.9f, 0.92f, 0.96f, 1.0f};
        pmr.metallic = 1.0f;
        pmr.roughness = 1.0f;
        registry.Emplace<forge::assets::MeshRendererComponent>(ped, std::move(pmr));

        auto visor = registry.Create();
        handles.heroEntity = visor;
        registry.Emplace<forge::assets::TagComponent>(visor, forge::assets::TagComponent{"ForgeVisor_glTF"});
        registry.Emplace<forge::math::Transform>(visor, forge::math::Transform{{0.0f, 1.45f, 0.0f}});
        forge::assets::MeshRendererComponent vmr;
        vmr.meshPath = handles.gltfHelmetPath.string();
        vmr.materialPreset = handles.gltfHelmetPath.string();
        vmr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        vmr.metallic = 1.0f;
        vmr.roughness = 1.0f;
        registry.Emplace<forge::assets::MeshRendererComponent>(visor, std::move(vmr));
        forge::assets::SetEntityParent(registry, visor, ped);
    }

    // 6. PBR Roughness/Metallic Reference Spheres Arc
    for (int i = 0; i < 5; ++i) {
        auto s = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(
            s, forge::assets::TagComponent{"PBR_Sphere_" + std::to_string(i)});
        const float x = -3.4f + static_cast<float>(i) * 1.7f;
        const float z = -2.6f - std::sin(static_cast<float>(i) / 4.0f * forge::math::kPi) * 1.2f;
        registry.Emplace<forge::math::Transform>(
            s, forge::math::Transform{{x, 0.55f, z}, {1, 0, 0, 0}, {0.9f, 0.9f, 0.9f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:sphere";
        mr.baseColor = {0.92f, 0.72f, 0.30f, 1.0f};
        mr.metallic = i >= 2 ? 0.96f : 0.05f;
        mr.roughness = 0.08f + static_cast<float>(i) * 0.21f;
        registry.Emplace<forge::assets::MeshRendererComponent>(s, std::move(mr));
    }

    // 7. Physics Stack of Crates (topples/settles in Play mode!)
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3 - row; ++col) {
            auto box = registry.Create();
            registry.Emplace<forge::assets::TagComponent>(
                box, forge::assets::TagComponent{"Crate_" + std::to_string(row) + "_" + std::to_string(col)});
            const float x = 2.8f + static_cast<float>(col) * 1.05f + static_cast<float>(row) * 0.52f;
            const float y = 0.52f + static_cast<float>(row) * 1.02f;
            registry.Emplace<forge::math::Transform>(box, forge::math::Transform{{x, y, 0.5f}});
            forge::assets::MeshRendererComponent mr;
            mr.meshPath = "procedural:cube";
            mr.materialPreset = "metal_plate";
            mr.baseColor = {0.85f, 0.45f, 0.25f, 1.0f};
            mr.metallic = 0.3f;
            mr.roughness = 0.65f;
            registry.Emplace<forge::assets::MeshRendererComponent>(box, std::move(mr));
            registry.Emplace<forge::physics::RigidBody3DComponent>(
                box, forge::physics::RigidBody3DComponent{forge::physics::BodyType3D::Dynamic, 1.0f, 0.5f, 0.25f});
            registry.Emplace<forge::physics::BoxCollider3DComponent>(
                box, forge::physics::BoxCollider3DComponent{{0.5f, 0.5f, 0.5f}});
        }
    }

    // 8. Animated Skinned Character with Character Controller
    {
        auto ch = registry.Create();
        handles.characterEntity = ch;
        registry.Emplace<forge::assets::TagComponent>(ch, forge::assets::TagComponent{"AnimatedBot"});
        registry.Emplace<forge::math::Transform>(ch, forge::math::Transform{{-1.6f, 0.0f, 1.8f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:character";
        mr.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
        mr.metallic = 0.15f;
        mr.roughness = 0.45f;
        registry.Emplace<forge::assets::MeshRendererComponent>(ch, std::move(mr));

        forge::gameplay::SkinnedAnimatorComponent anim;
        anim.joints = charModel.joints;
        anim.clips = charModel.animations;
        anim.playing = true;
        registry.Emplace<forge::gameplay::SkinnedAnimatorComponent>(ch, std::move(anim));
        registry.Emplace<forge::physics::CharacterController3DComponent>(ch);
    }

    // 9. Brazier + 3D Soft Particle Emitter (Fire preset, pre-warmed)
    {
        auto brazier = registry.Create();
        registry.Emplace<forge::assets::TagComponent>(brazier, forge::assets::TagComponent{"FireBrazier"});
        registry.Emplace<forge::math::Transform>(
            brazier, forge::math::Transform{{-3.0f, 0.18f, 1.5f}, {1, 0, 0, 0}, {1.1f, 0.24f, 1.1f}});
        forge::assets::MeshRendererComponent bmr;
        bmr.meshPath = "procedural:cylinder";
        bmr.materialPreset = "metal_plate";
        bmr.baseColor = {0.25f, 0.26f, 0.30f, 1.0f};
        registry.Emplace<forge::assets::MeshRendererComponent>(brazier, std::move(bmr));

        auto pe = registry.Create();
        handles.particleEntity = pe;
        registry.Emplace<forge::assets::TagComponent>(pe, forge::assets::TagComponent{"FireParticles"});
        registry.Emplace<forge::math::Transform>(pe, forge::math::Transform{{0.0f, 0.9f, 0.0f}});
        forge::gameplay::ParticleEmitterComponent emitter;
        forge::gameplay::ParticleSystem::ApplyPreset(emitter, forge::gameplay::ParticlePreset::Fire);
        emitter.ratePerSec = 500.0f;
        emitter.startSize = 0.95f;
        registry.Emplace<forge::gameplay::ParticleEmitterComponent>(pe, std::move(emitter));
        forge::assets::SetEntityParent(registry, pe, brazier);

        for (int w = 0; w < 60; ++w) {
            forge::gameplay::ParticleSystem::Update(1.0f / 60.0f, registry, nullptr);
        }
    }

    // 10. Orbiting 3D Spatial Audio Beacon
    {
        auto ab = registry.Create();
        handles.audioBeaconEntity = ab;
        registry.Emplace<forge::assets::TagComponent>(ab, forge::assets::TagComponent{"AudioBeacon_3D"});
        registry.Emplace<forge::math::Transform>(
            ab, forge::math::Transform{{0.0f, 1.5f, 3.0f}, {1, 0, 0, 0}, {0.4f, 0.4f, 0.4f}});
        forge::assets::MeshRendererComponent mr;
        mr.meshPath = "procedural:sphere";
        mr.baseColor = {0.2f, 0.9f, 1.0f, 1.0f};
        mr.emissiveColor = {0.3f, 1.6f, 2.2f};
        mr.metallic = 0.2f;
        mr.roughness = 0.2f;
        registry.Emplace<forge::assets::MeshRendererComponent>(ab, std::move(mr));

        forge::audio::AudioSourceComponent src;
        src.filePath = handles.pingWavPath.string();
        src.bus = forge::audio::AudioBus::SFX;
        src.spatial = true;
        src.looping = true;
        src.volume = 0.85f;
        registry.Emplace<forge::audio::AudioSourceComponent>(ab, std::move(src));
    }
}

} // namespace forge::editor
