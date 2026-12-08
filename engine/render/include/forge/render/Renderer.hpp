#pragma once

#include "forge/assets/AssetTypes.hpp"
#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"
#include "forge/rhi/RhiDevice.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace forge::render {

struct GpuMesh {
    std::unique_ptr<rhi::IBuffer> vertexBuffer;
    std::unique_ptr<rhi::IBuffer> indexBuffer;
    std::uint32_t indexCount{0};
    forge::math::AABB bounds;
    bool hasSkin{false};
};

struct GpuMaterial {
    std::unique_ptr<rhi::ITexture> albedo;
    std::unique_ptr<rhi::ITexture> normal;
    std::unique_ptr<rhi::ITexture> metallicRoughness;
    std::unique_ptr<rhi::ITexture> ao;
    std::unique_ptr<rhi::ITexture> emissive;
    std::unique_ptr<rhi::ITexture> albedoArray;
    std::unique_ptr<rhi::ITexture> normalArray;
    forge::math::Vec4 baseColor{1.0f};
    forge::math::Vec3 emissiveColor{0.0f};
    float metallic{1.0f};
    float roughness{1.0f};
    bool useTileArray{false};
    bool alphaCutout{false};
    float alphaCutoff{0.5f};
};

struct RenderCamera {
    forge::math::Mat4 view{1.0f};
    forge::math::Mat4 proj{1.0f};
    forge::math::Vec3 position{0.0f, 3.0f, 7.0f};
    float nearClip{0.1f};
    float farClip{250.0f};
};

enum class DebugViewMode : std::uint8_t {
    None = 0,
    Wireframe,
    ChunkBorders,
    UvVisualization,
    Normals,
    LightValues,
    AoOnly,
    AtlasTileIndex,
    Depth,
    BoundingBoxes
};

struct RenderSettings {
    float exposure{1.05f};
    float brightness{1.0f};
    float gamma{2.2f};
    float bloomIntensity{0.25f};
    float ssaoStrength{0.55f};
    float fogDensity{0.008f};
    forge::math::Vec3 fogColor{0.68f, 0.77f, 0.89f};
    std::uint32_t selectedEntityId{0};
    float cameraFovDeg{70.0f};
    bool enableShadows{true};
    bool enableSsao{true};
    bool enableBloom{true};
    bool enableMsaa{true};
    bool enableFxaa{true};

    DebugViewMode debugView{DebugViewMode::None};
    bool debugWireframe{false};
    bool debugChunkBorders{false};
    bool debugBoundingBoxes{false};
    float debugAtlasCols{8.0f};
    float debugAtlasRows{4.0f};
    float debugChunkSize{16.0f};
};

struct ParticleGpuInstance {
    forge::math::Vec4 posSize{0.0f, 0.0f, 0.0f, 0.5f};
    forge::math::Vec4 color{1.0f};
    forge::math::Vec4 uvRectRot{0.0f, 0.0f, 0.5f, 0.0f}; // u0, v0, uvScale, rotRad
};

struct ParticleRenderBatch {
    std::vector<ParticleGpuInstance> alphaInstances;
    std::vector<ParticleGpuInstance> additiveInstances;
};

struct SpriteVertex {
    forge::math::Vec2 pos{0.0f};
    forge::math::Vec2 uv{0.0f};
    forge::math::Vec4 color{1.0f};
};

struct SpriteDrawRun {
    std::uint32_t indexOffset{0};
    std::uint32_t indexCount{0};
    rhi::ITexture* texture{nullptr};
};

/// @brief Batched 2D quad/sprite/shape/text HUD renderer.
class SpriteBatch2D {
public:
    void Clear() {
        m_vertices.clear();
        m_indices.clear();
        m_runs.clear();
    }

    /// @brief Sets an optional virtual 2D coordinate canvas size (0 = use swapchain pixels).
    void SetLogicalSize(float width, float height) {
        m_logicalWidth = width;
        m_logicalHeight = height;
    }

    [[nodiscard]] float LogicalWidth() const { return m_logicalWidth; }
    [[nodiscard]] float LogicalHeight() const { return m_logicalHeight; }

    void DrawQuad(float x,
                  float y,
                  float w,
                  float h,
                  const forge::math::Vec4& color = {1.0f, 1.0f, 1.0f, 1.0f},
                  float u0 = 0.0f,
                  float v0 = 0.0f,
                  float u1 = 1.0f,
                  float v1 = 1.0f,
                  rhi::ITexture* texture = nullptr);

    void DrawQuadRotated(float cx,
                         float cy,
                         float w,
                         float h,
                         float angleRad,
                         const forge::math::Vec4& color = {1.0f, 1.0f, 1.0f, 1.0f},
                         rhi::ITexture* texture = nullptr,
                         float u0 = 0.0f,
                         float v0 = 0.0f,
                         float u1 = 1.0f,
                         float v1 = 1.0f);

    void DrawCircle(float cx,
                    float cy,
                    float radius,
                    const forge::math::Vec4& color,
                    int segments = 24);

    void DrawRing(float cx,
                  float cy,
                  float innerRadius,
                  float outerRadius,
                  float startAngleRad,
                  float endAngleRad,
                  const forge::math::Vec4& color,
                  int segments = 32);

    void DrawLine(float x0,
                  float y0,
                  float x1,
                  float y1,
                  float thickness,
                  const forge::math::Vec4& color);

    void DrawRectOutline(float x,
                         float y,
                         float w,
                         float h,
                         float thickness,
                         const forge::math::Vec4& color);

    void DrawText(const assets::FontAtlasData& font,
                  rhi::ITexture* fontTexture,
                  float x,
                  float y,
                  float scale,
                  const forge::math::Vec4& color,
                  std::string_view text);

    [[nodiscard]] static float MeasureTextWidth(const assets::FontAtlasData& font,
                                                float scale,
                                                std::string_view text);

    [[nodiscard]] const std::vector<SpriteVertex>& Vertices() const { return m_vertices; }
    [[nodiscard]] const std::vector<std::uint32_t>& Indices() const { return m_indices; }
    [[nodiscard]] const std::vector<SpriteDrawRun>& Runs() const { return m_runs; }

private:
    void RecordRun(rhi::ITexture* texture, std::uint32_t addedIndexCount);

    std::vector<SpriteVertex> m_vertices;
    std::vector<std::uint32_t> m_indices;
    std::vector<SpriteDrawRun> m_runs;
    float m_logicalWidth{0.0f};
    float m_logicalHeight{0.0f};
};

/// @brief Modern HDR PBR + IBL + 3-Cascade CSM + SSAO + Bloom + FXAA + Soft Particle Renderer.
class Renderer {
public:
    static constexpr std::uint32_t kMaxParticles = 150000;

    bool Init(rhi::IGpuDevice* device, rhi::TextureFormat outputFormat);
    void Shutdown();

    /// @brief Explicitly authorizes editor/diagnostic debug overlays (off by default in game builds).
    void SetDebugOverlayCapable(bool enabled) { m_debugOverlayCapable = enabled; }
    [[nodiscard]] bool IsDebugOverlayCapable() const { return m_debugOverlayCapable; }

    std::shared_ptr<GpuMesh> GetOrCreateMesh(const std::string& meshPath);
    std::shared_ptr<GpuMesh> UploadMesh(const std::string& key, const assets::MeshData& mesh);
    std::shared_ptr<GpuMaterial> UploadMaterial(const std::string& key,
                                                const assets::PbrMaterialAsset& mat);
    std::shared_ptr<GpuMaterial> GetOrCreateMaterial(const std::string& key);
    std::unique_ptr<rhi::ITexture> UploadTexture(const assets::TextureData& tex,
                                                 bool srgb = true,
                                                 bool generateMips = true,
                                                 bool magNearest = false,
                                                 bool renormalizeNormal = false);
    std::unique_ptr<rhi::ITexture> UploadTextureArray(std::span<const assets::TextureData> layers,
                                                      bool srgb = true,
                                                      bool generateMips = true,
                                                      bool magNearest = false,
                                                      bool renormalizeNormal = false);
    std::unique_ptr<rhi::ITexture> UploadFontTexture(const assets::FontAtlasData& font);

    void SetBoneMatrices(const std::vector<forge::math::Mat4>& bones);

    void RenderScene(rhi::ICommandList* cmd,
                     rhi::ISwapchain* swapchain,
                     rhi::ITexture* offscreenColor,
                     std::uint32_t width,
                     std::uint32_t height,
                     const forge::ecs::Registry& registry,
                     const RenderCamera* cameraOverride = nullptr,
                     const RenderSettings& settings = {},
                     const ParticleRenderBatch* particles = nullptr,
                     const SpriteBatch2D* overlay2D = nullptr);

    /// @brief Reads back the GPU Entity ID at pixel (x, y) from the last rendered ID buffer.
    [[nodiscard]] std::uint32_t PickEntityAtPixel(std::uint32_t x, std::uint32_t y);

    [[nodiscard]] std::uint32_t LastDrawCalls() const { return m_lastDrawCalls; }
    [[nodiscard]] std::uint32_t LastTriangles() const { return m_lastTriangles; }

private:
    void EnsureRenderTargets(std::uint32_t width, std::uint32_t height);
    GpuMaterial* ResolveMaterial(const std::string& key);

    rhi::IGpuDevice* m_device{nullptr};
    rhi::TextureFormat m_outputFormat{rhi::TextureFormat::RGBA8_UNORM};
    bool m_debugOverlayCapable{false};
    std::uint32_t m_maxMsaaSamples{1};

    // Default / IBL / Particle textures
    std::unique_ptr<rhi::ITexture> m_shadowAtlas;
    std::unique_ptr<rhi::ITexture> m_whiteTexture;
    std::unique_ptr<rhi::ITexture> m_flatNormalTexture;
    std::unique_ptr<rhi::ITexture> m_blackTexture;
    std::unique_ptr<rhi::ITexture> m_defaultMrTexture;
    std::unique_ptr<rhi::ITexture> m_whiteArrayTexture;
    std::unique_ptr<rhi::ITexture> m_flatNormalArrayTexture;
    std::unique_ptr<rhi::ITexture> m_particleAtlas;

    std::unique_ptr<rhi::ITexture> m_envCubemap;
    std::unique_ptr<rhi::ITexture> m_irradianceCubemap;
    std::unique_ptr<rhi::ITexture> m_prefilteredCubemap;
    std::unique_ptr<rhi::ITexture> m_brdfLut;

    // Screen-size targets
    std::uint32_t m_rtWidth{0};
    std::uint32_t m_rtHeight{0};
    std::unique_ptr<rhi::ITexture> m_hdrTarget;
    std::unique_ptr<rhi::ITexture> m_msaaHdrTarget;
    std::unique_ptr<rhi::ITexture> m_depthTarget;
    std::unique_ptr<rhi::ITexture> m_msaaDepthTarget;
    std::unique_ptr<rhi::ITexture> m_idTarget;
    std::unique_ptr<rhi::ITexture> m_idDepth;
    std::unique_ptr<rhi::ITexture> m_ssaoTarget;
    std::unique_ptr<rhi::ITexture> m_ssaoBlurredTarget;
    std::unique_ptr<rhi::ITexture> m_bloomA;
    std::unique_ptr<rhi::ITexture> m_bloomB;

    // Buffers
    std::unique_ptr<rhi::IBuffer> m_frameUbo;
    std::unique_ptr<rhi::IBuffer> m_particleUbo;
    std::unique_ptr<rhi::IBuffer> m_particleSsbo;
    std::unique_ptr<rhi::IBuffer> m_boneSsbo;
    std::unique_ptr<rhi::IBuffer> m_spriteVb;
    std::unique_ptr<rhi::IBuffer> m_spriteIb;
    std::unique_ptr<rhi::IBuffer> m_debugLineVb;
    std::unique_ptr<rhi::IBuffer> m_pickReadback;

    // Pipelines
    std::unique_ptr<rhi::IPipeline> m_shadowPipeline;
    std::unique_ptr<rhi::IPipeline> m_skyPipeline;
    std::unique_ptr<rhi::IPipeline> m_skyMsaaPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrMsaaPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrCutoutPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrCutoutMsaaPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrTranslucentPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrTranslucentMsaaPipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrWirePipeline;
    std::unique_ptr<rhi::IPipeline> m_pbrWireMsaaPipeline;
    std::unique_ptr<rhi::IPipeline> m_debugLinePipeline;
    std::unique_ptr<rhi::IPipeline> m_debugLineMsaaPipeline;
    std::unique_ptr<rhi::IPipeline> m_idPipeline;
    std::unique_ptr<rhi::IPipeline> m_ssaoPipeline;
    std::unique_ptr<rhi::IPipeline> m_ssaoBlurPipeline;
    std::unique_ptr<rhi::IPipeline> m_bloomBrightPipeline;
    std::unique_ptr<rhi::IPipeline> m_bloomBlurPipeline;
    std::unique_ptr<rhi::IPipeline> m_postPipeline;
    std::unique_ptr<rhi::IPipeline> m_particleAlphaPipeline;
    std::unique_ptr<rhi::IPipeline> m_particleAdditivePipeline;
    std::unique_ptr<rhi::IPipeline> m_spritePipeline;

    std::unordered_map<std::string, std::shared_ptr<GpuMesh>> m_meshCache;
    std::unordered_map<std::string, std::shared_ptr<GpuMaterial>> m_materialCache;
    std::uint32_t m_lastDrawCalls{0};
    std::uint32_t m_lastTriangles{0};
};

} // namespace forge::render
