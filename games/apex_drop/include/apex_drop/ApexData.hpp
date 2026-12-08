#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Math.hpp"
#include "forge/gameplay/Pathfinding.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace apex_drop {

constexpr float kIslandHalfExtent = 90.0f; // 180m x 180m tactical island
constexpr float kWaterLevel = 0.0f;
constexpr int kMaxBots = 15; // 16 total combatants (Player + 15 AI Bots)
constexpr int kHotbarSlots = 3;
constexpr int kNavGridDim = 90; // 2m per navigation cell across [-90..+90]

enum class WeaponType : std::uint8_t {
    Pistol = 0,
    Smg,
    Rifle,
    Shotgun,
    Count
};

struct WeaponSpec {
    WeaponType type{WeaponType::Pistol};
    const char* name{"Pistol"};
    const char* shortTag{"PST"};
    int damage{18};
    float fireInterval{0.30f};
    float spreadRad{0.025f};
    int pellets{1};
    int magSize{12};
    float reloadSec{1.25f};
    float projSpeed{92.0f};
    float range{65.0f};
    forge::math::Vec4 color{0.92f, 0.88f, 0.36f, 1.0f};
};

[[nodiscard]] const WeaponSpec& GetWeaponSpec(WeaponType t);

enum class LootType : std::uint8_t {
    WeaponSmg = 0,
    WeaponRifle,
    WeaponShotgun,
    AmmoCrate,
    Vest,
    Medkit
};

enum class ObstacleKind : std::uint8_t {
    Crate = 0,
    WarehouseWall,
    Watchtower,
    PalmTrunk
};

struct IslandObstacle {
    float cx{0.0f};
    float cz{0.0f};
    float halfX{1.0f};
    float halfZ{1.0f};
    float baseY{0.0f};
    float height{2.0f};
    ObstacleKind kind{ObstacleKind::Crate};
};

struct IslandLayout {
    std::uint32_t seed{202608U};
    std::vector<IslandObstacle> obstacles;
    std::vector<forge::math::Vec3> palmPositions;
    forge::gameplay::GridPathfinder pathfinder{kNavGridDim, kNavGridDim};
};

struct ApexSettings {
    float masterVolume{0.85f};
    float musicVolume{0.42f};
    float sfxVolume{0.88f};
    bool lowPowerMode{false};
};

struct ApexSaveData {
    int matchesPlayed{0};
    int wins{0};
    int totalKills{0};
    int bestPlacement{16};
    std::string lastHostIp{"127.0.0.1"};
    ApexSettings settings{};

    bool SaveToDir(const std::filesystem::path& saveDir) const;
    [[nodiscard]] static ApexSaveData LoadFromDir(const std::filesystem::path& saveDir);
};

[[nodiscard]] float EvaluateIslandHeight(float x, float z, std::uint32_t seed);
[[nodiscard]] forge::math::Vec3 EvaluateIslandNormal(float x, float z, std::uint32_t seed);
[[nodiscard]] IslandLayout BuildIslandLayout(std::uint32_t seed = 202608U);

[[nodiscard]] forge::math::IVec2 WorldToNavCell(float x, float z);
[[nodiscard]] forge::math::Vec2 NavCellToWorld(const forge::math::IVec2& cell);

[[nodiscard]] forge::assets::MeshData BuildTerrainMesh(std::uint32_t seed);
[[nodiscard]] forge::assets::MeshData BuildWaterMesh();
[[nodiscard]] forge::assets::MeshData BuildStructuresMesh(const IslandLayout& layout);
[[nodiscard]] forge::assets::MeshData BuildPalmFoliageMesh(const IslandLayout& layout, std::uint32_t seed);
[[nodiscard]] forge::assets::MeshData BuildTrooperMesh(const forge::math::Vec4& jerseyColor);
[[nodiscard]] forge::assets::MeshData BuildGliderMesh();
[[nodiscard]] forge::assets::MeshData BuildLootBeaconMesh(LootType type);
[[nodiscard]] forge::assets::MeshData BuildStormWallMesh(std::uint32_t segments = 64);

[[nodiscard]] forge::assets::PbrMaterialAsset CreateIslandMaterial();
[[nodiscard]] forge::assets::PbrMaterialAsset CreateStormWallMaterial();

} // namespace apex_drop
