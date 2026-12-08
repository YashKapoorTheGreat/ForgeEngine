#pragma once

#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace forge::editor {

/// @brief Reversible editor command for Undo/Redo.
class ICommand {
public:
    virtual ~ICommand() = default;
    virtual void Execute() = 0;
    virtual void Undo() = 0;
    [[nodiscard]] virtual std::string Name() const = 0;
};

class LambdaCommand final : public ICommand {
public:
    LambdaCommand(std::string name, std::function<void()> doFn, std::function<void()> undoFn)
        : m_name(std::move(name)), m_do(std::move(doFn)), m_undo(std::move(undoFn)) {}

    void Execute() override { m_do(); }
    void Undo() override { m_undo(); }
    [[nodiscard]] std::string Name() const override { return m_name; }

private:
    std::string m_name;
    std::function<void()> m_do;
    std::function<void()> m_undo;
};

class UndoStack {
public:
    void Execute(std::unique_ptr<ICommand> cmd);
    bool Undo();
    bool Redo();
    void Clear();

    [[nodiscard]] bool CanUndo() const { return m_cursor > 0; }
    [[nodiscard]] bool CanRedo() const { return m_cursor < m_commands.size(); }
    [[nodiscard]] std::size_t Size() const { return m_commands.size(); }

private:
    std::vector<std::unique_ptr<ICommand>> m_commands;
    std::size_t m_cursor{0};
};

/// @brief 2D Tilemap asset for the Tilemap Editor and 2D games.
struct TilemapData {
    std::uint32_t width{16};
    std::uint32_t height{12};
    float tileSize{32.0f};
    std::vector<std::int32_t> tiles;

    TilemapData() { tiles.assign(static_cast<std::size_t>(width) * height, 0); }
    TilemapData(std::uint32_t w, std::uint32_t h, float ts = 32.0f)
        : width(w), height(h), tileSize(ts), tiles(static_cast<std::size_t>(w) * h, 0) {}

    void SetTile(std::uint32_t x, std::uint32_t y, std::int32_t id);
    [[nodiscard]] std::int32_t GetTile(std::uint32_t x, std::uint32_t y) const;

    bool SaveToFile(const std::filesystem::path& path) const;
    static bool LoadFromFile(const std::filesystem::path& path, TilemapData& out);
};

/// @brief Prefab serialization helper.
class PrefabSerializer {
public:
    static bool SaveEntityPrefab(const std::filesystem::path& path,
                                 const forge::ecs::Registry& registry,
                                 forge::ecs::Entity entity);
    static forge::ecs::Entity InstantiatePrefab(const std::filesystem::path& path,
                                                forge::ecs::Registry& registry);
};

enum class ExportTarget : std::uint8_t {
    Windows = 0,
    Linux,
    MacOS,
    AndroidAPK
};

struct ExportResult {
    bool success{false};
    std::filesystem::path outputDir;
    std::vector<std::filesystem::path> generatedFiles;
    std::string message;
};

/// @brief Stages scene, assets, and platform build manifests for target export.
class TargetExporter {
public:
    static ExportResult ExportProject(const std::string& projectName,
                                      const std::filesystem::path& outputDir,
                                      ExportTarget target,
                                      const forge::ecs::Registry& scene);
};

/// @brief Ring buffer for editor frame-time profiler panel.
class ProfilerHistory {
public:
    static constexpr std::size_t kHistorySize = 120;

    void PushFrameMs(float ms);
    [[nodiscard]] const std::array<float, kHistorySize>& Samples() const { return m_samples; }
    [[nodiscard]] float AverageMs() const;
    [[nodiscard]] float AverageFps() const;

private:
    std::array<float, kHistorySize> m_samples{};
    std::size_t m_index{0};
    std::size_t m_count{0};
};

} // namespace forge::editor
