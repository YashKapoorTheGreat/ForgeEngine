#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "forge/assets/AssetImporters.hpp"
#include "forge/assets/AssetManager.hpp"
#include "forge/assets/SceneSerializer.hpp"
#include "forge/core/JobSystem.hpp"

#include <filesystem>

using Catch::Matchers::WithinAbs;

TEST_CASE("SceneSerializer JSON round-trip preserves entities and components",
          "[assets][serialization]") {
    forge::ecs::Registry src;
    const auto cam = src.Create();
    src.Emplace<forge::assets::TagComponent>(cam, forge::assets::TagComponent{"MainCamera"});
    src.Emplace<forge::math::Transform>(cam, forge::math::Transform{{1.0f, 2.0f, 3.0f}});
    src.Emplace<forge::assets::CameraComponent>(
        cam, forge::assets::CameraComponent{70.0f, 0.2f, 150.0f, true});

    const auto box = src.Create();
    src.Emplace<forge::assets::TagComponent>(box, forge::assets::TagComponent{"Crate"});
    src.Emplace<forge::math::Transform>(box, forge::math::Transform{{0.0f, 0.5f, 0.0f}});
    forge::assets::MeshRendererComponent boxMr;
    boxMr.meshPath = "procedural:cube";
    boxMr.baseColor = {0.8f, 0.2f, 0.1f, 1.0f};
    boxMr.metallic = 0.3f;
    boxMr.roughness = 0.6f;
    boxMr.castShadow = true;
    src.Emplace<forge::assets::MeshRendererComponent>(box, std::move(boxMr));

    const std::string json = forge::assets::SceneSerializer::SerializeToJson(src);
    REQUIRE_FALSE(json.empty());

    forge::ecs::Registry dst;
    REQUIRE(forge::assets::SceneSerializer::DeserializeFromJson(json, dst));

    int cameraCount = 0;
    for (auto [e, tag, tr, c] :
         dst.View<forge::assets::TagComponent, forge::math::Transform,
                  forge::assets::CameraComponent>()
             .each()) {
        REQUIRE(tag.name == "MainCamera");
        REQUIRE_THAT(tr.position.y, WithinAbs(2.0f, 1e-5f));
        REQUIRE_THAT(c.fovDegrees, WithinAbs(70.0f, 1e-5f));
        ++cameraCount;
    }
    REQUIRE(cameraCount == 1);

    int meshCount = 0;
    for (auto [e, tag, mr] :
         dst.View<forge::assets::TagComponent, forge::assets::MeshRendererComponent>().each()) {
        REQUIRE(tag.name == "Crate");
        REQUIRE(mr.meshPath == "procedural:cube");
        REQUIRE_THAT(mr.metallic, WithinAbs(0.3f, 1e-5f));
        ++meshCount;
    }
    REQUIRE(meshCount == 1);
}

TEST_CASE("Cooked MeshData and TextureData binary round-trip", "[assets][cooked]") {
    const auto tmpDir = std::filesystem::temp_directory_path() / "forge_asset_test";
    std::filesystem::create_directories(tmpDir);

    const auto cube = forge::assets::CreateCubeMesh(1.0f);
    const auto meshPath = tmpDir / "cube.fmesh";
    REQUIRE(cube.SaveCooked(meshPath));

    forge::assets::MeshData loadedMesh;
    REQUIRE(forge::assets::MeshData::LoadCooked(meshPath, loadedMesh));
    REQUIRE(loadedMesh.vertices.size() == cube.vertices.size());
    REQUIRE(loadedMesh.indices.size() == cube.indices.size());

    forge::assets::TextureData tex;
    tex.width = 2;
    tex.height = 2;
    tex.rgbaPixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
    const auto texPath = tmpDir / "test.ftex";
    REQUIRE(tex.SaveCooked(texPath));

    forge::assets::TextureData loadedTex;
    REQUIRE(forge::assets::TextureData::LoadCooked(texPath, loadedTex));
    REQUIRE(loadedTex.width == 2);
    REQUIRE(loadedTex.height == 2);
    REQUIRE(loadedTex.rgbaPixels == tex.rgbaPixels);
}

TEST_CASE("AssetManager loads procedural meshes asynchronously", "[assets][async]") {
    forge::core::JobSystem jobs(2);
    forge::assets::AssetManager mgr(jobs);

    auto fut = mgr.LoadMeshAsync("procedural:sphere");
    auto mesh = fut.get();
    REQUIRE(mesh != nullptr);
    REQUIRE_FALSE(mesh->vertices.empty());
    REQUIRE(mgr.GetCachedMesh("procedural:sphere") == mesh);
}
