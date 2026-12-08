#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Math.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace peak_climber {

constexpr int kNumVehicles = 4;
constexpr int kNumStages = 4;
constexpr int kNumUpgradeCategories = 4;
constexpr int kMaxUpgradeLevel = 5;

enum class UpgradeCategory : std::uint8_t {
    Engine = 0,
    Suspension,
    Tires,
    FuelTank
};

enum class DriveMode : std::uint8_t {
    RWD = 0,
    FWD,
    AWD
};

struct StageSpec {
    std::string id;
    std::string name;
    std::string subtitle;
    float gravity{-9.81f};
    float terrainFriction{1.0f};
    float hillAmplitude{1.0f};
    float hillFrequency{1.0f};
    std::uint32_t seed{101};
    int unlockCost{0};
    forge::math::Vec4 surfaceColor{0.25f, 0.58f, 0.22f, 1.0f};
    forge::math::Vec4 soilColor{0.34f, 0.24f, 0.16f, 1.0f};
    forge::math::Vec4 rockColor{0.24f, 0.22f, 0.22f, 1.0f};
    forge::math::Vec4 fogColor{0.68f, 0.78f, 0.90f, 1.0f};
    float surfaceRoughness{0.78f};
    float fogDensity{0.005f};
    float sunIntensity{3.6f};
};

struct VehicleSpec {
    std::string id;
    std::string name;
    std::string subtitle;
    int unlockCost{0};
    float chassisHalfW{1.15f};
    float chassisHalfH{0.34f};
    float chassisDensity{2.2f};
    float wheelbaseHalf{0.92f};
    float wheelAnchorY{-0.46f};
    float wheelRadius{0.44f};
    float wheelDensity{1.4f};
    float suspensionHertz{4.8f};
    float suspensionDamping{0.58f};
    float baseTorque{38.0f};
    float baseMaxWheelOmega{28.0f};
    float airPitchTorque{26.0f};
    float baseFuelSeconds{24.0f};
    DriveMode driveMode{DriveMode::RWD};
    forge::math::Vec4 paintColor{0.92f, 0.30f, 0.16f, 1.0f};
    forge::math::Vec4 accentColor{0.95f, 0.80f, 0.22f, 1.0f};
};

struct GameSettingsData {
    float masterVolume{0.85f};
    float musicVolume{0.50f};
    float sfxVolume{0.85f};
    bool lowPowerMode{false};
};

struct GameSaveData {
    int coins{250};
    int selectedVehicle{0};
    int selectedStage{0};
    std::array<bool, kNumVehicles> unlockedVehicles{true, false, false, false};
    std::array<bool, kNumStages> unlockedStages{true, false, false, false};
    std::array<std::array<int, kNumUpgradeCategories>, kNumVehicles> upgrades{};
    std::array<float, kNumStages> bestDistances{0.0f, 0.0f, 0.0f, 0.0f};
    GameSettingsData settings{};

    GameSaveData();
    [[nodiscard]] int UpgradeLevel(int vehicleIdx, UpgradeCategory cat) const;
    [[nodiscard]] int NextUpgradeCost(int vehicleIdx, UpgradeCategory cat) const;
    bool TryUpgrade(int vehicleIdx, UpgradeCategory cat);
    bool TryUnlockVehicle(int vehicleIdx);
    bool TryUnlockStage(int stageIdx);

    bool SaveToDir(const std::filesystem::path& saveDir) const;
    static GameSaveData LoadFromDir(const std::filesystem::path& saveDir);
};

[[nodiscard]] const std::array<StageSpec, kNumStages>& GetStages();
[[nodiscard]] const std::array<VehicleSpec, kNumVehicles>& GetVehicles();

/// @brief Deterministic terrain elevation y = h(x) for any world X coordinate.
[[nodiscard]] float EvaluateStageHeight(int stageIdx, float x);

/// @brief Procedural extruded 2.5D PBR terrain slab covering [xStart, xEnd].
[[nodiscard]] forge::assets::MeshData BuildTerrainChunkMesh(int stageIdx,
                                                            float xStart,
                                                            float xEnd,
                                                            float step = 0.75f);

/// @brief Procedural continuous distant mountain ridge backdrop ribbon for parallax depth.
[[nodiscard]] forge::assets::MeshData BuildBackdropRidgeMesh(int stageIdx,
                                                             float xStart,
                                                             float xEnd,
                                                             float zDepth,
                                                             float heightScale,
                                                             const forge::math::Vec4& tint);

/// @brief Procedural stylized roadside prop mesh (pine/cactus/crystal/radar beacon per stage).
[[nodiscard]] forge::assets::MeshData BuildStageDecorMesh(int stageIdx);

/// @brief Procedural stylized 3D vehicle chassis + cab + rollcage mesh.
[[nodiscard]] forge::assets::MeshData BuildVehicleChassisMesh(const VehicleSpec& spec);

/// @brief Procedural spoked rim + knobby tire wheel mesh oriented in XY plane (rotates around Z).
[[nodiscard]] forge::assets::MeshData BuildWheelMesh(float radius,
                                                     float width,
                                                     const forge::math::Vec4& rimColor);

/// @brief Procedural driver torso + helmet mesh attached above chassis.
[[nodiscard]] forge::assets::MeshData BuildDriverMesh(const forge::math::Vec4& suitColor);

/// @brief Procedural coin mesh in XY plane.
[[nodiscard]] forge::assets::MeshData BuildCoinMesh(float radius = 0.40f);

/// @brief Procedural fuel canister mesh with spout/handle silhouette.
[[nodiscard]] forge::assets::MeshData BuildFuelCanMesh();

/// @brief Generates textured procedural terrain PBR material tailored to a stage.
[[nodiscard]] forge::assets::PbrMaterialAsset CreateStageTerrainMaterial(const StageSpec& stage);

} // namespace peak_climber
