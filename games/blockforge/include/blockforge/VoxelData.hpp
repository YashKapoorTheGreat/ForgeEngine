#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Math.hpp"
#include "forge/gameplay/GameSettings.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace blockforge {

inline constexpr int kChunkSizeX = 16;
inline constexpr int kChunkSizeY = 48;
inline constexpr int kChunkSizeZ = 16;
inline constexpr int kChunkVolume = kChunkSizeX * kChunkSizeY * kChunkSizeZ;
inline constexpr int kLightPad = 4;
inline constexpr int kLightSpanX = kChunkSizeX + kLightPad * 2; // 24
inline constexpr int kLightSpanZ = kChunkSizeZ + kLightPad * 2; // 24
inline constexpr int kLightVolume = kLightSpanX * kChunkSizeY * kLightSpanZ;
inline constexpr int kWaterLevel = 14;
inline constexpr int kHotbarSlots = 9;
inline constexpr int kMainInventorySlots = 27; // 3 rows x 9 cols
inline constexpr int kTotalInventorySlots = kHotbarSlots + kMainInventorySlots; // 36
inline constexpr int kMaxStackSize = 64;
inline constexpr int kNumRecipes = 14;
inline constexpr int kNumAtlasTiles = 28;

enum class BlockId : std::uint8_t {
    Air = 0,
    Grass = 1,
    Dirt = 2,
    Stone = 3,
    Sand = 4,
    Sandstone = 5,
    WoodLog = 6,
    Leaves = 7,
    Planks = 8,
    Cobble = 9,
    Brick = 10,
    Glass = 11,
    Torch = 12,
    CoalOre = 13,
    IronOre = 14,
    GoldOre = 15,
    DiamondOre = 16,
    Snow = 17,
    Cactus = 18,
    Water = 19,
    Bedrock = 20,
    OakSlab = 21,
    TallGrass = 22,
    Wildflower = 23,
    Glowstone = 24,
    Campfire = 25,
    Stick = 26,
    CraftingTable = 27,
    Count
};

enum class BiomeId : std::uint8_t {
    EmeraldPlains = 0,
    SunfireDesert = 1,
    FrostpinePeaks = 2,
    QuarryMesa = 3,
};

struct BlockSpec {
    std::string name;
    bool solid{true};
    bool transparent{false};
    bool alphaCutout{false};
    bool emissive{false};
    bool crossPlant{false};
    float hardnessSec{0.5f};
    std::uint8_t lightAttenuation{15U};
    std::uint8_t emissiveLevel{0U};
    float blockHeight{1.0f};
    int tileTop{0};
    int tileSide{0};
    int tileBottom{0};
    forge::math::Vec4 iconColor{1.0f};
};

struct CraftRecipe {
    std::string title;
    std::string summary;
    std::uint8_t width{1};
    std::uint8_t height{1};
    bool requiresTable{false};
    std::array<BlockId, 9> pattern{};
    BlockId outputBlock{BlockId::Air}; // Air = pickaxe upgrade
    int outputCount{1};
    int outputPickTier{0};       // 1=Wood, 2=Stone, 3=Iron, 4=Diamond
    int outputDurability{0};
};

struct ItemStack {
    BlockId id{BlockId::Air};
    int count{0};

    [[nodiscard]] bool Empty() const { return id == BlockId::Air || count <= 0; }
    void Clear() {
        id = BlockId::Air;
        count = 0;
    }
};

using CraftGridSlot = ItemStack;

struct VoxelChunk {
    int cx{0};
    int cz{0};
    std::array<BlockId, kChunkVolume> blocks{};
    bool dirty{true};
    bool modifiedByPlayer{false};

    [[nodiscard]] static std::size_t Index(int lx, int ly, int lz) {
        return (static_cast<std::size_t>(ly) * static_cast<std::size_t>(kChunkSizeZ) +
                static_cast<std::size_t>(lz)) *
                   static_cast<std::size_t>(kChunkSizeX) +
               static_cast<std::size_t>(lx);
    }

    [[nodiscard]] BlockId Get(int lx, int ly, int lz) const {
        if (lx < 0 || lx >= kChunkSizeX || ly < 0 || ly >= kChunkSizeY || lz < 0 ||
            lz >= kChunkSizeZ) {
            return BlockId::Air;
        }
        return blocks[Index(lx, ly, lz)];
    }

    void Set(int lx, int ly, int lz, BlockId id) {
        if (lx >= 0 && lx < kChunkSizeX && ly >= 0 && ly < kChunkSizeY && lz >= 0 &&
            lz < kChunkSizeZ) {
            blocks[Index(lx, ly, lz)] = id;
            dirty = true;
        }
    }
};

struct ChunkMeshInput {
    std::array<std::array<VoxelChunk, 3>, 3> grid{}; // [dz + 1][dx + 1], center at [1][1]
    std::array<std::array<bool, 3>, 3> present{};

    [[nodiscard]] BlockId SampleLocal(int lx, int wy, int lz) const;
};

struct ChunkMeshOutput {
    forge::assets::MeshData opaqueMesh;
    forge::assets::MeshData cutoutMesh;
    forge::assets::MeshData waterMesh;
    std::uint32_t greedyQuadCount{0};
    std::uint32_t candidateFaceCount{0};
};

struct BlockSettings {
    float masterVolume{0.85f};
    float musicVolume{0.45f};
    float sfxVolume{0.85f};
    bool lowPowerMode{false};
    int viewDistance{3};
};

struct BlockforgeSaveData {
    std::uint32_t worldSeed{202607U};
    forge::math::Vec3 playerPos{8.0f, 25.0f, 8.0f};
    float yaw{1.57f};
    float pitch{-0.10f};
    float timeOfDay{0.26f}; // 0..1 (0.25 = bright morning, 0.75 = midnight)
    int selectedSlot{0};
    int pickaxeTier{1}; // 0=Hand, 1=Wood, 2=Stone, 3=Iron, 4=Diamond
    int toolDurability{60};
    int toolMaxDurability{60};
    float health{20.0f};
    float hunger{20.0f};
    int mobsDefeated{0};
    std::array<ItemStack, kTotalInventorySlots> slots{}; // 0..8 = Hotbar 1-9, 9..35 = 3x9 Backpack
    std::unordered_map<std::int64_t, std::vector<std::uint8_t>> editedChunks;
    BlockSettings settings;
    forge::gameplay::GameSettings controlSettings;

    BlockforgeSaveData();

    [[nodiscard]] int CountItem(BlockId id) const;
    int AddItem(BlockId id, int count);
    bool ConsumeItem(BlockId id, int count);
    int ConsumeSlot(int slotIdx, int count);

    [[nodiscard]] BlockId HotbarBlock(int slot) const;
    [[nodiscard]] int HotbarCount(int slot) const;
    void SetHotbarBlock(int slot, BlockId id, int count = 1);

    [[nodiscard]] bool CanCraft(int recipeIdx) const;
    bool TryCraft(int recipeIdx);
    [[nodiscard]] const CraftRecipe* MatchGridRecipe(const std::array<ItemStack, 9>& grid,
                                                     int gridSize) const;
    bool TryCraftFromGrid(std::array<ItemStack, 9>& grid, int gridSize);
    bool HandleSlotClick(int slotIdx, ItemStack& cursor, bool rightClick, bool shiftClick);
    bool HandleCraftCellClick(std::array<ItemStack, 9>& grid,
                              int cellIdx,
                              ItemStack& cursor,
                              bool rightClick);
    bool HandleCraftOutputClick(std::array<ItemStack, 9>& grid,
                                int gridSize,
                                ItemStack& cursor,
                                bool shiftClick);
    bool AutoFillRecipeToGrid(int recipeIdx, std::array<ItemStack, 9>& grid, int gridSize);
    void ReturnGridToInventory(std::array<ItemStack, 9>& grid, int gridSize);
    void ReturnGridAndCursorToInventory(std::array<ItemStack, 9>& grid,
                                        int gridSize,
                                        ItemStack& cursor);
    bool SaveToDir(const std::filesystem::path& saveDir) const;
    static BlockforgeSaveData LoadFromDir(const std::filesystem::path& saveDir);
};

[[nodiscard]] std::int64_t PackChunkKey(int cx, int cz);
[[nodiscard]] const BlockSpec& GetBlockSpec(BlockId id);
[[nodiscard]] const std::array<CraftRecipe, kNumRecipes>& GetCraftRecipes();
[[nodiscard]] BiomeId EvaluateBiome(int wx, int wz, std::uint32_t seed);
[[nodiscard]] const char* BiomeDisplayName(BiomeId b);
[[nodiscard]] int EvaluateSurfaceHeight(int wx, int wz, std::uint32_t seed);

void GenerateChunkTerrain(VoxelChunk& chunk, std::uint32_t seed);

/// @brief Computes 0-15 sunlight & emissive blocklight propagation across [ -4..19 ] x [0..47] x [ -4..19 ].
void ComputeChunkLighting(const ChunkMeshInput& input, std::vector<std::uint8_t>& outPackedLight);
[[nodiscard]] inline std::uint8_t ExtractSkyLight(std::uint8_t packed) {
    return static_cast<std::uint8_t>((packed >> 4U) & 0xFU);
}
[[nodiscard]] inline std::uint8_t ExtractBlockLight(std::uint8_t packed) {
    return static_cast<std::uint8_t>(packed & 0xFU);
}
[[nodiscard]] std::size_t LightBufferIndex(int lx, int ly, int lz);

/// @brief Greedy-meshes chunk using real 3x3 neighbors, integer local vertices, smooth light + AO quad flip.
[[nodiscard]] ChunkMeshOutput BuildChunkMeshes(const ChunkMeshInput& input);

/// @brief Legacy single-chunk helper wrapped around ChunkMeshInput (fills center + 3x3 procedural rim).
[[nodiscard]] forge::assets::MeshData BuildChunkMesh(
    const VoxelChunk& chunk, const std::function<BlockId(int wx, int wy, int wz)>& sampleWorld);

[[nodiscard]] forge::assets::MeshData BuildSelectionBoxMesh();
[[nodiscard]] forge::assets::MeshData BuildSheepMobMesh();
[[nodiscard]] forge::assets::MeshData BuildSlimeMobMesh();
[[nodiscard]] forge::assets::MeshData BuildDropItemMesh(BlockId id);

[[nodiscard]] forge::assets::PbrMaterialAsset CreateBlockAtlasMaterial();
[[nodiscard]] forge::assets::PbrMaterialAsset CreateBlockCutoutMaterial();
[[nodiscard]] forge::assets::PbrMaterialAsset CreateBlockWaterMaterial();

} // namespace blockforge
