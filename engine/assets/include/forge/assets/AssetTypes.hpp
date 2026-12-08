#pragma once

#include "forge/core/Math.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace forge::assets {

struct Vertex {
    forge::math::Vec3 position{0.0f};
    forge::math::Vec3 normal{0.0f, 1.0f, 0.0f};
    forge::math::Vec2 uv{0.0f};
    forge::math::Vec4 color{1.0f};
    forge::math::Vec4 tangent{1.0f, 0.0f, 0.0f, 1.0f};
    forge::math::IVec4 joints{0, 0, 0, 0};
    forge::math::Vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
};

struct MeshData {
    static constexpr std::uint32_t kMagic = 0x48534D46u; // "FMSH"
    static constexpr std::uint32_t kVersion = 2;

    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    forge::math::AABB bounds;
    bool hasSkin{false};

    void RecalculateBounds();
    void ComputeTangents();
    bool SaveCooked(const std::filesystem::path& path) const;
    static bool LoadCooked(const std::filesystem::path& path, MeshData& outMesh);
};

struct TextureData {
    static constexpr std::uint32_t kMagic = 0x58455446u; // "FTEX"
    static constexpr std::uint32_t kVersion = 1;

    std::uint32_t width{0};
    std::uint32_t height{0};
    std::vector<std::uint8_t> rgbaPixels;

    bool SaveCooked(const std::filesystem::path& path) const;
    static bool LoadCooked(const std::filesystem::path& path, TextureData& outTex);
};

struct PbrMaterialAsset {
    forge::math::Vec4 baseColor{1.0f};
    forge::math::Vec3 emissiveColor{0.0f};
    float metallic{0.0f};
    float roughness{0.5f};
    bool pixelArtFilter{false};
    bool alphaCutout{false};
    float alphaCutoff{0.5f};
    std::optional<TextureData> albedoTex;
    std::optional<TextureData> normalTex;
    std::optional<TextureData> metallicRoughnessTex;
    std::optional<TextureData> aoTex;
    std::optional<TextureData> emissiveTex;
    std::vector<TextureData> albedoArray;
    std::vector<TextureData> normalArray;
};

struct SkeletonJoint {
    std::string name;
    int parentIndex{-1};
    forge::math::Mat4 inverseBindMatrix{1.0f};
    forge::math::Transform bindPose;
};

struct AnimationKeyframeVec3 {
    float time{0.0f};
    forge::math::Vec3 value{0.0f};
};

struct AnimationKeyframeQuat {
    float time{0.0f};
    forge::math::Quat value{1.0f, 0.0f, 0.0f, 0.0f};
};

struct JointAnimationChannel {
    int jointIndex{-1};
    std::vector<AnimationKeyframeVec3> translations;
    std::vector<AnimationKeyframeQuat> rotations;
    std::vector<AnimationKeyframeVec3> scales;
};

struct AnimationClip {
    std::string name{"Idle"};
    float duration{1.0f};
    std::vector<JointAnimationChannel> channels;
};

struct GltfModelAsset {
    MeshData mesh;
    PbrMaterialAsset material;
    std::vector<SkeletonJoint> joints;
    std::vector<AnimationClip> animations;
};

struct GlyphMetric {
    float x0{0.0f}, y0{0.0f}, x1{0.0f}, y1{0.0f};
    float u0{0.0f}, v0{0.0f}, u1{0.0f}, v1{0.0f};
    float advance{0.0f};
};

struct FontAtlasData {
    std::uint32_t width{512};
    std::uint32_t height{512};
    float pixelHeight{24.0f};
    std::vector<std::uint8_t> alphaPixels;
    std::array<GlyphMetric, 96> asciiGlyphs{}; // ASCII 32..127
};

} // namespace forge::assets
