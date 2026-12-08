#pragma once

#include "forge/assets/AssetTypes.hpp"

#include <filesystem>
#include <optional>
#include <span>

namespace forge::assets {

[[nodiscard]] std::optional<TextureData> LoadTextureFromFile(const std::filesystem::path& path);
[[nodiscard]] std::optional<TextureData> LoadTextureFromMemory(
    std::span<const std::uint8_t> encodedBytes);
bool SavePngFile(const std::filesystem::path& path,
                 std::uint32_t width,
                 std::uint32_t height,
                 std::span<const std::uint8_t> rgbaPixels);

[[nodiscard]] std::optional<MeshData> LoadGltfMesh(const std::filesystem::path& path);
[[nodiscard]] std::optional<GltfModelAsset> LoadGltfModel(const std::filesystem::path& path);
[[nodiscard]] std::optional<FontAtlasData> LoadFontAtlas(const std::filesystem::path& ttfPath,
                                                         float pixelHeight = 24.0f);

// Procedural mesh primitives (all include computed tangents).
[[nodiscard]] MeshData CreateCubeMesh(float halfExtent = 0.5f);
[[nodiscard]] MeshData CreatePlaneMesh(float width = 10.0f, float depth = 10.0f);
[[nodiscard]] MeshData CreateSphereMesh(float radius = 0.5f,
                                        std::uint32_t stacks = 24,
                                        std::uint32_t slices = 36);
[[nodiscard]] MeshData CreateCylinderMesh(float radius = 0.4f,
                                          float height = 1.5f,
                                          std::uint32_t slices = 24);

// Procedural PBR texture sets & soft/flipbook particle atlas.
[[nodiscard]] PbrMaterialAsset CreateProceduralGridMaterial(std::uint32_t size = 256);
[[nodiscard]] PbrMaterialAsset CreateProceduralMetalPlateMaterial(std::uint32_t size = 256);
[[nodiscard]] TextureData CreateParticleAtlasTexture(std::uint32_t size = 256);

struct PaddedTileUv {
    float u0{0.0f};
    float v0{0.0f};
    float u1{1.0f};
    float v1{1.0f};
};

/// @brief Computes padded atlas UVs inset by a half-texel inside each tile to eliminate bleeding.
[[nodiscard]] PaddedTileUv ComputePaddedTileUv(std::uint32_t col,
                                               std::uint32_t row,
                                               std::uint32_t cols,
                                               std::uint32_t rows,
                                               std::uint32_t tileSizePx,
                                               std::uint32_t paddingPx = 2);

/// @brief Packs tiles into an atlas with edge-replicated padding (at least 2px per tile side).
[[nodiscard]] TextureData PackPaddedTileAtlas(std::span<const TextureData> tiles,
                                              std::uint32_t cols,
                                              std::uint32_t rows,
                                              std::uint32_t paddingPx = 2);

/// @brief Generates a full CPU mipmap chain (sRGB-linear for albedo, renormalized for normals).
[[nodiscard]] std::vector<TextureData> GenerateMipChain(const TextureData& baseLevel,
                                                        bool srgbColor,
                                                        bool renormalizeNormal = false);

} // namespace forge::assets
