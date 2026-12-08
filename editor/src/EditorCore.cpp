#include "EditorCore.hpp"

#include "forge/assets/SceneSerializer.hpp"
#include "forge/platform/FileSystem.hpp"

#include <nlohmann/json.hpp>

namespace forge::editor {

void UndoStack::Execute(std::unique_ptr<ICommand> cmd) {
    if (cmd == nullptr) {
        return;
    }
    if (m_cursor < m_commands.size()) {
        m_commands.erase(m_commands.begin() + static_cast<std::ptrdiff_t>(m_cursor),
                         m_commands.end());
    }
    cmd->Execute();
    m_commands.push_back(std::move(cmd));
    m_cursor = m_commands.size();
}

bool UndoStack::Undo() {
    if (!CanUndo()) {
        return false;
    }
    --m_cursor;
    m_commands[m_cursor]->Undo();
    return true;
}

bool UndoStack::Redo() {
    if (!CanRedo()) {
        return false;
    }
    m_commands[m_cursor]->Execute();
    ++m_cursor;
    return true;
}

void UndoStack::Clear() {
    m_commands.clear();
    m_cursor = 0;
}

void TilemapData::SetTile(std::uint32_t x, std::uint32_t y, std::int32_t id) {
    if (x < width && y < height) {
        tiles[static_cast<std::size_t>(y) * width + x] = id;
    }
}

std::int32_t TilemapData::GetTile(std::uint32_t x, std::uint32_t y) const {
    if (x < width && y < height) {
        return tiles[static_cast<std::size_t>(y) * width + x];
    }
    return -1;
}

bool TilemapData::SaveToFile(const std::filesystem::path& path) const {
    nlohmann::json j;
    j["version"] = 1;
    j["width"] = width;
    j["height"] = height;
    j["tileSize"] = tileSize;
    j["tiles"] = tiles;
    return forge::platform::FileSystem::WriteTextFile(path, j.dump(2));
}

bool TilemapData::LoadFromFile(const std::filesystem::path& path, TilemapData& out) {
    auto txt = forge::platform::FileSystem::ReadTextFile(path);
    if (!txt.has_value()) {
        return false;
    }
    auto j = nlohmann::json::parse(*txt, nullptr, false);
    if (j.is_discarded() || !j.contains("width") || !j.contains("height") || !j.contains("tiles")) {
        return false;
    }
    out.width = j["width"].get<std::uint32_t>();
    out.height = j["height"].get<std::uint32_t>();
    out.tileSize = j.value("tileSize", 32.0f);
    out.tiles = j["tiles"].get<std::vector<std::int32_t>>();
    return out.tiles.size() == static_cast<std::size_t>(out.width) * out.height;
}

bool PrefabSerializer::SaveEntityPrefab(const std::filesystem::path& path,
                                        const forge::ecs::Registry& registry,
                                        forge::ecs::Entity entity) {
    if (!registry.Valid(entity)) {
        return false;
    }
    forge::ecs::Registry single;
    auto e = single.Create();
    if (registry.Has<forge::assets::TagComponent>(entity)) {
        single.Emplace<forge::assets::TagComponent>(e, registry.Get<forge::assets::TagComponent>(entity));
    }
    if (registry.Has<forge::math::Transform>(entity)) {
        single.Emplace<forge::math::Transform>(e, registry.Get<forge::math::Transform>(entity));
    }
    if (registry.Has<forge::assets::MeshRendererComponent>(entity)) {
        single.Emplace<forge::assets::MeshRendererComponent>(
            e, registry.Get<forge::assets::MeshRendererComponent>(entity));
    }
    return forge::assets::SceneSerializer::SaveToFile(path, single);
}

forge::ecs::Entity PrefabSerializer::InstantiatePrefab(const std::filesystem::path& path,
                                                       forge::ecs::Registry& registry) {
    forge::ecs::Registry temp;
    if (!forge::assets::SceneSerializer::LoadFromFile(path, temp)) {
        return forge::ecs::kNullEntity;
    }
    for (auto src : temp.Raw().view<entt::entity>()) {
        auto dst = registry.Create();
        if (temp.Has<forge::assets::TagComponent>(src)) {
            registry.Emplace<forge::assets::TagComponent>(
                dst, temp.Get<forge::assets::TagComponent>(src));
        }
        if (temp.Has<forge::math::Transform>(src)) {
            registry.Emplace<forge::math::Transform>(dst, temp.Get<forge::math::Transform>(src));
        }
        if (temp.Has<forge::assets::MeshRendererComponent>(src)) {
            registry.Emplace<forge::assets::MeshRendererComponent>(
                dst, temp.Get<forge::assets::MeshRendererComponent>(src));
        }
        return dst;
    }
    return forge::ecs::kNullEntity;
}

ExportResult TargetExporter::ExportProject(const std::string& projectName,
                                           const std::filesystem::path& outputDir,
                                           ExportTarget target,
                                           const forge::ecs::Registry& scene) {
    ExportResult res;
    res.outputDir = outputDir;

    const auto scenePath = outputDir / "assets" / "main.fscene.json";
    if (!forge::assets::SceneSerializer::SaveToFile(scenePath, scene)) {
        res.message = "Failed to serialize scene";
        return res;
    }
    res.generatedFiles.push_back(scenePath);

    nlohmann::json manifest;
    manifest["project"] = projectName;
    manifest["entryScene"] = "assets/main.fscene.json";

    std::filesystem::path scriptPath;
    std::string scriptContent;

    switch (target) {
    case ExportTarget::Windows:
        manifest["target"] = "windows-msvc";
        scriptPath = outputDir / "build_windows.ps1";
        scriptContent = "cmake --preset windows-msvc; cmake --build --preset windows-msvc\n";
        break;
    case ExportTarget::Linux:
        manifest["target"] = "linux-gcc";
        scriptPath = outputDir / "build_linux.sh";
        scriptContent = "#!/usr/bin/env bash\ncmake --preset linux-gcc && cmake --build --preset linux-gcc\n";
        break;
    case ExportTarget::MacOS:
        manifest["target"] = "macos";
        scriptPath = outputDir / "build_macos.sh";
        scriptContent = "#!/usr/bin/env bash\ncmake --preset macos && cmake --build --preset macos\n";
        break;
    case ExportTarget::AndroidAPK:
        manifest["target"] = "android-arm64";
        scriptPath = outputDir / "AndroidManifest.xml";
        scriptContent =
            "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" "
            "package=\"com.forge." +
            projectName + "\">\n  <uses-sdk android:minSdkVersion=\"26\" android:targetSdkVersion=\"34\"/>\n"
            "  <application android:label=\"" + projectName + "\"/>\n</manifest>\n";
        break;
    }

    const auto manifestPath = outputDir / "forge_export.json";
    if (!forge::platform::FileSystem::WriteTextFile(manifestPath, manifest.dump(2)) ||
        !forge::platform::FileSystem::WriteTextFile(scriptPath, scriptContent)) {
        res.message = "Failed to write export files";
        return res;
    }

    res.generatedFiles.push_back(manifestPath);
    res.generatedFiles.push_back(scriptPath);
    res.success = true;
    res.message = "Exported " + projectName + " successfully";
    return res;
}

void ProfilerHistory::PushFrameMs(float ms) {
    m_samples[m_index] = ms;
    m_index = (m_index + 1) % kHistorySize;
    if (m_count < kHistorySize) {
        ++m_count;
    }
}

float ProfilerHistory::AverageMs() const {
    if (m_count == 0) {
        return 0.0f;
    }
    float sum = 0.0f;
    for (std::size_t i = 0; i < m_count; ++i) {
        sum += m_samples[i];
    }
    return sum / static_cast<float>(m_count);
}

float ProfilerHistory::AverageFps() const {
    const float avg = AverageMs();
    return avg > 0.001f ? 1000.0f / avg : 0.0f;
}

} // namespace forge::editor
