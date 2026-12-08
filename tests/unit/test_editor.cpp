#include <catch2/catch_test_macros.hpp>

#include "EditorCore.hpp"
#include "forge/assets/SceneSerializer.hpp"

#include <filesystem>

TEST_CASE("Editor UndoStack executes, undoes, and redoes commands", "[editor][undo]") {
    forge::editor::UndoStack stack;
    int value = 0;

    stack.Execute(std::make_unique<forge::editor::LambdaCommand>(
        "Add5", [&value]() { value += 5; }, [&value]() { value -= 5; }));
    REQUIRE(value == 5);
    REQUIRE(stack.CanUndo());
    REQUIRE_FALSE(stack.CanRedo());

    REQUIRE(stack.Undo());
    REQUIRE(value == 0);
    REQUIRE(stack.CanRedo());

    REQUIRE(stack.Redo());
    REQUIRE(value == 5);
}

TEST_CASE("TilemapData and PrefabSerializer round-trip", "[editor][tilemap][prefab]") {
    const auto tmpDir = std::filesystem::temp_directory_path() / "forge_editor_test";
    std::filesystem::create_directories(tmpDir);

    forge::editor::TilemapData tm(8, 6, 32.0f);
    tm.SetTile(3, 4, 7);
    const auto tmPath = tmpDir / "level.ftilemap.json";
    REQUIRE(tm.SaveToFile(tmPath));

    forge::editor::TilemapData loaded;
    REQUIRE(forge::editor::TilemapData::LoadFromFile(tmPath, loaded));
    REQUIRE(loaded.width == 8);
    REQUIRE(loaded.height == 6);
    REQUIRE(loaded.GetTile(3, 4) == 7);

    forge::ecs::Registry reg;
    auto e = reg.Create();
    reg.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"CoinPrefab"});
    reg.Emplace<forge::math::Transform>(e, forge::math::Transform{{1.0f, 2.0f, 0.0f}});
    const auto prefabPath = tmpDir / "coin.fprefab.json";
    REQUIRE(forge::editor::PrefabSerializer::SaveEntityPrefab(prefabPath, reg, e));

    auto spawned = forge::editor::PrefabSerializer::InstantiatePrefab(prefabPath, reg);
    REQUIRE(reg.Valid(spawned));
    REQUIRE(reg.Get<forge::assets::TagComponent>(spawned).name == "CoinPrefab");
}

TEST_CASE("TargetExporter generates files for all 4 platforms", "[editor][export]") {
    const auto tmpDir = std::filesystem::temp_directory_path() / "forge_export_test";
    forge::ecs::Registry scene;
    auto e = scene.Create();
    scene.Emplace<forge::assets::TagComponent>(e, forge::assets::TagComponent{"Player"});

    const forge::editor::ExportTarget targets[] = {
        forge::editor::ExportTarget::Windows,
        forge::editor::ExportTarget::Linux,
        forge::editor::ExportTarget::MacOS,
        forge::editor::ExportTarget::AndroidAPK,
    };

    for (auto t : targets) {
        const auto out = tmpDir / std::to_string(static_cast<int>(t));
        const auto res = forge::editor::TargetExporter::ExportProject("TestGame", out, t, scene);
        REQUIRE(res.success);
        for (const auto& f : res.generatedFiles) {
            REQUIRE(std::filesystem::exists(f));
        }
    }
}
