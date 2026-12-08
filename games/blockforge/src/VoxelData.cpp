#include "blockforge/VoxelData.hpp"

#include "forge/assets/AssetImporters.hpp"
#include "forge/gameplay/SaveSystem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <nlohmann/json.hpp>

namespace blockforge {

namespace {

std::uint32_t Hash3(int x, int y, int z, std::uint32_t seed) {
    std::uint32_t h = seed ^ (static_cast<std::uint32_t>(x) * 374761393U) ^
                      (static_cast<std::uint32_t>(y) * 668265263U) ^
                      (static_cast<std::uint32_t>(z) * 2147483647U);
    h = (h ^ (h >> 13U)) * 1274126177U;
    return h ^ (h >> 16U);
}

float Hash01(int x, int z, std::uint32_t seed) {
    return static_cast<float>(Hash3(x, 0, z, seed) & 0xFFFFU) / 65535.0f;
}

float Smooth01(float t) {
    return t * t * (3.0f - 2.0f * t);
}

float ValueNoise2D(float x, float z, std::uint32_t seed) {
    const int x0 = static_cast<int>(std::floor(x));
    const int z0 = static_cast<int>(std::floor(z));
    const float fx = Smooth01(x - static_cast<float>(x0));
    const float fz = Smooth01(z - static_cast<float>(z0));
    const float a = Hash01(x0, z0, seed);
    const float b = Hash01(x0 + 1, z0, seed);
    const float c = Hash01(x0, z0 + 1, seed);
    const float d = Hash01(x0 + 1, z0 + 1, seed);
    const float ab = a + (b - a) * fx;
    const float cd = c + (d - c) * fx;
    return ab + (cd - ab) * fz;
}

float Fbm2D(float x, float z, std::uint32_t seed, int octaves) {
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * ValueNoise2D(x * freq, z * freq, seed + static_cast<std::uint32_t>(i * 977));
        norm += amp;
        amp *= 0.5f;
        freq *= 2.03f;
    }
    return sum / std::max(0.001f, norm);
}

float Noise3D(float x, float y, float z, std::uint32_t seed) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const int zi = static_cast<int>(std::floor(z));
    const float fx = Smooth01(x - static_cast<float>(xi));
    const float fy = Smooth01(y - static_cast<float>(yi));
    const float fz = Smooth01(z - static_cast<float>(zi));
    auto h = [&](int dx, int dy, int dz) {
        return static_cast<float>(Hash3(xi + dx, yi + dy, zi + dz, seed) & 0xFFFFU) / 65535.0f;
    };
    const float c000 = h(0, 0, 0);
    const float c100 = h(1, 0, 0);
    const float c010 = h(0, 1, 0);
    const float c110 = h(1, 1, 0);
    const float c001 = h(0, 0, 1);
    const float c101 = h(1, 0, 1);
    const float c011 = h(0, 1, 1);
    const float c111 = h(1, 1, 1);
    const float x00 = c000 + (c100 - c000) * fx;
    const float x10 = c010 + (c110 - c010) * fx;
    const float x01 = c001 + (c101 - c001) * fx;
    const float x11 = c011 + (c111 - c011) * fx;
    const float y0 = x00 + (x10 - x00) * fy;
    const float y1 = x01 + (x11 - x01) * fy;
    return y0 + (y1 - y0) * fz;
}

int WrapFloorDiv(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) {
        --q;
    }
    return q;
}

int WrapFloorMod(int a, int b) {
    int r = a % b;
    if (r < 0) {
        r += std::abs(b);
    }
    return r;
}

void AppendBox(forge::assets::MeshData& m,
               const forge::math::Vec3& center,
               const forge::math::Vec3& halfExt,
               const forge::math::Vec4& col) {
    const forge::math::Vec3 mn = center - halfExt;
    const forge::math::Vec3 mx = center + halfExt;
    struct QuadFace {
        forge::math::Vec3 p0, p1, p2, p3, n;
    };
    const QuadFace qf[6] = {
        {{mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}, {0, 1, 0}},
        {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z}, {0, -1, 0}},
        {{mx.x, mn.y, mx.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {1, 0, 0}},
        {{mn.x, mn.y, mn.z}, {mn.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mn.x, mx.y, mn.z}, {-1, 0, 0}},
        {{mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}, {0, 0, 1}},
        {{mx.x, mn.y, mn.z}, {mn.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {0, 0, -1}},
    };
    for (const auto& f : qf) {
        const std::uint32_t vb = static_cast<std::uint32_t>(m.vertices.size());
        forge::assets::Vertex v0, v1, v2, v3;
        v0.position = f.p0; v0.normal = f.n; v0.color = col; v0.uv = {0, 1};
        v1.position = f.p1; v1.normal = f.n; v1.color = col; v1.uv = {1, 1};
        v2.position = f.p2; v2.normal = f.n; v2.color = col; v2.uv = {1, 0};
        v3.position = f.p3; v3.normal = f.n; v3.color = col; v3.uv = {0, 0};
        m.vertices.insert(m.vertices.end(), {v0, v1, v2, v3});
        m.indices.insert(m.indices.end(), {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
    }
}

} // namespace

BlockId ChunkMeshInput::SampleLocal(int lx, int wy, int lz) const {
    if (wy < 0) return BlockId::Bedrock;
    if (wy >= kChunkSizeY) return BlockId::Air;
    const int dx = WrapFloorDiv(lx, kChunkSizeX);
    const int dz = WrapFloorDiv(lz, kChunkSizeZ);
    const int nx = dx + 1;
    const int nz = dz + 1;
    if (nx < 0 || nx >= 3 || nz < 0 || nz >= 3) {
        return BlockId::Air;
    }
    const auto snz = static_cast<std::size_t>(nz);
    const auto snx = static_cast<std::size_t>(nx);
    if (!present[snz][snx]) {
        return BlockId::Air;
    }
    return grid[snz][snx].Get(WrapFloorMod(lx, kChunkSizeX), wy, WrapFloorMod(lz, kChunkSizeZ));
}

std::size_t LightBufferIndex(int lx, int ly, int lz) {
    const int px = std::clamp(lx + kLightPad, 0, kLightSpanX - 1);
    const int pz = std::clamp(lz + kLightPad, 0, kLightSpanZ - 1);
    const int py = std::clamp(ly, 0, kChunkSizeY - 1);
    return (static_cast<std::size_t>(py) * static_cast<std::size_t>(kLightSpanZ) +
            static_cast<std::size_t>(pz)) *
               static_cast<std::size_t>(kLightSpanX) +
           static_cast<std::size_t>(px);
}

std::int64_t PackChunkKey(int cx, int cz) {
    const std::uint64_t ux = static_cast<std::uint64_t>(static_cast<std::uint32_t>(cx));
    const std::uint64_t uz = static_cast<std::uint64_t>(static_cast<std::uint32_t>(cz));
    return static_cast<std::int64_t>((ux << 32ULL) | uz);
}

const BlockSpec& GetBlockSpec(BlockId id) {
    static const std::array<BlockSpec, static_cast<std::size_t>(BlockId::Count)> kSpecs{{
        {"Air", false, true, false, false, false, 0.0f, 1U, 0U, 1.0f, 0, 0, 0, {0, 0, 0, 0}},
        {"Grass", true, false, false, false, false, 0.30f, 15U, 0U, 1.0f, 0, 1, 2, {0.34f, 0.78f, 0.28f, 1.0f}},
        {"Dirt", true, false, false, false, false, 0.28f, 15U, 0U, 1.0f, 2, 2, 2, {0.56f, 0.38f, 0.24f, 1.0f}},
        {"Stone", true, false, false, false, false, 0.95f, 15U, 0U, 1.0f, 3, 3, 3, {0.55f, 0.58f, 0.62f, 1.0f}},
        {"Sand", true, false, false, false, false, 0.25f, 15U, 0U, 1.0f, 4, 4, 4, {0.90f, 0.82f, 0.56f, 1.0f}},
        {"Sandstone", true, false, false, false, false, 0.80f, 15U, 0U, 1.0f, 5, 5, 5, {0.82f, 0.72f, 0.46f, 1.0f}},
        {"Wood Log", true, false, false, false, false, 0.65f, 15U, 0U, 1.0f, 7, 6, 7, {0.46f, 0.32f, 0.18f, 1.0f}},
        {"Leaves", true, true, true, false, false, 0.18f, 2U, 0U, 1.0f, 8, 8, 8, {0.24f, 0.62f, 0.24f, 1.0f}},
        {"Planks", true, false, false, false, false, 0.55f, 15U, 0U, 1.0f, 9, 9, 9, {0.74f, 0.55f, 0.32f, 1.0f}},
        {"Cobble", true, false, false, false, false, 1.05f, 15U, 0U, 1.0f, 10, 10, 10, {0.46f, 0.50f, 0.54f, 1.0f}},
        {"Bricks", true, false, false, false, false, 1.15f, 15U, 0U, 1.0f, 11, 11, 11, {0.72f, 0.32f, 0.26f, 1.0f}},
        {"Glass", true, true, true, false, false, 0.22f, 1U, 0U, 1.0f, 12, 12, 12, {0.62f, 0.90f, 0.98f, 1.0f}},
        {"Torch", false, true, true, true, false, 0.08f, 1U, 14U, 1.0f, 13, 13, 13, {1.0f, 0.78f, 0.24f, 1.0f}},
        {"Coal Ore", true, false, false, false, false, 1.15f, 15U, 0U, 1.0f, 14, 14, 14, {0.25f, 0.26f, 0.28f, 1.0f}},
        {"Iron Ore", true, false, false, false, false, 1.45f, 15U, 0U, 1.0f, 15, 15, 15, {0.78f, 0.68f, 0.60f, 1.0f}},
        {"Gold Ore", true, false, false, false, false, 1.60f, 15U, 0U, 1.0f, 16, 16, 16, {0.98f, 0.82f, 0.22f, 1.0f}},
        {"Diamond Ore", true, false, false, false, false, 2.00f, 15U, 0U, 1.0f, 17, 17, 17, {0.30f, 0.94f, 1.0f, 1.0f}},
        {"Snow", true, false, false, false, false, 0.22f, 15U, 0U, 1.0f, 18, 18, 18, {0.94f, 0.97f, 1.0f, 1.0f}},
        {"Cactus", true, false, false, false, false, 0.35f, 15U, 0U, 1.0f, 19, 19, 19, {0.22f, 0.62f, 0.26f, 1.0f}},
        {"Water", false, true, false, false, false, 99.0f, 2U, 0U, 0.86f, 20, 20, 20, {0.18f, 0.50f, 0.90f, 1.0f}},
        {"Bedrock", true, false, false, false, false, -1.0f, 15U, 0U, 1.0f, 21, 21, 21, {0.16f, 0.17f, 0.20f, 1.0f}},
        {"Oak Slab", true, true, false, false, false, 0.45f, 1U, 0U, 0.5f, 9, 9, 9, {0.78f, 0.58f, 0.34f, 1.0f}},
        {"Tall Grass", false, true, true, false, true, 0.05f, 1U, 0U, 1.0f, 22, 22, 22, {0.32f, 0.78f, 0.28f, 1.0f}},
        {"Wildflower", false, true, true, false, true, 0.05f, 1U, 0U, 1.0f, 23, 23, 23, {0.98f, 0.78f, 0.24f, 1.0f}},
        {"Glowstone", true, false, false, true, false, 0.40f, 15U, 15U, 1.0f, 24, 24, 24, {1.0f, 0.88f, 0.48f, 1.0f}},
        {"Campfire", false, true, true, true, false, 0.30f, 1U, 13U, 0.4f, 25, 25, 25, {1.0f, 0.52f, 0.18f, 1.0f}},
        {"Stick", false, true, false, false, false, 0.0f, 1U, 0U, 1.0f, 6, 6, 6, {0.68f, 0.46f, 0.24f, 1.0f}},
        {"Craft Table", true, false, false, false, false, 0.65f, 15U, 0U, 1.0f, 26, 27, 9, {0.78f, 0.52f, 0.28f, 1.0f}},
    }};
    const auto ui = static_cast<std::size_t>(id);
    if (ui >= kSpecs.size()) {
        return kSpecs[0];
    }
    return kSpecs[ui];
}

const std::array<CraftRecipe, kNumRecipes>& GetCraftRecipes() {
    static const std::array<CraftRecipe, kNumRecipes> kRecipes{{
        // --- 2x2 Inventory (also works in 3x3 Crafting Table) ---
        {"Planks (x4)", "1x Wood Log -> 4x Planks [2x2]", 1, 1, false,
         {BlockId::WoodLog}, BlockId::Planks, 4, 0, 0},
        {"Sticks (x4)", "2x Planks (vertical) -> 4x Sticks [2x2]", 1, 2, false,
         {BlockId::Planks, BlockId::Planks}, BlockId::Stick, 4, 0, 0},
        {"Crafting Table", "2x2 Planks -> 3x3 Crafting Table [2x2]", 2, 2, false,
         {BlockId::Planks, BlockId::Planks, BlockId::Planks, BlockId::Planks},
         BlockId::CraftingTable, 1, 0, 0},
        {"Torches (x4)", "Coal Ore over Stick -> 4x Torches [2x2]", 1, 2, false,
         {BlockId::CoalOre, BlockId::Stick}, BlockId::Torch, 4, 0, 0},
        {"Masonry Bricks (x4)", "2x2 Cobble -> 4x Bricks [2x2]", 2, 2, false,
         {BlockId::Cobble, BlockId::Cobble, BlockId::Cobble, BlockId::Cobble},
         BlockId::Brick, 4, 0, 0},
        {"Sandstone (x4)", "2x2 Sand -> 4x Sandstone [2x2]", 2, 2, false,
         {BlockId::Sand, BlockId::Sand, BlockId::Sand, BlockId::Sand},
         BlockId::Sandstone, 4, 0, 0},
        {"Crystal Glass (x2)", "2x Sand (horizontal) -> 2x Glass [2x2]", 2, 1, false,
         {BlockId::Sand, BlockId::Sand}, BlockId::Glass, 2, 0, 0},
        {"Sun Glowstone (x2)", "2x2 Checker Gold + Glass -> Glowstone [2x2]", 2, 2, false,
         {BlockId::GoldOre, BlockId::Glass, BlockId::Glass, BlockId::GoldOre},
         BlockId::Glowstone, 2, 0, 0},

        // --- 3x3 Crafting Table Only ---
        {"Oak Slabs (x6)", "3x Planks row -> 6x Slabs [3x3 Table]", 3, 1, true,
         {BlockId::Planks, BlockId::Planks, BlockId::Planks},
         BlockId::OakSlab, 6, 0, 0},
        {"Campfire Hearth", "Stick + Coal + 3x Logs -> Campfire [3x3 Table]", 3, 3, true,
         {BlockId::Air, BlockId::Stick, BlockId::Air,
          BlockId::Stick, BlockId::CoalOre, BlockId::Stick,
          BlockId::WoodLog, BlockId::WoodLog, BlockId::WoodLog},
         BlockId::Campfire, 1, 0, 0},
        {"Wood Pickaxe", "3x Planks + 2x Sticks -> 60 Durability [3x3 Table]", 3, 3, true,
         {BlockId::Planks, BlockId::Planks, BlockId::Planks,
          BlockId::Air, BlockId::Stick, BlockId::Air,
          BlockId::Air, BlockId::Stick, BlockId::Air},
         BlockId::Air, 1, 1, 60},
        {"Stone Pickaxe", "3x Cobble + 2x Sticks -> Tier 2 (132 Dur) [3x3 Table]", 3, 3, true,
         {BlockId::Cobble, BlockId::Cobble, BlockId::Cobble,
          BlockId::Air, BlockId::Stick, BlockId::Air,
          BlockId::Air, BlockId::Stick, BlockId::Air},
         BlockId::Air, 1, 2, 132},
        {"Iron Pickaxe", "3x Iron Ore + 2x Sticks -> Tier 3 (251 Dur) [3x3 Table]", 3, 3, true,
         {BlockId::IronOre, BlockId::IronOre, BlockId::IronOre,
          BlockId::Air, BlockId::Stick, BlockId::Air,
          BlockId::Air, BlockId::Stick, BlockId::Air},
         BlockId::Air, 1, 3, 251},
        {"Diamond Pickaxe", "3x Diamond + 2x Sticks -> Tier 4 (1561 Dur) [3x3]", 3, 3, true,
         {BlockId::DiamondOre, BlockId::DiamondOre, BlockId::DiamondOre,
          BlockId::Air, BlockId::Stick, BlockId::Air,
          BlockId::Air, BlockId::Stick, BlockId::Air},
         BlockId::Air, 1, 4, 1561},
    }};
    return kRecipes;
}

BlockforgeSaveData::BlockforgeSaveData() {
    for (auto& sl : slots) sl.Clear();
    // Hotbar (0..8): primary building & tool blocks
    slots[0] = {BlockId::Planks, 24};
    slots[1] = {BlockId::Cobble, 24};
    slots[2] = {BlockId::OakSlab, 16};
    slots[3] = {BlockId::Glass, 12};
    slots[4] = {BlockId::Torch, 14};
    slots[5] = {BlockId::WoodLog, 12};
    slots[6] = {BlockId::Brick, 16};
    slots[7] = {BlockId::Glowstone, 6};
    slots[8] = {BlockId::CraftingTable, 1};

    // Main 3x9 Inventory Backpack (9..35)
    slots[9] = {BlockId::Dirt, 16};
    slots[10] = {BlockId::Sand, 12};
    slots[11] = {BlockId::Stick, 8};
    slots[12] = {BlockId::CoalOre, 4};
    slots[13] = {BlockId::IronOre, 6};
}

int BlockforgeSaveData::CountItem(BlockId id) const {
    if (id == BlockId::Air) return 0;
    int total = 0;
    for (const auto& sl : slots) {
        if (!sl.Empty() && sl.id == id) {
            total += sl.count;
        }
    }
    return total;
}

int BlockforgeSaveData::AddItem(BlockId id, int count) {
    if (id == BlockId::Air || count <= 0) return count;
    int rem = count;
    // 1. Fill existing partial stacks first (Hotbar then Backpack)
    for (auto& sl : slots) {
        if (!sl.Empty() && sl.id == id && sl.count < kMaxStackSize) {
            const int take = std::min(rem, kMaxStackSize - sl.count);
            sl.count += take;
            rem -= take;
            if (rem <= 0) return 0;
        }
    }
    // 2. Claim empty slots (Hotbar 0..8 first, then Backpack 9..35)
    for (auto& sl : slots) {
        if (sl.Empty()) {
            const int take = std::min(rem, kMaxStackSize);
            sl = {id, take};
            rem -= take;
            if (rem <= 0) return 0;
        }
    }
    return rem;
}

bool BlockforgeSaveData::ConsumeItem(BlockId id, int count) {
    if (id == BlockId::Air || count <= 0) return true;
    if (CountItem(id) < count) return false;
    int need = count;
    // Consume from Backpack first so Hotbar stays stocked until needed
    for (int i = kTotalInventorySlots - 1; i >= 0 && need > 0; --i) {
        auto& sl = slots[static_cast<std::size_t>(i)];
        if (!sl.Empty() && sl.id == id) {
            const int take = std::min(need, sl.count);
            sl.count -= take;
            need -= take;
            if (sl.count <= 0) sl.Clear();
        }
    }
    return true;
}

int BlockforgeSaveData::ConsumeSlot(int slotIdx, int count) {
    if (slotIdx < 0 || slotIdx >= kTotalInventorySlots || count <= 0) return 0;
    auto& sl = slots[static_cast<std::size_t>(slotIdx)];
    if (sl.Empty()) return 0;
    const int take = std::min(count, sl.count);
    sl.count -= take;
    if (sl.count <= 0) sl.Clear();
    return take;
}

BlockId BlockforgeSaveData::HotbarBlock(int slot) const {
    const int s = std::clamp(slot, 0, kHotbarSlots - 1);
    const auto& sl = slots[static_cast<std::size_t>(s)];
    return sl.Empty() ? BlockId::Air : sl.id;
}

int BlockforgeSaveData::HotbarCount(int slot) const {
    const int s = std::clamp(slot, 0, kHotbarSlots - 1);
    const auto& sl = slots[static_cast<std::size_t>(s)];
    return sl.Empty() ? 0 : sl.count;
}

void BlockforgeSaveData::SetHotbarBlock(int slot, BlockId id, int count) {
    if (slot < 0 || slot >= kHotbarSlots) return;
    if (static_cast<std::size_t>(id) >= static_cast<std::size_t>(BlockId::Count)) return;
    if (id == BlockId::Air || count <= 0) {
        slots[static_cast<std::size_t>(slot)].Clear();
    } else {
        slots[static_cast<std::size_t>(slot)] = {id, std::clamp(count, 1, kMaxStackSize)};
    }
}

bool BlockforgeSaveData::CanCraft(int recipeIdx) const {
    if (recipeIdx < 0 || recipeIdx >= kNumRecipes) {
        return false;
    }
    const auto& r = GetCraftRecipes()[static_cast<std::size_t>(recipeIdx)];
    std::array<int, static_cast<std::size_t>(BlockId::Count)> needed{};
    const int patCount = static_cast<int>(r.width) * static_cast<int>(r.height);
    for (int i = 0; i < patCount; ++i) {
        const BlockId ing = r.pattern[static_cast<std::size_t>(i)];
        if (ing != BlockId::Air) {
            ++needed[static_cast<std::size_t>(ing)];
        }
    }
    for (std::size_t b = 1; b < needed.size(); ++b) {
        if (needed[b] > 0 && CountItem(static_cast<BlockId>(b)) < needed[b]) {
            return false;
        }
    }
    return true;
}

bool BlockforgeSaveData::TryCraft(int recipeIdx) {
    if (!CanCraft(recipeIdx)) {
        return false;
    }
    const auto& r = GetCraftRecipes()[static_cast<std::size_t>(recipeIdx)];
    const int patCount = static_cast<int>(r.width) * static_cast<int>(r.height);
    for (int i = 0; i < patCount; ++i) {
        const BlockId ing = r.pattern[static_cast<std::size_t>(i)];
        if (ing != BlockId::Air) {
            ConsumeItem(ing, 1);
        }
    }
    if (r.outputBlock == BlockId::Air && r.outputPickTier > 0) {
        if (r.outputPickTier >= pickaxeTier) {
            pickaxeTier = r.outputPickTier;
            toolMaxDurability = r.outputDurability;
            toolDurability = r.outputDurability;
        }
    } else if (r.outputBlock != BlockId::Air) {
        AddItem(r.outputBlock, r.outputCount);
    }
    return true;
}

const CraftRecipe* BlockforgeSaveData::MatchGridRecipe(const std::array<ItemStack, 9>& grid,
                                                       int gridSize) const {
    const int gs = std::clamp(gridSize, 2, 3);
    int minR = gs;
    int maxR = -1;
    int minC = gs;
    int maxC = -1;
    for (int r = 0; r < gs; ++r) {
        for (int c = 0; c < gs; ++c) {
            const auto& slot = grid[static_cast<std::size_t>(r * 3 + c)];
            if (!slot.Empty()) {
                minR = std::min(minR, r);
                maxR = std::max(maxR, r);
                minC = std::min(minC, c);
                maxC = std::max(maxC, c);
            }
        }
    }
    if (maxR < minR || maxC < minC) {
        return nullptr;
    }
    const int w = maxC - minC + 1;
    const int h = maxR - minR + 1;
    for (const auto& rec : GetCraftRecipes()) {
        if (rec.requiresTable && gs < 3) {
            continue;
        }
        if (static_cast<int>(rec.width) != w || static_cast<int>(rec.height) != h) {
            continue;
        }
        bool match = true;
        for (int pr = 0; pr < h && match; ++pr) {
            for (int pc = 0; pc < w; ++pc) {
                const BlockId expected = rec.pattern[static_cast<std::size_t>(pr * w + pc)];
                const auto& cell = grid[static_cast<std::size_t>((minR + pr) * 3 + (minC + pc))];
                const BlockId actual = !cell.Empty() ? cell.id : BlockId::Air;
                if (actual != expected) {
                    match = false;
                    break;
                }
            }
        }
        if (match) {
            return &rec;
        }
    }
    return nullptr;
}

bool BlockforgeSaveData::TryCraftFromGrid(std::array<ItemStack, 9>& grid, int gridSize) {
    const CraftRecipe* rec = MatchGridRecipe(grid, gridSize);
    if (rec == nullptr) {
        return false;
    }
    const int gs = std::clamp(gridSize, 2, 3);
    for (int r = 0; r < gs; ++r) {
        for (int c = 0; c < gs; ++c) {
            auto& slot = grid[static_cast<std::size_t>(r * 3 + c)];
            if (!slot.Empty()) {
                --slot.count;
                if (slot.count <= 0) {
                    slot.Clear();
                }
            }
        }
    }
    if (rec->outputBlock == BlockId::Air && rec->outputPickTier > 0) {
        if (rec->outputPickTier >= pickaxeTier) {
            pickaxeTier = rec->outputPickTier;
            toolMaxDurability = rec->outputDurability;
            toolDurability = rec->outputDurability;
        }
    } else if (rec->outputBlock != BlockId::Air) {
        AddItem(rec->outputBlock, rec->outputCount);
    }
    return true;
}

bool BlockforgeSaveData::HandleSlotClick(int slotIdx,
                                         ItemStack& cursor,
                                         bool rightClick,
                                         bool shiftClick) {
    if (slotIdx < 0 || slotIdx >= kTotalInventorySlots) {
        return false;
    }
    auto& slot = slots[static_cast<std::size_t>(slotIdx)];

    // Shift-click: quick-move stack between Hotbar (0..8) and Main Inventory (9..35)
    if (shiftClick) {
        if (slot.Empty()) return false;
        const int dstBegin = (slotIdx < kHotbarSlots) ? kHotbarSlots : 0;
        const int dstEnd = (slotIdx < kHotbarSlots) ? kTotalInventorySlots : kHotbarSlots;
        for (int i = dstBegin; i < dstEnd && !slot.Empty(); ++i) {
            auto& dst = slots[static_cast<std::size_t>(i)];
            if (!dst.Empty() && dst.id == slot.id && dst.count < kMaxStackSize) {
                const int move = std::min(slot.count, kMaxStackSize - dst.count);
                dst.count += move;
                slot.count -= move;
                if (slot.count <= 0) slot.Clear();
            }
        }
        for (int i = dstBegin; i < dstEnd && !slot.Empty(); ++i) {
            auto& dst = slots[static_cast<std::size_t>(i)];
            if (dst.Empty()) {
                dst = slot;
                slot.Clear();
                break;
            }
        }
        return true;
    }

    if (rightClick) {
        if (cursor.Empty()) {
            if (slot.Empty()) return false;
            const int take = (slot.count + 1) / 2;
            cursor = {slot.id, take};
            slot.count -= take;
            if (slot.count <= 0) slot.Clear();
            return true;
        }
        // Drop 1 item from cursor into empty or matching slot
        if (slot.Empty()) {
            slot = {cursor.id, 1};
            --cursor.count;
            if (cursor.count <= 0) cursor.Clear();
            return true;
        }
        if (slot.id == cursor.id && slot.count < kMaxStackSize) {
            ++slot.count;
            --cursor.count;
            if (cursor.count <= 0) cursor.Clear();
            return true;
        }
        return false;
    }

    // Left-click: pick up, place, merge up to 64, or swap
    if (cursor.Empty()) {
        if (slot.Empty()) return false;
        cursor = slot;
        slot.Clear();
        return true;
    }
    if (slot.Empty()) {
        slot = cursor;
        cursor.Clear();
        return true;
    }
    if (slot.id == cursor.id) {
        const int move = std::min(cursor.count, kMaxStackSize - slot.count);
        if (move <= 0) return false;
        slot.count += move;
        cursor.count -= move;
        if (cursor.count <= 0) cursor.Clear();
        return true;
    }
    std::swap(slot, cursor);
    return true;
}

bool BlockforgeSaveData::HandleCraftCellClick(std::array<ItemStack, 9>& grid,
                                              int cellIdx,
                                              ItemStack& cursor,
                                              bool rightClick) {
    if (cellIdx < 0 || cellIdx >= 9) return false;
    auto& cell = grid[static_cast<std::size_t>(cellIdx)];
    if (rightClick) {
        if (cursor.Empty()) {
            if (cell.Empty()) return false;
            const int take = (cell.count + 1) / 2;
            cursor = {cell.id, take};
            cell.count -= take;
            if (cell.count <= 0) cell.Clear();
            return true;
        }
        if (cell.Empty()) {
            cell = {cursor.id, 1};
            --cursor.count;
            if (cursor.count <= 0) cursor.Clear();
            return true;
        }
        if (cell.id == cursor.id && cell.count < kMaxStackSize) {
            ++cell.count;
            --cursor.count;
            if (cursor.count <= 0) cursor.Clear();
            return true;
        }
        return false;
    }
    if (cursor.Empty()) {
        if (cell.Empty()) return false;
        cursor = cell;
        cell.Clear();
        return true;
    }
    if (cell.Empty()) {
        cell = cursor;
        cursor.Clear();
        return true;
    }
    if (cell.id == cursor.id) {
        const int move = std::min(cursor.count, kMaxStackSize - cell.count);
        if (move <= 0) return false;
        cell.count += move;
        cursor.count -= move;
        if (cursor.count <= 0) cursor.Clear();
        return true;
    }
    std::swap(cell, cursor);
    return true;
}

bool BlockforgeSaveData::HandleCraftOutputClick(std::array<ItemStack, 9>& grid,
                                                int gridSize,
                                                ItemStack& cursor,
                                                bool shiftClick) {
    const CraftRecipe* rec = MatchGridRecipe(grid, gridSize);
    if (rec == nullptr) {
        return false;
    }
    const int gs = std::clamp(gridSize, 2, 3);
    auto consumeOneSet = [&]() {
        for (int r = 0; r < gs; ++r) {
            for (int c = 0; c < gs; ++c) {
                auto& s = grid[static_cast<std::size_t>(r * 3 + c)];
                if (!s.Empty()) {
                    --s.count;
                    if (s.count <= 0) s.Clear();
                }
            }
        }
    };

    if (rec->outputBlock == BlockId::Air && rec->outputPickTier > 0) {
        consumeOneSet();
        if (rec->outputPickTier >= pickaxeTier) {
            pickaxeTier = rec->outputPickTier;
            toolMaxDurability = rec->outputDurability;
            toolDurability = rec->outputDurability;
        }
        return true;
    }

    if (shiftClick) {
        int guard = 0;
        while (MatchGridRecipe(grid, gridSize) == rec && guard < 64) {
            const int rem = AddItem(rec->outputBlock, rec->outputCount);
            if (rem > 0) break;
            consumeOneSet();
            ++guard;
        }
        return guard > 0;
    }

    if (cursor.Empty()) {
        consumeOneSet();
        cursor = {rec->outputBlock, rec->outputCount};
        return true;
    }
    if (cursor.id == rec->outputBlock && cursor.count + rec->outputCount <= kMaxStackSize) {
        consumeOneSet();
        cursor.count += rec->outputCount;
        return true;
    }
    return false;
}

bool BlockforgeSaveData::AutoFillRecipeToGrid(int recipeIdx,
                                              std::array<ItemStack, 9>& grid,
                                              int gridSize) {
    if (recipeIdx < 0 || recipeIdx >= kNumRecipes) {
        return false;
    }
    const int gs = std::clamp(gridSize, 2, 3);
    const auto& rec = GetCraftRecipes()[static_cast<std::size_t>(recipeIdx)];
    if (rec.requiresTable && gs < 3) {
        return false;
    }
    if (static_cast<int>(rec.width) > gs || static_cast<int>(rec.height) > gs) {
        return false;
    }
    ReturnGridToInventory(grid, gs);
    if (!CanCraft(recipeIdx)) {
        return false;
    }
    for (int pr = 0; pr < static_cast<int>(rec.height); ++pr) {
        for (int pc = 0; pc < static_cast<int>(rec.width); ++pc) {
            const BlockId ing =
                rec.pattern[static_cast<std::size_t>(pr * static_cast<int>(rec.width) + pc)];
            if (ing != BlockId::Air) {
                ConsumeItem(ing, 1);
                grid[static_cast<std::size_t>(pr * 3 + pc)] = {ing, 1};
            }
        }
    }
    return true;
}

void BlockforgeSaveData::ReturnGridToInventory(std::array<ItemStack, 9>& grid, int /*gridSize*/) {
    for (auto& slot : grid) {
        if (!slot.Empty()) {
            AddItem(slot.id, slot.count);
        }
        slot.Clear();
    }
}

void BlockforgeSaveData::ReturnGridAndCursorToInventory(std::array<ItemStack, 9>& grid,
                                                        int gridSize,
                                                        ItemStack& cursor) {
    ReturnGridToInventory(grid, gridSize);
    if (!cursor.Empty()) {
        AddItem(cursor.id, cursor.count);
        cursor.Clear();
    }
}

bool BlockforgeSaveData::SaveToDir(const std::filesystem::path& saveDir) const {
    forge::gameplay::SaveSystem saver(saveDir);
    nlohmann::json root;
    root["worldSeed"] = worldSeed;
    root["playerPos"] = {playerPos.x, playerPos.y, playerPos.z};
    root["yaw"] = yaw;
    root["pitch"] = pitch;
    root["timeOfDay"] = timeOfDay;
    root["selectedSlot"] = selectedSlot;
    root["pickaxeTier"] = pickaxeTier;
    root["toolDurability"] = toolDurability;
    root["toolMaxDurability"] = toolMaxDurability;
    root["health"] = health;
    root["hunger"] = hunger;
    root["mobsDefeated"] = mobsDefeated;
    nlohmann::json slotsArr = nlohmann::json::array();
    for (const auto& sl : slots) {
        slotsArr.push_back({{"id", static_cast<int>(sl.id)}, {"count", sl.count}});
    }
    root["slots"] = slotsArr;
    nlohmann::json chunksJson = nlohmann::json::object();
    for (const auto& [k, bytes] : editedChunks) {
        chunksJson[std::to_string(k)] = bytes;
    }
    root["editedChunks"] = chunksJson;
    root["settings"] = {
        {"masterVolume", settings.masterVolume},
        {"musicVolume", settings.musicVolume},
        {"sfxVolume", settings.sfxVolume},
        {"lowPowerMode", settings.lowPowerMode},
        {"viewDistance", settings.viewDistance},
    };
    root["controls"] = nlohmann::json::parse(controlSettings.SerializeJson());
    return saver.SaveSlot("blockforge", root);
}

BlockforgeSaveData BlockforgeSaveData::LoadFromDir(const std::filesystem::path& saveDir) {
    BlockforgeSaveData out;
    forge::gameplay::SaveSystem saver(saveDir);
    auto loaded = saver.LoadSlot("blockforge");
    if (!loaded.has_value()) {
        return out;
    }
    const auto& r = *loaded;
    out.worldSeed = r.value("worldSeed", out.worldSeed);
    if (r.contains("playerPos") && r["playerPos"].is_array() && r["playerPos"].size() == 3) {
        out.playerPos = {r["playerPos"][0].get<float>(), r["playerPos"][1].get<float>(),
                         r["playerPos"][2].get<float>()};
    }
    out.yaw = r.value("yaw", out.yaw);
    out.pitch = std::clamp(r.value("pitch", out.pitch), -1.48f, 1.48f);
    out.timeOfDay = std::fmod(std::max(0.0f, r.value("timeOfDay", out.timeOfDay)), 1.0f);
    out.selectedSlot = std::clamp(r.value("selectedSlot", 0), 0, kHotbarSlots - 1);
    out.pickaxeTier = std::clamp(r.value("pickaxeTier", 1), 0, 4);
    out.toolMaxDurability = std::max(0, r.value("toolMaxDurability", out.toolMaxDurability));
    out.toolDurability =
        std::clamp(r.value("toolDurability", out.toolDurability), 0, std::max(1, out.toolMaxDurability));
    out.health = std::clamp(r.value("health", 20.0f), 1.0f, 20.0f);
    out.hunger = std::clamp(r.value("hunger", 20.0f), 0.0f, 20.0f);
    out.mobsDefeated = std::max(0, r.value("mobsDefeated", 0));
    if (r.contains("slots") && r["slots"].is_array()) {
        for (std::size_t i = 0; i < out.slots.size() && i < r["slots"].size(); ++i) {
            const auto& entry = r["slots"][i];
            if (entry.is_object()) {
                const int bid = std::clamp(entry.value("id", 0), 0,
                                           static_cast<int>(BlockId::Count) - 1);
                const int cnt = std::clamp(entry.value("count", 0), 0, kMaxStackSize);
                if (bid > 0 && cnt > 0) {
                    out.slots[i] = {static_cast<BlockId>(bid), cnt};
                } else {
                    out.slots[i].Clear();
                }
            }
        }
    } else if (r.contains("inventory") && r["inventory"].is_array()) {
        // Legacy flat inventory migration
        for (auto& sl : out.slots) sl.Clear();
        for (std::size_t i = 1; i < static_cast<std::size_t>(BlockId::Count) && i < r["inventory"].size(); ++i) {
            const int cnt = std::max(0, r["inventory"][i].get<int>());
            if (cnt > 0) out.AddItem(static_cast<BlockId>(i), cnt);
        }
    }
    if (r.contains("editedChunks") && r["editedChunks"].is_object()) {
        for (const auto& [kStr, arr] : r["editedChunks"].items()) {
            if (arr.is_array() && arr.size() == static_cast<std::size_t>(kChunkVolume)) {
                std::vector<std::uint8_t> v(static_cast<std::size_t>(kChunkVolume));
                for (std::size_t i = 0; i < v.size(); ++i) {
                    v[i] = arr[i].get<std::uint8_t>();
                }
                out.editedChunks[std::stoll(kStr)] = std::move(v);
            }
        }
    }
    if (r.contains("settings") && r["settings"].is_object()) {
        const auto& s = r["settings"];
        out.settings.masterVolume = std::clamp(s.value("masterVolume", 0.85f), 0.0f, 1.0f);
        out.settings.musicVolume = std::clamp(s.value("musicVolume", 0.45f), 0.0f, 1.0f);
        out.settings.sfxVolume = std::clamp(s.value("sfxVolume", 0.85f), 0.0f, 1.0f);
        out.settings.lowPowerMode = s.value("lowPowerMode", false);
        out.settings.viewDistance = std::clamp(s.value("viewDistance", 3), 2, 5);
    }
    if (r.contains("controls") && r["controls"].is_object()) {
        out.controlSettings.DeserializeJson(r["controls"].dump());
    }
    return out;
}

BiomeId EvaluateBiome(int wx, int wz, std::uint32_t seed) {
    const float fx = static_cast<float>(wx) * 0.012f;
    const float fz = static_cast<float>(wz) * 0.012f;
    const float temp = Fbm2D(fx + 17.0f, fz - 9.0f, seed + 313U, 3);
    const float moist = Fbm2D(fx - 29.0f, fz + 41.0f, seed + 701U, 3);
    if (temp > 0.60f && moist < 0.48f) {
        return BiomeId::SunfireDesert;
    }
    if (temp < 0.36f) {
        return BiomeId::FrostpinePeaks;
    }
    if (moist < 0.40f) {
        return BiomeId::QuarryMesa;
    }
    return BiomeId::EmeraldPlains;
}

const char* BiomeDisplayName(BiomeId b) {
    switch (b) {
    case BiomeId::EmeraldPlains: return "Emerald Plains";
    case BiomeId::SunfireDesert: return "Sunfire Desert";
    case BiomeId::FrostpinePeaks: return "Frostpine Peaks";
    case BiomeId::QuarryMesa: return "Quarry Mesa";
    default: return "Frontier";
    }
}

int EvaluateSurfaceHeight(int wx, int wz, std::uint32_t seed) {
    const float fx = static_cast<float>(wx) * 0.025f;
    const float fz = static_cast<float>(wz) * 0.025f;
    const float base = Fbm2D(fx, fz, seed, 4);
    const float ridge = std::abs(Fbm2D(fx * 1.9f + 11.0f, fz * 1.9f - 7.0f, seed + 99U, 2) - 0.5f);
    const BiomeId b = EvaluateBiome(wx, wz, seed);
    float amp = 11.0f;
    float offset = 13.0f;
    if (b == BiomeId::FrostpinePeaks) {
        amp = 16.0f;
        offset = 16.0f;
    } else if (b == BiomeId::SunfireDesert) {
        amp = 7.0f;
        offset = 14.0f;
    }
    const int h = static_cast<int>(std::round(offset + base * amp + ridge * 6.0f));
    return std::clamp(h, 6, kChunkSizeY - 12);
}

void GenerateChunkTerrain(VoxelChunk& chunk, std::uint32_t seed) {
    chunk.blocks.fill(BlockId::Air);
    const int baseX = chunk.cx * kChunkSizeX;
    const int baseZ = chunk.cz * kChunkSizeZ;

    for (int lz = 0; lz < kChunkSizeZ; ++lz) {
        for (int lx = 0; lx < kChunkSizeX; ++lx) {
            const int wx = baseX + lx;
            const int wz = baseZ + lz;
            const int surfY = EvaluateSurfaceHeight(wx, wz, seed);
            const BiomeId biome = EvaluateBiome(wx, wz, seed);

            chunk.Set(lx, 0, lz, BlockId::Bedrock);
            for (int ly = 1; ly < kChunkSizeY; ++ly) {
                if (ly > surfY) {
                    if (ly <= kWaterLevel) {
                        chunk.Set(lx, ly, lz, BlockId::Water);
                    }
                    continue;
                }

                // Cave voids underground
                if (ly >= 2 && ly < surfY - 3) {
                    const float c1 = Noise3D(static_cast<float>(wx) * 0.08f,
                                             static_cast<float>(ly) * 0.11f,
                                             static_cast<float>(wz) * 0.08f, seed + 5501U);
                    if (c1 > 0.72f) {
                        continue;
                    }
                }

                BlockId blk = BlockId::Stone;
                if (ly == surfY) {
                    if (biome == BiomeId::SunfireDesert || surfY <= kWaterLevel + 1) {
                        blk = BlockId::Sand;
                    } else if (biome == BiomeId::FrostpinePeaks || ly >= 29) {
                        blk = BlockId::Snow;
                    } else if (biome == BiomeId::QuarryMesa) {
                        blk = BlockId::Brick;
                    } else {
                        blk = BlockId::Grass;
                    }
                } else if (ly >= surfY - 3) {
                    blk = (biome == BiomeId::SunfireDesert || surfY <= kWaterLevel + 1)
                              ? BlockId::Sandstone
                              : BlockId::Dirt;
                } else {
                    const std::uint32_t oh = Hash3(wx, ly, wz, seed + 8819U) & 127U;
                    if (ly <= 10 && oh == 0U) {
                        blk = BlockId::DiamondOre;
                    } else if (ly <= 16 && oh <= 2U) {
                        blk = BlockId::GoldOre;
                    } else if (ly <= 24 && oh <= 6U) {
                        blk = BlockId::IronOre;
                    } else if (oh <= 11U) {
                        blk = BlockId::CoalOre;
                    } else {
                        blk = BlockId::Stone;
                    }
                }
                chunk.Set(lx, ly, lz, blk);
            }

            // Flora (tall grass & wildflowers) on sunlit grassy meadows
            const BlockId topBlk = chunk.Get(lx, surfY, lz);
            if (surfY > kWaterLevel && surfY < kChunkSizeY - 3) {
                const std::uint32_t hf = Hash3(wx, surfY, wz, seed + 1337U) & 31U;
                if (topBlk == BlockId::Grass) {
                    if (hf < 4U) {
                        chunk.Set(lx, surfY + 1, lz, BlockId::TallGrass);
                    } else if (hf == 5U) {
                        chunk.Set(lx, surfY + 1, lz, BlockId::Wildflower);
                    }
                }
            }

            // Trees & Cacti strictly inside chunk interior so canopies never clip across boundaries
            if (lx >= 2 && lx <= kChunkSizeX - 3 && lz >= 2 && lz <= kChunkSizeZ - 3 &&
                surfY > kWaterLevel + 1 && surfY < kChunkSizeY - 9) {
                const std::uint32_t hTree = Hash3(wx, surfY, wz, seed + 4242U) & 127U;
                if (biome == BiomeId::SunfireDesert && hTree < 2U) {
                    for (int ty = 1; ty <= 3; ++ty) {
                        chunk.Set(lx, surfY + ty, lz, BlockId::Cactus);
                    }
                } else if ((biome == BiomeId::EmeraldPlains || biome == BiomeId::FrostpinePeaks) &&
                           hTree < 3U) {
                    const int trunkH = 4 + static_cast<int>(hTree % 2U);
                    for (int ty = 1; ty <= trunkH; ++ty) {
                        chunk.Set(lx, surfY + ty, lz, BlockId::WoodLog);
                    }
                    const BlockId leafBlk = BlockId::Leaves;
                    for (int dy = trunkH - 1; dy <= trunkH + 2; ++dy) {
                        const int rad = (dy == trunkH + 2) ? 1 : 2;
                        for (int dz = -rad; dz <= rad; ++dz) {
                            for (int dx = -rad; dx <= rad; ++dx) {
                                if (std::abs(dx) == 2 && std::abs(dz) == 2 && dy > trunkH) {
                                    continue;
                                }
                                const BlockId ex = chunk.Get(lx + dx, surfY + dy, lz + dz);
                                if (ex == BlockId::Air || ex == BlockId::TallGrass ||
                                    ex == BlockId::Wildflower) {
                                    chunk.Set(lx + dx, surfY + dy, lz + dz, leafBlk);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Spawn chunk (0, 0) Starter Sanctuary Outpost (anchored cleanly at spawn height (8, 8)!)
    if (chunk.cx == 0 && chunk.cz == 0) {
        const int cy = std::max(kWaterLevel + 2, EvaluateSurfaceHeight(8, 8, seed));
        // Clear trees & tall blocks across courtyard + sightline (5..20, 5..12)
        for (int z = 5; z <= 12; ++z) {
            for (int x = 5; x <= 15; ++x) {
                for (int y = cy + 1; y < std::min(kChunkSizeY, cy + 9); ++y) {
                    chunk.Set(x, y, z, BlockId::Air);
                }
            }
        }
        // Flat starter courtyard lawn around (7..10, 6..11) at ground level cy (walk height cy+1)
        for (int z = 6; z <= 11; ++z) {
            for (int x = 7; x <= 10; ++x) {
                for (int y = std::max(1, cy - 3); y < cy; ++y) {
                    chunk.Set(x, y, z, BlockId::Dirt);
                }
                chunk.Set(x, cy, z, BlockId::Grass);
            }
        }
        // Step-up Oak Slabs at x=11, z=7..10 (surface cy+1.5) leading onto terrace x=12..15 (surface cy+2.0)
        for (int z = 6; z <= 11; ++z) {
            chunk.Set(11, cy, z, BlockId::Grass);
            chunk.Set(11, cy + 1, z, (z >= 7 && z <= 10) ? BlockId::OakSlab : BlockId::Grass);
            for (int x = 12; x <= 15; ++x) {
                for (int y = std::max(1, cy - 3); y <= cy; ++y) {
                    chunk.Set(x, y, z, BlockId::Dirt);
                }
                chunk.Set(x, cy + 1, z,
                          (x >= 13 && x <= 14 && z >= 7 && z <= 10) ? BlockId::Planks : BlockId::Cobble);
            }
        }
        // Four corner timber pillars (framing view without blocking center z=8..9!)
        const int pillarCoords[4][2] = {{12, 6}, {15, 6}, {12, 11}, {15, 11}};
        for (const auto& pc : pillarCoords) {
            chunk.Set(pc[0], cy + 2, pc[1], BlockId::WoodLog);
            chunk.Set(pc[0], cy + 3, pc[1], BlockId::WoodLog);
            chunk.Set(pc[0], cy + 4, pc[1], BlockId::Torch);
        }
        chunk.Set(13, cy + 2, 8, BlockId::Campfire);
        chunk.Set(14, cy + 2, 9, BlockId::Glowstone);
        chunk.Set(14, cy + 2, 7, BlockId::CraftingTable);
        chunk.Set(13, cy + 2, 7, BlockId::TallGrass);
        chunk.Set(14, cy + 2, 10, BlockId::Wildflower);
    }

    chunk.dirty = true;
}

void ComputeChunkLighting(const ChunkMeshInput& input, std::vector<std::uint8_t>& outPackedLight) {
    outPackedLight.assign(static_cast<std::size_t>(kLightVolume), 0U);
    struct LightNode {
        std::int8_t lx;
        std::int8_t ly;
        std::int8_t lz;
    };
    std::vector<LightNode> skyQueue;
    std::vector<LightNode> blkQueue;
    skyQueue.reserve(4096);
    blkQueue.reserve(1024);

    // 1. Top-down direct sunlight propagation + seed emissive block lights
    for (int lz = -kLightPad; lz < kChunkSizeZ + kLightPad; ++lz) {
        for (int lx = -kLightPad; lx < kChunkSizeX + kLightPad; ++lx) {
            int curSky = 15;
            for (int ly = kChunkSizeY - 1; ly >= 0; --ly) {
                const BlockId bid = input.SampleLocal(lx, ly, lz);
                const auto& sp = GetBlockSpec(bid);
                if (sp.emissiveLevel > 0U) {
                    const std::size_t li = LightBufferIndex(lx, ly, lz);
                    outPackedLight[li] = static_cast<std::uint8_t>(
                        (outPackedLight[li] & 0xF0U) | (sp.emissiveLevel & 0x0FU));
                    blkQueue.push_back({static_cast<std::int8_t>(lx), static_cast<std::int8_t>(ly),
                                        static_cast<std::int8_t>(lz)});
                }
                if (sp.solid && !sp.transparent) {
                    curSky = 0;
                } else if (sp.lightAttenuation > 1U) {
                    curSky = std::max(0, curSky - static_cast<int>(sp.lightAttenuation));
                }
                if (curSky > 0) {
                    const std::size_t li = LightBufferIndex(lx, ly, lz);
                    outPackedLight[li] = static_cast<std::uint8_t>(
                        (outPackedLight[li] & 0x0FU) | ((static_cast<std::uint8_t>(curSky) & 0x0FU) << 4U));
                    if (curSky > 1) {
                        skyQueue.push_back({static_cast<std::int8_t>(lx),
                                            static_cast<std::int8_t>(ly),
                                            static_cast<std::int8_t>(lz)});
                    }
                }
            }
        }
    }

    constexpr int kDirs[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

    // 2. Sunlight floodfill into overhangs, under leaves & caves
    for (std::size_t head = 0; head < skyQueue.size(); ++head) {
        const auto cur = skyQueue[head];
        const int curSky = static_cast<int>(
            ExtractSkyLight(outPackedLight[LightBufferIndex(cur.lx, cur.ly, cur.lz)]));
        if (curSky <= 1) continue;
        for (const auto& d : kDirs) {
            const int nx = static_cast<int>(cur.lx) + d[0];
            const int ny = static_cast<int>(cur.ly) + d[1];
            const int nz = static_cast<int>(cur.lz) + d[2];
            if (nx < -kLightPad || nx >= kChunkSizeX + kLightPad || ny < 0 || ny >= kChunkSizeY ||
                nz < -kLightPad || nz >= kChunkSizeZ + kLightPad) {
                continue;
            }
            const auto& nsp = GetBlockSpec(input.SampleLocal(nx, ny, nz));
            if (nsp.solid && !nsp.transparent) continue;
            const int atten = std::max(1, static_cast<int>(nsp.lightAttenuation));
            const int nextSky = curSky - atten;
            if (nextSky <= 0) continue;
            const std::size_t nIdx = LightBufferIndex(nx, ny, nz);
            const int oldSky = static_cast<int>(ExtractSkyLight(outPackedLight[nIdx]));
            if (nextSky > oldSky) {
                outPackedLight[nIdx] = static_cast<std::uint8_t>(
                    (outPackedLight[nIdx] & 0x0FU) | ((static_cast<std::uint8_t>(nextSky) & 0x0FU) << 4U));
                if (nextSky > 1) {
                    skyQueue.push_back(
                        {static_cast<std::int8_t>(nx), static_cast<std::int8_t>(ny),
                         static_cast<std::int8_t>(nz)});
                }
            }
        }
    }

    // 3. Block-light (torches, glowstone, campfires) BFS propagation
    for (std::size_t head = 0; head < blkQueue.size(); ++head) {
        const auto cur = blkQueue[head];
        const int curBlk = static_cast<int>(
            ExtractBlockLight(outPackedLight[LightBufferIndex(cur.lx, cur.ly, cur.lz)]));
        if (curBlk <= 1) continue;
        for (const auto& d : kDirs) {
            const int nx = static_cast<int>(cur.lx) + d[0];
            const int ny = static_cast<int>(cur.ly) + d[1];
            const int nz = static_cast<int>(cur.lz) + d[2];
            if (nx < -kLightPad || nx >= kChunkSizeX + kLightPad || ny < 0 || ny >= kChunkSizeY ||
                nz < -kLightPad || nz >= kChunkSizeZ + kLightPad) {
                continue;
            }
            const auto& nsp = GetBlockSpec(input.SampleLocal(nx, ny, nz));
            if (nsp.solid && !nsp.transparent) continue;
            const int atten = std::max(1, static_cast<int>(nsp.lightAttenuation));
            const int nextBlk = curBlk - atten;
            if (nextBlk <= 0) continue;
            const std::size_t nIdx = LightBufferIndex(nx, ny, nz);
            const int oldBlk = static_cast<int>(ExtractBlockLight(outPackedLight[nIdx]));
            if (nextBlk > oldBlk) {
                outPackedLight[nIdx] = static_cast<std::uint8_t>(
                    (outPackedLight[nIdx] & 0xF0U) | (static_cast<std::uint8_t>(nextBlk) & 0x0FU));
                if (nextBlk > 1) {
                    blkQueue.push_back(
                        {static_cast<std::int8_t>(nx), static_cast<std::int8_t>(ny),
                         static_cast<std::int8_t>(nz)});
                }
            }
        }
    }
}

ChunkMeshOutput BuildChunkMeshes(const ChunkMeshInput& input) {
    ChunkMeshOutput out;
    std::vector<std::uint8_t> lightMap;
    ComputeChunkLighting(input, lightMap);

    auto isFullCubeBlock = [](BlockId b) -> bool {
        if (b == BlockId::Air || b == BlockId::Water || b == BlockId::Torch ||
            b == BlockId::OakSlab || b == BlockId::TallGrass || b == BlockId::Wildflower ||
            b == BlockId::Campfire || b == BlockId::Stick) {
            return false;
        }
        return true;
    };

    auto isOpaqueOccluder = [&](int lx, int ly, int lz) -> bool {
        const auto& sp = GetBlockSpec(input.SampleLocal(lx, ly, lz));
        return sp.solid && !sp.transparent;
    };

    auto sampleSkyClamped = [&](int lx, int ly, int lz) -> int {
        if (ly < 0) return 0;
        if (ly >= kChunkSizeY) return 15;
        return static_cast<int>(ExtractSkyLight(lightMap[LightBufferIndex(lx, ly, lz)]));
    };

    auto sampleBlkClamped = [&](int lx, int ly, int lz) -> int {
        if (ly < 0 || ly >= kChunkSizeY) return 0;
        return static_cast<int>(ExtractBlockLight(lightMap[LightBufferIndex(lx, ly, lz)]));
    };

    struct FaceAxisDef {
        int normal[3];
        int uAxis[3];
        int vAxis[3];
        float dirShade;
        int faceType; // 0=top, 1=bottom, 2=side
    };
    static constexpr FaceAxisDef kFaces[6] = {
        {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}, 1.00f, 0},   // +Y
        {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}, 0.58f, 1}, // -Y
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, 0.84f, 2},  // +X
        {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, 0.80f, 2},  // -X
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, 0.90f, 2},   // +Z
        {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, 0.86f, 2}, // -Z
    };

    auto bakeVertexColor = [&](int sky, int blk, int aoOcc, float dirShade,
                               float alpha = 1.0f) -> forge::math::Vec4 {
        constexpr float kAoLevels[4] = {1.0f, 0.80f, 0.62f, 0.44f};
        const float ao = kAoLevels[static_cast<std::size_t>(std::clamp(aoOcc, 0, 3))];
        const float skyTerm = (0.14f + 0.86f * (static_cast<float>(sky) / 15.0f)) * dirShade * ao;
        const float blkTerm = (static_cast<float>(blk) / 15.0f) * (0.65f + 0.35f * ao);
        const forge::math::Vec3 skyCol{skyTerm, skyTerm, skyTerm};
        const forge::math::Vec3 blkCol{blkTerm * 1.10f, blkTerm * 0.88f, blkTerm * 0.60f};
        const forge::math::Vec3 finalCol = glm::max(skyCol, blkCol);
        return {finalCol.x, finalCol.y, finalCol.z, alpha};
    };

    // Helper: compute AO (0..3) and smooth (sky, blk) for 4 corners of face d at (lx, ly, lz)
    struct CellMask {
        bool valid{false};
        bool cutout{false};
        std::uint16_t tile{0};
        std::uint8_t ao[4]{};
        std::uint8_t sky[4]{};
        std::uint8_t blk[4]{};
        std::uint64_t key{0};
    };

    auto evalFaceCell = [&](int d, int lx, int ly, int lz) -> CellMask {
        CellMask cell;
        const BlockId bid = input.SampleLocal(lx, ly, lz);
        if (!isFullCubeBlock(bid)) return cell;
        const auto& sp = GetBlockSpec(bid);
        const auto& fd = kFaces[static_cast<std::size_t>(d)];
        const int nx = lx + fd.normal[0];
        const int ny = ly + fd.normal[1];
        const int nz = lz + fd.normal[2];
        const BlockId nb = input.SampleLocal(nx, ny, nz);
        const auto& nbSp = GetBlockSpec(nb);

        if (bid == BlockId::Glass && nb == BlockId::Glass) return cell;
        if (!nbSp.transparent) return cell;
        // Leaves culls internal leaves faces in distant/dense clusters slightly to preserve lush shapes
        if (bid == BlockId::Leaves && nb == BlockId::Leaves && d == 1) return cell;

        cell.valid = true;
        cell.cutout = sp.alphaCutout;
        cell.tile = static_cast<std::uint16_t>(
            (fd.faceType == 0) ? sp.tileTop : ((fd.faceType == 1) ? sp.tileBottom : sp.tileSide));

        // 4 corners in (u, v) tangent space: (0,0)=p0, (1,0)=p1, (1,1)=p2, (0,1)=p3
        static constexpr int kSigns[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        // Align corner tangent signs cleanly with quad vertex p0..p3 for face d:
        for (int ci = 0; ci < 4; ++ci) {
            // Note: u goes along uAxis, v goes along vAxis!
            const int su = kSigns[ci][0];
            const int sv = (d == 0) ? ((ci == 0 || ci == 1) ? 1 : -1)
                                    : (d == 1 ? ((ci == 0 || ci == 1) ? -1 : 1) : kSigns[ci][1]);
            // Simplify cleanly: use world corner sign directly from actual corner displacement
            const int s1x = nx + fd.uAxis[0] * su;
            const int s1y = ny + fd.uAxis[1] * su;
            const int s1z = nz + fd.uAxis[2] * su;

            const int s2x = nx + fd.vAxis[0] * sv;
            const int s2y = ny + fd.vAxis[1] * sv;
            const int s2z = nz + fd.vAxis[2] * sv;

            const int crx = s1x + fd.vAxis[0] * sv;
            const int cry = s1y + fd.vAxis[1] * sv;
            const int crz = s1z + fd.vAxis[2] * sv;

            const bool b1 = isOpaqueOccluder(s1x, s1y, s1z);
            const bool b2 = isOpaqueOccluder(s2x, s2y, s2z);
            const bool bc = isOpaqueOccluder(crx, cry, crz);
            const int occ = (b1 && b2) ? 3 : ((b1 ? 1 : 0) + (b2 ? 1 : 0) + (bc ? 1 : 0));
            cell.ao[ci] = static_cast<std::uint8_t>(occ);

            int skySum = sampleSkyClamped(nx, ny, nz);
            int blkSum = sampleBlkClamped(nx, ny, nz);
            int cnt = 1;
            if (!b1) {
                skySum += sampleSkyClamped(s1x, s1y, s1z);
                blkSum += sampleBlkClamped(s1x, s1y, s1z);
                ++cnt;
            }
            if (!b2) {
                skySum += sampleSkyClamped(s2x, s2y, s2z);
                blkSum += sampleBlkClamped(s2x, s2y, s2z);
                ++cnt;
            }
            if (!bc && !(b1 && b2)) {
                skySum += sampleSkyClamped(crx, cry, crz);
                blkSum += sampleBlkClamped(crx, cry, crz);
                ++cnt;
            }
            cell.sky[ci] = static_cast<std::uint8_t>(skySum / cnt);
            cell.blk[ci] = static_cast<std::uint8_t>(blkSum / cnt);
        }

        // Pack exact merge key: tile (6b) | cutout (1b) | 4 corners of (ao 2b + sky 4b + blk 4b = 10b each -> 40b)
        std::uint64_t k = static_cast<std::uint64_t>(cell.tile) | (cell.cutout ? (1ULL << 6ULL) : 0ULL);
        for (int ci = 0; ci < 4; ++ci) {
            const std::uint64_t ck = static_cast<std::uint64_t>(cell.ao[ci]) |
                                     (static_cast<std::uint64_t>(cell.sky[ci]) << 2ULL) |
                                     (static_cast<std::uint64_t>(cell.blk[ci]) << 6ULL);
            k |= (ck << static_cast<std::uint64_t>(8 + ci * 10));
        }
        cell.key = k;
        return cell;
    };

    // 1. Greedy Meshing Sweep across all 6 face orientations (integer chunk-local coordinates!)
    // Slice dimensions: +Y/-Y => u=X(16), v=Z(16), s=Y(48); sides => u=H(16), v=Y(48), s=D(16)
    std::array<CellMask, kChunkSizeY * kChunkSizeX> slice{};
    for (int d = 0; d < 6; ++d) {
        const auto& fd = kFaces[static_cast<std::size_t>(d)];
        const int sliceCount = (d < 2) ? kChunkSizeY : kChunkSizeX;
        const int uMax = kChunkSizeX;
        const int vMax = (d < 2) ? kChunkSizeZ : kChunkSizeY;

        for (int s = 0; s < sliceCount; ++s) {
            for (int v = 0; v < vMax; ++v) {
                for (int u = 0; u < uMax; ++u) {
                    int lx = 0, ly = 0, lz = 0;
                    if (d == 0 || d == 1) {
                        lx = u;
                        ly = s;
                        lz = v;
                    } else if (d == 2 || d == 3) {
                        lx = s;
                        ly = v;
                        lz = u;
                    } else {
                        lx = u;
                        ly = v;
                        lz = s;
                    }
                    const CellMask cm = evalFaceCell(d, lx, ly, lz);
                    if (cm.valid) {
                        ++out.candidateFaceCount;
                    }
                    slice[static_cast<std::size_t>(v) * static_cast<std::size_t>(uMax) +
                          static_cast<std::size_t>(u)] = cm;
                }
            }

            // Greedy 2D rectangle extraction over the active slice
            for (int v = 0; v < vMax; ++v) {
                for (int u = 0; u < uMax;) {
                    const CellMask& c0 =
                        slice[static_cast<std::size_t>(v) * static_cast<std::size_t>(uMax) +
                              static_cast<std::size_t>(u)];
                    if (!c0.valid) {
                        ++u;
                        continue;
                    }

                    int w = 1;
                    while (u + w < uMax &&
                           slice[static_cast<std::size_t>(v) * static_cast<std::size_t>(uMax) +
                                 static_cast<std::size_t>(u + w)]
                               .valid &&
                           slice[static_cast<std::size_t>(v) * static_cast<std::size_t>(uMax) +
                                 static_cast<std::size_t>(u + w)]
                                   .key == c0.key) {
                        ++w;
                    }

                    int h = 1;
                    while (v + h < vMax) {
                        bool rowMatch = true;
                        for (int k = 0; k < w; ++k) {
                            const CellMask& cm =
                                slice[static_cast<std::size_t>(v + h) *
                                          static_cast<std::size_t>(uMax) +
                                      static_cast<std::size_t>(u + k)];
                            if (!cm.valid || cm.key != c0.key) {
                                rowMatch = false;
                                break;
                            }
                        }
                        if (!rowMatch) break;
                        ++h;
                    }

                    // Mark merged cells consumed
                    for (int dy = 0; dy < h; ++dy) {
                        for (int dx = 0; dx < w; ++dx) {
                            slice[static_cast<std::size_t>(v + dy) *
                                      static_cast<std::size_t>(uMax) +
                                  static_cast<std::size_t>(u + dx)]
                                .valid = false;
                        }
                    }

                    // Compute exact integer local quad corners p0..p3 matching CCW + normal + upright UVs
                    forge::math::Vec3 p0, p1, p2, p3;
                    const float fu = static_cast<float>(u);
                    const float fv = static_cast<float>(v);
                    const float fw = static_cast<float>(w);
                    const float fh = static_cast<float>(h);
                    const float fs = static_cast<float>(s);

                    if (d == 0) { // +Y
                        p0 = {fu, fs + 1.0f, fv + fh};
                        p1 = {fu + fw, fs + 1.0f, fv + fh};
                        p2 = {fu + fw, fs + 1.0f, fv};
                        p3 = {fu, fs + 1.0f, fv};
                    } else if (d == 1) { // -Y
                        p0 = {fu, fs, fv};
                        p1 = {fu + fw, fs, fv};
                        p2 = {fu + fw, fs, fv + fh};
                        p3 = {fu, fs, fv + fh};
                    } else if (d == 2) { // +X (slice u spans Z in order, need reversed for +X U axis)
                        // Note: for +X, u index corresponds to lz; face span [u..u+w] in Z -> (lz+w) down to lz!
                        p0 = {fs + 1.0f, fv, fu + fw};
                        p1 = {fs + 1.0f, fv, fu};
                        p2 = {fs + 1.0f, fv + fh, fu};
                        p3 = {fs + 1.0f, fv + fh, fu + fw};
                    } else if (d == 3) { // -X
                        p0 = {fs, fv, fu};
                        p1 = {fs, fv, fu + fw};
                        p2 = {fs, fv + fh, fu + fw};
                        p3 = {fs, fv + fh, fu};
                    } else if (d == 4) { // +Z
                        p0 = {fu, fv, fs + 1.0f};
                        p1 = {fu + fw, fv, fs + 1.0f};
                        p2 = {fu + fw, fv + fh, fs + 1.0f};
                        p3 = {fu, fv + fh, fs + 1.0f};
                    } else { // -Z
                        p0 = {fu + fw, fv, fs};
                        p1 = {fu, fv, fs};
                        p2 = {fu, fv + fh, fs};
                        p3 = {fu + fw, fv + fh, fs};
                    }

                    forge::assets::MeshData& dst = c0.cutout ? out.cutoutMesh : out.opaqueMesh;
                    const std::uint32_t vb = static_cast<std::uint32_t>(dst.vertices.size());
                    const forge::math::Vec3 nrm{static_cast<float>(fd.normal[0]),
                                                static_cast<float>(fd.normal[1]),
                                                static_cast<float>(fd.normal[2])};
                    const forge::math::Vec3 pts[4] = {p0, p1, p2, p3};
                    const forge::math::Vec2 uvs[4] = {
                        {0.0f, fh}, {fw, fh}, {fw, 0.0f}, {0.0f, 0.0f}};
                    const float alpha = (c0.tile == 12) ? 0.72f : 1.0f;

                    for (int vi = 0; vi < 4; ++vi) {
                        forge::assets::Vertex vt;
                        vt.position = pts[vi];
                        vt.normal = nrm;
                        vt.uv = uvs[vi];
                        vt.color = bakeVertexColor(c0.sky[vi], c0.blk[vi], c0.ao[vi], fd.dirShade,
                                                   alpha);
                        vt.joints = {static_cast<int>(c0.tile), 0, 0, 0};
                        dst.vertices.push_back(vt);
                    }

                    // Anisotropy-preserving AO + light diagonal flip
                    const int s02 = static_cast<int>(c0.ao[0]) + static_cast<int>(c0.ao[2]);
                    const int s13 = static_cast<int>(c0.ao[1]) + static_cast<int>(c0.ao[3]);
                    if (s02 > s13) {
                        dst.indices.insert(dst.indices.end(),
                                           {vb + 1, vb + 2, vb + 3, vb + 1, vb + 3, vb + 0});
                    } else {
                        dst.indices.insert(dst.indices.end(),
                                           {vb + 0, vb + 1, vb + 2, vb + 0, vb + 2, vb + 3});
                    }
                    ++out.greedyQuadCount;
                    u += w;
                }
            }
        }
    }

    // 2. Non-cubic special geometry: Water volumes, Oak Slabs (0.5m), Torches, Campfires, Cross Flora
    for (int ly = 0; ly < kChunkSizeY; ++ly) {
        for (int lz = 0; lz < kChunkSizeZ; ++lz) {
            for (int lx = 0; lx < kChunkSizeX; ++lx) {
                const BlockId bid = input.SampleLocal(lx, ly, lz);
                if (bid == BlockId::Air || isFullCubeBlock(bid)) continue;
                const auto& sp = GetBlockSpec(bid);
                const forge::math::Vec3 org{static_cast<float>(lx), static_cast<float>(ly),
                                            static_cast<float>(lz)};
                const int sky = sampleSkyClamped(lx, std::min(kChunkSizeY - 1, ly + 1), lz);
                const int blk = sampleBlkClamped(lx, ly, lz);

                if (bid == BlockId::Water) {
                    const BlockId nbUp = input.SampleLocal(lx, ly + 1, lz);
                    if (nbUp == BlockId::Water) continue;
                    const float topY = org.y + 0.86f;
                    const std::uint32_t vb =
                        static_cast<std::uint32_t>(out.waterMesh.vertices.size());
                    const forge::math::Vec4 col = bakeVertexColor(sky, blk, 0, 1.0f, 0.78f);
                    const forge::math::Vec3 pts[4] = {{org.x, topY, org.z + 1},
                                                      {org.x + 1, topY, org.z + 1},
                                                      {org.x + 1, topY, org.z},
                                                      {org.x, topY, org.z}};
                    const forge::math::Vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                    for (int vi = 0; vi < 4; ++vi) {
                        forge::assets::Vertex vt;
                        vt.position = pts[vi];
                        vt.normal = {0, 1, 0};
                        vt.uv = uvs[vi];
                        vt.color = col;
                        vt.joints = {sp.tileTop, 0, 0, 0};
                        out.waterMesh.vertices.push_back(vt);
                    }
                    out.waterMesh.indices.insert(out.waterMesh.indices.end(),
                                                 {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
                } else if (bid == BlockId::OakSlab) {
                    const float h = 0.50f;
                    struct SlabFace {
                        forge::math::Vec3 p0, p1, p2, p3, n;
                        float shade;
                    };
                    const SlabFace sfs[6] = {
                        {{0, h, 1}, {1, h, 1}, {1, h, 0}, {0, h, 0}, {0, 1, 0}, 1.0f},
                        {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}, {0, -1, 0}, 0.58f},
                        {{1, 0, 1}, {1, 0, 0}, {1, h, 0}, {1, h, 1}, {1, 0, 0}, 0.84f},
                        {{0, 0, 0}, {0, 0, 1}, {0, h, 1}, {0, h, 0}, {-1, 0, 0}, 0.80f},
                        {{0, 0, 1}, {1, 0, 1}, {1, h, 1}, {0, h, 1}, {0, 0, 1}, 0.90f},
                        {{1, 0, 0}, {0, 0, 0}, {0, h, 0}, {1, h, 0}, {0, 0, -1}, 0.86f},
                    };
                    for (int fi = 0; fi < 6; ++fi) {
                        const auto& sf = sfs[fi];
                        const std::uint32_t vb =
                            static_cast<std::uint32_t>(out.opaqueMesh.vertices.size());
                        const forge::math::Vec4 col = bakeVertexColor(sky, blk, 0, sf.shade, 1.0f);
                        const forge::math::Vec3 pts[4] = {sf.p0, sf.p1, sf.p2, sf.p3};
                        const float vTop = (fi < 2) ? 1.0f : h;
                        const forge::math::Vec2 uvs[4] = {{0, vTop}, {1, vTop}, {1, 0}, {0, 0}};
                        for (int vi = 0; vi < 4; ++vi) {
                            forge::assets::Vertex vt;
                            vt.position = org + pts[vi];
                            vt.normal = sf.n;
                            vt.uv = uvs[vi];
                            vt.color = col;
                            vt.joints = {sp.tileTop, 0, 0, 0};
                            out.opaqueMesh.vertices.push_back(vt);
                        }
                        out.opaqueMesh.indices.insert(out.opaqueMesh.indices.end(),
                                                      {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
                    }
                } else if (bid == BlockId::Torch || bid == BlockId::Campfire) {
                    const float wBox = (bid == BlockId::Torch) ? 0.20f : 0.72f;
                    const float hBox = (bid == BlockId::Torch) ? 0.68f : 0.40f;
                    const float xOff = (1.0f - wBox) * 0.5f;
                    const forge::math::Vec4 col = {1.15f, 1.02f, 0.82f, 1.0f};
                    struct RodFace {
                        forge::math::Vec3 p0, p1, p2, p3, n;
                    };
                    const RodFace rfs[5] = {
                        {{xOff, hBox, xOff + wBox}, {xOff + wBox, hBox, xOff + wBox}, {xOff + wBox, hBox, xOff}, {xOff, hBox, xOff}, {0, 1, 0}},
                        {{xOff + wBox, 0, xOff + wBox}, {xOff + wBox, 0, xOff}, {xOff + wBox, hBox, xOff}, {xOff + wBox, hBox, xOff + wBox}, {1, 0, 0}},
                        {{xOff, 0, xOff}, {xOff, 0, xOff + wBox}, {xOff, hBox, xOff + wBox}, {xOff, hBox, xOff}, {-1, 0, 0}},
                        {{xOff, 0, xOff + wBox}, {xOff + wBox, 0, xOff + wBox}, {xOff + wBox, hBox, xOff + wBox}, {xOff, hBox, xOff + wBox}, {0, 0, 1}},
                        {{xOff + wBox, 0, xOff}, {xOff, 0, xOff}, {xOff, hBox, xOff}, {xOff + wBox, hBox, xOff}, {0, 0, -1}},
                    };
                    for (const auto& rf : rfs) {
                        const std::uint32_t vb =
                            static_cast<std::uint32_t>(out.cutoutMesh.vertices.size());
                        const forge::math::Vec3 pts[4] = {rf.p0, rf.p1, rf.p2, rf.p3};
                        const forge::math::Vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                        for (int vi = 0; vi < 4; ++vi) {
                            forge::assets::Vertex vt;
                            vt.position = org + pts[vi];
                            vt.normal = rf.n;
                            vt.uv = uvs[vi];
                            vt.color = col;
                            vt.joints = {sp.tileTop, 0, 0, 0};
                            out.cutoutMesh.vertices.push_back(vt);
                        }
                        out.cutoutMesh.indices.insert(out.cutoutMesh.indices.end(),
                                                      {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
                    }
                } else if (sp.crossPlant) {
                    const forge::math::Vec4 col = bakeVertexColor(sky, blk, 0, 0.95f, 1.0f);
                    const forge::math::Vec3 blades[2][4] = {
                        {{0.15f, 0, 0.15f}, {0.85f, 0, 0.85f}, {0.85f, 0.88f, 0.85f}, {0.15f, 0.88f, 0.15f}},
                        {{0.85f, 0, 0.15f}, {0.15f, 0, 0.85f}, {0.15f, 0.88f, 0.85f}, {0.85f, 0.88f, 0.15f}},
                    };
                    const forge::math::Vec3 bladeNorms[2] = {{0.707f, 0.25f, -0.707f},
                                                            {-0.707f, 0.25f, -0.707f}};
                    for (int bi = 0; bi < 2; ++bi) {
                        const std::uint32_t vb =
                            static_cast<std::uint32_t>(out.cutoutMesh.vertices.size());
                        const forge::math::Vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                        for (int vi = 0; vi < 4; ++vi) {
                            forge::assets::Vertex vt;
                            vt.position = org + blades[bi][vi];
                            vt.normal = glm::normalize(bladeNorms[bi]);
                            vt.uv = uvs[vi];
                            vt.color = col;
                            vt.joints = {sp.tileTop, 0, 0, 0};
                            out.cutoutMesh.vertices.push_back(vt);
                        }
                        out.cutoutMesh.indices.insert(out.cutoutMesh.indices.end(),
                                                      {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
                    }
                }
            }
        }
    }

    auto finalizeMesh = [](forge::assets::MeshData& m) {
        if (!m.indices.empty()) {
            m.ComputeTangents();
            m.RecalculateBounds();
        }
    };
    finalizeMesh(out.opaqueMesh);
    finalizeMesh(out.cutoutMesh);
    finalizeMesh(out.waterMesh);
    return out;
}

forge::assets::MeshData BuildChunkMesh(const VoxelChunk& chunk,
                                       const std::function<BlockId(int, int, int)>& /*sampleWorld*/) {
    ChunkMeshInput in;
    in.grid[1][1] = chunk;
    in.present[1][1] = true;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dz == 0) continue;
            auto& n = in.grid[static_cast<std::size_t>(dz + 1)][static_cast<std::size_t>(dx + 1)];
            n.cx = chunk.cx + dx;
            n.cz = chunk.cz + dz;
            GenerateChunkTerrain(n, 202607U);
            in.present[static_cast<std::size_t>(dz + 1)][static_cast<std::size_t>(dx + 1)] = true;
        }
    }
    return BuildChunkMeshes(in).opaqueMesh;
}

forge::assets::MeshData BuildSelectionBoxMesh() {
    forge::assets::MeshData mesh;
    const forge::math::Vec4 c{1.0f, 0.96f, 0.55f, 1.0f};
    const float lo = -0.506f;
    const float hi = 0.506f;
    const float t = 0.014f;
    // Complete centered wireframe-style thin edge bars along all 12 edges of unit cube [-0.5..0.5]^3
    for (int e = 0; e < 4; ++e) {
        const float ex = (e == 1 || e == 2) ? hi : lo;
        const float ez = (e >= 2) ? hi : lo;
        AppendBox(mesh, {ex, 0.0f, ez}, {t, 0.506f, t}, c);
    }
    for (int yIdx = 0; yIdx < 2; ++yIdx) {
        const float y = (yIdx == 0) ? lo : hi;
        AppendBox(mesh, {0.0f, y, lo}, {0.506f, t, t}, c);
        AppendBox(mesh, {0.0f, y, hi}, {0.506f, t, t}, c);
        AppendBox(mesh, {lo, y, 0.0f}, {t, t, 0.506f}, c);
        AppendBox(mesh, {hi, y, 0.0f}, {t, t, 0.506f}, c);
    }
    mesh.ComputeTangents();
    mesh.RecalculateBounds();
    return mesh;
}

forge::assets::MeshData BuildSheepMobMesh() {
    forge::assets::MeshData m;
    const forge::math::Vec4 fleece{0.94f, 0.94f, 0.90f, 1.0f};
    const forge::math::Vec4 skin{0.34f, 0.30f, 0.32f, 1.0f};
    const forge::math::Vec4 eye{0.06f, 0.06f, 0.08f, 1.0f};
    const forge::math::Vec4 muzzle{0.82f, 0.64f, 0.60f, 1.0f};
    // Wool torso + small wool tail at +Z; dark face, eyes, and pink muzzle facing local -Z
    AppendBox(m, {0.0f, 0.58f, 0.0f}, {0.32f, 0.26f, 0.44f}, fleece);
    AppendBox(m, {0.0f, 0.62f, 0.46f}, {0.10f, 0.09f, 0.07f}, fleece);
    AppendBox(m, {0.0f, 0.72f, -0.48f}, {0.18f, 0.17f, 0.20f}, skin);
    AppendBox(m, {-0.10f, 0.77f, -0.685f}, {0.035f, 0.035f, 0.015f}, eye);
    AppendBox(m, {0.10f, 0.77f, -0.685f}, {0.035f, 0.035f, 0.015f}, eye);
    AppendBox(m, {0.0f, 0.65f, -0.69f}, {0.09f, 0.055f, 0.02f}, muzzle);
    AppendBox(m, {-0.18f, 0.19f, -0.28f}, {0.07f, 0.19f, 0.07f}, skin);
    AppendBox(m, {0.18f, 0.19f, -0.28f}, {0.07f, 0.19f, 0.07f}, skin);
    AppendBox(m, {-0.18f, 0.19f, 0.28f}, {0.07f, 0.19f, 0.07f}, skin);
    AppendBox(m, {0.18f, 0.19f, 0.28f}, {0.07f, 0.19f, 0.07f}, skin);
    m.ComputeTangents();
    m.RecalculateBounds();
    return m;
}

forge::assets::MeshData BuildSlimeMobMesh() {
    forge::assets::MeshData m;
    const forge::math::Vec4 outer{0.22f, 0.76f, 0.28f, 1.0f};
    const forge::math::Vec4 eye{0.08f, 0.12f, 0.08f, 1.0f};
    // Face unambiguously along local -Z
    AppendBox(m, {0.0f, 0.36f, 0.0f}, {0.36f, 0.36f, 0.36f}, outer);
    AppendBox(m, {-0.14f, 0.46f, -0.37f}, {0.06f, 0.06f, 0.02f}, eye);
    AppendBox(m, {0.14f, 0.46f, -0.37f}, {0.06f, 0.06f, 0.02f}, eye);
    AppendBox(m, {0.0f, 0.26f, -0.37f}, {0.10f, 0.045f, 0.02f}, eye);
    m.ComputeTangents();
    m.RecalculateBounds();
    return m;
}

forge::assets::MeshData BuildDropItemMesh(BlockId id) {
    forge::assets::MeshData m;
    const BlockSpec& sp = GetBlockSpec(id);
    const forge::math::Vec3 hx =
        (id == BlockId::Stick)
            ? forge::math::Vec3{0.045f, 0.18f, 0.045f}
            : ((id == BlockId::Torch)
                   ? forge::math::Vec3{0.055f, 0.18f, 0.055f}
                   : ((id == BlockId::OakSlab) ? forge::math::Vec3{0.15f, 0.08f, 0.15f}
                                               : forge::math::Vec3{0.145f, 0.145f, 0.145f}));
    const forge::math::Vec3 c{0.0f, hx.y, 0.0f};
    const forge::math::Vec3 mn = c - hx;
    const forge::math::Vec3 mx = c + hx;
    struct DropFace {
        forge::math::Vec3 p0, p1, p2, p3, n;
        int tile;
        float shade;
    };
    const DropFace faces[6] = {
        {{mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}, {0, 1, 0}, sp.tileTop, 1.0f},
        {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z}, {0, -1, 0}, sp.tileBottom, 0.65f},
        {{mx.x, mn.y, mx.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {1, 0, 0}, sp.tileSide, 0.88f},
        {{mn.x, mn.y, mn.z}, {mn.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mn.x, mx.y, mn.z}, {-1, 0, 0}, sp.tileSide, 0.84f},
        {{mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}, {0, 0, 1}, sp.tileSide, 0.94f},
        {{mx.x, mn.y, mn.z}, {mn.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {0, 0, -1}, sp.tileSide, 0.90f},
    };
    for (const auto& f : faces) {
        const std::uint32_t vb = static_cast<std::uint32_t>(m.vertices.size());
        const forge::math::Vec4 col{f.shade, f.shade, f.shade, 1.0f};
        const forge::math::Vec3 pts[4] = {f.p0, f.p1, f.p2, f.p3};
        const forge::math::Vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        for (int vi = 0; vi < 4; ++vi) {
            forge::assets::Vertex vt;
            vt.position = pts[vi];
            vt.normal = f.n;
            vt.color = col;
            vt.uv = uvs[vi];
            vt.joints = {f.tile, 0, 0, 0};
            m.vertices.push_back(vt);
        }
        m.indices.insert(m.indices.end(), {vb, vb + 1, vb + 2, vb, vb + 2, vb + 3});
    }
    m.ComputeTangents();
    m.RecalculateBounds();
    return m;
}

namespace {

forge::assets::PbrMaterialAsset CreateBlockTileSet(bool cutout) {
    forge::assets::PbrMaterialAsset mat;
    mat.metallic = 0.02f;
    mat.roughness = cutout ? 0.88f : 0.84f;
    mat.pixelArtFilter = true;
    mat.alphaCutout = cutout;
    mat.alphaCutoff = 0.45f;

    constexpr int kTilePx = 64;
    mat.albedoArray.resize(kNumAtlasTiles);
    mat.normalArray.resize(kNumAtlasTiles);

    struct Rgba {
        std::uint8_t r, g, b, a;
    };
    auto putPx = [&](int tile, int px, int py, Rgba c) {
        auto& aTex = mat.albedoArray[static_cast<std::size_t>(tile)];
        auto& nTex = mat.normalArray[static_cast<std::size_t>(tile)];
        const std::size_t idx =
            (static_cast<std::size_t>(py) * kTilePx + static_cast<std::size_t>(px)) * 4ULL;
        aTex.rgbaPixels[idx + 0] = c.r;
        aTex.rgbaPixels[idx + 1] = c.g;
        aTex.rgbaPixels[idx + 2] = c.b;
        aTex.rgbaPixels[idx + 3] = c.a;
        nTex.rgbaPixels[idx + 0] = 128U;
        nTex.rgbaPixels[idx + 1] = 128U;
        nTex.rgbaPixels[idx + 2] = 255U;
        nTex.rgbaPixels[idx + 3] = 255U;
    };

    for (int tile = 0; tile < kNumAtlasTiles; ++tile) {
        mat.albedoArray[static_cast<std::size_t>(tile)] = {
            kTilePx, kTilePx,
            std::vector<std::uint8_t>(static_cast<std::size_t>(kTilePx) * kTilePx * 4ULL, 255U)};
        mat.normalArray[static_cast<std::size_t>(tile)] = {
            kTilePx, kTilePx,
            std::vector<std::uint8_t>(static_cast<std::size_t>(kTilePx) * kTilePx * 4ULL, 255U)};
        for (int py = 0; py < kTilePx; ++py) {
            for (int px = 0; px < kTilePx; ++px) {
                // True 16x16 pixel-art texel grid mapped cleanly onto 64x64 array layer
                const int tx = px / 4;
                const int ty = py / 4;
                const std::uint32_t h = Hash3(tx, ty, tile, 12345U);
                const int grain = static_cast<int>(h & 31U) - 16;
                auto cu8 = [](int v) -> std::uint8_t {
                    return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
                };
                Rgba c{180, 180, 180, 255};

                switch (tile) {
                case 0: // Grass Top
                    c = {cu8(86 + grain), cu8(172 + grain), cu8(64 + grain / 2), 255};
                    break;
                case 1: // Grass Side
                    if (ty < 3 + static_cast<int>((Hash3(tx, 0, 1, 777U) & 1U))) {
                        c = {cu8(84 + grain), cu8(170 + grain), cu8(62 + grain / 2), 255};
                    } else {
                        c = {cu8(126 + grain), cu8(86 + grain), cu8(52 + grain / 2), 255};
                    }
                    break;
                case 2: // Dirt
                    c = {cu8(126 + grain), cu8(86 + grain), cu8(52 + grain / 2), 255};
                    break;
                case 3: // Stone
                    c = {cu8(136 + grain), cu8(140 + grain), cu8(148 + grain), 255};
                    break;
                case 4: // Sand
                    c = {cu8(228 + grain / 2), cu8(206 + grain / 2), cu8(138 + grain / 2), 255};
                    break;
                case 5: // Sandstone
                    c = {cu8(204 + (ty / 2) * 3), cu8(178 + (ty / 2) * 3), 112, 255};
                    break;
                case 6: // Wood Log Side
                    c = ((tx & 3) == 1)
                            ? Rgba{cu8(78 + grain / 2), cu8(54 + grain / 2), 34, 255}
                            : Rgba{cu8(108 + grain / 2), cu8(76 + grain / 2), 46, 255};
                    break;
                case 7: // Wood Log Top
                    c = (std::max(std::abs(tx - 7), std::abs(ty - 7)) & 1)
                            ? Rgba{168, 128, 80, 255}
                            : Rgba{128, 92, 54, 255};
                    break;
                case 8: { // Alpha-Cutout Crisp Leaves
                    const bool hole = ((h & 7U) == 0U) && ((tx + ty) % 3 == 0);
                    c = hole ? Rgba{42, 112, 38, 0}
                             : Rgba{cu8(58 + grain), cu8(146 + grain), cu8(52 + grain / 2), 255};
                    break;
                }
                case 9: // Planks
                    c = ((ty & 3) == 0 || ((tx + (ty / 4) * 8) & 15) == 0)
                            ? Rgba{132, 92, 50, 255}
                            : Rgba{cu8(188 + grain / 2), cu8(140 + grain / 2), 80, 255};
                    break;
                case 10: // Cobble
                    c = ((tx & 3) == 0 || ((ty + (tx / 4) * 2) & 3) == 0)
                            ? Rgba{80, 84, 92, 255}
                            : Rgba{cu8(126 + grain), cu8(130 + grain), cu8(136 + grain), 255};
                    break;
                case 11: // Brick
                    c = ((ty & 3) == 0 || ((tx + (ty / 4) * 4) & 7) == 0)
                            ? Rgba{204, 198, 190, 255}
                            : Rgba{cu8(170 + grain / 2), cu8(68 + grain / 2), 54, 255};
                    break;
                case 12: { // Glass with alpha-cutout frame + specular streak
                    const bool frame = (tx == 0 || tx == 15 || ty == 0 || ty == 15);
                    const bool shine = (tx + ty == 6 || tx + ty == 19);
                    c = frame ? Rgba{210, 240, 252, 255}
                              : (shine ? Rgba{236, 250, 255, 190} : Rgba{120, 200, 224, 48});
                    break;
                }
                case 13: // Torch
                    c = (ty < 4) ? Rgba{255, 224, 92, 255} : Rgba{112, 76, 40, 255};
                    break;
                case 14: case 15: case 16: case 17: {
                    const bool ore = (Hash3(tx / 2, ty / 2, tile, 999U) & 7U) == 0U;
                    if (!ore) {
                        c = {cu8(134 + grain), cu8(138 + grain), cu8(146 + grain), 255};
                    } else if (tile == 14) {
                        c = {28, 30, 36, 255};
                    } else if (tile == 15) {
                        c = {210, 180, 152, 255};
                    } else if (tile == 16) {
                        c = {248, 210, 50, 255};
                    } else {
                        c = {70, 240, 252, 255};
                    }
                    break;
                }
                case 18: // Snow
                    c = {cu8(238 + grain / 2), cu8(246 + grain / 2), 255, 255};
                    break;
                case 19: // Cactus
                    c = ((tx % 3) == 0) ? Rgba{32, 100, 38, 255} : Rgba{58, 148, 60, 255};
                    break;
                case 20: // Water
                    c = {cu8(42 + grain / 2), cu8(122 + grain / 2), cu8(220 + grain / 2), 196};
                    break;
                case 21: // Bedrock
                    c = {cu8(44 + grain / 2), cu8(46 + grain / 2), cu8(52 + grain / 2), 255};
                    break;
                case 22: { // TallGrass Cross Cutout
                    const bool stalk = (ty > 4) && ((tx == 3 || tx == 6 || tx == 9 || tx == 12) ||
                                                    (ty > 9 && (tx % 2 == 1)));
                    c = stalk ? Rgba{cu8(66 + grain), cu8(168 + grain), 52, 255}
                              : Rgba{40, 120, 40, 0};
                    break;
                }
                case 23: { // Wildflower Cross Cutout
                    const bool stem = (ty >= 7 && (tx == 7 || tx == 8));
                    const bool petals = (ty >= 3 && ty <= 7 && tx >= 5 && tx <= 10);
                    if (petals && !(tx == 7 && ty == 5)) {
                        c = {250, 206, 48, 255};
                    } else if (petals) {
                        c = {220, 110, 24, 255};
                    } else if (stem) {
                        c = {58, 146, 48, 255};
                    } else {
                        c = {60, 140, 50, 0};
                    }
                    break;
                }
                case 24: // Glowstone
                    c = ((tx & 3) == 0 || (ty & 3) == 0)
                            ? Rgba{198, 142, 62, 255}
                            : Rgba{255, 224, 134, 255};
                    break;
                case 25: // Campfire logs + ember core
                    c = (ty > 5 && tx > 4 && tx < 11) ? Rgba{255, 138, 32, 255}
                                                      : Rgba{112, 74, 40, 255};
                    break;
                case 26: { // Crafting Table Top (16x16 oak frame + iconic 3x3 dark grid lines)
                    const bool outer = (tx <= 1 || tx >= 14 || ty <= 1 || ty >= 14);
                    const bool grid = (!outer && (tx == 5 || tx == 10 || ty == 5 || ty == 10));
                    c = outer ? Rgba{cu8(116 + grain / 2), cu8(78 + grain / 2), 42, 255}
                              : (grid ? Rgba{58, 40, 24, 255}
                                      : Rgba{cu8(192 + grain / 2), cu8(146 + grain / 2), 88, 255});
                    break;
                }
                case 27: // Crafting Table Side (planks + saw/tool strip)
                default: {
                    const bool trim = (ty <= 1 || ty >= 14 || tx == 0 || tx == 15);
                    const bool toolBlade = (ty >= 4 && ty <= 9 && (tx == 4 || tx == 5 || tx == 11));
                    const bool toolHandle = (ty >= 2 && ty <= 4 && (tx == 4 || tx == 5 || tx == 11));
                    c = trim ? Rgba{106, 72, 38, 255}
                             : (toolBlade ? Rgba{170, 182, 196, 255}
                                          : (toolHandle ? Rgba{76, 50, 28, 255}
                                                        : Rgba{cu8(182 + grain / 2), cu8(136 + grain / 2), 80, 255}));
                    break;
                }
                }
                putPx(tile, px, py, c);
            }
        }
    }
    return mat;
}

} // namespace

forge::assets::PbrMaterialAsset CreateBlockAtlasMaterial() {
    return CreateBlockTileSet(false);
}

forge::assets::PbrMaterialAsset CreateBlockCutoutMaterial() {
    return CreateBlockTileSet(true);
}

forge::assets::PbrMaterialAsset CreateBlockWaterMaterial() {
    auto mat = CreateBlockTileSet(false);
    mat.baseColor = {1.0f, 1.0f, 1.0f, 0.72f};
    mat.roughness = 0.12f;
    mat.metallic = 0.06f;
    return mat;
}

} // namespace blockforge
