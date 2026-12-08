#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Math.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace hollowveil {

inline constexpr int kNumZones = 4;
inline constexpr int kNumCharms = 4;
inline constexpr int kMaxMasks = 5;
inline constexpr int kMapWidth = 144;
inline constexpr int kMapHeight = 40;
inline constexpr float kTileSize = 1.0f;

enum class TileKind : std::uint8_t {
    Empty = 0,
    StoneBrick = 1,
    MossyFloor = 2,
    CrystalWall = 3,
    Spike = 4,
    OneWayPlatform = 5,
    BossGate = 6,
};

enum class CharmId : std::uint8_t {
    Longblade = 0,
    Quickstrike = 1,
    SoulCatcher = 2,
    VanguardShell = 3,
};

struct CharmSpec {
    std::string name;
    std::string description;
    int cost{50};
    forge::math::Vec4 iconColor{1.0f};
};

struct ZoneInfo {
    std::string name;
    std::string subtitle;
    int xMin{0};
    int xMax{35};
    forge::math::Vec4 fogColor{0.05f, 0.08f, 0.14f, 1.0f};
    forge::math::Vec4 accentColor{0.35f, 0.85f, 1.0f, 1.0f};
};

struct HollowSettings {
    float masterVolume{0.85f};
    float musicVolume{0.55f};
    float sfxVolume{0.85f};
    bool lowPowerMode{false};
};

struct HollowSaveData {
    int shards{60};
    int maxMasks{kMaxMasks};
    int benchZone{0};
    bool unlockedWallJump{false};
    bool unlockedDoubleJump{false};
    bool bossDefeated{false};
    float bestClearSeconds{0.0f};
    std::array<bool, kNumCharms> unlockedCharms{true, false, false, false};
    std::array<bool, kNumCharms> equippedCharms{true, false, false, false};
    HollowSettings settings;

    [[nodiscard]] bool HasCharm(CharmId id) const;
    bool TryUnlockOrToggleCharm(int idx);
    bool SaveToDir(const std::filesystem::path& saveDir) const;
    static HollowSaveData LoadFromDir(const std::filesystem::path& saveDir);
};

[[nodiscard]] const std::array<CharmSpec, kNumCharms>& GetCharms();
[[nodiscard]] const std::array<ZoneInfo, kNumZones>& GetZones();
[[nodiscard]] int ZoneForWorldX(float x);

struct HollowTilemap {
    int width{kMapWidth};
    int height{kMapHeight};
    float tileSize{kTileSize};
    std::vector<TileKind> tiles;

    HollowTilemap() : tiles(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), TileKind::Empty) {}

    [[nodiscard]] TileKind At(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return TileKind::StoneBrick;
        }
        return tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(x)];
    }

    void Set(int x, int y, TileKind k) {
        if (x >= 0 && y >= 0 && x < width && y < height) {
            tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                  static_cast<std::size_t>(x)] = k;
        }
    }
};

/// @brief Populates the unified 4-zone interconnected Metroidvania tilemap.
[[nodiscard]] HollowTilemap BuildHollowveilTilemap();

/// @brief Builds merged static 2.5D extruded cavern tile geometry (blocks, spikes, platforms, back walls).
[[nodiscard]] forge::assets::MeshData BuildTilemapGeometry(const HollowTilemap& map,
                                                           bool includeBossGate = false);
[[nodiscard]] forge::assets::MeshData BuildParallaxCavernMesh();
[[nodiscard]] forge::assets::MeshData BuildKnightMesh();
[[nodiscard]] forge::assets::MeshData BuildEnemyMesh(int kind); // 0=Crawler, 1=Buzzer, 2=Sentinel, 3=WardenBoss
[[nodiscard]] forge::assets::MeshData BuildSlashArcMesh();
[[nodiscard]] forge::assets::MeshData BuildBenchMesh();
[[nodiscard]] forge::assets::MeshData BuildRelicPedestalMesh(const forge::math::Vec4& crystalCol);
[[nodiscard]] forge::assets::MeshData BuildOrbMesh(const forge::math::Vec4& col, float radius = 0.25f);
[[nodiscard]] forge::assets::PbrMaterialAsset CreateCavernMaterial();

} // namespace hollowveil
