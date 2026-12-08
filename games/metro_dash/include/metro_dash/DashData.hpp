#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Math.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace metro_dash {

constexpr int kNumCharacters = 4;
constexpr int kNumPowerups = 4;
constexpr int kMaxPowerupLevel = 5;
constexpr float kLaneSpacing = 2.8f;

enum class PowerupType : std::uint8_t {
    Magnet = 0,
    Jetpack,
    Sneakers,
    Multiplier
};

struct CharacterSpec {
    std::string id;
    std::string name;
    std::string subtitle;
    int unlockCost{0};
    forge::math::Vec4 jacketColor{0.84f, 0.14f, 0.10f, 1.0f};
    forge::math::Vec4 trimColor{0.18f, 0.78f, 0.96f, 1.0f};
    forge::math::Vec4 pantsColor{0.09f, 0.12f, 0.18f, 1.0f};
    forge::math::Vec4 boardColor{0.96f, 0.54f, 0.10f, 1.0f};
};

struct DashSettingsData {
    float masterVolume{0.85f};
    float musicVolume{0.50f};
    float sfxVolume{0.85f};
    bool lowPowerMode{false};
};

struct DashSaveData {
    int coins{300};
    int highScore{0};
    float bestDistance{0.0f};
    int hoverboards{3};
    int selectedCharacter{0};
    std::array<bool, kNumCharacters> unlockedCharacters{true, false, false, false};
    std::array<int, kNumPowerups> powerupLevels{1, 1, 1, 1};
    DashSettingsData settings{};

    [[nodiscard]] int PowerupLevel(PowerupType type) const;
    [[nodiscard]] int NextUpgradeCost(PowerupType type) const;
    [[nodiscard]] float PowerupDuration(PowerupType type) const;
    bool TryUpgradePowerup(PowerupType type);
    bool TryUnlockCharacter(int idx);
    bool TryBuyHoverboard(int cost = 50);

    bool SaveToDir(const std::filesystem::path& saveDir) const;
    static DashSaveData LoadFromDir(const std::filesystem::path& saveDir);
};

[[nodiscard]] const std::array<CharacterSpec, kNumCharacters>& GetCharacters();

/// @brief 3-lane track segment with gravel ballast, 6 steel rails, crossties, and station curb walls.
[[nodiscard]] forge::assets::MeshData BuildTrackSegmentMesh(float lengthZ = 30.0f);

/// @brief Overhead steel catenary signal arch spanning all 3 lanes.
[[nodiscard]] forge::assets::MeshData BuildOverheadGantryMesh();

/// @brief Articulated 10.5m PBR metro passenger train boxcar (windows, ribs, bogies, lamps).
[[nodiscard]] forge::assets::MeshData BuildTrainCarMesh(const forge::math::Vec4& bodyColor,
                                                        const forge::math::Vec4& stripeColor);

/// @brief Sloped yellow-and-steel ramp connecting track surface (y=0) up to train roof (y=3.25).
[[nodiscard]] forge::assets::MeshData BuildTrainRampMesh();

/// @brief Low jumpable striped track barricade (y = 0 .. 1.05m).
[[nodiscard]] forge::assets::MeshData BuildLowBarrierMesh();

/// @brief High overhead portal sign beam (clearance y = 0 .. 1.25m, solid 1.25 .. 3.0m -> roll under).
[[nodiscard]] forge::assets::MeshData BuildHighBarrierMesh();

/// @brief Stylized power-up pickup mesh (Magnet, Jetpack, Sneakers, 2X Star).
[[nodiscard]] forge::assets::MeshData BuildPowerupMesh(PowerupType type);

/// @brief Spinning beveled gold coin mesh.
[[nodiscard]] forge::assets::MeshData BuildCoinMesh(float radius = 0.38f);

/// @brief Stylized hoverboard deck with thrusters.
[[nodiscard]] forge::assets::MeshData BuildHoverboardMesh(const forge::math::Vec4& deckColor);

/// @brief Builds skinned runner mesh (joints 0..6 OR offset by baseJoint for guard character).
[[nodiscard]] forge::assets::MeshData BuildSkinnedRunnerMesh(const CharacterSpec& spec,
                                                             int baseJoint = 0);

/// @brief Track gravel + wooden tie 512x512 procedural PBR material.
[[nodiscard]] forge::assets::PbrMaterialAsset CreateTrackMaterial();

} // namespace metro_dash
